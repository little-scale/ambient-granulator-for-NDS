#!/usr/bin/env bash
set -euo pipefail

mkdir -p assets
rm -f assets/sample.bin assets/sample.raw source/sample_bank_meta.h
perl tools/build-sample-bank.pl samples assets/sample_bank.bin
