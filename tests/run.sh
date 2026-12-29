#!/bin/sh
# Protocol core tests, needs g++ and python3 only.
set -e
cd "$(dirname "$0")"
out=$(mktemp -d)
g++ -std=c++20 -Wall -Wextra -fsanitize=address,undefined -g core_test.cpp ../components/klafs_baos/baos_server.cpp -o "$out/core"
"$out/core" > "$out/log" || { tail -1 "$out/log"; exit 1; }
tail -1 "$out/log"
python3 check_tables.py < "$out/log"
