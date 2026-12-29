#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
apple=dist/CrewLink777/mac_x64/CrewLink777.xpl
windows=dist/CrewLink777/win_x64/CrewLink777.xpl
codesign --verify --strict --all-architectures "$apple"
lipo "$apple" -verify_arch arm64 x86_64
file "$windows" | grep -q 'PE32+.*x86-64'
python3 tools/package_release.py
python3 tools/fo-station.py --package
