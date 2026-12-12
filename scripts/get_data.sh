#!/bin/bash
# Download the curve-reconstruction benchmark (Ohrhallinger et al., CGF 2021) into data/
set -e
cd "$(dirname "$0")/.."
mkdir -p data
[ -d data/curve-benchmark ] || git clone --depth 1 https://gitlab.com/stefango74/curve-benchmark.git data/curve-benchmark
ls data/curve-benchmark/imagedataset
