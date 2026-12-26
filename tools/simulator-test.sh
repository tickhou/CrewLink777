#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
sdk=${XPLANE_SDK:-.build/SDK}
mkdir -p .build
clang -std=c99 -fsanitize=address,undefined -c third_party/monocypher/monocypher.c -o .build/crypto-mock.o
clang++ -std=c++17 -Wall -Wextra -g -fsanitize=address,undefined -DAPL=1 -DXPLM200 -DXPLM210 -DXPLM300 -DXPLM301 -DXPLM303 -I"$sdk/CHeaders/XPLM" tests/plugin_test.cpp .build/crypto-mock.o -o .build/plugin-test
.build/plugin-test
