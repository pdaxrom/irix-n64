"""Single-use data-path test for the Mac and the board on the same test LAN."""
from ipaddress import IPv4Address, IPv4Network
import socket
import sys
import time

burst = sys.argv[3:] == ["--burst"]
local, peer = map(IPv4Address,sys.argv[1:3] if burst else sys.argv[1:])
net = IPv4Network((str(local),24),strict=False)
if not local.is_private or peer not in net or peer in (local,net.network_address,net.broadcast_address):
    raise ValueError("expected two distinct local test addresses")
with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as server:
    server.bind((str(local),47063))
    print("READY",local,peer,flush=True)
    deadline = time.monotonic()+120
    for j in range(12):
        n = 1472 if j%2 else 37
        payload = bytes((i*17+3+j)&255 for i in range(n))
        while True:
            remaining = deadline-time.monotonic()
            if remaining<=0:
                raise TimeoutError("peer timeout")
            server.settimeout(remaining)
            data, sender = server.recvfrom(2048)
            if sender[0] == str(peer) and data == payload:
                if server.sendto(payload,sender) != n:
                    raise RuntimeError("short echo")
                print(j+1,n,flush=True)
                break
    print("PASS UDP payloads 12/12")
    if burst:
        server.settimeout(5)
        data, addr = server.recvfrom(2048)
        if addr != sender or data != b"RX16":
            raise ValueError("expected RX16 on the same socket")
        packet = bytearray((i*17+3)&255 for i in range(43))
        stamps = []
        for j in range(16):
            if j:
                time.sleep(0.0005)
            packet[0] = j
            stamps.append(time.monotonic_ns())
            if server.sendto(packet, addr) != len(packet):
                raise RuntimeError("short burst")
        print("TX 16, host send intervals (us)", *[(b-a)//1000 for a,b in zip(stamps,stamps[1:])])
