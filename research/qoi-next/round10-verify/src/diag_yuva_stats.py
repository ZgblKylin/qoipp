import csv
y=list(csv.DictReader(open('research/qoi-next/round10-verify/results/verify_yuva10_raw.csv')))
bad=[x for x in y if x['stats_equal']!='1']
print(len(bad),'bad ids',[x['id'] for x in bad][:10])
for x in bad[:2]:
    print(x['id'], {k:(x['enc_'+k+'_bits'],x['dec_'+k+'_bits']) for k in ['y','u','v','a']})
    print('  enc',{k:x[k] for k in ['row_flags','row_copied_rows','full_blocks','tail_blocks','tail_samples','left_blocks','up_blocks','zero_run_blocks','tag14_blocks','run_short_tags','run_long_tokens','run_tokens256','run_segments','max_run_blocks']})
    print('  dec',{k:x[k] for k in ['dec_left_blocks','dec_up_blocks','dec_zero_run_blocks','dec_tag14_blocks']})