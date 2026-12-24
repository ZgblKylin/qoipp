# shellcheck shell=bash
# AArch64 交叉编译与 QEMU 功能测试的公共函数。
# 仅在 WSL Linux 中由 bash source；不修改 prototype 源码，不写仓库其他工作流目录。
set -u

ARM64_CPU="${ARM64_CPU:-cortex-a76}"
ARM64_RUN_TIMEOUT="${ARM64_RUN_TIMEOUT:-180}"
ARM64_CC="${ARM64_CC:-aarch64-linux-gnu-gcc}"
ARM64_CXX="${ARM64_CXX:-aarch64-linux-gnu-g++}"
ARM64_COMMON_CFLAGS=(-O2 -DNDEBUG "-mcpu=${ARM64_CPU}" -static)
ARM64_COMMON_CXXFLAGS=(-O2 -DNDEBUG -std=c++14 "-mcpu=${ARM64_CPU}" -static)

arm64_repo_root() {
  (cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)
}

arm64_say() { printf '[arm64] %s\n' "$*"; }

# arm64_compile_c <out> <src> [额外编译器参数...]
arm64_compile_c() {
  local out="$1" src="$2"
  shift 2
  "$ARM64_CC" "${ARM64_COMMON_CFLAGS[@]}" -std=c99 -Wall -Wextra -Wpedantic "$@" "$src" -o "$out"
}

# arm64_compile_cxx <out> <src> [额外编译器参数...]
arm64_compile_cxx() {
  local out="$1" src="$2"
  shift 2
  "$ARM64_CXX" "${ARM64_COMMON_CXXFLAGS[@]}" -Wall -Wextra -Wpedantic "$@" "$src" -o "$out"
}

# 记录 ELF 可执行文件的事实信息：file、sha256、字节数、ELF 头与静态链接证据。
arm64_record_binary() {
  local bin="$1"
  printf '== binary: %s ==\n' "$bin"
  file "$bin"
  sha256sum "$bin"
  stat -c 'size_bytes=%s' "$bin"
  readelf -h "$bin" | grep -E 'Class:|Data:|Machine:|Type:' || true
  if readelf -l "$bin" | grep -q 'Requesting program interpreter'; then
    echo 'PT_INTERP present: dynamic executable'
  else
    echo 'no PT_INTERP: statically linked'
  fi
}

# arm64_run <label> <stdout-file> <stderr-file> -- <cmd> [args...]
# 始终设置 QEMU_CPU；捕获 stdout/stderr/退出码。返回被运行程序的退出码（超时为 124）。
arm64_run() {
  local label="$1" out="$2" err="$3" rc=0
  shift 3
  if [ "${1:-}" = "--" ]; then shift; fi
  if timeout --foreground "${ARM64_RUN_TIMEOUT}s" env QEMU_CPU="$ARM64_CPU" "$@" >"$out" 2>"$err"; then
    rc=0
  else
    rc=$?
  fi
  printf '== run %s ==\n' "$label"
  printf 'QEMU_CPU=%s timeout=%ss cmd:' "$ARM64_CPU" "$ARM64_RUN_TIMEOUT"
  printf ' %q' "$@"
  printf '\n'
  printf 'exit_code=%s\n' "$rc"
  printf '%s\n' '-- stdout --'
  cat "$out"
  printf '%s\n' '-- stderr --'
  cat "$err"
  return "$rc"
}
