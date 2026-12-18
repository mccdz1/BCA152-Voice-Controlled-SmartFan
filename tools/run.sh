#!/bin/sh
# Host only. No USB or network access.
set -eu
cd "$(dirname "$0")/.."
case "${1:-simulate}" in
    simulate) src=tools/simulate.cpp ;;
    test) src=test/fan_test.cpp ;;
    *) echo 'Usage: sh tools/run.sh [simulate|test]' >&2; exit 2 ;;
esac
out="$(mktemp -d "${TMPDIR:-/tmp}/fan.XXXXXXXX")"
trap 'rm -f "$out/fan"; rmdir "$out"' EXIT
"${CXX:-c++}" -std=c++11 -Wall -Wextra -Werror -Iinclude "$src" -o "$out/fan"
"$out/fan"
