#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
tag=v0.6.0-alpha.1
apple=CrewLink777/mac_x64/CrewLink777.xpl
windows=CrewLink777/win_x64/CrewLink777.xpl
codesign --verify --strict --all-architectures "dist/$apple"
lipo "dist/$apple" -verify_arch arm64 x86_64
file "dist/$windows" | grep -q 'PE32+.*x86-64'
mkdir -p dist/docs
cp README.md dist/
cp third_party/monocypher/LICENCE.md dist/docs/Monocypher-LICENCE.md
cp docs/{zh-Hant,aircraft,privacy,compatibility-research,verification,build}.md dist/docs/
cd dist
archive="CrewLink777-$tag.zip"
if test -f "$archive"; then rm "$archive"; fi
extras=()
if [[ -f CrewLink777-QuickStart.html ]]; then extras+=(CrewLink777-QuickStart.html); fi
COPYFILE_DISABLE=1 zip -q -X "$archive" "$apple" "$windows" README.md docs/{zh-Hant,aircraft,privacy,compatibility-research,verification,build,Monocypher-LICENCE}.md ${extras[@]+"${extras[@]}"}
unzip -t "$archive"
shasum -a 256 "$archive" > "$archive.sha256"
