import re
t = open('/tmp/qnc3_spec_pdf_text.txt').read()
t2 = re.sub(r'\s+', '', t)
needles = ['QNC3','hflags=0','u32le','cw=(W+1)/2','ngy=(H+1)/2','ZERO','FIXED','SPARSE1','SPARSE-SMALL','SPARSE8','SPARSE2','ESCAPE2','ESCAPE4','ESCAPE3','CONST','tag=f>>1','pred=f&1','0x3C','popcount','am=0','am=1','am=2','am=3','B2R','0x13','FC/FD','INDEX','DIFF','LUMA','RUN','FE','FF','h16','h24','(R-G,G,B-G)','cache','bits2..5','bits6..7','ERR_GRAMMAR','ERR_TRAILING','KEEP=0xFFFFFFFF','QOI_NEXT_ROW_RUN','724','b4ceaba4b61ee0a9597be3b9fbe6c68e636883d757fcb3e546572a56ff01f88f']
for n in needles:
    if n.replace(' ','') not in t2: print('PDF text missing:', n)
print('pdf text chars', len(t), 'nonspace', len(t2))
# show page split and first lines
print('--- page1 head ---')
print(t.split('\n')[:6])