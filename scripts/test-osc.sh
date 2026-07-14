#!/usr/bin/env bash
set -euo pipefail

project_dir="$(cd "$(dirname "$0")/.." && pwd)"
test_binary="${TMPDIR:-/tmp}/nds-granulator-osc-test.$$"
trap 'rm -f "$test_binary"' EXIT

cc -std=c11 -Wall -Wextra -Werror \
    -I"$project_dir/source" \
    "$project_dir/tests/osc_test.c" \
    "$project_dir/source/osc.c" \
    -o "$test_binary"
"$test_binary"
