#!/bin/bash
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/bin/qoi-next-research/build-verify16
ls venv/lib/python3.12/site-packages | grep -i -E 'pypdf|fitz|pymupdf' || true
UV_LINK_MODE=copy UV_HTTP_TIMEOUT=30 uv pip install --python venv/bin/python --link-mode=copy pypdf 2>&1 | tail -4
ls venv/lib/python3.12/site-packages | grep -i pypdf || true
venv/bin/python -c 'import pypdf; print(pypdf.__file__, getattr(pypdf, "__version__", "?")); print(hasattr(pypdf, "PdfReader"))'