import json
from pathlib import Path
R = Path("research/qoi-next/exp23_yuv444/results")
for fn in ("bench_102.json", "bench_102_cpu11_5x.json", "bench_102_cpu9_7x.json"):
    p = R / fn
    t = p.read_text()
    t2 = t.rstrip()
    assert t2.endswith("  },"), fn
    # remove root-object trailing comma and close root object
    t2 = t2[:-1] + "\n}\n"
    json.loads(t2)
    p.write_text(t2)
    print(fn, "repaired OK")
