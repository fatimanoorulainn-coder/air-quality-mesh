"""Simulated low-power sensor: python sim_node.py [pm25] [count]"""
import socket, struct, sys, time

pm25 = float(sys.argv[1]) if len(sys.argv) > 1 else 80.0
count = int(sys.argv[2]) if len(sys.argv) > 2 else 12
sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
for seq in range(1, count + 1):
    frame = struct.pack("!BHHHhB", 1, seq, int(pm25 * 10), 100, 240, 55)
    sock.sendto(frame, ("127.0.0.1", 5683))
    print("sent seq", seq, "(", len(frame), "bytes )", flush=True)
    time.sleep(5)
