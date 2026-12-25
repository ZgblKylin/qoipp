#!/usr/bin/env python3
"""Generate isa_codec_test.cpp from lean-hot/lean_codec_test.cpp."""
from pathlib import Path
root = Path(__file__).resolve().parents[3]
src = (root / 'research/qoi-next/lean-hot/lean_codec_test.cpp').read_text()
out = src.replace('#include "qn_lean_decode.hpp"', '#include "qn_lean_decode.hpp"')
out = out.replace('#include "qn_lean_encode.hpp"', '#include "qn_isa_encode.hpp"')
out = out.replace('lean_hot_test:', 'isa_codec_test:')
(Path(__file__).resolve().parent / 'isa_codec_test.cpp').write_text(out)
print('wrote isa_codec_test.cpp', len(out), 'bytes')
