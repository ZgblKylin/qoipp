#!/usr/bin/env bash
# 探测 WSL 中的 AArch64 交叉编译器、静态 libc 与 QEMU user-mode/binfmt_misc。
# 运行：wsl.exe -- bash -lc 'cd <repo> && bash research/qoi-next/arm64/probe_env.sh'
# 输出同时写入 research/qoi-next/arm64/logs/env-probe.log。
set -u

SCRIPT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
# shellcheck source=common.sh
source "$SCRIPT_DIR/common.sh"
ROOT_DIR=$(arm64_repo_root)
LOG_DIR="$ROOT_DIR/research/qoi-next/arm64/logs"
BUILD_DIR="${ARM64_PROBE_BUILD_DIR:-/tmp/qoi-next-arm64-probe}"
mkdir -p "$LOG_DIR" "$BUILD_DIR"
LOG_FILE="$LOG_DIR/env-probe.log"
: > "$LOG_FILE"
exec > >(tee -a "$LOG_FILE") 2>&1

FAIL=0
mark() { printf '\n===== %s =====\n' "$*"; }

mark '0. 主机与时间'
date -u '+%Y-%m-%dT%H:%M:%SZ'
uname -a
if [ -r /etc/os-release ]; then . /etc/os-release; echo "os: ${PRETTY_NAME:-unknown}"; fi
echo "logical_cpus: $(nproc)"
free -h | sed -n '1,2p'

mark '1. 交叉编译器'
for tool in aarch64-linux-gnu-gcc aarch64-linux-gnu-g++ aarch64-linux-gnu-ld aarch64-linux-gnu-readelf file sha256sum timeout; do
  printf '%-26s %s\n' "$tool:" "$(command -v "$tool" 2>/dev/null || echo NOT_FOUND)"
done
echo '-- aarch64-linux-gnu-gcc --version --'
aarch64-linux-gnu-gcc --version | head -n 2
echo '-- aarch64-linux-gnu-g++ --version --'
aarch64-linux-gnu-g++ --version | head -n 2
echo "gcc_dumpmachine: $(aarch64-linux-gnu-gcc -dumpmachine)"
echo "gcc_dumpversion: $(aarch64-linux-gnu-gcc -dumpversion)"
echo '-- static libraries --'
LIBC_A=$(aarch64-linux-gnu-gcc -print-file-name=libc.a)
LIBSTDCXX_A=$(aarch64-linux-gnu-g++ -print-file-name=libstdc++.a)
for lib in "$LIBC_A" "$LIBSTDCXX_A"; do
  if [ -f "$lib" ]; then
    printf 'found: %s  resolved=%s  size=%s\n' "$lib" "$(readlink -f "$lib")" "$(stat -c %s "$lib")"
  else
    printf 'MISSING: %s\n' "$lib"
    FAIL=1
  fi
done

mark '2. binfmt_misc 与 QEMU 路径'
if [ -r /proc/sys/fs/binfmt_misc/status ]; then cat /proc/sys/fs/binfmt_misc/status; else echo 'binfmt_misc/status 不可读'; fi
if [ -r /proc/sys/fs/binfmt_misc/aarch64 ]; then
  cat /proc/sys/fs/binfmt_misc/aarch64
else
  echo 'binfmt_misc/aarch64 条目不存在'; FAIL=1
fi
if command -v qemu-aarch64 >/dev/null 2>&1; then
  echo "qemu-aarch64 on PATH: $(command -v qemu-aarch64)"
  qemu-aarch64 --version | head -n 2
else
  echo 'qemu-aarch64 不在 PATH/可见文件系统中；下面通过正在运行的 binfmt 转交进程 /proc/<pid>/exe 确认解释器与版本。'
fi

mark '3. 最小 C99 静态程序'
cat > "$BUILD_DIR/min_c.c" <<'EOF'
#include <stdint.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    const char *tag = "hello aarch64 c99";
    uint32_t acc = 0;
    for (uint32_t i = 0; i < 16; ++i) acc = acc * 33u + i;
    printf("%s long=%zu ptr=%zu acc=%08x\n", tag, sizeof(long), sizeof(void *), (unsigned)acc);
    return strcmp(tag, "hello aarch64 c99") == 0 ? 0 : 3;
}
EOF
if arm64_compile_c "$BUILD_DIR/min_c" "$BUILD_DIR/min_c.c"; then
  echo 'compile: PASS'
else
  echo 'compile: FAIL'; FAIL=1
fi
arm64_record_binary "$BUILD_DIR/min_c"
if arm64_run 'minimal C99 (QEMU_CPU=cortex-a76)' "$BUILD_DIR/min_c.stdout" "$BUILD_DIR/min_c.stderr" -- "$BUILD_DIR/min_c" && grep -q 'hello aarch64 c99' "$BUILD_DIR/min_c.stdout"; then
  echo 'run/output: PASS'
else
  echo 'run/output: FAIL'; FAIL=1
fi

mark '4. QEMU_CPU 环境变量确实被 QEMU 处理'
set +e
QEMU_CPU=no-such-cpu timeout 20s "$BUILD_DIR/min_c" >"$BUILD_DIR/min_c.badcpu.stdout" 2>"$BUILD_DIR/min_c.badcpu.stderr"
BAD_CPU_RC=$?
set -e
echo "invalid QEMU_CPU exit_code=$BAD_CPU_RC"
echo '-- stdout --'; cat "$BUILD_DIR/min_c.badcpu.stdout"
echo '-- stderr --'; cat "$BUILD_DIR/min_c.badcpu.stderr"
if [ "$BAD_CPU_RC" -ne 0 ] && grep -q "unable to find CPU model" "$BUILD_DIR/min_c.badcpu.stderr"; then
  echo 'QEMU_CPU handling: PASS（无效 CPU 被 QEMU 拒绝）'
else
  echo 'QEMU_CPU handling: FAIL'; FAIL=1
fi
set +e

mark '5. 最小 C++14 静态程序'
cat > "$BUILD_DIR/min_cxx.cpp" <<'EOF'
#include <iostream>
#include <string>
#include <vector>

int main() {
    std::vector<int> values{1, 2, 3, 4, 5};
    int sum = 0;
    for (int v : values) sum += v;
    std::cout << "hello aarch64 c++14 sum=" << sum << " sizeof(std::string)=" << sizeof(std::string) << '\n';
    return sum == 15 ? 0 : 4;
}
EOF
if arm64_compile_cxx "$BUILD_DIR/min_cxx" "$BUILD_DIR/min_cxx.cpp"; then
  echo 'compile: PASS'
else
  echo 'compile: FAIL'; FAIL=1
fi
if [ -x "$BUILD_DIR/min_cxx" ]; then
  arm64_record_binary "$BUILD_DIR/min_cxx"
  if arm64_run 'minimal C++14 (QEMU_CPU=cortex-a76)' "$BUILD_DIR/min_cxx.stdout" "$BUILD_DIR/min_cxx.stderr" -- "$BUILD_DIR/min_cxx" && grep -q 'hello aarch64 c++14 sum=15' "$BUILD_DIR/min_cxx.stdout"; then
    echo 'run/output: PASS'
  else
    echo 'run/output: FAIL'; FAIL=1
  fi
fi

mark '6. QEMU 解释器与版本'
if ! command -v qemu-aarch64 >/dev/null 2>&1; then
  cat > "$BUILD_DIR/sleeper.c" <<'EOF'
#include <unistd.h>
int main(void) { sleep(2); return 0; }
EOF
  aarch64-linux-gnu-gcc "-mcpu=${ARM64_CPU}" -O2 -static "$BUILD_DIR/sleeper.c" -o "$BUILD_DIR/sleeper"
  QEMU_CPU="$ARM64_CPU" "$BUILD_DIR/sleeper" >/dev/null 2>&1 &
  TAIL_PID=$!
  sleep 0.4
  echo "bg pid=$TAIL_PID"
  echo "comm: $(cat /proc/$TAIL_PID/comm 2>/dev/null || echo unavailable)"
  echo "cmdline: $(tr '\0' ' ' < /proc/$TAIL_PID/cmdline 2>/dev/null || echo unavailable)"
  EXE_LINK=$(readlink "/proc/$TAIL_PID/exe" 2>/dev/null || true)
  echo "exe link: $EXE_LINK"
  if [ -r "/proc/$TAIL_PID/exe" ]; then
    cp "/proc/$TAIL_PID/exe" "$BUILD_DIR/qemu-aarch64-from-proc" 2>/dev/null || true
  fi
  wait "$TAIL_PID" || true
  if [ -s "$BUILD_DIR/qemu-aarch64-from-proc" ]; then
    chmod +x "$BUILD_DIR/qemu-aarch64-from-proc"
    file "$BUILD_DIR/qemu-aarch64-from-proc"
    sha256sum "$BUILD_DIR/qemu-aarch64-from-proc"
    stat -c 'qemu_copy_size_bytes=%s' "$BUILD_DIR/qemu-aarch64-from-proc"
    "$BUILD_DIR/qemu-aarch64-from-proc" --version | head -n 3
  else
    echo '无法从 /proc/<pid>/exe 读取 binfmt 解释器'; FAIL=1
  fi
fi

mark '7. 说明'
echo 'AArch64 结果只用于正确性/可构建性验证，不用于性能、周期、指令数或代码生成质量结论。'
echo "env-probe result: FAIL=$FAIL"
exit "$FAIL"
