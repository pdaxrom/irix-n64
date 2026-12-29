"""Check single-peer HXR1 load runs using paired UART and Mac logs."""
import argparse
from pathlib import Path
import re


def report(directory, uart, name):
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
    run, done, _ = markers[1].partition("RXEND\n")
    check(done and "FAIL" not in run and not re.search(r"^BEGIN_", run, re.M), "incomplete RX")
    rx = re.findall(r"^R (\d+) n=(\d+) got=(\d+)/(\d+) stale=(\d+) ok=(\d+) "
                    r"miss=(\d+) desc=(\d+) bad=(\d+) filt=\d+ hw=(\d+) q=(\d+) "
                    r"qfull=(\d+) mem=(\d+) pool=\d+ pend=(\d+)$", run, re.M)
    check(len(tx) == len(rx) and f"RXBEGIN groups={len(tx)} " in run, "round count")
    totals = [0] * 7
    print(name, "id size gap_us received sent accepted refused desc space bad qfull nomem hw_peak q_peak pending")
    for i, (a, b) in enumerate(zip(tx, rx)):
        ix, n, total, us = map(int, a)
        (j, size, count, expect, stale, ok, miss, desc, bad, hw, q,
         qfull, nomem, pend) = map(int, b)
        check(ix == i == j and not stale and 0 <= count <= total and desc <= miss
              and hw <= 32 and q <= 50, f"inconsistent counters at {i}")
        check(not count or (n == size and total == expect), f"packet format at {i}")
        # RX includes other LAN traffic. Only compare refusals to missing UDP.
        check(total - count == miss, f"UDP losses differ from hardware misses at {i}")
        check(not (bad or qfull or nomem or pend), f"RX error or pending frames at {i}")
        totals = [x + y for x, y in zip(totals, (count, total, miss, desc, bad, qfull, nomem))]
        print(name, i, n, us, count, total, ok, miss, desc, miss-desc, bad, qfull, nomem, hw, q, pend)
    check(totals[1] == int(end[0]), "sender total")
    check(n == 1472 and total == count == 1, "final full-size probe")
    print(name, "TOTAL got sent miss desc bad qfull nomem", *totals)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("names", nargs="+")
    args = parser.parse_args()
    uart = (args.directory / "diagnostics.log").read_text()
    for name in args.names:
        report(args.directory, uart, name)
