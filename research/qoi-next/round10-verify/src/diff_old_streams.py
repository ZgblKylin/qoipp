import struct, csv
for i in ['real_icon_ignore','r9a04','real_icon_answer','r9a14','r9a15','real_ui_card_paused','r9a18']:
    a=open(f'bin/qoi-next-research/round10-verify/streams-old/{i}.qna9-rgba','rb').read()
    b=open(f'bin/qoi-next-research/round10-verify/ref-alpha9-rgba/{i}.qna9-rgba','rb').read()
    ab=struct.unpack('<Q',a[-12:-4])[0]; bb=struct.unpack('<Q',b[-12:-4])[0]
    # first differing byte
    first=next((k for k in range(min(len(a),len(b))) if a[k]!=b[k]), None)
    print(i,'len',len(a),len(b),'bits mine/ref',ab,bb,'diffbits',ab-bb,'header eq',a[:20]==b[:20],'firstdiff',first,'firstdiff from end', None if first is None else len(a)-first)