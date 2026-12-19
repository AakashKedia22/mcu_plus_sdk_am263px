#!/usr/bin/env python3
"""Four-way PSA Crypto comparison table from four UART logs.

  compare.py A.log B.log C.log D.log [--stat avg|min|max]

A = R5 SW (local), B = R5 -> M4 TF-M software, C = R5 HW (local, TI PSA driver), D = R5 -> M4 TF-M hardware.
Parses  "[BENCH] <op> <bytes> n=<N> min=<us> avg=<us> max=<us>"  and  "PSA SUMMARY: pass=N fail=M"
(the old "TFM-PSA SUMMARY:" prefix is accepted too). Prints a markdown table: op x {A,B,C,D} (avg us by
default) plus the ratios B/A, D/C, C/A, D/B (>1 means the numerator is slower), and pass/fail per config.
"""
import argparse, re, sys

BENCH = re.compile(r"\[BENCH\]\s+(\S+)\s+(\d+)\s+n=(\d+)\s+min=([\d.]+)\s+avg=([\d.]+)\s+max=([\d.]+)")
SUMM = re.compile(r"(?:TFM-)?PSA SUMMARY:\s*pass=(\d+)\s+fail=(\d+)")
CONF = re.compile(r"CONFIG=(.+?)\s*$")
FAIL = re.compile(r"\[(?:FAIL|BENCH-FAIL)\]\s*(.*)")


def parse(path):
    r = {"bench": {}, "order": [], "summary": None, "fails": [], "config": None, "n": {}}
    try:
        text = open(path, errors="replace").read()
    except OSError as e:
        r["error"] = str(e)
        return r
    for line in text.replace("\r", "\n").split("\n"):
        m = BENCH.search(line)
        if m:
            key = (m.group(1), int(m.group(2)))
            r["bench"][key] = {"min": float(m.group(4)), "avg": float(m.group(5)), "max": float(m.group(6))}
            r["n"][key] = int(m.group(3))
            if key not in r["order"]:
                r["order"].append(key)
            continue
        m = SUMM.search(line)
        if m:
            r["summary"] = (int(m.group(1)), int(m.group(2)))
            continue
        m = FAIL.search(line)
        if m:
            r["fails"].append(m.group(1).strip()[:80])
            continue
        m = CONF.search(line)
        if m and r["config"] is None:
            r["config"] = m.group(1)
    return r


def fmt(x):
    if x is None:
        return "-"
    return ("%.1f" % x) if x >= 100 else ("%.2f" % x)


def ratio(a, b):
    if a is None or b is None or b == 0:
        return "-"
    return "%.2fx" % (a / b)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("logs", nargs=4, metavar="LOG", help="A.log B.log C.log D.log")
    ap.add_argument("--stat", choices=["avg", "min", "max"], default="avg")
    a = ap.parse_args()
    names = ["A", "B", "C", "D"]
    res = dict(zip(names, (parse(p) for p in a.logs)))
    ops = []
    for n in names:
        for k in res[n]["order"]:
            if k not in ops:
                ops.append(k)
    print("## PSA Crypto: %s us per call (R5F cycle counter)\n" % a.stat)
    print("| op | bytes | A R5-SW | B M4-SW | C R5-HW | D M4-HW | B/A | D/C | C/A | D/B |")
    print("|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|")
    for k in ops:
        v = {n: res[n]["bench"].get(k, {}).get(a.stat) for n in names}
        print("| %s | %d | %s | %s | %s | %s | %s | %s | %s | %s |" % (
            k[0], k[1], fmt(v["A"]), fmt(v["B"]), fmt(v["C"]), fmt(v["D"]),
            ratio(v["B"], v["A"]), ratio(v["D"], v["C"]), ratio(v["C"], v["A"]), ratio(v["D"], v["B"])))
    print("\nRatios: B/A = M4 SW vs R5 SW, D/C = M4 HW vs R5 HW, C/A = R5 HW vs R5 SW (<1: hardware faster),"
          " D/B = M4 HW vs M4 SW. psa_crypto_init is local-only (A, C).\n")
    print("| config | log | banner | pass | fail | failing items |")
    print("|---|---|---|---:|---:|---|")
    rc = 0
    for n in names:
        r = res[n]
        s = r["summary"]
        if "error" in r:
            print("| %s | %s | - | - | - | cannot read: %s |" % (n, a.logs[names.index(n)], r["error"]))
            rc = 1
            continue
        if s is None:
            print("| %s | %s | %s | - | - | NO SUMMARY LINE (run incomplete?) |" % (n, a.logs[names.index(n)], r["config"] or "-"))
            rc = 1
            continue
        if s[1]:
            rc = 1
        print("| %s | %s | %s | %d | %d | %s |" % (n, a.logs[names.index(n)], r["config"] or "-", s[0], s[1], "; ".join(r["fails"]) or "-"))
    return rc


if __name__ == "__main__":
    sys.exit(main())
