#!/usr/bin/env python3
"""Validate the built QNC2-spec14 PDF, examples and cross-check results.

Run with the temporary validation venv (markdown-it-py, pypdf, pymupdf) on Windows:
  <venv>/Scripts/python.exe research/qoi-next/qnc2-spec14/validate_pdf.py
Rendered page PNGs go to bin/qoi-next-research/ref14/render (ignored); only
validation.json is written next to the spec.
"""
import hashlib, json, os, re, subprocess, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
CORE = HERE
ROOT = HERE.parents[2]
OUT = CORE / "validation.json"
RENDER = ROOT / "bin/qoi-next-research/ref14/render"
PDFTOTEXT = os.environ.get("PDFTOTEXT", r"C:\Program Files\Git\mingw64\bin\pdftotext.exe")

sys.path.insert(0, str(HERE))
import check_examples as ce

def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()

def norm(s):
    s = s.replace("\\|", "|")
    return re.sub(r"\s+", "", s)

def main():
    md = (CORE / "QNC2-spec.md").read_text(encoding="utf-8")
    html = CORE / "QNC2-spec.print.html"
    pdf = CORE / "QNC2-spec.pdf"
    info = json.loads((CORE / "BUILD_INFO.json").read_text(encoding="utf-8"))

    import pypdf, pymupdf
    reader = pypdf.PdfReader(str(pdf))
    doc = pymupdf.open(str(pdf))
    pages_pypdf = len(reader.pages)
    pages_mupdf = doc.page_count
    sizes = []
    for i, page in enumerate(reader.pages):
        box = page.mediabox
        sizes.append({"page": i + 1, "width_pt": round(float(box.width), 3), "height_pt": round(float(box.height), 3)})
    pages_text = [doc[i].get_text() for i in range(doc.page_count)]
    pypdf_text = [p.extract_text() or "" for p in reader.pages]

    # Raw /Count parser (same logic as the builder, independent of both libraries).
    data = pdf.read_bytes()
    counts = [int(m.group(1)) for m in re.finditer(rb"/Type\s*/Pages[^>]{0,400}?/Count\s+(\d+)", data, re.S)]
    count_raw = max(counts) if counts else None

    # Text extraction with xpdf pdftotext -layout.
    xpdf_ok = os.path.exists(PDFTOTEXT)
    xpdf_text = ""
    if xpdf_ok:
        p = subprocess.run([PDFTOTEXT, "-enc", "UTF-8", "-layout", str(pdf), "-"],
                           capture_output=True, timeout=120)
        xpdf_text = p.stdout.decode("utf-8", "replace")
        xpdf_ok = p.returncode == 0

    # Render every page at 150 dpi with MuPDF (independent of Chrome's renderer).
    RENDER.mkdir(parents=True, exist_ok=True)
    renders = []
    for i, page in enumerate(doc):
        pix = page.get_pixmap(dpi=150)
        rp = RENDER / ("spec14-page-%d.png" % (i + 1))
        pix.save(str(rp))
        renders.append({"page": i + 1, "width": pix.width, "height": pix.height,
                        "bytes": rp.stat().st_size, "sha256": sha(rp)})

    formulas = ["u=(q<<k)|low", "u>255", "slot=(b0&31)|(hi<<5)", "v=(color[slot].RGB, A)",
                "idx=(b0&15)|(hi<<4)", "idx==bucket(v)", "all_up", "COPY_UP",
                "cw=ceil(W/sx)", "2WH+2cwH", "WH+2cwH", "799 计行", "L+P+4"]
    all_md = "".join(pages_text)
    all_pypdf = "".join(pypdf_text)
    formulas_mupdf = {f: f in all_md for f in formulas}
    formulas_pypdf = {f: f in all_pypdf for f in formulas}
    formulas_xpdf = {f: f in xpdf_text for f in formulas} if xpdf_ok else None

    # Every inline code span in the Markdown must survive PDF text extraction.
    spans = re.findall(r"`([^`\n]+)`", md)
    span_missing = []
    for sp in spans:
        if norm(sp) not in norm(all_md):
            span_missing.append(sp)

    # Independent decode of every examples.json entry.
    examples = json.loads((CORE / "examples.json").read_text(encoding="utf-8"))["examples"]
    ex_ok = 0
    ex_fail = []
    for e in examples:
        try:
            raw, bits, H = ce.decode(bytes.fromhex(e["hex"]))
            good = raw.hex() == e["raw_hex"] and bits == e["payload_bits"] and H == e["header_bytes"] and len(bytes.fromhex(e["hex"])) == e["total_bytes"]
        except Exception as ex:
            good = False; ex_fail.append([e["name"], repr(ex)])
        if good: ex_ok += 1
        else: ex_fail.append([e["name"], "mismatch"])

    # Every example row printed in the Markdown section 6 table must itself be
    # the exact stream recorded in examples.json (a missing payload byte here
    # cannot be caught by validating examples.json alone).
    md_examples = {}
    for row in re.findall(r"^\|\s*([A-Za-z0-9_]+)\s*\|\s*(0x[0-9A-Fa-f]{2})\s*\|\s*(\d+)×(\d+)\s*\|\s*(\d+)\s*\|\s*(\d+)\s*\|\s*`([0-9A-Fa-f ]+)`\s*\|\s*$", md, re.M):
        md_examples[row[0]] = {"flags": int(row[1], 16), "width": int(row[2]), "height": int(row[3]),
                               "payload_bits": int(row[4]), "payload_bytes": int(row[5]),
                               "hex": row[6].replace(" ", "").lower()}
    by_name = {e["name"]: e for e in examples}
    md_ok = 0; md_fail = []
    for name, row in md_examples.items():
        try:
            b = bytes.fromhex(row["hex"])
            raw, bits, H = ce.decode(b)
            ref = by_name.get(name)
            good = (bits == row["payload_bits"] and len(b) == H + row["payload_bytes"] + 4
                    and ref is not None and ref["hex"].lower() == row["hex"]
                    and ref["raw_hex"] == raw.hex() and ref["flags"] == row["flags"]
                    and ref["header_bytes"] == H and ref["total_bytes"] == len(b))
        except Exception as ex:
            good = False; md_fail.append([name, repr(ex)])
        if good: md_ok += 1
        else:
            if not any(x[0] == name for x in md_fail): md_fail.append([name, "mismatch"])
    md_required = ["RGB24_RUN1", "I420_16x1_zero", "RGBA32_1x1_INDEX0", "RGBA_COPY_UP_1group",
                   "RGBA_COPY_UP_2groups", "RGBA_COPY_UP_3groups", "RGBA_RUN_4groups",
                   "I422_8x1_zero", "YUVA422P_8x1_zero", "I444_8x1_zero", "YUVA444P_8x1_zero"]

    cross = json.loads((CORE / "crosscheck_results.json").read_text(encoding="utf-8"))
    checks = {
        "pypdf_pages": pages_pypdf, "mupdf_pages": pages_mupdf, "pdf_pages_raw_count": count_raw,
        "pages_all_two": pages_pypdf == 2 and pages_mupdf == 2 and count_raw == 2,
        "a4_pages": all(abs(s["width_pt"] - 594.96) < 0.2 and abs(s["height_pt"] - 841.92) < 0.2 for s in sizes),
        "build_info_hashes_match": info.get("md_sha256") == sha(CORE / "QNC2-spec.md")
            and info.get("html_sha256") == sha(html) and info.get("pdf_sha256") == sha(pdf),
        "all_formulas_mupdf": all(formulas_mupdf.values()),
        "all_formulas_pypdf": all(formulas_pypdf.values()),
        "all_formulas_xpdf": (all(formulas_xpdf.values()) if formulas_xpdf is not None else "pdftotext_not_found"),
        "code_spans_total": len(spans), "code_spans_missing": span_missing,
        "code_spans_all_present": not span_missing,
        "examples_total": len(examples), "examples_ok": ex_ok, "examples_all_ok": ex_ok == len(examples),
        "examples_md_total": len(md_examples), "examples_md_ok": md_ok, "examples_md_fail": md_fail,
        "examples_md_all_present": all(n in md_examples for n in md_required),
        "examples_md_all_ok": md_ok == len(md_examples) == len(md_required),
        "examples_required_new_present": all(n in [e["name"] for e in examples] for n in
            ["RGBA_COPY_UP_1group", "RGBA_COPY_UP_2groups", "RGBA_COPY_UP_3groups", "RGBA_RUN_4groups",
             "I422_8x1_zero", "YUVA422P_8x1_zero", "I444_8x1_zero", "YUVA444P_8x1_zero"]),
        "crosscheck_errors": len(cross.get("errors", [])),
        "crosscheck_cases": cross.get("cases"), "crosscheck_ok": cross.get("ok"),
        "crosscheck_targeted_count": cross.get("targeted_count"), "crosscheck_targeted_ok": cross.get("targeted_ok"),
        "crosscheck_examples_count": cross.get("examples_count"), "crosscheck_examples_ok": cross.get("examples_ok"),
    }
    checks["passed"] = bool(checks["pages_all_two"] and checks["a4_pages"] and checks["build_info_hashes_match"]
        and checks["all_formulas_mupdf"] and checks["all_formulas_pypdf"]
        and checks["all_formulas_xpdf"] is not False and checks["code_spans_all_present"]
        and checks["examples_all_ok"] and checks["examples_required_new_present"]
        and checks["examples_md_all_ok"] and checks["examples_md_all_present"]
        and checks["crosscheck_errors"] == 0 and checks["crosscheck_ok"] == checks["crosscheck_cases"]
        and checks["crosscheck_targeted_ok"] == checks["crosscheck_targeted_count"]
        and checks["crosscheck_examples_ok"] == checks["crosscheck_examples_count"])
    out = {"task": "qnc2-spec14", "md_sha256": sha(CORE / "QNC2-spec.md"),
           "html_sha256": sha(html), "pdf_sha256": sha(pdf), "pdf_bytes": pdf.stat().st_size,
           "pages": pages_mupdf, "page_sizes": sizes, "formulas_mupdf": formulas_mupdf,
           "formulas_pypdf": formulas_pypdf, "formulas_xpdf": formulas_xpdf,
           "page_char_counts_mupdf": [len(t) for t in pages_text],
           "renders_150dpi": renders, "checks": checks,
           "build_info": info}
    OUT.write_text(json.dumps(out, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(checks, ensure_ascii=False, indent=2))
    print("PDF:", sha(pdf), "pages", pages_mupdf, "bytes", pdf.stat().st_size)
    return 0 if checks["passed"] else 1

if __name__ == "__main__":
    sys.exit(main())
