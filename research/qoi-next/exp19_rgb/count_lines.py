#!/usr/bin/env python3
"""Thin wrapper for the lead's authoritative source audit tool (tools18/count_lines18.py)."""
import os, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
TOOL = os.path.normpath(os.path.join(HERE, "..", "tools18", "count_lines18.py"))
target = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "qoi_plus.h")
raise SystemExit(subprocess.call([sys.executable, "-B", TOOL, target]))
