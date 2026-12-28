"""SIMULATED second zone (z2). Run from anywhere:  python gateway/sim_zone2.py [pm25] [count]
First run creates the certificate, adds the access rule and restarts the broker."""
import json, os, subprocess, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
os.chdir(ROOT)
NODE, TOPIC = "out-z2-01", "aq/z2/outdoor/out-z2-01/telemetry"
CERTS = os.path.join("broker", "certs")


def setup():
    changed = False
    if not os.path.exists(os.path.join(CERTS, NODE + ".key")):
        subprocess.run([sys.executable, os.path.join("scripts", "make_certs.py"), NODE], check=True)
        changed = True
    with open(os.path.join("broker", "acl"), encoding="utf-8") as f:
        acl = f.read()
    if "user " + NODE not in acl:
        with open(os.path.join("broker", "acl"), "a", encoding="utf-8") as f:
            f.write("\nuser %s\ntopic write %s\n" % (NODE, TOPIC))
        changed = True
    path = os.path.join("dashboard", "locations.private.json")
    if os.path.exists(path):
        with open(path, encoding="utf-8") as f:
            places = json.load(f)
        if not any(p["zone"] == "z2" for p in places):
            places.append({"node": NODE, "zone": "z2", "lat": 31.54218, "lon": 74.34672})  # made up
            with open(path, "w", encoding="utf-8") as f:
                json.dump(places, f, indent=1)
    if changed and "--no-restart" not in sys.argv:
        subprocess.run(["docker", "compose", "restart", "mosquitto"], check=True)
        time.sleep(5)


def main():
    import paho.mqtt.client as mqtt
    args = [a for a in sys.argv[1:] if not a.startswith("-")]
    pm25 = float(args[0]) if args else 120.0
    count = int(args[1]) if len(args) > 1 else 120
    setup()
    c = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id=NODE)
    c.tls_set(os.path.join(CERTS, "ca.crt"), os.path.join(CERTS, NODE + ".crt"),
              os.path.join(CERTS, NODE + ".key"))
    c.connect("localhost", 8883)
    c.loop_start()
    for seq in range(1, count + 1):
        msg = dict(v=1, node=NODE, zone="z2", role="outdoor", seq=seq, ts=int(time.time()),
                   pm25=pm25, no2=20, temp=22, hum=60)
        info = c.publish(TOPIC, json.dumps(msg), qos=1)
        info.wait_for_publish(10)
        if not info.is_published():
            raise SystemExit("Broker did not confirm the message.")
        print("z2 sent seq", seq)
        time.sleep(5)
    c.loop_stop()


if __name__ == "__main__":
    main()
