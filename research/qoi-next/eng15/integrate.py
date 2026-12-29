#!/usr/bin/env python3
"""Write the eng15 engineering header: review-rate14/combined + c99ref15 container writer."""
import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parent))
import eng_variants as mv

def main():
    s = (mv.ROOT/'bin/qoi-next-research/review-rate14/combined/qoi_next.h').read_text()
    s = mv.container15(s)
    (mv.R/'eng15/qoi_next.h').write_text(s, newline='\n')
    print('eng15/qoi_next.h', len(s.splitlines()), 'physical lines', len(s), 'bytes')

if __name__ == '__main__':
    main()
