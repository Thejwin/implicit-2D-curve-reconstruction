#!/bin/bash
# System libraries needed to build the curve-benchmark (15 published curve-reconstruction algorithms).
# Run once:  sudo bash scripts/install_benchmark_deps.sh
set -e
apt-get update -qq
apt-get install -y \
  build-essential pkg-config \
  libargtable2-dev \
  libcgal-dev libgmp-dev libmpfr-dev \
  libann-dev \
  freeglut3-dev libglu1-mesa-dev libglew-dev libpng++-dev libpng-dev \
  libeigen3-dev \
  mono-complete
echo "Done. Now run (without sudo):  bash scripts/build_benchmark.sh"
