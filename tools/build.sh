#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
sdk=${XPLANE_SDK:-.build/SDK}
zig=${ZIG:-.build/ziglang/zig}
flags=(-DCREW_FONT_ATLAS -std=c++17 -O2 -Wall -Wextra -Wpedantic -fvisibility=hidden -I"$sdk/CHeaders/XPLM" -DXPLM200 -DXPLM210 -DXPLM300 -DXPLM301 -DXPLM303)
out=dist/CrewLink777
mkdir -p "$out/mac_x64" "$out/win_x64"
if [[ ${1:-all} != win ]]; then
  mkdir -p .build
  clang -std=c99 -O2 -fvisibility=hidden -mmacosx-version-min=11.0 -arch arm64 -arch x86_64 -c third_party/monocypher/monocypher.c -o .build/crypto-mac.o
  clang++ "${flags[@]}" -DAPL=1 -mmacosx-version-min=11.0 -arch arm64 -arch x86_64 -DCREW_TAILSCALE_MAC=1 -bundle src/plugin.cpp src/invite.mm src/tailscale_mac.mm .build/crypto-mac.o -framework AppKit -framework CoreGraphics -framework CoreText -framework CoreFoundation -F"$sdk/Libraries/Mac" -framework XPLM -framework OpenGL -o "$out/mac_x64/CrewLink777.xpl"
  codesign --force --sign - --timestamp=none "$out/mac_x64/CrewLink777.xpl"
  codesign --verify --strict --all-architectures "$out/mac_x64/CrewLink777.xpl"
fi
if [[ ${1:-all} != mac ]]; then
  mkdir -p .build
  "$zig" cc -target x86_64-windows-gnu -std=c99 -O2 -c third_party/monocypher/monocypher.c -o .build/crypto-win.o
  "$zig" c++ -target x86_64-windows-gnu "${flags[@]}" -DIBM=1 -shared -s src/plugin.cpp .build/crypto-win.o "$sdk/Libraries/Win/XPLM_64.lib" -lws2_32 -liphlpapi -lbcrypt -lopengl32 -luser32 -lgdi32 -o "$out/win_x64/CrewLink777.xpl"
  rm -f "$out/win_x64/plugin.lib"
fi
