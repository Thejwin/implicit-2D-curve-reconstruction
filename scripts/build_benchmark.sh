#!/bin/bash
# Build curve-benchmark's CurveBenchmark binary (15 published algorithms).
# Prerequisite (once): sudo bash scripts/install_benchmark_deps.sh
# Applies two small compatibility patches for Ubuntu 24.04 / GCC 13 (no algorithm code is changed):
#   1. stretchdenoise: add the missing  #include <limits>
#   2. CurveBenchmark.cpp: also write the output vertex coordinates (<out>.edg.pts), needed because
#      fitconnect / stretchdenoise move the input points and optimaltransport replaces them.
set -e
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT/data/curve-benchmark"
[ -d fitconnect ] || sh ./download-sources.sh
grep -q "#include <limits>" stretchdenoise/src/Reconstruct2D.cpp || \
  sed -i '0,/#include/s//#include <limits>\n#include/' stretchdenoise/src/Reconstruct2D.cpp
grep -q "curverecon patch" src/CurveBenchmark.cpp || patch -p1 < "$ROOT/patches/curvebenchmark-output-vertices.diff"
make 2>&1 | tee build.log
ls -l src/CurveBenchmark && echo "OK - use e.g. --methods ext:fitconnect in scripts/evaluate.py"
echo "note: ext:optimaltransport does not work with CGAL 5.6 (aborts on an internal assertion)"
