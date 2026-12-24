"""Simulated low-power gateway (NOT real 6LoWPAN).
Receives 10-byte UDP frames from a sensor node and republishes them as
telemetry JSON over MQTT with mutual TLS."""
import json, socket, struct, time
import paho.mqtt.client as mqtt

NODE = "out-z1-02"
BASE = "aq/z1/outdoor/" + NODE + "/"
FRAME = struct.Struct("!BHHHhB")  # version, seq, pm25*10, no2*10, temp*10, humidity
SILENCE_S = 30

client = mqtt.Client(mqtt.CallbackAPIVersion.VERSION2, client_id="gw-z1")
client.tls_set("/certs/ca.crt", "/certs/client.crt", "/certs/client.key")
client.will_set(BASE + "status", "offline", qos=1, retain=True)
client.max_queued_messages_set(20)  # held while the broker is unreachable
online = False

def on_connect(c, userdata, flags, reason, properties):
    print("broker:", reason, flush=True)
    c.publish(BASE + "status", "online" if online else "offline", qos=1, retain=True)

client.on_connect = on_connect
client.connect_async("host.wokwi.internal", 8883, keepalive=15)
client.loop_start()

sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
sock.bind(("0.0.0.0", 5683))
sock.settimeout(1)
last = 0.0
print("gateway listening on UDP 5683", flush=True)

while True:
    try:
        data, _ = sock.recvfrom(127)  # 127 bytes: the 802.15.4 frame limit
    except socket.timeout:
        if online and time.time() - last > SILENCE_S:
            online = False
            client.publish(BASE + "status", "offline", qos=1, retain=True)
            print("node offline", flush=True)
        continue
    if len(data) != FRAME.size or data[0] != 1:
        print("dropped a bad frame", flush=True)
        continue
    _, seq, pm25, no2, temp, hum = FRAME.unpack(data)
    if pm25 > 10000 or hum > 100:
        print("dropped out-of-range values", flush=True)
        continue
    last = time.time()
    if not online:
        online = True
        client.publish(BASE + "status", "online", qos=1, retain=True)
    client.publish(BASE + "telemetry", json.dumps({
        "v": 1, "node": NODE, "zone": "z1", "role": "outdoor", "seq": seq,
        "ts": int(last), "pm25": pm25 / 10, "no2": no2 / 10,
        "temp": temp / 10, "hum": hum}), qos=1)
    print("forwarded seq", seq, flush=True)
