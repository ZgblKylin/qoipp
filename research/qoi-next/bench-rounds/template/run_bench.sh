#!/usr/bin/env bash
# Run one bench-rounds measurement session under the CPU6 flock.
# usage: run_bench.sh <out-dir> <label=plugin.so> [<label=plugin.so> ...]
# env: ROUNDS, TARGET_MS, WARMUP_MS, SEED, EXTRA_ARGS (space-separated driver args)
set -euo pipefail

usage() {
    cat >&2 <<'EOF'
usage: run_bench.sh <out-dir> <label=plugin.so> [<label=plugin.so> ...]
env: ROUNDS (default 5) TARGET_MS (100) WARMUP_MS (100) SEED (20261229) EXTRA_ARGS
EOF
}

if [ "$#" -lt 2 ]; then usage; exit 2; fi
out_dir=$1
shift

script_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
root=$(cd "$script_dir/../../../.." && pwd)
build_dir="$root/bin/qoi-next-research/build-bench-rounds"
# QNB_DRIVER is an optional override used by the template smoke test; keep the default for real rounds.
driver="${QNB_DRIVER:-$build_dir/qnb_driver}"
lock_file="$build_dir/bench.lock"
manifests="$root/research/qoi-next/bench-rounds/manifests"

mkdir -p "$build_dir"
mkdir -p "$out_dir"
out_dir=$(cd "$out_dir" && pwd)

if [ ! -x "$driver" ]; then
    echo "driver not built: $driver" >&2
    echo "build with: bash $script_dir/build_driver.sh" >&2
    exit 2
fi

# Dataset validation is outside the timing lock.
python3 "$script_dir/check_manifest.py" --manifests "$manifests"

snapshot() {
    local file=$1
    {
        echo "time_utc=$(date -u +%Y-%m-%dT%H:%M:%SZ)"
        echo "time_local=$(date -Is)"
        echo "loadavg=$(cat /proc/loadavg)"
        echo "uptime_seconds=$(cut -d' ' -f1 /proc/uptime)"
        echo "out_dir=$out_dir"
    } > "$file"
}

snapshot "$out_dir/run_before.txt"

extra=()
if [ -n "${EXTRA_ARGS:-}" ]; then
    read -r -a extra <<< "$EXTRA_ARGS"
fi

specs=()
for spec in "$@"; do
    case "$spec" in
        *=*) specs+=("--plugin" "$spec") ;;
        *) echo "plugin spec must be label=path: $spec" >&2; exit 2 ;;
    esac
done

# The flock is held only around the driver run (plus its stderr/stdout tee).
set +e
(
    cd "$root"
    flock -x 9
    taskset -c 6 "$driver" \
        "${extra[@]}" \
        --manifests "$manifests" \
        --out-dir "$out_dir" \
        --rounds "${ROUNDS:-5}" \
        --target-ms "${TARGET_MS:-100}" \
        --warmup-ms "${WARMUP_MS:-100}" \
        --seed "${SEED:-20261229}" \
        --cpu 6 \
        "${specs[@]}" 2>&1 | tee "$out_dir/driver.log"
    exit "${PIPESTATUS[0]}"
) 9>"$lock_file"
rc=$?
set -e

snapshot "$out_dir/run_after.txt"
exit "$rc"
