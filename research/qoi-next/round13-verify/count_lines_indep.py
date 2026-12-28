#!/usr/bin/env python3
import hashlib, json, re, sys
from pathlib import Path
p=Path(sys.argv[1])
t=p.read_text(encoding='utf-8')
# independent comment stripper (strings respected)
out=[]; i=0; n=len(t); block=False; quote=None
while i<n:
    c=t[i]; nx=t[i+1] if i+1<n else ''
    if block:
        if c=='*' and nx=='/': block=False; i+=2; continue
        if c=='\n': out.append('\n')
        i+=1; continue
    if quote:
        out.append(c)
        if c=='\\' and i+1<n: out.append(t[i+1]); i+=2; continue
        if c==quote: quote=None
        i+=1; continue
    if c=='/' and nx=='/':
        while i<n and t[i]!='\n': i+=1
        continue
    if c=='/' and nx=='*': block=True; i+=2; continue
    if c in ('\"',"'"): quote=c; out.append(c); i+=1; continue
    out.append(c); i+=1
stripped=''.join(out)
counted=sum(1 for l in stripped.split('\n') if l.strip())
physical=len(t.splitlines())
print(json.dumps({'file':str(p),'sha256':hashlib.sha256(p.read_bytes()).hexdigest(),'counted':counted,'physical':physical,'blank_comment':physical-counted},indent=2))
if len(sys.argv)>2:
    want=json.load(open(sys.argv[2])) if sys.argv[2].endswith('.json') else None
