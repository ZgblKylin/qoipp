"""有边界的预测器估算：不写码流、不解码，只按 W8 同规则计算字节。

受限说明：LEFT 基线应与 sizes.csv 完全一致；其余只是块间/二维预测的可行性
上界探针，不是新 codec，也不能替代实测编码验收。
"""
from __future__ import annotations
import csv, json, sys
from pathlib import Path
import numpy as np
HERE=Path(__file__).resolve().parent
ROOT=HERE.parents[2]
sys.path.insert(0,str(HERE))
import budget_w8 as bw

RAW=ROOT/"bin/qoi-next-research/data/round6/raw"
PREDICTORS=("left","left_carry","up","med","paeth")

def residual_u(vals: np.ndarray, pred: str) -> np.ndarray:
    h,w=vals.shape
    left=np.zeros_like(vals); left[:,1:]=vals[:,:-1]
    if pred=="left_carry":
        if h>1: left[1:,0]=vals[:-1,-1]
    up=np.zeros_like(vals); up[1:,:]=vals[:-1,:]
    ul=np.zeros_like(vals); ul[1:,1:]=vals[:-1,:-1]
    if pred in ("left","left_carry"): p=left
    elif pred=="up": p=up
    elif pred=="med":
        p=left+up-ul
        p=np.minimum(p,np.maximum(left,up)); p=np.maximum(p,np.minimum(left,up))
    elif pred=="paeth":
        p=left+up-ul
        pl=np.abs(p-left); pu=np.abs(p-up); pul=np.abs(p-ul)
        p=np.where((pl<=pu)&(pl<=pul),left,np.where(pu<=pul,up,ul))
    else: raise ValueError(pred)
    d=vals-p
    delta=((d+128)%256)-128
    return np.where(delta>=0,delta*2,-delta*2-1).astype(np.int32)

def budget_from_u(u: np.ndarray, w: int) -> dict:
    h=u.shape[0]
    starts,tails=bw._chunk_columns(w)
    tail_bits=int(tails.size*h*8)
    hist=np.zeros(9,dtype=np.int64)
    if starts.size:
        cols=starts[:,None]+np.arange(8)[None,:]
        ug=u[:,cols].reshape(h,int(starts.size),8)
        m=np.bitwise_or.reduce(ug,axis=2)
        widths=bw._WIDTH_MAP[m]
        hist=np.bincount(widths.ravel(),minlength=9)
    groups=h*int(starts.size)
    tag_bits=groups*3
    payload_bits=int(sum(int(hist[wi])*wi*8 for wi in bw.ALLOWED_WIDTHS))
    body=tag_bits+payload_bits+tail_bits
    total=32+(body+7)//8
    return {"total_bytes":total,"tag_bits":tag_bits,"payload_bits":payload_bits,"tail_bits":tail_bits,
            "zero_groups":int(hist[0]),"raw8_groups":int(hist[8]),"group_count":groups}

def eval_pair(row, raw):
    w,h=row["width"],row["height"]
    pixels=w*h; cw,ch=(w+1)//2,(h+1)//2
    if row["layout"]=="rgb24":
        rgb=raw.reshape(h,w,3); r=rgb[:,:,0].astype(np.int32); g=rgb[:,:,1].astype(np.int32); b=rgb[:,:,2].astype(np.int32)
        transforms={"W8":(("R",r),("G",g),("B",b)),"GW8":(("R-G",r-g),("G",g),("B-G",b-g))}
    else:
        y=raw[:pixels].reshape(h,w).astype(np.int32)
        u=raw[pixels:pixels+cw*ch].reshape(ch,cw).astype(np.int32)
        v=raw[pixels+cw*ch:].reshape(ch,cw).astype(np.int32)
        transforms={"W8":(("Y",y),("U",u),("V",v))}
    out=[]
    for tname,planes in transforms.items():
        for pred in PREDICTORS:
            total=0; tb=0; pb=0; tail=0; z=0; r8=0; groups=0
            for _,arr in planes:
                u=residual_u(arr,pred)
                b=budget_from_u(u,arr.shape[1])
                total+=b["total_bytes"]  # 仅用于各自对比前先减去重复头
                tb+=b["tag_bits"]; pb+=b["payload_bits"]; tail+=b["tail_bits"]
                z+=b["zero_groups"]; r8+=b["raw8_groups"]; groups+=b["group_count"]
            # 每平面各自加了32B头，合并后只保留一个32B头
            merged=32+(tb+pb+tail+7)//8
            out.append({"item":row["item"],"bucket":row["bucket"],"layout":row["layout"],"transform":tname,"predictor":pred,
                        "total_bytes":int(merged),"tag_bits":tb,"payload_bits":pb,"tail_bits":tail,
                        "group_count":groups,"zero_groups":z,"raw8_groups":r8,
                        "ref_bytes":int(row["ref"]),"gap_bytes":int(merged-int(row["ref"])),
                        "lt_ref":int(merged<int(row["ref"]))})
    return out

def main():
    with open(ROOT/"bin/qoi-next-research/review-rate6/sizes.csv",encoding="utf-8-sig",newline="") as f: sizes=list(csv.DictReader(f))
    with open(ROOT/"research/qoi-next/realset/results/dataset_items.csv",encoding="utf-8-sig",newline="") as f: items={r["id"]:r for r in csv.DictReader(f)}
    failed=[]
    for r in sizes:
        best=min(int(r["W8"]),int(r["GW8"]))
        if best>=int(r["ref"]) and r["layout"]!="nv12" and r["item"].startswith(("win","game")): failed.append(r)
    rows=[]
    for r in failed:
        it=items[r["item"]]; folder="windows" if it["category"]=="window" else "games"
        w,h=int(it["width"]),int(it["height"])
        item,layout=r["item"],r["layout"]
        raw=np.fromfile(RAW/folder/f"{item}_{layout}.raw",dtype=np.uint8)
        rr=dict(r); rr["width"]=w; rr["height"]=h
        res=eval_pair(rr,raw)
        # 验证 LEFT 与 W8/GW8 估算逐字节一致
        for x in res:
            if x["predictor"]=="left":
                key="W8" if x["transform"]=="W8" else "GW8"
                assert x["total_bytes"]==int(r[key]),(r["item"],r["layout"],key,x["total_bytes"],r[key])
        rows.extend(res)
    fields=["item","bucket","layout","transform","predictor","total_bytes","tag_bits","payload_bits","tail_bits","group_count","zero_groups","raw8_groups","ref_bytes","gap_bytes","lt_ref"]
    with open(HERE/"predictor-probe.csv","w",encoding="utf-8",newline="") as f:
        w=csv.DictWriter(f,fieldnames=fields); w.writeheader(); w.writerows(rows)
    summary={} 
    for layout in ("rgb24","i420"):
        for transform in (("W8","GW8") if layout=="rgb24" else ("W8",)):
            for pred in PREDICTORS:
                xs=[x for x in rows if x["layout"]==layout and x["transform"]==transform and x["predictor"]==pred]
                k=f"{layout}/{transform}/{pred}"
                summary[k]={"n":len(xs),"total_bytes":sum(x["total_bytes"] for x in xs),"ref_bytes":sum(x["ref_bytes"] for x in xs),"gap_bytes":sum(x["gap_bytes"] for x in xs),"lt_ref_count":sum(x["lt_ref"] for x in xs),
                            "payload_bytes":round(sum(x["payload_bits"] for x in xs)/8,1),"zero_groups":sum(x["zero_groups"] for x in xs),"group_count":sum(x["group_count"] for x in xs)}
    # 每样本跨估算组合取最小，仅作上行空间参考
    best={}
    for x in rows:
        cur=best.get(x["item"]+"_"+x["layout"])
        if cur is None or x["total_bytes"]<cur["total_bytes"]: best[x["item"]+"_"+x["layout"]]=x
    summary["best_estimate_per_pair"]={"n":len(best),"total_bytes":sum(x["total_bytes"] for x in best.values()),"ref_bytes":sum(x["ref_bytes"] for x in best.values()),"gap_bytes":sum(x["gap_bytes"] for x in best.values()),"lt_ref_count":sum(x["lt_ref"] for x in best.values()),
        "still_fail":[x["item"]+"/"+x["layout"] for x in best.values() if not x["lt_ref"]],
        "best_choice_counts":{k:sum(1 for x in best.values() if x["predictor"]==k) for k in PREDICTORS}}
    with open(HERE/"predictor-summary.json","w",encoding="utf-8") as f: json.dump(summary,f,ensure_ascii=False,indent=2)
    print(json.dumps(summary,ensure_ascii=False,indent=2))

if __name__=="__main__": main()
