#!/usr/bin/env python3
"""SP-19 / M1 demo + integration helper (pip install paho-mqtt).

Lets you drive the indoor node's purifier FSM from a laptop while it runs in
Wokwi, without needing the outdoor node, M4's model or M3's dashboard:

  python scripts/mqtt_demo.py watch                      # print everything in the zone
  python scripts/mqtt_demo.py outdoor 4                  # fake clean outdoor air (PM2.5=4)
  python scripts/mqtt_demo.py outdoor 180 --repeat 10    # fake Lahore smog, every 10 s
  python scripts/mqtt_demo.py forecast on                # pretend the model predicts a spike
  python scripts/mqtt_demo.py cmd high                   # dashboard override (auto/off/low/high/ventilate)

Use the same --host / --zone as the firmware (platformio.ini).
"""
import argparse
import json
import time

import paho.mqtt.client as mqtt


def make_client():
    try:  # paho-mqtt >= 2.0
        return mqtt.Client(mqtt.CallbackAPIVersion.VERSION2)
    except AttributeError:  # paho-mqtt 1.x
        return mqtt.Client()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", default="broker.hivemq.com")
    ap.add_argument("--port", type=int, default=1883)
    ap.add_argument("--zone", default="z1")
    ap.add_argument("--node", default="in-z1-01", help="indoor node id (for cmd)")
    sub = ap.add_subparsers(dest="action", required=True)
    o = sub.add_parser("outdoor"); o.add_argument("pm25", type=float)
    o.add_argument("--no2", type=float, default=30.0)
    o.add_argument("--repeat", type=float, default=0, help="seconds between repeats")
    f = sub.add_parser("forecast"); f.add_argument("state", choices=["on", "off"])
    c = sub.add_parser("cmd")
    c.add_argument("mode", choices=["auto", "off", "low", "high", "ventilate"])
    sub.add_parser("watch")
    a = ap.parse_args()

    cl = make_client()
    cl.connect(a.host, a.port, 30)
    cl.loop_start()
    base = f"aq/{a.zone}"

    if a.action == "watch":
        cl.on_message = lambda c, u, m: print(f"{m.topic}: {m.payload.decode(errors='replace')}")
        cl.subscribe(f"{base}/#", qos=1)
        print(f"watching {base}/# on {a.host} - Ctrl+C to stop")
        try:
            while True:
                time.sleep(1)
        except KeyboardInterrupt:
            pass
    elif a.action == "outdoor":
        seq = 0
        while True:
            seq += 1
            msg = {"v": 1, "node": "out-sim-01", "zone": a.zone, "role": "outdoor",
                   "seq": seq, "ts": int(time.time()), "up_ms": seq * 10000,
                   "pm25": a.pm25, "no2": a.no2, "hum": 60.0, "temp": 12.0,
                   "health": {"pm25": "ok", "no2": "ok", "hum": "ok", "temp": "ok"}}
            cl.publish(f"{base}/outdoor/out-sim-01/telemetry", json.dumps(msg), qos=1).wait_for_publish()
            print("sent outdoor", msg["pm25"])
            if a.repeat <= 0:
                break
            time.sleep(a.repeat)
    elif a.action == "forecast":
        spike = a.state == "on"
        msg = {"spike": spike, "pm25_3h": 160.0 if spike else 20.0, "aqi_3h": 212 if spike else 68}
        cl.publish(f"{base}/forecast", json.dumps(msg), qos=1, retain=True).wait_for_publish()
        print("sent forecast", msg)
    elif a.action == "cmd":
        cl.publish(f"{base}/indoor/{a.node}/cmd", json.dumps({"cmd": a.mode}), qos=1).wait_for_publish()
        print("sent command", a.mode)

    cl.loop_stop()
    cl.disconnect()


if __name__ == "__main__":
    main()
