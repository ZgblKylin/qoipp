#!/usr/bin/env python3
"""stream12: run actual verifier shards in parallel and merge CSVs.
Usage: run_actual_shards.py <manifest> <suite> <mode> <shards> <out_csv> [workdir]
All shard manifests/logs/CSVs go to ignored build-stream12/i420_shards (or given workdir).
"""
import csv, os, subprocess, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
BUILD = os.path.join(ROOT, "bin", "qoi-next-research", "build-stream12")
BIN = os.path.join(BUILD, "stream12_test")

def main():
    if len(sys.argv) < 6:
        print(__doc__); return 2
    manifest = sys.argv[1]; suite = sys.argv[2]; mode = sys.argv[3]
    nsh = int(sys.argv[4]); out_csv = sys.argv[5]
    workdir = sys.argv[6] if len(sys.argv) > 6 else os.path.join(BUILD, "shards_" + suite + "_" + mode)
    os.makedirs(workdir, exist_ok=True)
    with open(manifest, newline="", encoding="utf-8") as f:
        lines = [l for l in f.read().splitlines() if l.strip()]
    header = lines[0]; rows = lines[1:]
    def refsize(line):
        cols = line.split("\t")
        p = os.path.join(ROOT, cols[5])
        return os.path.getsize(p) if os.path.exists(p) else 0
    # Balance by reference stream size, greedy longest-processing-time first.
    loads = [0] * nsh
    buckets = [[] for _ in range(nsh)]
    for line in sorted(rows, key=refsize, reverse=True):
        i = min(range(nsh), key=lambda j: loads[j])
        buckets[i].append(line); loads[i] += refsize(line)
    procs = []
    t0 = time.time()
    for i in range(nsh):
        sm = os.path.join(workdir, "shard_%02d.tsv" % i)
        with open(sm, "w", encoding="utf-8", newline="") as f:
            f.write(header + "\n")
            for line in buckets[i]:
                f.write(line + "\n")
        so = os.path.join(workdir, "shard_%02d.csv" % i)
        lo = os.path.join(workdir, "shard_%02d.log" % i)
        lf = open(lo, "w", encoding="utf-8")
        p = subprocess.Popen([BIN, "actual", "--manifest", sm, "--out", so, "--suite", suite, "--mode", mode],
                             cwd=ROOT, stdout=lf, stderr=subprocess.STDOUT)
        procs.append((p, lf, so, lo, len(buckets[i])))
        print("started shard %d items=%d refbytes=%d" % (i, len(buckets[i]), loads[i]), flush=True)
    failed = 0
    for i, (p, lf, so, lo, cnt) in enumerate(procs):
        rc = p.wait(); lf.close()
        print("shard %d done rc=%d elapsed=%.1fs log=%s" % (i, rc, time.time() - t0, lo), flush=True)
        if rc != 0: failed += 1
    # Merge CSVs in manifest order.
    by_id = {}
    header_line = None
    for i in range(nsh):
        so = os.path.join(workdir, "shard_%02d.csv" % i)
        if not os.path.exists(so):
            print("missing shard csv", so); failed += 1; continue
        with open(so, newline="", encoding="utf-8") as f:
            rd = list(csv.reader(f))
        if not rd: continue
        if header_line is None: header_line = rd[0]
        elif rd[0] != header_line: print("header mismatch", so); failed += 1
        for row in rd[1:]:
            if row: by_id[row[0]] = row
    os.makedirs(os.path.dirname(os.path.abspath(out_csv)), exist_ok=True)
    with open(out_csv, "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(header_line or [])
        missing = 0
        for line in rows:
            iid = line.split("\t")[0]
            if iid in by_id: w.writerow(by_id[iid])
            else: missing += 1
    # Aggregate summary CSV categories across shards.
    agg = {}
    for i in range(nsh):
        path = os.path.join(workdir, "shard_%02d.csv.summary.csv" % i)
        if not os.path.exists(path): continue
        with open(path, newline="", encoding="utf-8") as f:
            for r in csv.DictReader(f):
                a = agg.setdefault(r["category"], [0, 0])
                a[0] += int(r["checks"]); a[1] += int(r["failed"])
    with open(out_csv + ".summary.csv", "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f); w.writerow(["category", "checks", "failed"])
        for k, v in agg.items(): w.writerow([k, v[0], v[1]])
    print("MERGED rows=%d missing=%d failed_shards=%d elapsed=%.1fs total_checks=%d total_failed=%d" % (
        len(by_id), missing, failed, time.time() - t0, sum(v[0] for v in agg.values()), sum(v[1] for v in agg.values())), flush=True)
    return 1 if (failed or missing) else 0

if __name__ == "__main__":
    sys.exit(main())
