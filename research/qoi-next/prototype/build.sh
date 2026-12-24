#!/bin/sh
# QOI Next 原型构建脚本。默认构建目录为 /tmp/qoi-next-proto-build，可用 QN_BUILD_DIR 覆盖。
set -eu

here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
out=${QN_BUILD_DIR:-/tmp/qoi-next-proto-build}
cc=${CC:-gcc}
python=${PYTHON:-python3}

mkdir -p "$out"

usage() {
    echo "usage: $0 [test|san|lib|all|count]" >&2
    echo "  test   编译并运行 test_proto（-O2 -DNDEBUG，严格警告）" >&2
    echo "  san    以 ASan+UBSan 编译并运行 test_proto" >&2
    echo "  lib    编译 qoi_next_proto.o 供 bench/arm64 链接" >&2
    echo "  all    lib + test + san" >&2
    echo "  count  运行 count_lines.py 统计非空非注释行" >&2
}

cmd=${1:-test}

case "$cmd" in
test)
    "$cc" -std=c99 -O2 -DNDEBUG -Wall -Wextra -Wpedantic -Werror \
        "$here/qoi_next_proto.c" "$here/test_proto.c" -o "$out/test_proto"
    "$out/test_proto"
    ;;
san)
    "$cc" -std=c99 -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined \
        -fno-sanitize-recover=all -Wall -Wextra -Wpedantic -Werror \
        "$here/qoi_next_proto.c" "$here/test_proto.c" -o "$out/test_proto_san"
    ASAN_OPTIONS=detect_leaks=1:abort_on_error=1 \
    UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 "$out/test_proto_san"
    ;;
lib)
    "$cc" -std=c99 -O2 -DNDEBUG -Wall -Wextra -Wpedantic -Werror \
        -c "$here/qoi_next_proto.c" -o "$out/qoi_next_proto.o"
    echo "built $out/qoi_next_proto.o"
    ;;
all)
    "$0" lib
    "$0" test
    "$0" san
    ;;
count)
    "$python" "$here/count_lines.py" qoi_next_proto.c qoi_next_proto.h test_proto.c
    ;;
*)
    usage
    exit 2
    ;;
esac
