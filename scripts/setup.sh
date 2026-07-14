#!/usr/bin/env bash
set -euo pipefail

project_dir="$(cd "$(dirname "$0")/.." && pwd)"

docker pull skylyrac/blocksds:slim-latest
docker build --tag nds-locked-dev:latest --file "$project_dir/tools/Dockerfile" "$project_dir"

printf 'Nintendo DS development environment is ready.\n'
