#!/usr/bin/env bash
set -euo pipefail

project_dir="$(cd "$(dirname "$0")/.." && pwd)"

docker run --rm \
    --volume "$project_dir:/work" \
    --workdir /work \
    nds-locked-dev:latest \
    bash -lc '
        if [ "${1:-}" = clean ]; then
            make "$@"
        else
            scripts/prepare-sample.sh
            make "$@"
        fi
    ' bash "$@"

if [ "${1:-}" != "clean" ]; then
    "$project_dir/scripts/stamp-rom.sh" "$project_dir/nds_granulator.nds"
fi
