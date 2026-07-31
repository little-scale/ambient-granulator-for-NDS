#!/usr/bin/env bash
set -euo pipefail

project_dir="$(cd "$(dirname "$0")/.." && pwd)"

# Keep the normal patchable ROM's 16 MiB bank, but provide a smaller diagnostic
# build for older flashcart kernels that struggle with large homebrew binaries.
docker run --rm \
    --volume "$project_dir:/work" \
    --workdir /work \
    nds-locked-dev:latest \
    bash -lc '
        NDS_SAMPLE_BANK_CAPACITY=1048576 scripts/prepare-sample.sh
        make NAME=nds_granulator_r4
    '

"$project_dir/scripts/stamp-rom.sh" "$project_dir/nds_granulator_r4.nds"
