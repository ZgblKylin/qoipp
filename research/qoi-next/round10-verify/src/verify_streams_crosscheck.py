import csv, hashlib, json, os
res={}
# ---------- RGBA10 ----------
vr={r['id']:r for r in csv.DictReader(open('research/qoi-next/round10-verify/results/verify_rgba10_raw.csv',encoding='utf-8'))}
cr={r['id']:r for r in csv.DictReader(open('research/qoi-next/rgba10/results/comparison.csv',encoding='utf-8'))}
ar={r['item']:r for r in csv.DictReader(open('bin/qoi-next-research/review-rate9/alpha.csv',encoding='utf-8'))}
sdir='bin/qoi-next-research/build-rgba10/streams/rgba10'
pairs={'enc_ref17':'qoi_ref17','enc_rgba_literal':'qoi_rgba_literals','enc_qoi_index':'qoi_index','enc_qoi_diff':'qoi_diff','enc_qoi_luma':'qoi_luma','enc_qoi_rgb':'qoi_rgb','enc_mask_groups':'mask_groups','enc_gw8_groups':'gw8_groups','enc_run_groups':'run_groups','enc_copy_up_groups':'copy_up_groups','enc_changed_pixels':'changed_pixels'}
bad=[]; wins=ties=losses=0; margins=[]; total=0; qtotal=0; shabad=0
for i,v in vr.items():
    c=cr[i]; a=ar[i];
    data=open(f'{sdir}/{i}.qna9v2-rgba','rb').read(); h=hashlib.sha256(data).hexdigest()
    if h!=c['rgba10_sha256']: shabad+=1
    if v['stream_bytes']!=c['rgba10_bytes'] or v['stream_bytes']!=a['rgba_hint17'] or v['reencoded_equal']!='1' or v['raw_equal']!='1': bad.append((i,'core',v['stream_bytes'],c['rgba10_bytes'],a['rgba_hint17']))
    if v['payload_bits']!=c['payload_bits']: bad.append((i,'bits',v['payload_bits'],c['payload_bits']))
    for k,ck in pairs.items():
        if v[k]!=c[ck]: bad.append((i,k,v[k],c[ck]))
    total+=int(v['stream_bytes']); q=int(c['qoi_rgba_bytes']); qtotal+=q; d=int(v['stream_bytes'])-q; margins.append((d,i)); wins+=d<0; ties+=d==0; losses+=d>0
res['rgba10']={'rows':len(vr),'all_raw_equal':sum(x['raw_equal']=='1' for x in vr.values()),'all_reencoded_equal':sum(x['reencoded_equal']=='1' for x in vr.values()),'all_stats_equal':sum(x['stats_equal']=='1' for x in vr.values()),'all_parse_decode_ok':sum(x['parse_status']=='OK' and x['decode_status']=='OK' for x in vr.values()),'total_bytes':total,'qoi_total':qtotal,'wins':wins,'ties':ties,'losses':losses,'sha_match_comparison':len(vr)-shabad,'sha_checked':len(vr),'mismatch_count':len(bad),'mismatch_first':bad[:8],'min_abs_margin':sorted(margins,key=lambda x:abs(x[0]))[:3],'max_margin':sorted(margins)[:2]}
# ---------- YUVA10 ----------
vy={r['id']:r for r in csv.DictReader(open('research/qoi-next/round10-verify/results/verify_yuva10_raw.csv',encoding='utf-8'))}
cy={r['id']:r for r in csv.DictReader(open('research/qoi-next/yuva10/results/comparison.csv',encoding='utf-8'))}
man={r['id']:r for r in csv.DictReader(open('research/qoi-next/yuva10/results/manifest.csv',encoding='utf-8'))}
root='bin/qoi-next-research/build-yuva10/streams'
pairsy={'enc_y_bits':'v2_y_bits','enc_u_bits':'v2_u_bits','enc_v_bits':'v2_v_bits','enc_a_bits':'v2_a_bits','row_flags':'v2_row_flags','row_copied_rows':'v2_row_copied_rows','full_blocks':'v2_full_blocks','tail_blocks':'v2_tail_blocks','tail_samples':'v2_tail_samples','left_blocks':'v2_left_blocks','up_blocks':'v2_up_blocks','zero_run_blocks':'v2_zero_run_blocks','tag14_blocks':'v2_tag14_blocks','run_short_tags':'v2_run_short_tags','run_long_tokens':'v2_run_long_tokens','run_tokens256':'v2_run_tokens256','run_segments':'v2_run_segments','max_run_blocks':'v2_max_run_blocks'}
bad=[]; wins=ties=losses=0; margins=[]; total=0; qtotal=0; shabad=0; mansha=0
for i,v in vy.items():
    c=cy[i]; a=ar[i]; m=man[i]
    data=open(f"{root}/{m['stream_relpath']}",'rb').read(); h=hashlib.sha256(data).hexdigest(); rh=hashlib.sha256(open(m['raw_relpath'],'rb').read()).hexdigest()
    if h!=c['v2_sha256'] or h!=m['stream_sha256']: shabad+=1
    if rh!=c['raw_sha256'] or rh!=m['raw_sha256']: mansha+=1
    if len(data)!=int(m['stream_bytes']) or len(data)!=int(c['v2_bytes']): bad.append((i,'manbytes',len(data),m['stream_bytes'],c['v2_bytes']))
    if v['stream_bytes']!=c['v2_bytes'] or v['stream_bytes']!=a['yuva_flags7'] or v['reencoded_equal']!='1' or v['raw_equal']!='1': bad.append((i,'core',v['stream_bytes'],c['v2_bytes'],a['yuva_flags7']))
    if v['payload_bits']!=c['v2_payload_bits']: bad.append((i,'bits',v['payload_bits'],c['v2_payload_bits']))
    for k,ck in pairsy.items():
        if v[k]!=c[ck]: bad.append((i,k,v[k],c[ck]))
    total+=int(v['stream_bytes']); q=int(c['qoy4_bytes']); qtotal+=q; d=int(v['stream_bytes'])-q; margins.append((d,i)); wins+=d<0; ties+=d==0; losses+=d>0
res['yuva10']={'rows':len(vy),'all_raw_equal':sum(x['raw_equal']=='1' for x in vy.values()),'all_reencoded_equal':sum(x['reencoded_equal']=='1' for x in vy.values()),'all_stats_equal':sum(x['stats_equal']=='1' for x in vy.values()),'all_parse_decode_ok':sum(x['parse_status']=='OK' and x['decode_status']=='OK' for x in vy.values()),'total_bytes':total,'qoy4_total':qtotal,'wins':wins,'ties':ties,'losses':losses,'sha_match_comparison_and_manifest':len(vy)-shabad,'raw_sha_match':len(vy)-mansha,'mismatch_count':len(bad),'mismatch_first':bad[:8],'min_abs_margin':sorted(margins,key=lambda x:abs(x[0]))[:3],'worst_loss':sorted(margins)[-2:]}
json.dump(res,open('research/qoi-next/round10-verify/results/streams_crosscheck_summary.json','w'),indent=1,ensure_ascii=False)
print(json.dumps(res,indent=1,ensure_ascii=False))