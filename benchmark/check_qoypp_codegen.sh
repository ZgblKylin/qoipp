#!/usr/bin/env bash
# Verify that optimized code generated for contiguous range and streaming
# iterator-pair paths contains no per-element iterator function calls.
set -u

usage() {
    cat <<'EOF'
Usage: check_qoypp_codegen.sh [options]

Compiles qoypp_codegen_probe.cpp with the configured compiler and optimization
level, disassembles the object, and checks every call instruction/relocation
for per-element std::iterator calls. Writes artifacts and a report to the
output directory (default: <repo>/build-qoypp-codegen).

Options:
  --compiler PATH   compiler to use (default: $CXX or g++)
  --opt FLAG        optimization flag (default: -O2)
  --out DIR         artifact/report directory
  --objdump PATH    objdump matching the target (default: objdump in PATH)
  --nm PATH         nm matching the target (default: nm in PATH)
  --help            show this help
EOF
}

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$SCRIPT_DIR/.." && pwd)
CXX_BIN=${CXX:-g++}
OPT_FLAG=-O2
OUT_DIR=${QOYPP_BENCH_CODEGEN_OUT:-$ROOT/build-qoypp-codegen}
OBJDUMP_BIN=${OBJDUMP:-objdump}
NM_BIN=${NM:-nm}

while [ $# -gt 0 ]; do
    case "$1" in
        --compiler) [ $# -ge 2 ] || { echo "missing value for --compiler" >&2; exit 2; }; CXX_BIN=$2; shift 2 ;;
        --opt) [ $# -ge 2 ] || { echo "missing value for --opt" >&2; exit 2; }; OPT_FLAG=$2; shift 2 ;;
        --out) [ $# -ge 2 ] || { echo "missing value for --out" >&2; exit 2; }; OUT_DIR=$2; shift 2 ;;
        --objdump) [ $# -ge 2 ] || { echo "missing value for --objdump" >&2; exit 2; }; OBJDUMP_BIN=$2; shift 2 ;;
        --nm) [ $# -ge 2 ] || { echo "missing value for --nm" >&2; exit 2; }; NM_BIN=$2; shift 2 ;;
        --help|-h) usage; exit 0 ;;
        *) echo "unknown option: $1" >&2; usage >&2; exit 2 ;;
    esac
done

if [ ! -f "$ROOT/include/qoypp.hpp" ]; then
    echo "check_qoypp_codegen: $ROOT/include/qoypp.hpp not found" >&2
    exit 1
fi
if ! command -v "$OBJDUMP_BIN" >/dev/null 2>&1; then
    echo "check_qoypp_codegen: required tool not found: $OBJDUMP_BIN" >&2
    exit 1
fi
if ! command -v "$NM_BIN" >/dev/null 2>&1; then
    echo "check_qoypp_codegen: required tool not found: $NM_BIN" >&2
    exit 1
fi

mkdir -p "$OUT_DIR" || exit 1

TAG=$(printf '%s' "$CXX_BIN" | tr -c 'A-Za-z0-9' '_')
TAG="${TAG}_$(printf '%s' "$OPT_FLAG" | tr -c 'A-Za-z0-9' '_')"
OBJ="$OUT_DIR/qoypp_codegen_probe_${TAG}.o"
ASM="$OUT_DIR/qoypp_codegen_probe_${TAG}.s"
DIS="$OUT_DIR/qoypp_codegen_probe_${TAG}.disasm.txt"
SYMS="$OUT_DIR/qoypp_codegen_probe_${TAG}.symbols.txt"
CALLS="$OUT_DIR/qoypp_codegen_probe_${TAG}.calls.txt"
REPORT="$OUT_DIR/qoypp_codegen_report_${TAG}.txt"

COMMON_FLAGS=(-std=c++14 "$OPT_FLAG" -DNDEBUG -I"$ROOT/include" -I"$ROOT/third_party")

echo "check_qoypp_codegen: compiler=$CXX_BIN opt=$OPT_FLAG"
"$CXX_BIN" --version | head -n 1 || true
"$CXX_BIN" "${COMMON_FLAGS[@]}" -S "$SCRIPT_DIR/qoypp_codegen_probe.cpp" -o "$ASM" || { echo "check_qoypp_codegen: compile to assembly failed" >&2; exit 1; }
"$CXX_BIN" "${COMMON_FLAGS[@]}" -c "$SCRIPT_DIR/qoypp_codegen_probe.cpp" -o "$OBJ" || { echo "check_qoypp_codegen: compile to object failed" >&2; exit 1; }

"$OBJDUMP_BIN" -drC "$OBJ" > "$DIS"
"$NM_BIN" -C "$OBJ" > "$SYMS"

# Parse every call instruction and pair it with its relocation symbol when present.
awk '
function emit_call(caller, target) {
    if (caller == "" || target == "") return;
    print caller " | " target;
}
function flush_pending() {
    if (pending_caller != "") {
        emit_call(pending_caller, pending_target);
        pending_caller = "";
        pending_target = "";
    }
}
/^[0-9a-fA-F]+ <.*>:$/ {
    flush_pending();
    cur = $0;
    sub(/^[0-9a-fA-F]+ </, "", cur);
    sub(/>:$/, "", cur);
    next;
}
pending_caller != "" && /R_(X86_64|AARCH64)_/ {
    line = $0;
    sub(/^[ \t]*[0-9a-fA-F]+:[ \t]*R_(X86_64|AARCH64)_[A-Z0-9_]+[ \t]*/, "", line);
    sub(/\(.*\)$/, "", line);
    sub(/-0x[0-9a-fA-F]+$/, "", line);
    sub(/\+0x[0-9a-fA-F]+$/, "", line);
    pending_target = line;
    flush_pending();
    next;
}
/R_(X86_64|AARCH64)_/ { next; }
/^[ \t]*[0-9a-fA-F]+:.*[ \t]call[ \t]/ {
    flush_pending();
    line = $0;
    if (line ~ /call[ \t]+\*/) {
        pending_caller = cur;
        pending_target = "(indirect call)";
        flush_pending();
        next;
    }
    if (match(line, /call[ \t]+[0-9a-fA-F]+ </) > 0) {
        t = substr(line, RSTART + RLENGTH);
        sub(/>[ \t]*$/, "", t);
        pending_caller = cur;
        pending_target = t;
        next;
    }
    t = line;
    sub(/^.*call[ \t]+/, "", t);
    sub(/[ \t]+#.*$/, "", t);
    pending_caller = cur;
    pending_target = t;
    next;
}
/^[ \t]*[0-9a-fA-F]+:.*[ \t]blr([ \t]|$)/ {
    flush_pending();
    pending_caller = cur;
    pending_target = "(indirect call)";
    flush_pending();
    next;
}
/^[ \t]*[0-9a-fA-F]+:.*[ \t]bl[ \t]/ {
    flush_pending();
    line = $0;
    if (match(line, /[ \t]bl[ \t]+[0-9a-fA-F]+ </) > 0) {
        t = substr(line, RSTART + RLENGTH);
        sub(/>[ \t]*$/, "", t);
        pending_caller = cur;
        pending_target = t;
        next;
    }
    t = line;
    sub(/^.*[ \t]bl[ \t]+/, "", t);
    sub(/[ \t]+#.*$/, "", t);
    pending_caller = cur;
    pending_target = t;
    next;
}
{ flush_pending(); }
END { flush_pending(); }
' "$DIS" > "$CALLS"

FORBIDDEN='__normal_iterator<.*>::|iterator_traits<.*>::|std::distance|std::__distance|std::advance|std::__advance|__iterator_category'

VIOLATIONS=0
FAIL_REASONS=""

# 1. Probe instantiations must have been emitted.
for sym in \
    probe_range_encode_ptr_yuv probe_range_decode_ptr_yuv \
    probe_range_encode_ptr_yuva probe_range_decode_ptr_yuva \
    probe_range_encode_ptr_nv12 probe_range_decode_ptr_nv12 \
    probe_range_encode_vec_yuv probe_range_decode_vec_yuv \
    probe_range_encode_vec_yuva probe_range_decode_vec_yuva \
    probe_range_encode_vec_nv12 probe_range_decode_vec_nv12 \
    probe_stream_encode_ptr_yuv probe_stream_decode_ptr_yuv \
    probe_stream_encode_ptr_yuva probe_stream_decode_ptr_yuva \
    probe_stream_encode_ptr_nv12 probe_stream_decode_ptr_nv12 \
    probe_stream_encode_iter_yuv probe_stream_decode_iter_yuv \
    probe_stream_encode_iter_yuva probe_stream_decode_iter_yuva \
    probe_stream_encode_iter_nv12 probe_stream_decode_iter_nv12; do
    if ! grep -q " [TtWw] ${sym}(" "$SYMS"; then
        if ! grep -q " ${sym}" "$SYMS"; then
            FAIL_REASONS="${FAIL_REASONS}missing probe symbol: ${sym}"$'\n'
            VIOLATIONS=$((VIOLATIONS + 1))
        fi
    fi
done

# 2. No calls to per-element iterator member/utility functions.
grep -E "\| .*(${FORBIDDEN})" "$CALLS" > "$OUT_DIR/qoypp_codegen_probe_${TAG}.forbidden_calls.txt" || true
FORBIDDEN_CALL_COUNT=$(wc -l < "$OUT_DIR/qoypp_codegen_probe_${TAG}.forbidden_calls.txt" | tr -d ' ')
if [ "$FORBIDDEN_CALL_COUNT" != "0" ]; then
    FAIL_REASONS="${FAIL_REASONS}forbidden iterator calls: ${FORBIDDEN_CALL_COUNT}"$'\n'
    VIOLATIONS=$((VIOLATIONS + FORBIDDEN_CALL_COUNT))
fi

# 3. No out-of-line iterator helper symbols in the object symbol table.
grep -E "(${FORBIDDEN})" "$SYMS" > "$OUT_DIR/qoypp_codegen_probe_${TAG}.forbidden_symbols.txt" || true
FORBIDDEN_SYMBOL_COUNT=$(wc -l < "$OUT_DIR/qoypp_codegen_probe_${TAG}.forbidden_symbols.txt" | tr -d ' ')
if [ "$FORBIDDEN_SYMBOL_COUNT" != "0" ]; then
    FAIL_REASONS="${FAIL_REASONS}forbidden iterator symbols: ${FORBIDDEN_SYMBOL_COUNT}"$'\n'
    VIOLATIONS=$((VIOLATIONS + FORBIDDEN_SYMBOL_COUNT))
fi

# 4. No indirect calls in the probe paths (no std::function/virtual dispatch).
grep -n '| (indirect call)' "$CALLS" > "$OUT_DIR/qoypp_codegen_probe_${TAG}.indirect_calls.txt" || true
INDIRECT_CALL_COUNT=$(wc -l < "$OUT_DIR/qoypp_codegen_probe_${TAG}.indirect_calls.txt" | tr -d ' ')
if [ "$INDIRECT_CALL_COUNT" != "0" ]; then
    FAIL_REASONS="${FAIL_REASONS}indirect calls: ${INDIRECT_CALL_COUNT}"$'\n'
    VIOLATIONS=$((VIOLATIONS + INDIRECT_CALL_COUNT))
fi

{
    echo "qoypp codegen check"
    echo "===================="
    echo "root              : $ROOT"
    echo "compiler          : $CXX_BIN"
    echo "objdump           : $OBJDUMP_BIN"
    echo "nm                : $NM_BIN"
    "$CXX_BIN" --version | head -n 1 || true
    echo "optimization      : $OPT_FLAG"
    echo "probe source      : $SCRIPT_DIR/qoypp_codegen_probe.cpp"
    echo "object            : $OBJ"
    echo "assembly          : $ASM"
    echo "disassembly       : $DIS"
    echo "symbols           : $SYMS"
    echo "calls             : $CALLS"
    echo
    echo "Method:"
    echo "  1. Compile qoypp_codegen_probe.cpp at -std=c++14 $OPT_FLAG -DNDEBUG with the"
    echo "     qoypp include path. Probes instantiate encode_range/decode_range with"
    echo "     raw pointer pairs and std::vector<uint8_t>::iterator, plus streaming"
    echo "     pointer append and chunked iterator-pair append for yuv420p, yuva420p"
    echo "     and nv12; wrappers are noinline so they are emitted."
    echo "  2. Disassemble the object with objdump -drC. Every call instruction is"
    echo "     paired with its R_X86_64_/R_AARCH64_ relocation symbol (or direct target)."
    echo "  3. Reject calls whose demangled target matches:"
    echo "     $FORBIDDEN"
    echo "  4. Reject out-of-line symbols matching the same patterns and indirect calls."
    echo "  5. Calls to qoypp internal helpers, memory functions and exception"
    echo "     runtime are allowed; the complete call list is saved for review."
    echo
    echo "Call sites (caller | target):"
    sed 's/^/  /' "$CALLS"
    echo
    echo "Forbidden iterator calls  : $FORBIDDEN_CALL_COUNT"
    echo "Forbidden iterator symbols: $FORBIDDEN_SYMBOL_COUNT"
    echo "Indirect calls            : $INDIRECT_CALL_COUNT"
    echo
    if [ "$VIOLATIONS" = "0" ]; then
        echo "RESULT: PASS - no per-element iterator function calls found"
    else
        echo "RESULT: FAIL - ${VIOLATIONS} violation(s)"
        printf '%s' "$FAIL_REASONS" | sed 's/^/  /'
    fi
} > "$REPORT"

echo "check_qoypp_codegen: report: $REPORT"
if [ "$VIOLATIONS" = "0" ]; then
    echo "check_qoypp_codegen: PASS"
    exit 0
else
    echo "check_qoypp_codegen: FAIL" >&2
    grep -E 'RESULT|forbidden|indirect|missing' "$REPORT" >&2 || true
    exit 1
fi
