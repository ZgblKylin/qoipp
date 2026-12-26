#!/usr/bin/env python3
"""Aggregate metrics used by REPORT.md from the independent artifacts."""
import csv, json
from pathlib import Path
HERE = Path(__file__).resolve().parent
def load(p): return list(csv.DictReader(open(p, encoding="utf-8-sig")))
rec = load(HERE/"recount_streams.csv")
ver = load(HERE/"verify_streams.csv")
out = {}
for tag in ("W8","GW8"):
    hist = {w:0 for w in (0,2,3,4,5,6,7,8)}; blocks=0; tail=0
    for x in rec:
        pass
    for x in ver:
        if x["model"] != tag: continue
        blocks += int(x["blocks"]); tail += int(x["raw_tail"])
        for w in hist: hist[w] += int(x["hist_w%d" % w])
    padhist = {}
    for x in rec:
        k = x[tag+"_payload_bits_mod8"]; padhist[k] = padhist.get(k,0)+1
    ratios = [(int(x[tag+"_bytes"])/int(x["ref"]), x["item"]+"/"+x["layout"], int(x["ref"]), int(x[tag+"_bytes"])) for x in rec]
    best = min(ratios); worst = max(ratios)
    wins = [r for r in ratios if r[0] < 1]
    losses = [r for r in ratios if r[0] > 1]
    out[tag] = {"blocks": blocks, "raw_tail": tail, "hist": hist, "padding_mod8_streams": padhist,
                "nonzero_padding_streams": sum(v for k,v in padhist.items() if k!="0"),
                "best": {"item": best[1], "ratio": best[0], "ref": best[2], "bytes": best[3]},
                "worst": {"item": worst[1], "ratio": worst[0], "ref": worst[2], "bytes": worst[3]},
                "wins": len(wins), "losses": len(losses),
                "smallest_win_bytes": min((r[2]-r[3], r[1]) for r in wins) if wins else None,
                "smallest_win_pct": min(((r[2]-r[3])/r[2]*100, r[1]) for r in wins) if wins else None,
                "smallest_loss_bytes": min((r[3]-r[2], r[1]) for r in losses) if losses else None}
# auto per-bucket worst saving and winner lists
for tag in ("W8","GW8"):
    auto = [x for x in rec if x["group"]=="车载 I420"]
    sav = sorted(((int(x["ref"])-int(x[tag+"_bytes"]))/int(x["ref"])*100, x["item"]+"/"+x["layout"]) for x in auto)
    out[tag]["auto_min_saving_pct"] = sav[0]; out[tag]["auto_max_saving_pct"] = sav[-1]
    photo_rgb = [x for x in rec if x["group"]=="照片 RGB24"]
    out[tag]["photo_rgb_winners"] = [x["item"] for x in photo_rgb if x[tag+"_win"]=="lt"]
    out[tag]["photo_rgb_savings_minmax"] = [min((int(x["ref"])-int(x[tag+"_bytes"]))/int(x["ref"])*100 for x in photo_rgb), max((int(x["ref"])-int(x[tag+"_bytes"]))/int(x["ref"])*100 for x in photo_rgb)]
    grp = {}
    for x in rec:
        g = x["group"]; d=grp.setdefault(g,{"lt":0,"n":0})
        d["n"]+=1; d["lt"] += x[tag+"_win"]=="lt"
    out[tag]["group_counts"] = grp
    # largest / smallest absolute margins
    out[tag]["largest_win_bytes"] = max((int(x["ref"])-int(x[tag+"_bytes"]), x["item"]+"/"+x["layout"]) for x in rec)
    out[tag]["largest_loss_bytes"] = max((int(x[tag+"_bytes"])-int(x["ref"]), x["item"]+"/"+x["layout"]) for x in rec)
(HERE/"metrics_for_report.json").write_text(json.dumps(out, ensure_ascii=False, indent=2)+"\n", encoding="utf-8")
print(json.dumps(out, ensure_ascii=False, indent=2))
