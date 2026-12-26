#!/usr/bin/env python3
"""Check old YUV8 / new YUV9 decoder version rejection (two directions)."""
import csv
import subprocess
from pathlib import Path

ROOT = Path(__file__).resolve().parents[4]
B = ROOT / "bin/qoi-next-research/build-yuv9"
RES = B / "results"
tool = B / "yuv9_tool"
legacy = B / "yuv8_tool_legacy"
old_raw = ROOT / "bin/qoi-next-research/data/round6/raw/windows/win02_i420.raw"
old_stream = Path("/tmp/yuv9_legacy_win02.yuv8")
new_stream = B / "streams/tailTagRow/win07.yuv8"
new_sample = B / "streams/tailTagRow/uic000.yuv8"


def run(cmd):
    p = subprocess.run([str(x) for x in cmd], capture_output=True, text=True)
    return p.returncode, (p.stdout + p.stderr).strip()


rc1, msg1 = run([legacy, "decode", "--stream", new_stream, "--out", "/tmp/yuv9_olddec.raw"])
rc2, msg2 = run([tool, "decode", "--stream", new_sample, "--out", "/tmp/yuv9_newdec.raw"])
rce, msge = run([legacy, "encode", "--raw", old_raw, "--width", "800", "--height", "548", "--out", old_stream])
rc3, msg3 = run([tool, "decode", "--stream", old_stream, "--out", "/tmp/yuv8_old_dec.raw"])
rows = [
    ("old_yuv8_decoder_rejects_yuv9", rc1, msg1, rc1 != 0 and "bad_magic" in msg1),
    ("yuv9_decoder_accepts_new_tailTagRow", rc2, msg2, rc2 == 0),
    ("old_yuv8_encoder_smoke", rce, msge, rce == 0),
    ("yuv9_decoder_rejects_old_yuv8", rc3, msg3, rc3 != 0 and "bad_magic" in msg3),
]
out = RES / "version_reject.csv"
with open(out, "w", newline="", encoding="utf-8") as f:
    w = csv.writer(f)
    w.writerow(["test", "rc", "message", "pass"])
    for name, rc, msg, ok in rows:
        w.writerow([name, rc, msg, int(ok)])
print("version_reject:", [r[0] + ":" + str(int(r[3])) for r in rows])
