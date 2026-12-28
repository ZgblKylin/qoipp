import subprocess as sp, sys, random
from pathlib import Path
sys.path.insert(0,'research/qoi-next/round13-verify')
import spec_decoder13 as sd
ROOT=Path.cwd(); OUT=ROOT/'bin/qoi-next-research/round13-verify/spec13'
name='t_const_4_16x4'; data=(OUT/(name+'.qnc')).read_bytes()
sd._TRACE=[]
try:
    sd.decode_rgb_rgba(data)
except Exception as e:
    print('ERR',e)
for t in sd._TRACE[:20]: print(t)
print('last', sd._TRACE[-8:])
