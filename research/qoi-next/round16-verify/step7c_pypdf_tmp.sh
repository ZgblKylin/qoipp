#!/bin/bash
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
rm -rf /tmp/verify16venv
uv venv --python python3 /tmp/verify16venv >/dev/null 2>&1
UV_LINK_MODE=copy UV_HTTP_TIMEOUT=30 uv pip install --python /tmp/verify16venv/bin/python pypdf 2>&1 | tail -3
/tmp/verify16venv/bin/python -c 'import pypdf; print(pypdf.__file__, getattr(pypdf, "__version__", "?")); print(hasattr(pypdf, "PdfReader"))'
/tmp/verify16venv/bin/python -B research/qoi-next/round16-verify/pdf_check.py