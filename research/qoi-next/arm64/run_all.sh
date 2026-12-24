#!/usr/bin/env bash
# 一键复跑：环境探测 + AArch64 交叉编译 + QEMU 功能/错误/C++/原型自测。
set -u
SCRIPT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
FAIL=0
bash "$SCRIPT_DIR/probe_env.sh" || FAIL=1
echo
bash "$SCRIPT_DIR/build_and_test.sh" || FAIL=1
exit "$FAIL"
