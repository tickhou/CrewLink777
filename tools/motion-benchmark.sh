#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
sdk=${XPLANE_SDK:-.build/SDK}
mkdir -p .build
clang -std=c99 -O2 -c third_party/monocypher/monocypher.c -o .build/crypto-benchmark.o
clang++ -std=c++17 -O2 -Wall -Wextra -DAPL=1 -DXPLM200 -DXPLM210 -DXPLM300 -DXPLM301 -DXPLM303 \
    -I"$sdk/CHeaders/XPLM" tests/motion_benchmark.cpp .build/crypto-benchmark.o -o .build/motion-benchmark
.build/motion-benchmark
