#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p .build
clang++ -std=c++17 -g -Wall -Wextra -fsanitize=address,undefined tests/ff_profile_test.cpp -o .build/ff-profile-test
.build/ff-profile-test
clang -std=c99 -fsanitize=address,undefined -c third_party/monocypher/monocypher.c -o .build/crypto-test.o
clang++ -std=c++17 -g -Wall -Wextra -fsanitize=address,undefined tests/test.cpp .build/crypto-test.o -o .build/test
.build/test
if [[ ${1:-} == --wine ]]; then
    "${ZIG:-.build/ziglang/zig}" cc -target x86_64-windows-gnu -std=c99 -O2 -c third_party/monocypher/monocypher.c -o .build/crypto-test-win.o
    "${ZIG:-.build/ziglang/zig}" c++ -std=c++17 -O2 -target x86_64-windows-gnu tests/test.cpp .build/crypto-test-win.o -o .build/test.exe -lbcrypt -lws2_32 -liphlpapi
    export WINEDEBUG=-all WINEPREFIX="$PWD/.build/wine"
    wine64 .build/test.exe
    port=$((54000+RANDOM%4000))
    .build/test host "$port" & pid=$!
    sleep 0.3
    wine64 .build/test.exe join "$port"
    wait "$pid"
    wine64 .build/test.exe host "$((port+1))" & pid=$!
    sleep 1
    .build/test join "$((port+1))"
    wait "$pid"
fi
