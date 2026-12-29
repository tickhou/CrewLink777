#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p .build
if command -v node >/dev/null 2>&1; then node tests/efb_browser_test.js; fi
clang++ -std=c++17 -g -Wall -Wextra -fsanitize=address,undefined tests/ff_profile_test.cpp -o .build/ff-profile-test
.build/ff-profile-test
clang -std=c99 -fsanitize=address,undefined -c third_party/monocypher/monocypher.c -o .build/crypto-test.o
clang++ -std=c++17 -g -Wall -Wextra -fsanitize=address,undefined tests/route_timing_test.cpp .build/crypto-test.o -o .build/route-timing-test
.build/route-timing-test
native_suites=(generic_identity tailscale navdata ff_devices system_readings bug_log ff_cdu ff_exchange ff_state_fields ff_checkpoint afds fmc_live fmc_mirror shared_fmc ff_live_faults ff_fault_follow voice_check efb_touch engine_faults)
for suite in "${native_suites[@]}"; do
    clang++ -std=c++17 -g -Wall -Wextra -fsanitize=address,undefined "tests/${suite}_test.cpp" .build/crypto-test.o -o ".build/${suite}-test"
    ".build/${suite}-test"
done
clang++ -std=c++17 -g -Wall -Wextra -fsanitize=address,undefined tests/test.cpp .build/crypto-test.o -o .build/test
.build/test
if [[ ${1:-} == --wine ]]; then
    "${ZIG:-.build/ziglang/zig}" cc -target x86_64-windows-gnu -std=c99 -O2 -c third_party/monocypher/monocypher.c -o .build/crypto-test-win.o
    "${ZIG:-.build/ziglang/zig}" c++ -std=c++17 -O2 -target x86_64-windows-gnu tests/test.cpp .build/crypto-test-win.o -o .build/test.exe -lbcrypt -lws2_32 -liphlpapi
    export WINEDEBUG=-all WINEPREFIX="$PWD/.build/wine"
    "${ZIG:-.build/ziglang/zig}" c++ -std=c++17 -O2 -target x86_64-windows-gnu tests/route_timing_test.cpp .build/crypto-test-win.o -o .build/route-timing-test.exe -lbcrypt -lws2_32 -liphlpapi
    wine64 .build/route-timing-test.exe
    for suite in "${native_suites[@]}"; do
        "${ZIG:-.build/ziglang/zig}" c++ -std=c++17 -O2 -UNDEBUG -target x86_64-windows-gnu \
            "tests/${suite}_test.cpp" .build/crypto-test-win.o -o ".build/${suite}-test.exe" -lbcrypt -lws2_32 -liphlpapi
        wine64 ".build/${suite}-test.exe"
    done
    wine64 .build/test.exe
    python3 tests/mixed_link.py
fi
