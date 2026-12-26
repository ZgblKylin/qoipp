#!/usr/bin/env python3
# Explicitly-labelled cross-check of prefix11 CSV/source claims (NOT an independent rerun of its encoder).
import csv, json, os
ROOT=os.path.abspath(os.path.join(os.path.dirname(__file__),'..','..','..'))
PB=os.path.join(ROOT,'research/qoi-next/prefix11/results')
def load(p): return list(csv.DictReader(open(p,newline='')))
def main():
    checks=[]
    def add(name,declared,recomputed,match,scope,note=''):
        checks.append({'check':name,'declared':declared,'recomputed_from_prefix11_csv':recomputed,'match':bool(match),'scope':scope,'note':note})
    files=['selftest.csv','boundary.csv','matrix_yuv9.csv','matrix_yuva10.csv']
    total_rows=0; total_valid=0; bad=[]; max_stage_bytes=0; max_stage_bits=0; max_group=0; max_stage_data=0; max_held=0; max_stage_cap=0; found_4607=0
    byfile={}
    for f in files:
        rows=load(os.path.join(PB,f)); total_rows+=len(rows)
        valid=[r for r in rows if r.get('all_ok')=='1' and r.get('raw_bytes','')!='']; total_valid+=len(valid)
        if f=='boundary.csv': found_4607_boundary=sum(1 for r in valid if int(r['stage_bytes_peak'])==4607)
        badext=[r['id'] for r in valid if int(r['external_reads'])!=int(r['raw_bytes'])]
        bad_out=[r['id'] for r in valid if r['bytes_equal']!='1' or r['decode_eq']!='1']
        if badext or bad_out: bad.append({'file':f,'external_reads_mismatch':badext[:5],'bytes_decode_mismatch':bad_out[:5]})
        for r in valid:
            max_stage_bytes=max(max_stage_bytes,int(r['stage_bytes_peak'])); max_stage_bits=max(max_stage_bits,int(r['stage_bits_peak'])); max_group=max(max_group,int(r['group_bytes_peak'])); max_stage_data=max(max_stage_data,int(r['stage_data_peak'])); max_held=max(max_held,int(r['held_peak'])); max_stage_cap=max(max_stage_cap,int(r['stage_capacity']));
            if int(r['stage_bytes_peak'])==4607: found_4607+=1
        byfile[f]={'rows':len(rows),'valid_rows':len(valid),'external_reads_eq_raw':len(valid)-len(badext),'bad_rows':len(bad)}
    add('valid_rows_total',12438,total_valid,total_valid==12438,'prefix11 CSV recompute','2068 selftest valid (2075 incl 7 negative) + 8778 boundary + 640 yuv9 + 952 yuva10')
    add('all_valid_rows_bytes_equal_decode_eq','all 1', 'all 1' if not bad else 'bad',not bad,'prefix11 CSV recompute')
    add('external_reads_eq_raw_bytes','12438 rows','%d rows'%(total_valid-sum(len(x.get('external_reads_mismatch',[])) for x in bad)),not any(x.get('external_reads_mismatch') for x in bad),'prefix11 CSV recompute','counters are implementation-reported, not independently observed')
    add('stage_bytes_peak<=4608','4607',max_stage_bytes,max_stage_bytes<=4608,'prefix11 CSV recompute','max over valid rows in 4 CSVs; boundary-only max also 4607')
    add('stage_bits_peak<=36864','36855',max_stage_bits,max_stage_bits<=36864,'prefix11 CSV recompute')
    add('group_bytes_peak<=16','16',max_group,max_group<=16,'prefix11 CSV recompute')
    add('stage_data_peak<=4623','4623',max_stage_data,max_stage_data<=4623,'prefix11 CSV recompute')
    add('boundary_found_4607','42',found_4607_boundary,found_4607_boundary==42,'prefix11 boundary CSV recompute')
    sj=json.load(open(os.path.join(PB,'summary.json')))
    declared={c['name']:c['detail'] for c in sj['checks']}
    add('summary_all_pass',True,sj.get('all_pass'),bool(sj.get('all_pass')),'prefix11 summary.json')
    for name,val in [('boundary_stage_bytes_le_4608',max_stage_bytes),('boundary_stage_bits_le_36864',max_stage_bits),('boundary_group_le_16',max_group),('boundary_stage_data_le_4623',max_stage_data),('boundary_external_reads_eq_raw','%d rows; bad=[]'%len(load(os.path.join(PB,'boundary.csv'))))]:
        add('summary.json:'+name,declared.get(name),val,str(declared.get(name))==str(val),'prefix11 summary vs CSV recompute')
    # gap8 actual stream SHA independent comparison with actual yuva11 streams
    yuva={r['item']:r for r in load(os.path.join(ROOT,'research/qoi-next/round11-verify/yuva11_verification.csv'))}
    g=load(os.path.join(PB,'gap8_actual_sha.csv')); m=0; bm=0; bmatch=0
    for r in g:
        y=yuva.get(r['id']); sh=bool(y and r['sha256_actual']==y['stream_sha256']); bb=bool(y and int(r['bytes'])==int(y['stream_bytes']));
        m+=1 if sh else 0; bmatch+=1 if bb else 0; bm+=1 if r.get('match')=='match' else 0
    add('gap8_actual_sha_119','119/119',f'{m}/{len(g)}',m==len(g)==119 and bm==119,'independent: actual yuva11 stream SHA recomputed by verify11')
    add('gap8_actual_bytes_119','119/119',f'{bmatch}/{len(g)}',bmatch==len(g)==119,'independent: actual yuva11 stream bytes recomputed by verify11')
    # aggregates vs matrix sums and independent totals
    ag=load(os.path.join(PB,'aggregates.csv')); yuva_rows=load(os.path.join(PB,'matrix_yuva10.csv')); yuv9_rows=load(os.path.join(PB,'matrix_yuv9.csv'));
    def sum_ref(rows,profile): return sum(int(r['ref_bytes']) for r in rows if r['profile']==profile and r['variant']=='stage')
    for profile,indep in [('QNC2_0x15',21851087),('QNC2_0x0D',22324999),('QNC2_0x05',None),('YUVA10_FLAGS7',None)]:
        ar=[r for r in ag if r['profile']==profile and r['variant']=='stage']
        if ar:
            a=ar[0]; declared_sum=int(a['ref_bytes']); recomputed=sum_ref(yuva_rows,profile); ok=declared_sum==recomputed and (indep is None or declared_sum==indep); add('aggregate_'+profile,declared_sum,recomputed,ok,'prefix11 aggregate vs matrix sum'+(' + verify11/rate independent total' if indep is not None else ''),'stage variant')
    ar=[r for r in ag if r['profile']=='YUV9_FLAGS7' and r['variant']=='stage'][0]; add('aggregate_YUV9_FLAGS7',int(ar['ref_bytes']),sum_ref(yuv9_rows,'YUV9_FLAGS7'),int(ar['ref_bytes'])==sum_ref(yuv9_rows,'YUV9_FLAGS7'),'prefix11 aggregate vs matrix sum','not independently rerun')
    out={'scope_note':'These are CROSS-CHECKS of prefix11 CSV/JSON declarations and independent comparison only of gap8 actual stream SHA/bytes against verify11 actual streams. prefix11 encoder/read counters/stage memory were NOT independently rerun by verify11.','checks':checks,'byfile':byfile,'summary_all_pass':sj.get('all_pass'),'summary_check_count':len(sj.get('checks',[]))}
    with open(os.path.join(ROOT,'research/qoi-next/round11-verify/prefix11_crosscheck.json'),'w') as f: json.dump(out,f,indent=1)
    with open(os.path.join(ROOT,'research/qoi-next/round11-verify/prefix11_crosscheck.csv'),'w',newline='') as f:
        w=csv.DictWriter(f,fieldnames=['check','declared','recomputed_from_prefix11_csv','match','scope','note']); w.writeheader(); w.writerows(checks)
    print('checks',len(checks),'failed',[c['check'] for c in checks if not c['match']])
    print('max stage bytes',max_stage_bytes,'bits',max_stage_bits,'group',max_group,'stage_data',max_stage_data,'cap',max_stage_cap,'found4607',found_4607)
    print('gap8 sha',m,'/',len(g),'bytes',bmatch,'/',len(g),'total_valid',total_valid,'bad',bad)
    for c in checks: print(c['check'],'::',c['declared'],'vs',c['recomputed_from_prefix11_csv'],c['match'])
if __name__=='__main__': main()