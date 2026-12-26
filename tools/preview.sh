#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
sdk=${XPLANE_SDK:-.build/SDK}
mkdir -p .build dist
flags=(-std=c++17 -DCREW_PREVIEW -DCREW_FONT_ATLAS -DAPL=1 -DXPLM200 -DXPLM210 -DXPLM300 -DXPLM301 -DXPLM303 -I"$sdk/CHeaders/XPLM")
archName=${PREVIEW_ARCH:-$(uname -m)}
clang -arch "$archName" -std=c99 -c third_party/monocypher/monocypher.c -o .build/preview-crypto.o
clang++ -arch "$archName" -g "${flags[@]}" tests/plugin_test.cpp .build/preview-crypto.o -o .build/panel-preview $(pkg-config --cflags --libs cairo) -framework CoreText -framework CoreGraphics -framework CoreFoundation
.build/panel-preview
