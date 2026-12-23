#!/usr/bin/env bash
# Compile each negative case with -fsyntax-only and verify it fails to compile
# (and, when listed in cases.txt, emits the required diagnostic).
set -u

compiler="${1:-g++}"
include_dir="${2:-}"
cases_dir="${3:-}"

if [ -z "$include_dir" ] || [ -z "$cases_dir" ]; then
    echo "usage: $0 <compiler> <include-dir> <cases-dir>" >&2
    exit 2
fi
if [ ! -f "$include_dir/qoipp.hpp" ]; then
    echo "FAIL: $include_dir/qoipp.hpp not found"
    exit 1
fi
manifest="$cases_dir/cases.txt"
if [ ! -f "$manifest" ]; then
    echo "FAIL: manifest not found: $manifest"
    exit 1
fi

tmp_dir="${TMPDIR:-/tmp}/qoipp-compile-fail-$$"
mkdir -p "$tmp_dir"
trap 'rm -rf "$tmp_dir"' EXIT

total=0
passed=0
failed=0
while IFS='|' read -r name source pattern || [ -n "$name" ]; do
    case "$name" in
        ''|'#'*) continue ;;
    esac
    total=$((total + 1))
    src="$cases_dir/$source"
    if [ ! -f "$src" ]; then
        echo "FAIL $name: source not found: $src"
        failed=$((failed + 1))
        continue
    fi
    log="$tmp_dir/$name.log"
    if "$compiler" -std=c++14 -fsyntax-only -I"$include_dir" "$src" >"$log" 2>&1; then
        echo "FAIL $name: compiled successfully (expected compile failure)"
        failed=$((failed + 1))
        continue
    fi
    if grep -q "qoipp.hpp: No such file" "$log"; then
        echo "FAIL $name: failed because qoipp.hpp was not found"
        failed=$((failed + 1))
        continue
    fi
    if [ -n "$pattern" ] && ! grep -Eq -- "$pattern" "$log"; then
        echo "FAIL $name: missing expected diagnostic matching /$pattern/"
        sed -n '1,14p' "$log" | sed 's/^/    /'
        failed=$((failed + 1))
        continue
    fi
    echo "PASS $name"
    passed=$((passed + 1))
done < "$manifest"

echo "SUMMARY $passed passed, $failed failed, $total total compile-fail cases"
if [ "$total" -eq 0 ]; then
    echo "FAIL: no compile-fail cases found"
    exit 1
fi
if [ "$failed" -ne 0 ]; then
    exit 1
fi
exit 0
