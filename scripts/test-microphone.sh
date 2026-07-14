#!/usr/bin/env bash
set -euo pipefail

project_dir="$(cd "$(dirname "$0")/.." && pwd)"
test_binary="${TMPDIR:-/tmp}/nds-granulator-microphone-test.$$"
trap 'rm -f "$test_binary"' EXIT

cc -std=c11 -Wall -Wextra -Werror \
    -I"$project_dir/source" \
    "$project_dir/tests/microphone_test.c" \
    -o "$test_binary"
"$test_binary"
