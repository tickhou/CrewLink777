#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
sdk=${XPLANE_SDK:-.build/SDK}
mkdir -p .build
clang -std=c99 -fsanitize=address,undefined -c third_party/monocypher/monocypher.c -o .build/crypto-mock.o
clang++ -std=c++17 -Wall -Wextra -g -fsanitize=address,undefined -DAPL=1 -DXPLM200 -DXPLM210 -DXPLM300 -DXPLM301 -DXPLM303 -I"$sdk/CHeaders/XPLM" tests/plugin_test.cpp .build/crypto-mock.o -o .build/plugin-test
.build/plugin-test
if [[ ${1:-} == --wine ]]; then
    # The fixture provides its own XPLM, OpenGL and clipboard functions.
    zig=${ZIG:-.build/ziglang/zig}
    "$zig" cc -target x86_64-windows-gnu -std=c99 -O2 -c third_party/monocypher/monocypher.c -o .build/crypto-mock-win.o
    "$zig" c++ -target x86_64-windows-gnu -std=c++17 -O1 -UNDEBUG -Wall -Wextra -DIBM=1 -DXPLM=1 -D_GDI32_ \
        -DXPLM200 -DXPLM210 -DXPLM300 -DXPLM301 -DXPLM303 -I"$sdk/CHeaders/XPLM" \
        tests/plugin_test.cpp .build/crypto-mock-win.o -o .build/plugin-test.exe -lbcrypt -lws2_32 -liphlpapi
    WINEDEBUG=-all WINEPREFIX="$PWD/.build/wine" wine64 .build/plugin-test.exe
fi
