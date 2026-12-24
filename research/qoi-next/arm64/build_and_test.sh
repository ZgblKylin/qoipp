#!/usr/bin/env bash
# 交叉编译 QOI Next 原型及 AArch64 测试驱动，并在 QEMU_CPU=cortex-a76 下运行。
# 用法（WSL）: bash research/qoi-next/arm64/build_and_test.sh
# 可选环境变量: ARM64_BUILD_DIR、ARM64_RUN_TIMEOUT、ARM64_CPU、ARM64_CC、ARM64_CXX。
# 构建产物默认写入 bin/qoi-next-research/build-arm64（.gitignore 忽略 /bin/）；日志写入本目录 logs/。
set -u

SCRIPT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
# shellcheck source=common.sh
source "$SCRIPT_DIR/common.sh"
ROOT_DIR=$(arm64_repo_root)
PROTO_DIR="$ROOT_DIR/research/qoi-next/prototype"
TESTS_DIR="$SCRIPT_DIR/tests"
LOG_DIR="$SCRIPT_DIR/logs"
BUILD_DIR="${ARM64_BUILD_DIR:-$ROOT_DIR/bin/qoi-next-research/build-arm64}"
REAL_DIR="$ROOT_DIR/bin/qoi-next-research/data/real"
mkdir -p "$LOG_DIR" "$BUILD_DIR"
MAIN_LOG="$LOG_DIR/build.log"
: > "$MAIN_LOG"
exec > >(tee -a "$MAIN_LOG") 2>&1

FAIL=0
mark() { printf "\n===== %s =====\n" "$*"; }

mark "0. 构建信息"
date -u "+%Y-%m-%dT%H:%M:%SZ"
echo "repo_root=$ROOT_DIR"
echo "build_dir=$BUILD_DIR"
echo "log_dir=$LOG_DIR"
echo "ARM64_CPU=$ARM64_CPU ARM64_RUN_TIMEOUT=$ARM64_RUN_TIMEOUT"
echo "host=$(uname -a)"
if command -v git >/dev/null 2>&1; then
  echo "git_head=$(git -C "$ROOT_DIR" rev-parse HEAD 2>/dev/null || echo unknown)"
  echo "-- git status (research/qoi-next/arm64 only, read-only) --"
  git -C "$ROOT_DIR" status --short -- research/qoi-next/arm64 2>/dev/null | head -40 || true
fi
echo "-- toolchain --"
"$ARM64_CC" --version | head -n 2
"$ARM64_CXX" --version | head -n 2
echo "-- prototype/source hashes --"
(
  cd "$ROOT_DIR" && sha256sum research/qoi-next/prototype/qoi_next_proto.h research/qoi-next/prototype/qoi_next_proto.c research/qoi-next/arm64/tests/arm64_layout.h research/qoi-next/arm64/tests/arm64_layout.c research/qoi-next/arm64/tests/arm64_test.c research/qoi-next/arm64/tests/arm64_error_test.c research/qoi-next/arm64/tests/arm64_cxx_test.cpp
) 2>&1 || true

mark "1. 检查必需文件"
for f in "$PROTO_DIR/qoi_next_proto.h" "$PROTO_DIR/qoi_next_proto.c" "$TESTS_DIR/arm64_layout.c" "$TESTS_DIR/arm64_layout.h" "$TESTS_DIR/arm64_test.c" "$TESTS_DIR/arm64_error_test.c" "$TESTS_DIR/arm64_cxx_test.cpp"; do
  if [ -f "$f" ]; then echo "found: $f"; else echo "MISSING: $f"; FAIL=1; fi
done
if [ ! -f "$PROTO_DIR/test_proto.c" ]; then echo "WARN: prototype/test_proto.c missing; prototype self-test will be skipped"; fi

CFLAGS=(-std=c99 -O2 -DNDEBUG "-mcpu=$ARM64_CPU" -static -Wall -Wextra -Wpedantic -I "$PROTO_DIR" -I "$TESTS_DIR")
CXXFLAGS=(-std=c++14 -O2 -DNDEBUG "-mcpu=$ARM64_CPU" -static -Wall -Wextra -Wpedantic -I "$PROTO_DIR" -I "$TESTS_DIR")

compile_obj() {
  local name="$1"; shift
  echo "CC $name: $*"
  if "$@" > "$LOG_DIR/compile-$name.log" 2>&1; then
    if [ -s "$LOG_DIR/compile-$name.log" ]; then
      echo "PASS compile $name (warnings in compile-$name.log)"
    else
      echo "PASS compile $name (clean)"
    fi
  else
    echo "FAIL compile $name"
    tail -n 30 "$LOG_DIR/compile-$name.log"
    FAIL=1
  fi
}

link_bin() {
  local name="$1"; shift
  echo "LINK $name: $*"
  if "$@" > "$LOG_DIR/link-$name.log" 2>&1; then
    echo "PASS link $name"
  else
    echo "FAIL link $name"
    tail -n 30 "$LOG_DIR/link-$name.log"
    FAIL=1
  fi
}

mark "2. 交叉编译（-mcpu=$ARM64_CPU -static）"
compile_obj proto "$ARM64_CC" "${CFLAGS[@]}" -c "$PROTO_DIR/qoi_next_proto.c" -o "$BUILD_DIR/qoi_next_proto.o"
compile_obj layout "$ARM64_CC" "${CFLAGS[@]}" -c "$TESTS_DIR/arm64_layout.c" -o "$BUILD_DIR/arm64_layout.o"
compile_obj functional "$ARM64_CC" "${CFLAGS[@]}" -c "$TESTS_DIR/arm64_test.c" -o "$BUILD_DIR/arm64_test.o"
compile_obj errors "$ARM64_CC" "${CFLAGS[@]}" -c "$TESTS_DIR/arm64_error_test.c" -o "$BUILD_DIR/arm64_error_test.o"
compile_obj cxx "$ARM64_CXX" "${CXXFLAGS[@]}" -c "$TESTS_DIR/arm64_cxx_test.cpp" -o "$BUILD_DIR/arm64_cxx_test.o"

if [ -f "$BUILD_DIR/qoi_next_proto.o" ] && [ -f "$BUILD_DIR/arm64_layout.o" ]; then
  link_bin functional "$ARM64_CC" "${CFLAGS[@]}" "$BUILD_DIR/arm64_test.o" "$BUILD_DIR/arm64_layout.o" "$BUILD_DIR/qoi_next_proto.o" -o "$BUILD_DIR/arm64_test"
  link_bin errors "$ARM64_CC" "${CFLAGS[@]}" "$BUILD_DIR/arm64_error_test.o" "$BUILD_DIR/arm64_layout.o" "$BUILD_DIR/qoi_next_proto.o" -o "$BUILD_DIR/arm64_error_test"
  link_bin cxx "$ARM64_CXX" "${CXXFLAGS[@]}" "$BUILD_DIR/arm64_cxx_test.o" "$BUILD_DIR/qoi_next_proto.o" -o "$BUILD_DIR/arm64_cxx_test"
  if [ -f "$PROTO_DIR/test_proto.c" ]; then
    link_bin proto-selftest "$ARM64_CC" "${CFLAGS[@]}" "$PROTO_DIR/test_proto.c" "$BUILD_DIR/qoi_next_proto.o" -o "$BUILD_DIR/proto_selftest"
  fi
else
  echo "SKIP link: core objects missing"; FAIL=1
fi

mark "3. 二进制信息（file / sha256 / size / ELF 静态链接）"
: > "$LOG_DIR/binaries.txt"
for bin in "$BUILD_DIR/arm64_test" "$BUILD_DIR/arm64_error_test" "$BUILD_DIR/arm64_cxx_test" "$BUILD_DIR/proto_selftest"; do
  if [ -x "$bin" ]; then
    arm64_record_binary "$bin" | tee -a "$LOG_DIR/binaries.txt"
  fi
done
if [ ! -s "$LOG_DIR/binaries.txt" ]; then echo "FAIL no binaries built"; FAIL=1; fi

mark "4. QEMU_CPU=$ARM64_CPU 功能运行"
: > "$LOG_DIR/exit-codes.txt"
run_logged() {
  local name="$1"; shift
  local out="$LOG_DIR/$name.log"
  local err="$LOG_DIR/$name.stderr.log"
  local start end rc
  if [ ! -x "$1" ]; then echo "SKIP run $name: binary missing"; FAIL=1; return; fi
  start=$(date +%s)
  {
    printf "# binary: %s\n" "$1"
    printf "# QEMU_CPU=%s\n" "$ARM64_CPU"
    printf "# timeout_seconds=%s\n" "$ARM64_RUN_TIMEOUT"
  } > "$out"
  timeout --foreground "${ARM64_RUN_TIMEOUT}s" env QEMU_CPU="$ARM64_CPU" "$@" >> "$out" 2> "$err"
  rc=$?
  end=$(date +%s)
  printf "\n# exit_code=%s\n# elapsed_seconds=%s\n" "$rc" "$((end - start))" >> "$out"
  printf "%s exit_code=%s elapsed_seconds=%s\n" "$name" "$rc" "$((end - start))" >> "$LOG_DIR/exit-codes.txt"
  if [ "$rc" -eq 0 ]; then
    echo "PASS run $name (exit=0, $((end - start))s)"
    grep -E "^(SUMMARY|ERROR-SUMMARY|CXX-SUMMARY|[0-9]+ checks)" "$out" | tail -n 2 || true
  else
    echo "FAIL run $name (exit=$rc, $((end - start))s)"
    echo "-- last stdout --"; tail -n 30 "$out"
    echo "-- stderr --"; tail -n 20 "$err"
    FAIL=1
  fi
  if [ -s "$err" ]; then echo "[run $name stderr non-empty; see $err]"; tail -n 8 "$err"; fi
}

if [ -d "$REAL_DIR" ]; then
  run_logged functional "$BUILD_DIR/arm64_test" "$REAL_DIR"
else
  echo "NOTE: real data dir not found, functional driver will SKIP real-image cases: $REAL_DIR"
  run_logged functional "$BUILD_DIR/arm64_test"
fi
run_logged errors "$BUILD_DIR/arm64_error_test"
run_logged cxx "$BUILD_DIR/arm64_cxx_test"
if [ -x "$BUILD_DIR/proto_selftest" ]; then run_logged proto-selftest "$BUILD_DIR/proto_selftest"; fi

mark "5. 运行结果汇总"
cat "$LOG_DIR/exit-codes.txt"
echo "-- functional summary --"
grep -E "^== group |^(SUMMARY|ERROR-SUMMARY|CXX-SUMMARY|PASS|FAIL|SKIP)" "$LOG_DIR/functional.log" | tail -n 25 || true
echo "-- errors summary --"
tail -n 5 "$LOG_DIR/errors.log" || true
echo "-- cxx summary --"
tail -n 5 "$LOG_DIR/cxx.log" || true
if [ -x "$BUILD_DIR/proto_selftest" ]; then echo "-- proto-selftest summary --"; tail -n 5 "$LOG_DIR/proto-selftest.log" || true; fi

mark "6. 结论标记"
echo "QEMU 仅用于功能正确性/可构建性验证；不用于性能、周期、指令数或代码生成质量结论。"
if [ "$FAIL" -eq 0 ]; then echo "RESULT: PASS"; else echo "RESULT: FAIL"; fi
exit "$FAIL"
