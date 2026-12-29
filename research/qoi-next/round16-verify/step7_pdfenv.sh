#!/bin/bash
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/bin/qoi-next-research/build-verify16
uv venv --python python3 venv >/dev/null 2>&1 || true
UV_HTTP_TIMEOUT=20 uv pip install --python venv/bin/python pypdf pymupdf 2>&1 | tail -8
venv/bin/python -c 'import pypdf; print("pypdf", pypdf.__version__)' 2>&1
venv/bin/python -c 'import fitz; print("pymupdf", fitz.__doc__[:50])' 2>&1