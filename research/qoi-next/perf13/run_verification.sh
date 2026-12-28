#!/usr/bin/env bash
# perf13 functional verification: encode/decode roundtrip, cross-decoding and dumped-stream audits.
# Writes only to ignored bin/qoi-next-research/build-perf13/verification and logs.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
B=bin/qoi-next-research/build-perf13
P=research/qoi-next/perf13
M="$P/manifests"
V="$B/verification"
L="$B/logs"
D="$B/bin/perf_driver"
mkdir -p "$V" "$L"
LOG="$L/verification.log"
: > "$LOG"
exec > >(tee -a "$LOG") 2>&1
echo "perf13 verification $(date -Iseconds)"

run() {
    local label="$1"; shift
    echo "=== $label $(date -Iseconds)"
    "$D" "$@"
    echo "=== END $label $(date -Iseconds)"
}

echo '## Q1 main-set 798 vs 873 (streams cross-decoded by formal 798)'
for spec in 'rgb24 rgb_main' 'rgba32 rgba_main' 'i420 i420_main' 'yuva420p yuva_main'; do
    set -- $spec; fmt=$1; man=$2
    run "q1_$fmt" --manifest "$M/$man.tsv" --format "$fmt" \
        --plugin "$B/plugins/qn798.so:qn798" --plugin "$B/plugins/qn873.so:qn873" \
        --cross-decoder qn798 --samples 0 \
        --verify-out "$V/q1_${fmt}_verify.csv" --meta-out "$V/q1_${fmt}_meta.tsv" \
        --dump-dir "$V/q1_${fmt}_dump"
done

echo '## Q2 RGBA full 144: 0x24 variants (cross-decoded by formal 798)'
run full144_v11 --manifest "$M/rgba_full144.tsv" --format rgba32 \
    --plugin "$B/plugins/qn798.so:qn798" \
    --plugin "$B/plugins/qn_rgba_v11_formal.so:v11_formal" \
    --plugin "$B/plugins/qn_rgba_v11_noref.so:v11_noref" \
    --plugin "$B/plugins/qn_rgba_v11_noindex2.so:v11_noindex2" \
    --plugin "$B/plugins/qn_rgba_v11_notab2.so:v11_notab2" \
    --cross-decoder qn798 --samples 0 \
    --verify-out "$V/full144_v11_verify.csv" --meta-out "$V/full144_v11_meta.tsv" \
    --dump-dir "$V/full144_v11_dump"

echo '## Q2 RGBA full 144: 0x04 variants (cross-decoded by historical 0x04 reference)'
run full144_v10 --manifest "$M/rgba_full144.tsv" --format rgba32 \
    --plugin "$B/plugins/qn10ref.so:qn10ref" \
    --plugin "$B/plugins/qn_rgba_v10_rgba10.so:v10_rgba10" \
    --plugin "$B/plugins/qn_rgba_v10_noref.so:v10_noref" \
    --cross-decoder qn10ref --samples 0 \
    --verify-out "$V/full144_v10_verify.csv" --meta-out "$V/full144_v10_meta.tsv" \
    --dump-dir "$V/full144_v10_dump"

echo '## Q5 RGBA full 144: 798 vs copy799 vs early-memcmp probe'
run full144_copy --manifest "$M/rgba_full144.tsv" --format rgba32 \
    --plugin "$B/plugins/qn798.so:qn798" \
    --plugin "$B/plugins/qn_earlycmp_probe.so:earlycmp" \
    --plugin "$B/plugins/qn_copy799.so:copy799" \
    --cross-decoder qn798 --samples 0 \
    --verify-out "$V/full144_copy_verify.csv" --meta-out "$V/full144_copy_meta.tsv" \
    --dump-dir "$V/full144_copy_dump"

echo '## Q3 YUVA full 119: formal 0x15'
run full119_v15 --manifest "$M/yuva_full119.tsv" --format yuva420p \
    --plugin "$B/plugins/qn798.so:qn798" \
    --plugin "$B/plugins/qn_yuva_15_formal.so:v15" \
    --cross-decoder qn798 --samples 0 \
    --verify-out "$V/full119_v15_verify.csv" --meta-out "$V/full119_v15_meta.tsv" \
    --dump-dir "$V/full119_v15_dump"

echo '## Q3 YUVA full 119: 0x0D noest/est (cross-decoded by historical 0x0D reference)'
run full119_v0d --manifest "$M/yuva_full119.tsv" --format yuva420p \
    --plugin "$B/plugins/qn10ref.so:qn10ref" \
    --plugin "$B/plugins/qn_yuva_0d_noest.so:v0d_noest" \
    --plugin "$B/plugins/qn_yuva_0d_est.so:v0d_est" \
    --cross-decoder qn10ref --samples 0 \
    --verify-out "$V/full119_v0d_verify.csv" --meta-out "$V/full119_v0d_meta.tsv" \
    --dump-dir "$V/full119_v0d_dump"

echo '## Q4 stream13 main-set verification: staged/replay/WholeRaw/RowSink/chunks vs formal 798'
for spec in 'rgb24 rgb_main' 'rgba32 rgba_main' 'i420 i420_main' 'yuva420p yuva_main'; do
    set -- $spec; fmt=$1; man=$2
    run "q4_$fmt" --manifest "$M/$man.tsv" --format "$fmt" \
        --plugin "$B/plugins/qn798.so:qn798" \
        --plugin "$B/plugins/stream_staged.so:stream_staged" \
        --plugin "$B/plugins/stream_replay.so:stream_replay" \
        --plugin "$B/plugins/stream_rowsink.so:stream_rowsink" \
        --plugin "$B/plugins/stream_chunk64.so:stream_chunk64" \
        --plugin "$B/plugins/stream_chunk4096.so:stream_chunk4096" \
        --plugin "$B/plugins/stream_chunk65536.so:stream_chunk65536" \
        --cross-decoder qn798 --samples 0 \
        --verify-out "$V/q4_${fmt}_verify.csv" --meta-out "$V/q4_${fmt}_meta.tsv" \
        --dump-dir "$V/q4_${fmt}_dump"
done

echo "ALL VERIFICATION DONE $(date -Iseconds)"
