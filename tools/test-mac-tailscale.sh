#!/usr/bin/env bash
# This optional test requires an already running local macOS userspace node.
# Run after tools/test.sh, separately from the other XPLM fixture tests.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p .build/tail
sdk=${XPLANE_SDK:-.build/SDK}
flags=(-std=c++17 -Wall -Wextra -g -fsanitize=address,undefined -DCREW_TAILSCALE_MAC=1)
clang++ "${flags[@]}" tests/tailscale_mac_test.mm .build/crypto-test.o -framework Foundation -o .build/tail/mac-status
.build/tail/mac-status --local
clang++ "${flags[@]}" -DAPL=1 -DXPLM200 -DXPLM210 -DXPLM300 -DXPLM301 -DXPLM303 -I"$sdk/CHeaders/XPLM" \
  tests/plugin_test.cpp src/tailscale_mac.mm .build/crypto-test.o -framework Foundation -o .build/tail/plugin-real-ts
python3 -B tests/tailscale_pair.py "$@"
.build/tail/plugin-real-ts
