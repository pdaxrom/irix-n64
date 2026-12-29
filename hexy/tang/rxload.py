"""Finite UDP test peer. Reply only to the configured Tang on the local LAN."""
import argparse
import ipaddress
import socket
import time

# Each tuple is payload bytes, number of packets, inter-send delay in us.
# The delay is between send calls on the Mac. The PHY may space frames further.
probe = (1472, 1, 0)
profiles = {
    "short": [(43, 16, 500)] + [(43, 16, 0)] * 5 + [(43, n, 0) for n in (24, 32, 48, 64)] + [probe],
    "mtu": [(1472, 16, us) for us in (5000, 3000, 2000, 1500, 1000, 500, 250, 0)] + [probe],
    "mixed": [(43, 16, 0), (1472, 16, 3000), (43, 16, 500)] * 5 + [probe],
    "steady": [(43, 100, 1000), (1472, 64, 3000)] * 5 + [probe],
    "sweep": [(1472, 48, us) for us in (1000, 750, 500, 400, 300, 250, 200, 0)] * 3 + [probe],
    "soak": [(43, 100, 1000), (1472, 64, 3000), (1472, 48, 1000)] * 20 + [probe],
}
parser = argparse.ArgumentParser()
parser.add_argument("host", type=ipaddress.IPv4Address)
parser.add_argument("peer", type=ipaddress.IPv4Address)
parser.add_argument("profile", choices=profiles)
args = parser.parse_args()
network = ipaddress.IPv4Network((str(args.host), 24), strict=False)
if (not args.host.is_private or args.peer not in network or
        args.peer in (network.network_address, network.broadcast_address, args.host)):
    parser.error("expected two local test addresses")
cases = profiles[args.profile]
with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as server:
    server.bind((str(args.host), 47064))
    print("READY", args.profile, len(cases), args.host, args.peer, flush=True)
    sender = None
    for j, (n, count, gap) in enumerate(cases):
        end = time.monotonic() + (90 if j == 0 else 15)
        while True:
            timeout = end - time.monotonic()
            if timeout <= 0:
                raise TimeoutError("peer timeout")
            server.settimeout(timeout)
            msg, addr = server.recvfrom(256)
            if addr[0] != str(args.peer) or (sender and addr != sender):
                continue
            if msg == b"HXR1" + bytes([j]):
                sender = addr
                break
        tail = bytes((i * 17 + j + 3) & 255 for i in range(3, n))
        frames = [bytes((j, k, count)) + tail for k in range(count)]
        stamps = []
        for frame in frames:
            if gap and stamps:
                target = stamps[-1] + gap * 1000
                remaining = target - time.monotonic_ns()
                if remaining > 400000:
                    time.sleep((remaining - 300000) / 1e9)
                while time.monotonic_ns() < target:
                    pass
            stamps.append(time.monotonic_ns())
            if server.sendto(frame, sender) != n:
                raise OSError("short UDP send")
        gaps = [(b-a)//1000 for a,b in zip(stamps, stamps[1:])] or [0]
        print(f"TX {j} n={n} count={count} us={gap} min={min(gaps)} max={max(gaps)} span={(stamps[-1]-stamps[0])//1000}", flush=True)
    print("TXEND", sum(c for _,c,_ in cases))
