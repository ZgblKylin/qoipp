#!/usr/bin/env python3
"""Check availability of a real inference stack on the Windows host (round 3)."""
import importlib.util
import os
import platform
import shutil
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
print("python:", sys.version.replace("\n", " "))
print("platform:", platform.platform())
print("executable:", sys.executable)
print("-- import probes (find_spec) --")
for mod in ("torch", "onnxruntime", "tensorrt", "cv2", "numpy"):
    spec = importlib.util.find_spec(mod)
    print(f"{mod}: {'present' if spec else 'absent'}" + (f" ({spec.origin})" if spec else ""))
print("-- cv2.dnn probe --")
try:
    import cv2
    print("cv2 version:", cv2.__version__, "dnn module:", hasattr(cv2, "dnn"))
except Exception as exc:
    print("cv2 import failed:", repr(exc))
print("-- executables --")
for exe in ("trtexec.exe", "trtexec", "onnxruntime_perf_test.exe", "nsys.exe"):
    print(exe, "->", shutil.which(exe))
print("-- CUDA dir inference libraries --")
cuda_bin = r"C:\Program Files\NVIDIA GPU Computing Toolkit\CUDA\v13.3\bin"
if os.path.isdir(cuda_bin):
    names = sorted(os.listdir(cuda_bin))
    hits = [n for n in names if any(k in n.lower() for k in ("cudnn", "nvinfer", "cublas", "cudart"))]
    print("CUDA bin matches:", hits)
else:
    print("CUDA bin not found")
print("-- model fixtures under workspace (onnx/pt/pth/engine/pb/tflite) --")
hits = []
for base, dirs, files in os.walk(ROOT):
    dirs[:] = [d for d in dirs if d not in (".git", "node_modules", "third_party") ]
    for f in files:
        if f.lower().endswith((".onnx", ".pt", ".pth", ".engine", ".pb", ".tflite")):
            hits.append(os.path.join(base, f))
            if len(hits) >= 20:
                break
    if len(hits) >= 20:
        break
print("model fixtures found:", hits if hits else "none")
print("CONCLUSION: torch/onnxruntime/tensorrt " + ("available" if all(importlib.util.find_spec(m) for m in ("torch", "onnxruntime", "tensorrt")) else "not all available; use fixed GPU consumer kernel as post-processing proxy, not a real model"))
