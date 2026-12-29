"""Check single-peer HXR1 or HXD1 load runs using paired UART and Mac logs."""
import argparse
from pathlib import Path
import re


def report(directory, uart, name, dma=False):
    def check(ok, reason):
        if not ok:
            raise SystemExit(f"{name}: {reason}")

    mac = (directory / (name + ".log")).read_text()
    tx = re.findall(r"^TX (\d+) n=(\d+) count=(\d+) us=(\d+) min=\d+ max=\d+ span=\d+$",
                    mac, re.M)
    end = re.findall(r"^TXEND (\d+)$", mac, re.M)
    check(tx and len(end) == 1, "incomplete TX")
    markers = re.split(r"^BEGIN_" + re.escape(name) + r"\n", uart, flags=re.M)
    check(len(markers) == 2, "missing or repeated start")
    run, done, after = markers[1].partition("RXEND\n")
    check(done and "FAIL" not in run and not re.search(r"^BEGIN_", run, re.M), "incomplete RX")
    rx = re.findall(r"^R (\d+) n=(\d+) got=(\d+)/(\d+) stale=(\d+) ok=(\d+) "
                    r"miss=(\d+) desc=(\d+) bad=(\d+) filt=\d+ hw=(\d+) q=(\d+) "
                    r"qfull=(\d+) mem=(\d+) pool=\d+ pend=(\d+)(?: fullsock=(\d+))?$", run, re.M)
    check(len(tx) == len(rx) and f"RXBEGIN groups={len(tx)} " in run, "round count")
    have_sock = bool(rx[0][-1])
    check(all(bool(row[-1]) == have_sock for row in rx), "missing socket snapshot")
    extra = " fullsock" if have_sock else ""
    totals = [0] * (8 if have_sock else 7)
    print(name, "id size gap_us received sent accepted refused desc space bad qfull nomem hw_peak q_peak pending" + extra)
    for i, (a, b) in enumerate(zip(tx, rx)):
        ix, n, total, us = map(int, a)
        (j, size, count, expect, stale, ok, miss, desc, bad, hw, q,
         qfull, nomem, pend) = map(int, b[:-1])
        sock = int(b[-1] or 0)
        check(ix == i == j and not stale and 0 <= count <= total and desc <= miss
              and hw <= 32 and q <= 50, f"inconsistent counters at {i}")
        check(not count or (n == size and total == expect), f"packet format at {i}")
        if total == 1 and n == 1472:
            check(count == 1, f"lost recovery probe at {i}")
        # Counters are machine-wide. Do not infer a socket loss from a gap.
        check(total - count == miss + sock,
              f"round {i}: missing={total-count}, hardware={miss}, fullsock={sock if have_sock else 'unknown'}")
        check(not (bad or qfull or nomem or pend), f"RX error or pending frames at {i}")
        values = (count, total, miss, desc, bad, qfull, nomem, sock)
        totals = [x + y for x, y in zip(totals, values)]
        print(name, i, n, us, count, total, ok, miss, desc, miss-desc, bad, qfull, nomem, hw, q, pend,
              *([sock] if have_sock else []))
    check(totals[1] == int(end[0]), "sender total")
    check(n == 1472 and total == count == 1, "final full-size probe")
    if dma:
        # hxcheck stat must follow this run, before the next shell prompt.
        snapshot = re.split(r"^(?:# |BEGIN_)", after, maxsplit=1, flags=re.M)[0]
        match = re.search(r"^HX DDR status=([0-9a-f]+) pub=(\d+) done=(\d+) peak=(\d+) "
                          r"stalls=(\d+) cancel=(\d+) faults=(\d+) ", snapshot, re.M)
        check(match, "missing DDR snapshot after RXEND")
        status = int(match[1], 16)
        pub, returned, peak, stalls, cancel, faults = map(int, match.groups()[1:])
        check(status & (1 << 22) and not status & (1 << 21), "DMA inactive or fault")
        check(not (cancel or faults) and 0 < peak <= 64, "DMA error or impossible peak")
        check(pub == returned and pub >= totals[0], "DMA not drained or inconsistent counts")
        print(name, "DDR pub done peak stalls cancel faults", pub, returned, peak, stalls, cancel, faults)
    print(name, "TOTAL got sent miss desc bad qfull nomem" + extra, *totals)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--dma", action="store_true", help="require HXD1 snapshots from hxcheck stat")
    parser.add_argument("directory", type=Path)
    parser.add_argument("names", nargs="+")
    args = parser.parse_args()
    uart = (args.directory / "diagnostics.log").read_text()
    for name in args.names:
        report(args.directory, uart, name, args.dma)
