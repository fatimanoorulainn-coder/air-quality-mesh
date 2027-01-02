"""Public dashboard server.  python dashboard/server.py [--demo]
Keeps the InfluxDB token on the server and publishes only zone-level, fuzzed locations.
--demo treats 1 minute as 1 hour for the forecast (shows it runs, says nothing on accuracy)."""
import csv, json, math, os, sys, urllib.request
from datetime import datetime, timedelta
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEMO = "--demo" in sys.argv
GRID = 0.01  # about 1 km
BANDS = [(9.0, 0, 50), (35.4, 51, 100), (55.4, 101, 150), (125.4, 151, 200),
         (225.4, 201, 300), (325.4, 301, 500)]


def aqi(pm):
    low = 0.0
    for high, a, b in BANDS:
        if pm <= high + 0.05:
            return round(a + (b - a) * max(pm - low, 0) / (high - low))
        low = high + 0.1
    return 500


def fuzz(points):
    """One point per zone: average, then snap to the centre of a ~1 km grid cell.
    Deterministic, so repeated requests cannot be averaged to find a sensor."""
    zones = {}
    for p in points:
        zones.setdefault(p["zone"], []).append(p)
    snap = lambda v: round((math.floor(v / GRID) + 0.5) * GRID, 3)
    return {z: {"lat": snap(sum(p["lat"] for p in ps) / len(ps)),
                "lon": snap(sum(p["lon"] for p in ps) / len(ps))}
            for z, ps in zones.items()}


def predict(model, values, hour):
    a = 2 * math.pi * hour / 24
    x = [v / 100.0 for v in values] + [math.sin(a), math.cos(a)]
    for k, (W, b) in enumerate(model):
        x = [sum(x[i] * W[i][o] for i in range(len(x))) + b[o] for o in range(len(b))]
        if k < len(model) - 1:
            x = [max(v, 0) for v in x]
    return max(values[-1] + x[0] * 100.0, 0)


def forecast(model, series, step):
    """series: {time: pm25}. Needs 6 consecutive steps, otherwise returns None."""
    # Align historical data to the configured step before creating the model window.
    # The unfinished window is stamped "now": use only values on exact step boundaries.
    series = {t: v for t, v in series.items() if (t - datetime.min) % step == timedelta(0)}
    if not series:
        return None
    last = max(series)
    times = [last - step * i for i in range(5, -1, -1)]
    if any(t not in series for t in times):
        return None
    return round(predict(model, [series[t] for t in times], (last.hour + 5) % 24), 1)


def parse_csv(text):
    header, out = None, []
    for r in csv.reader(text.splitlines()):
        if not r or not any(r):
            header = None
        elif header is None:
            header = r
        else:
            out.append(dict(zip(header, r)))
    return out


def env():
    with open(os.path.join(ROOT, ".env"), encoding="utf-8-sig") as f:
        return dict(l.strip().split("=", 1) for l in f if "=" in l and not l.startswith("#"))


def query(window, every):
    e = env()
    flux = ('from(bucket: "%s") |> range(start: -%s) '
            '|> filter(fn: (r) => r._measurement == "air_quality" and r._field == "pm25") '
            '|> aggregateWindow(every: %s, fn: mean, createEmpty: false)'
            % (e["INFLUXDB_BUCKET"], window, every))
    req = urllib.request.Request(
        "http://localhost:8086/api/v2/query?org=" + e["INFLUXDB_ORG"], flux.encode(),
        {"Authorization": "Token " + e["INFLUXDB_TOKEN"],
         "Content-Type": "application/vnd.flux", "Accept": "application/csv"})
    with urllib.request.urlopen(req, timeout=10) as r:
        rows = parse_csv(r.read().decode())
    return [{"t": datetime.fromisoformat(x["_time"][:19]), "pm25": float(x["_value"]),
             "node": x["node"], "zone": x["zone"], "role": x["role"]} for x in rows]


def load_json(*parts):
    with open(os.path.join(ROOT, *parts), encoding="utf-8") as f:
        return json.load(f)


def summary():
    step = timedelta(minutes=1) if DEMO else timedelta(hours=1)
    model = load_json("ml", "model.json")
    rows = query("15m" if DEMO else "12h", "1m" if DEMO else "1h")
    try:
        places = fuzz(load_json("dashboard", "locations.private.json"))
    except FileNotFoundError:
        places = {}
    zones = {}
    for r in rows:
        if r["role"] == "outdoor":
            zones.setdefault(r["zone"], {}).setdefault(r["t"], []).append(r["pm25"])
    out = {}
    for z, series in zones.items():
        s = {t: sum(v) / len(v) for t, v in series.items()}
        f = forecast(model, s, step)
        out[z] = {"pm25": round(s[max(s)], 1), "aqi": aqi(s[max(s)]), "forecast": f,
                  "forecast_aqi": None if f is None else aqi(f), "location": places.get(z)}
    history = [dict(r, t=r["t"].isoformat() + "Z", pm25=round(r["pm25"], 1))
               for r in query("1h", "1m")]
    return {"demo": DEMO, "zones": out, "history": history}


class Handler(BaseHTTPRequestHandler):
    def send(self, code, kind, body):
        self.send_response(code)
        self.send_header("Content-Type", kind + "; charset=utf-8")
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):  # only these two paths exist: no file listing, no private files
        try:
            if self.path == "/":
                with open(os.path.join(ROOT, "dashboard", "public", "index.html"), "rb") as f:
                    self.send(200, "text/html", f.read())
            elif self.path == "/api/summary":
                self.send(200, "application/json", json.dumps(summary()).encode())
            else:
                self.send(404, "text/plain", b"not found")
        except Exception as ex:
            print("error:", repr(ex))
            self.send(500, "text/plain", b"server error")


if __name__ == "__main__":
    print("Dashboard on http://localhost:5500" + (" (DEMO forecast)" if DEMO else ""))
    ThreadingHTTPServer(("127.0.0.1", 5500), Handler).serve_forever()    # NOSONAR: loopback only, never exposed to the network
