#!/usr/bin/env python3
"""gate22 formal quiet-window runner (WSL, single pinned CPU6, public API, -O2 scalar).
Stages: initial = 8 perf_driver suites + 422 interleaved subset + 444 yuvbench reference + initial analysis;
        rerun   = +5 rounds (seed+1000) for units flagged CI_CROSS_RETRY, then final analysis.
All raw samples are kept; only attempts with valid quiet before/after are used (invalid attempts preserved)."""
import argparse, csv, datetime, json, os, platform, re, shutil, subprocess as sp, sys, time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
G = ROOT / "research/qoi-next/gate22"
B = ROOT / "bin/qoi-next-research/build-gate22"
P = ROOT / "research/qoi-next/perf14"
RES = G / "results"
RAW = G / "raw_samples"
CPU = 6
SUBSET = "bin/qoi-next-research/build-c99ref21-yuv/subset_manifests"
SUITE_ORDER = ["rgb_strat", "rgb_full59", "rgba_strat", "rgba_full148",
               "i420_strat", "i420_full320", "yuva_strat", "yuva_full119"]
SUITES = {
    "rgb_strat": {"manifest": "rgb_strat.tsv", "format": "rgb", "kind": "strat", "seed": 2201,
                  "plugins": [("qoi_c", "qoi_c.so"), ("qoi_plus19", "qoi_plus19.so"), ("qpu21", "qpu21.so")]},
    "rgb_full59": {"manifest": "rgb_full59.tsv", "format": "rgb", "kind": "full", "seed": 2202,
                   "plugins": [("qoi_c", "qoi_c.so"), ("qoi_plus19", "qoi_plus19.so"), ("qpu21", "qpu21.so")]},
    "rgba_strat": {"manifest": "rgba_strat.tsv", "format": "rgba", "kind": "strat", "seed": 2203,
                   "plugins": [("qoi_c", "qoi_c.so"), ("qoi_plus19", "qoi_plus19.so"), ("qpu21", "qpu21.so")]},
    "rgba_full148": {"manifest": "rgba_full148.tsv", "format": "rgba", "kind": "full", "seed": 2204,
                     "plugins": [("qoi_c", "qoi_c.so"), ("qoi_plus19", "qoi_plus19.so"), ("qpu21", "qpu21.so")]},
    "i420_strat": {"manifest": "i420_strat.tsv", "format": "i420", "kind": "strat", "seed": 2205,
                   "plugins": [("ref21yuv", "ref21yuv.so"), ("exp19yuv", "exp19yuv.so"),
                               ("qoy_e2e", "qoy_e2e.so"), ("lz4_fast", "lz4_fast.so")]},
    "i420_full320": {"manifest": "i420_full320.tsv", "format": "i420", "kind": "full", "seed": 2206,
                     "plugins": [("ref21yuv", "ref21yuv.so"), ("exp19yuv", "exp19yuv.so"),
                                 ("qoy_e2e", "qoy_e2e.so"), ("lz4_fast", "lz4_fast.so")]},
    "yuva_strat": {"manifest": "yuva_strat.tsv", "format": "yuva", "kind": "strat", "seed": 2207,
                   "plugins": [("ref21yuv", "ref21yuv.so"), ("exp19yuv", "exp19yuv.so"),
                               ("qoy_e2e", "qoy_e2e.so"), ("lz4_fast", "lz4_fast.so")]},
    "yuva_full119": {"manifest": "yuva_full119.tsv", "format": "yuva", "kind": "full", "seed": 2208,
                     "plugins": [("ref21yuv", "ref21yuv.so"), ("exp19yuv", "exp19yuv.so"),
                                 ("qoy_e2e", "qoy_e2e.so"), ("lz4_fast", "lz4_fast.so")]},
}
SEED_422 = 2209
QUIET_MAX_ATTEMPTS = 24
QUIET_INTERVAL_S = 5
SUITE_MAX_ATTEMPTS = 3


def rel(p):
    return Path(p).resolve().relative_to(ROOT).as_posix()


def now_iso():
    return datetime.datetime.now().astimezone().isoformat(timespec="seconds")


def sh(cmd, timeout=60):
    try:
        r = sp.run(["bash", "-lc", cmd], cwd=ROOT, capture_output=True, text=True, timeout=timeout)
        return (r.stdout + r.stderr).strip()
    except Exception as exc:
        return "err: %s" % exc


def append_jsonl(path, obj):
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("a", encoding="utf-8") as f:
        f.write(json.dumps(obj, ensure_ascii=False) + "\n")


def parse_quiet(text):
    loadavg = None
    cpu6 = None
    foreign = []
    in_f = False
    for ln in text.splitlines():
        parts = ln.split()
        if loadavg is None and len(parts) >= 4 and all(re.match(r"^\d+(\.\d+)?$", x) for x in parts[:3]) and "/" in parts[3]:
            loadavg = parts[:3]
        m = re.match(r"cpu(\d+) busy_pct=([\d.]+)", ln)
        if m and int(m.group(1)) == CPU:
            cpu6 = float(m.group(2))
        if ln.strip() == "foreign_processes:":
            in_f = True
            continue
        if in_f:
            if ln.startswith("cpu"):
                in_f = False
                continue
            if ln.strip():
                foreign.append(ln.strip())
    load1 = float(loadavg[0]) if loadavg else None
    quiet = (load1 is not None and load1 < 0.30 and cpu6 is not None and cpu6 < 5.0 and not foreign)
    return {"loadavg": loadavg, "load1": load1, "load5": float(loadavg[1]) if loadavg else None,
            "load15": float(loadavg[2]) if loadavg else None, "cpu6_busy_pct": cpu6,
            "foreign_processes": foreign, "quiet": quiet,
            "criteria": "loadavg(1m) < 0.30 AND cpu6 busy_pct < 5.0 AND no foreign perf_driver/gcc/bench processes"}


def capture_quiet(tag):
    r = sp.run(["bash", str(G / "check_quiet.sh")], cwd=ROOT, capture_output=True, text=True, timeout=60)
    text = r.stdout + (("\n[stderr]\n" + r.stderr) if r.stderr else "")
    qdir = B / "quiet"
    qdir.mkdir(parents=True, exist_ok=True)
    ts = datetime.datetime.now().astimezone().strftime("%Y%m%dT%H%M%S")
    path = qdir / f"{tag}_{ts}.txt"
    path.write_text(text, encoding="utf-8")
    info = parse_quiet(text)
    info.update({"tag": tag, "time": now_iso(), "file": rel(path)})
    append_jsonl(RES / "quiet_checks.jsonl", info)
    return info


def wait_quiet(tag, max_attempts=QUIET_MAX_ATTEMPTS, interval=QUIET_INTERVAL_S):
    attempts = []
    for i in range(max_attempts):
        info = capture_quiet(f"{tag}_try{i}")
        attempts.append(info)
        if info["quiet"]:
            return info, attempts
        time.sleep(interval)
    return None, attempts


def env_snapshot():
    lscpu = sh("lscpu | grep -E 'Architecture|Model name|CPU\\(s\\)|Thread|Core|Socket|L1d|L2|L3|Virtualization'")
    return {
        "captured": now_iso(),
        "uname": sh("uname -a"),
        "kernel": platform.release(),
        "machine": platform.machine(),
        "gcc": sh("gcc --version | head -1"),
        "g++": sh("g++ --version | head -1"),
        "python": platform.python_version(),
        "liblz4": sh("pkg-config --modversion liblz4 2>/dev/null || true"),
        "nproc": sh("nproc"),
        "online_cpus": sh("cat /sys/devices/system/cpu/online 2>/dev/null || true"),
        "lscpu": lscpu,
        "perf_event_paranoid": sh("cat /proc/sys/kernel/perf_event_paranoid 2>/dev/null"),
        "loadavg": sh("cat /proc/loadavg"),
        "cpu6_freq_khz": sh("cat /sys/devices/system/cpu/cpu6/cpufreq/scaling_cur_freq 2>/dev/null || echo no-cpufreq"),
        "cflags": "driver: g++ -O2 -std=c++14; plugins: gcc -O2 -std=c99 (strict -Wall -Wextra -Wpedantic -Werror for ref/core/exp19yuv); no -march=native, no SIMD flags",
        "pinning": "sched_setaffinity logical CPU 6 (sched_getcpu recorded per sample)",
        "threading": "single-threaded",
        "timer": "CLOCK_MONOTONIC_RAW",
        "hw_counters": "perf_event_open user instructions/cycles, exclude_kernel=1, exclude_hv=1",
    }


def backup_invalid(prefix, attempt, paths):
    inv = RAW / "invalid"
    inv.mkdir(parents=True, exist_ok=True)
    saved = []
    for p in paths:
        if p.exists():
            d = inv / f"{prefix}__attempt{attempt}__{p.name}"
            shutil.move(str(p), str(d))
            saved.append(rel(d))
    return saved


def run_logged(tag, cmd, log_name, before_quiet, after_tag, meta):
    logdir = B / "logs"
    logdir.mkdir(parents=True, exist_ok=True)
    log = logdir / log_name
    t0 = time.time()
    with log.open("w", encoding="utf-8") as f:
        r = sp.run(cmd, cwd=ROOT, stdout=f, stderr=f)
    elapsed = time.time() - t0
    # Frozen rule: the snapshot after the run must satisfy the same quiet criteria.
    # The single-threaded timed run itself raises loadavg(1m); wait for its tail to decay
    # before taking the after snapshot (environment excluding our own run must be quiet).
    after_quiet, after_attempts = wait_quiet(after_tag)
    if after_quiet is None:
        after_quiet = after_attempts[-1]
    rec = dict(meta)
    rec.update({"tag": tag, "command": " ".join(str(c) for c in cmd), "log": rel(log),
                "rc": r.returncode, "elapsed_s": round(elapsed, 2),
                "started": before_quiet.get("time"), "finished": after_quiet.get("time"),
                "quiet_before": {k: before_quiet.get(k) for k in ("file", "load1", "cpu6_busy_pct", "quiet", "foreign_processes")},
                "quiet_after": {k: after_quiet.get(k) for k in ("file", "load1", "cpu6_busy_pct", "quiet", "foreign_processes")},
                "valid": bool(before_quiet.get("quiet") and after_quiet.get("quiet") and r.returncode == 0)})
    append_jsonl(RES / "run_log.jsonl", rec)
    return rec, log


def perf_suite_cmd(name, seed, raw_rel, ver_rel, sizes_rel):
    spec = SUITES[name]
    kind = spec["kind"]
    samples = 7 if kind == "strat" else 5
    target_ms = 120 if kind == "strat" else 1
    warmup_ms = 30 if kind == "strat" else 0
    cmd = [str(B / "perf_driver"), "--manifest", rel(P / "manifests" / spec["manifest"]),
           "--format", spec["format"], "--modes", "public", "--ops", "encode,decode",
           "--hw-counters", "--samples", str(samples), "--target-ms", str(target_ms),
           "--warmup-ms", str(warmup_ms), "--seed", str(seed), "--cpu", str(CPU),
           "--out", raw_rel, "--verify-out", ver_rel, "--sizes-out", sizes_rel]
    for label, so in spec["plugins"]:
        cmd += ["--plugin", rel(B / "plugins" / so) + ":" + label]
    return cmd, {"samples": samples, "target_ms": target_ms, "warmup_ms": warmup_ms}


def check_verify(path):
    if not path.exists():
        return {"ok": False, "reason": "missing verify csv"}
    rows = list(csv.DictReader(open(path, encoding="utf-8")))
    fails = [r for r in rows if r["own_public_ok"] != "1" or r["own_prealloc_ok"] not in ("1", "-1")]
    return {"ok": len(fails) == 0, "rows": len(rows), "failures": len(fails),
            "labels": sorted(set(r["label"] for r in rows)),
            "stream_bytes_total": sum(int(r["stream_bytes"]) for r in rows)}


def run_perf_suite(name, rerun=False):
    spec = SUITES[name]
    seed = spec["seed"] + (1000 if rerun else 0)
    suffix = "__rerun" if rerun else ""
    raw_path = RAW / f"{name}{suffix}.csv"
    ver_path = B / "verify" / f"{name}{suffix}.csv"
    sizes_path = B / "sizes" / f"{name}{suffix}.csv"
    cmd, params = perf_suite_cmd(name, seed, rel(raw_path), rel(ver_path), rel(sizes_path))
    print(f"[gate22] suite {name}{suffix}: seed={seed} samples={params['samples']} target_ms={params['target_ms']} warmup_ms={params['warmup_ms']}", flush=True)
    for attempt in range(1, SUITE_MAX_ATTEMPTS + 1):
        before, att = wait_quiet(f"suite_{name}{suffix}_before_attempt{attempt}")
        if before is None:
            print(f"[gate22] ERROR quiet not achieved before {name}{suffix} after {len(att)} attempts", flush=True)
            raise SystemExit(f"quiet not achieved before {name}{suffix}")
        rec, log = run_logged(name + suffix, cmd, f"{name}{suffix}_attempt{attempt}.log", before,
                              f"suite_{name}{suffix}_after_attempt{attempt}",
                              {"suite": name, "rerun": rerun, "attempt": attempt, "seed": seed, "params": params})
        print(f"[gate22]   rc={rec['rc']} elapsed={rec['elapsed_s']}s quiet_before={before['quiet']} quiet_after={rec['quiet_after']['quiet']} valid={rec['valid']}", flush=True)
        if rec["valid"]:
            v = check_verify(ver_path)
            if not v["ok"]:
                raise SystemExit(f"verify check failed for {name}{suffix}: {v}")
            rec["verify"] = v
            print(f"[gate22]   verify ok rows={v['rows']} labels={v['labels']}", flush=True)
            return rec
        saved = backup_invalid(name + suffix, attempt, [raw_path, ver_path, sizes_path])
        print(f"[gate22]   invalid attempt preserved: {saved}; retrying after quiet wait", flush=True)
        time.sleep(QUIET_INTERVAL_S)
    raise SystemExit(f"suite {name}{suffix} failed to obtain a valid quiet run")


def run_gate422(rerun=False):
    seed = SEED_422 + (1000 if rerun else 0)
    suffix = "__rerun" if rerun else ""
    samples = 5 if rerun else 7
    raw_path = RAW / f"gate422{suffix}.csv"
    cmd = [str(B / "bench_gate422"), SUBSET, rel(raw_path), str(samples), "120", "30", str(seed), str(CPU)]
    print(f"[gate22] 422 subset{suffix}: seed={seed} samples={samples} target_ms=120 warmup_ms=30", flush=True)
    for attempt in range(1, SUITE_MAX_ATTEMPTS + 1):
        before, _ = wait_quiet(f"gate422{suffix}_before_attempt{attempt}")
        if before is None:
            raise SystemExit("quiet not achieved before 422")
        rec, log = run_logged("gate422" + suffix, cmd, f"gate422{suffix}_attempt{attempt}.log", before,
                              f"gate422{suffix}_after_attempt{attempt}",
                              {"suite": "422_subset", "rerun": rerun, "attempt": attempt, "seed": seed,
                               "params": {"samples": samples, "target_ms": 120, "warmup_ms": 30}})
        print(f"[gate22]   rc={rec['rc']} elapsed={rec['elapsed_s']}s quiet_before={before['quiet']} quiet_after={rec['quiet_after']['quiet']} valid={rec['valid']}", flush=True)
        if rec["valid"]:
            text = log.read_text(encoding="utf-8", errors="replace")
            rec["verify_lines"] = [ln for ln in text.splitlines() if ln.startswith("VERIFY ")]
            return rec
        saved = backup_invalid("gate422" + suffix, attempt, [raw_path])
        print(f"[gate22]   invalid attempt preserved: {saved}; retrying after quiet wait", flush=True)
        time.sleep(QUIET_INTERVAL_S)
    raise SystemExit("422 subset failed to obtain a valid quiet run")


def run_444():
    fixtures = [("i444", "bin/qoi-next-research/build-c99ref21-core/yuv_i444.raw", "3840", "2160", "3", "444_i444.csv"),
                ("yuva444p", "bin/qoi-next-research/build-c99ref21-core/yuv_yuva444p.raw", "2700", "1800", "4", "444_yuva444p.csv")]
    for name, raw_src, w, h, ch, out_name in fixtures:
        out_path = RAW / out_name
        cmd = [str(B / "yuvbench"), "time", raw_src, w, h, ch, rel(out_path), "7", "120", "30", str(CPU)]
        print(f"[gate22] 444 reference {name}: 7x120ms warmup30ms", flush=True)
        for attempt in range(1, SUITE_MAX_ATTEMPTS + 1):
            before, _ = wait_quiet(f"444_{name}_before_attempt{attempt}")
            if before is None:
                raise SystemExit("quiet not achieved before 444")
            rec, log = run_logged("444_" + name, cmd, f"444_{name}_attempt{attempt}.log", before,
                                  f"444_{name}_after_attempt{attempt}",
                                  {"suite": "444_reference", "model": name, "rerun": False, "attempt": attempt,
                                   "params": {"rounds": 7, "target_ms": 120, "warmup_ms": 30}})
            print(f"[gate22]   rc={rec['rc']} elapsed={rec['elapsed_s']}s quiet_before={before['quiet']} quiet_after={rec['quiet_after']['quiet']} valid={rec['valid']}", flush=True)
            if rec["valid"]:
                break
            backup_invalid("444_" + name, attempt, [out_path])
            time.sleep(QUIET_INTERVAL_S)
        else:
            raise SystemExit(f"444 {name} failed to obtain a valid quiet run")


def run_analyzer(phase):
    log = B / "logs" / f"analyze_{phase}.log"
    log.parent.mkdir(parents=True, exist_ok=True)
    with log.open("w", encoding="utf-8") as f:
        r = sp.run([sys.executable, "-B", str(G / "analyze_gate22.py"), phase], cwd=ROOT, stdout=f, stderr=f)
    text = log.read_text(encoding="utf-8", errors="replace")
    print(text, flush=True)
    if r.returncode != 0:
        raise SystemExit(f"analyzer failed phase={phase} rc={r.returncode}")


def stage_initial():
    RES.mkdir(parents=True, exist_ok=True)
    RAW.mkdir(parents=True, exist_ok=True)
    env = env_snapshot()
    (RES / "environment.json").write_text(json.dumps(env, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    build_sha = (B / "build_sha256.txt").read_text(encoding="utf-8") if (B / "build_sha256.txt").exists() else ""
    (RES / "build_info.json").write_text(json.dumps({"captured": now_iso(), "build_sha256": build_sha}, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    print(f"[gate22] environment: {env['uname']} | {env['gcc']} | loadavg {env['loadavg']} | cpu6_freq {env['cpu6_freq_khz']}", flush=True)
    info, attempts = wait_quiet("window_before")
    if info is None:
        raise SystemExit("quiet window not achieved at start; refusing to measure")
    window = {"started": now_iso(), "quiet_checks_before": len(attempts), "cpu": CPU,
              "suites_order": SUITE_ORDER}
    for name in SUITE_ORDER:
        run_perf_suite(name, rerun=False)
    run_gate422(rerun=False)
    run_444()
    after, after_att = wait_quiet("window_after")
    if after is None:
        after = after_att[-1]
    window["finished"] = now_iso()
    window["quiet_after"] = {k: after.get(k) for k in ("file", "load1", "cpu6_busy_pct", "quiet", "foreign_processes")}
    (RES / "window.json").write_text(json.dumps(window, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    run_analyzer("initial")
    st = json.loads((RES / "gate_status_initial.json").read_text(encoding="utf-8"))
    print(f"[gate22] initial status={st['overall_status']} needs_rerun={st['needs_rerun']}", flush=True)


def stage_rerun():
    init = RES / "analysis_initial.json"
    if not init.exists():
        raise SystemExit("analysis_initial.json missing; run --stage initial first")
    rep = json.loads(init.read_text(encoding="utf-8"))
    needs = rep.get("needs_rerun", [])
    suites_needing = sorted({x["suite"] for x in needs if not x["suite"].startswith("422")})
    need_422 = any(x["suite"] == "422_subset" for x in needs)
    print(f"[gate22] rerun stage: suites={suites_needing} 422={need_422}", flush=True)
    if not suites_needing and not need_422:
        run_analyzer("final")
        st = json.loads((RES / "gate_status_final.json").read_text(encoding="utf-8"))
        print(f"[gate22] final status={st['overall_status']} (no rerun required)", flush=True)
        return
    info, attempts = wait_quiet("rerun_window_before")
    if info is None:
        raise SystemExit("quiet window not achieved before rerun; refusing to measure")
    window = {"started": now_iso(), "quiet_checks_before": len(attempts), "cpu": CPU,
              "suites_order": [s + "__rerun" for s in suites_needing] + (["gate422__rerun"] if need_422 else [])}
    for name in suites_needing:
        run_perf_suite(name, rerun=True)
    if need_422:
        run_gate422(rerun=True)
    after, after_att = wait_quiet("rerun_window_after")
    if after is None:
        after = after_att[-1]
    window["finished"] = now_iso()
    window["quiet_after"] = {k: after.get(k) for k in ("file", "load1", "cpu6_busy_pct", "quiet", "foreign_processes")}
    (RES / "window_rerun.json").write_text(json.dumps(window, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
    run_analyzer("final")
    st = json.loads((RES / "gate_status_final.json").read_text(encoding="utf-8"))
    print(f"[gate22] final status={st['overall_status']} gated={st['gated_counts']}", flush=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--stage", choices=["initial", "rerun"], required=True)
    args = ap.parse_args()
    if args.stage == "initial":
        stage_initial()
    else:
        stage_rerun()
    return 0


if __name__ == "__main__":
    sys.exit(main())
