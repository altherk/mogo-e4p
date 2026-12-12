#!/usr/bin/env bash
# 明文 socketpair 只替代已配对传输层；两端运行真实交换、指纹与进度合并逻辑。
# A socketpair stands in for the paired channel; both endpoints run production exchange, identity and progress merge code.
set -euo pipefail
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
flags=(-std=gnu11 -Wall -Wextra -Werror -Wno-deprecated-declarations -g
    -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
    -Itools/read_sync_stubs -Itools/book_storage_stubs -Imain/book -Imain/services
    tools/read_sync_host_test.c main/services/read_sync_exchange.c main/reader_engine/re_xpointer_wire.c)
if [[ $(uname) != Darwin ]]; then flags+=(-lcrypto); fi
"${CC:-cc}" "${flags[@]}" -o "$work/exchange"
"$work/exchange" "$work"
