#!/bin/sh
set -eu
cd "$(dirname "$0")/.."

cjson=managed_components/espressif__cjson/cJSON
if [ ! -f "$cjson/cJSON.c" ]; then
    echo "Build once with pio run to install cJSON." >&2
    exit 1
fi
tmpdir=$(mktemp -d)
trap 'rm -f "$tmpdir/test_fan"; rmdir "$tmpdir"' EXIT
cc -std=c11 -Wall -Wextra -Werror -Iinclude -Isrc -I"$cjson" \
    tests/test_fan.c src/shadow.c "$cjson/cJSON.c" -lm -o "$tmpdir/test_fan"
"$tmpdir/test_fan"
FAN_SIMULATOR="$tmpdir/test_fan" python3 -B -m unittest discover -s aws/lambda -p 'test_*.py'
