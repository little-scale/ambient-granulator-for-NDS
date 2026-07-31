#!/usr/bin/env bash
set -euo pipefail

rom="${1:?usage: stamp-rom.sh path-to-rom.nds}"
if [ ! -f "$rom" ]; then
    printf 'ROM not found: %s\n' "$rom" >&2
    exit 1
fi

if command -v sha256sum >/dev/null 2>&1; then
    full_hash="$(sha256sum "$rom" | awk '{ print $1 }')"
else
    full_hash="$(shasum -a 256 "$rom" | awk '{ print $1 }')"
fi

short_hash="${full_hash:0:8}"
stamped_rom="${rom%.nds}-${short_hash}.nds"
cp "$rom" "$stamped_rom"

printf '  HASH    %s\n' "$full_hash"
printf '  ROM     %s\n' "$stamped_rom"
