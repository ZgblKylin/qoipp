#!/usr/bin/env python3
"""Bounded Wikimedia Commons fetch for round14-newdata (Windows Python; Pillow/numpy).

Source/exclusion rules were frozen in PREREGISTRATION.md before running this script.
Only metadata-listed, freely licensed PNG candidates are downloaded; bounded counts.
Writes only ignored files.
"""
from pathlib import Path
import json, urllib.request, urllib.parse, urllib.error, time, re, hashlib, sys
from PIL import Image
import numpy as np

ROOT = Path(__file__).resolve().parents[3]
B = ROOT / "bin/qoi-next-research/build-alpha14/newdata"
B.mkdir(parents=True, exist_ok=True)
UA = {"User-Agent": "qoi-next-alpha14-research/1.0 (local research)"}
API = "https://commons.wikimedia.org/w/api.php"
LAST = [0.0]

# (class hint, category title, max files to inspect)
ROOTS = [
    ("natural_cutout", "Category:Fruits on transparent background", 8),
    ("natural_cutout", "Category:Food on transparent background", 70),
    ("natural_cutout", "Category:Animals on transparent background", 70),
    ("natural_cutout", "Category:Objects on transparent background", 50),
    ("natural_cutout", "Category:Objects with transparent background", 50),
    ("natural_cutout", "Category:Food and beverages with transparent background", 40),
    ("natural_cutout", "Category:Plants with transparent background", 50),
    ("natural_cutout", "Category:Flowers with transparent background", 50),
    ("original_character_artwork", "Category:Fictional characters on transparent background", 60),
]
BAD_TITLE = re.compile(r"nude|topless|erotic|sex|fetish|nsfw", re.I)


def get(url):
    req = urllib.request.Request(url, headers=UA)
    for attempt in range(7):
        wait = 1.0 - (time.time() - LAST[0])
        if wait > 0:
            time.sleep(wait)
        try:
            with urllib.request.urlopen(req, timeout=60) as r:
                data = r.read()
                LAST[0] = time.time()
                return data
        except urllib.error.HTTPError as e:
            LAST[0] = time.time()
            if e.code == 429:
                ra = e.headers.get("Retry-After") if e.headers else None
                time.sleep(float(ra) if ra and ra.isdigit() else 5.0 * (attempt + 1))
                continue
            if attempt == 6:
                raise
            time.sleep(2 + attempt * 2)
        except Exception:
            LAST[0] = time.time()
            if attempt == 6:
                raise
            time.sleep(2 + attempt * 2)


def api(params):
    params = dict(params, format="json")
    return json.loads(get(API + "?" + urllib.parse.urlencode(params)))


def cat_files(title, limit):
    files = []
    cont = {}
    while len(files) < limit:
        d = api(dict(action="query", list="categorymembers", cmtitle=title, cmtype="file",
                     cmlimit="200", **cont))
        files += [m["title"] for m in d.get("query", {}).get("categorymembers", [])]
        if "continue" not in d:
            break
        cont = d["continue"]
    return files[:limit]


def good_license(meta):
    lic = (meta.get("LicenseShortName", {}).get("value", "") or "") + " " + (meta.get("License", {}).get("value", "") or "")
    low = lic.lower()
    if "fair use" in low or "non-free" in low:
        return False
    return bool(re.search(r"(cc0|public domain|pd|cc by|cc-by|attribution)", low))


def main():
    titles = {}
    cat_counts = {}
    for cls, cat, limit in ROOTS:
        try:
            fs = cat_files(cat, limit)
        except Exception as e:
            print("CATERR", cat, repr(e), file=sys.stderr)
            fs = []
        cat_counts[cat] = len(fs)
        print(cat, len(fs), flush=True)
        for t in fs:
            if not BAD_TITLE.search(t):
                titles.setdefault(t, set()).add(cls)
    print("titles to inspect (metadata only)", len(titles), flush=True)
    ex = json.loads((ROOT / "bin/qoi-next-research/build-alpha14/newdata_exclusions.json").read_text(encoding="utf-8"))
    forbidden = set(ex["union_forbidden_shas"])
    all_titles = sorted(titles)
    info = {}
    for i in range(0, len(all_titles), 45):
        chunk = all_titles[i:i + 45]
        d = api(dict(action="query", titles="|".join(chunk), prop="imageinfo",
                     iiprop="url|size|mime|sha1|extmetadata"))
        for p in d.get("query", {}).get("pages", {}).values():
            if "imageinfo" in p:
                info[p["title"]] = p["imageinfo"][0]
        print("info batch", i, len(info), flush=True)
    rows = []
    for t in all_titles:
        ii = info.get(t)
        if not ii:
            continue
        meta = ii.get("extmetadata", {})
        w, h, sz = ii.get("width", 0), ii.get("height", 0), ii.get("size", 0)
        rec = dict(title=t, cls_hint=";".join(sorted(titles[t])), url=ii.get("url"),
                   page=ii.get("descriptionurl"), w=w, h=h, bytes=sz, mime=ii.get("mime"),
                   license=meta.get("LicenseShortName", {}).get("value", ""),
                   license_raw=meta.get("License", {}).get("value", ""),
                   artist=re.sub("<[^>]+>", " ", meta.get("Artist", {}).get("value", ""))[:120],
                   desc=re.sub("<[^>]+>", " ", meta.get("ImageDescription", {}).get("value", ""))[:200],
                   sha1=ii.get("sha1"))
        if ii.get("mime") != "image/png" or not (16 <= w <= 8192 and 16 <= h <= 8192):
            continue
        if not (4096 <= w * h <= 16777216 and sz <= 25000000):
            continue
        if not good_license(meta):
            continue
        rec["license_ok"] = True
        rows.append(rec)
    print("metadata-filtered", len(rows), flush=True)
    caps = {"natural_cutout": 40, "original_character_artwork": 8, "texture_material": 6}
    counts = {k: 0 for k in caps}
    family_seen = {}
    out = []
    for rec in sorted(rows, key=lambda r: (r["cls_hint"], r["title"])):
        cls_main = "original_character_artwork" if "original_character_artwork" in rec["cls_hint"] else "natural_cutout"
        if counts.get(cls_main, 0) >= caps.get(cls_main, 0):
            continue
        fam = re.sub(r"[^a-z0-9]+", "", rec["title"].lower())[:6]
        if family_seen.get((cls_main, fam), 0) >= 2:
            continue
        try:
            data = get(rec["url"])
        except Exception as e:
            print("DOWNLOAD_ERR", rec["title"], repr(e), file=sys.stderr)
            continue
        sha = hashlib.sha256(data).hexdigest()
        if sha in forbidden:
            print("EXCLUDED_SHA", rec["title"], flush=True)
            continue
        fn = B / "commons" / (sha[:16] + ".png")
        fn.parent.mkdir(parents=True, exist_ok=True)
        fn.write_bytes(data)
        try:
            im = Image.open(fn)
            assert im.format == "PNG" and im.size == (rec["w"], rec["h"])
            arr = np.asarray(im.convert("RGBA"), dtype=np.uint8)
        except Exception as e:
            print("PNG_ERR", rec["title"], repr(e), file=sys.stderr)
            fn.unlink(missing_ok=True)
            continue
        a = arr[..., 3]
        hist = np.bincount(a.ravel(), minlength=256)
        amin = int(np.nonzero(hist)[0][0]); amax = int(np.nonzero(hist)[0][-1])
        auniq = int((hist > 0).sum())
        if not (amin < 255 and auniq > 1):
            print("ALPHA_CONST", rec["title"], "min", amin, "uniq", auniq, flush=True)
            fn.unlink(missing_ok=True)
            continue
        rec.update(local=str(fn), source_sha256=sha, actual_bytes=len(data),
                   alpha_min=amin, alpha_max=amax, alpha_unique=auniq,
                   alpha_zero_px=int(hist[0]), alpha_full_px=int(hist[255]),
                   alpha_partial_px=int(arr.shape[0] * arr.shape[1] - hist[0] - hist[255]),
                   K_rgba=int(len(np.unique(arr.reshape(-1, 4), axis=0))),
                   K_rgb=int(len(np.unique(arr[..., :3].reshape(-1, 3), axis=0))))
        out.append(rec)
        counts[cls_main] = counts.get(cls_main, 0) + 1
        family_seen[(cls_main, fam)] = family_seen.get((cls_main, fam), 0) + 1
        print("KEEP", cls_main, rec["title"], rec["w"], rec["h"], rec["license"], round(100 * hist[0] / (rec["w"] * rec["h"]), 2), flush=True)
    inv = B / "commons_inventory.json"
    inv.write_text(json.dumps(dict(schema="qoi-next-round14-commons-inventory-v1", cat_counts=cat_counts,
                                   downloaded=out, counts=counts, metadata_filtered=len(rows),
                                   titles_inspected=len(all_titles)), ensure_ascii=False, indent=1), encoding="utf-8")
    print("DOWNLOADED", len(out), counts, "->", inv)
    for r in out:
        print(r["cls_hint"], "|", r["title"], "|", r["license"], "|", r["w"], "x", r["h"], "| a0%", round(100 * r["alpha_zero_px"] / (r["w"] * r["h"]), 2), "| partial%", round(100 * r["alpha_partial_px"] / (r["w"] * r["h"]), 2))


if __name__ == "__main__":
    main()
