#!/usr/bin/env bash
# Run in the original checkout, after verifying the test build.
set -euo pipefail
cd "$(dirname "$0")/.."
export GH_PAGER=cat
gh="$(command -v gh || true)"
if [[ -z "$gh" ]]; then
  for tool in "$PWD"/.build/gh_*/bin/gh; do
    if [[ -x "$tool" ]]; then gh="$tool"; break; fi
  done
fi
if [[ ! -x "$gh" ]]; then echo "Install GitHub CLI from https://cli.github.com/ first."; exit 1; fi
test -z "$(git status --porcelain)" || { echo "Uncommitted files. Review the checkout first."; exit 1; }
tag=v0.5.0-alpha.1
archive=dist/CrewLink777-$tag.zip
(cd dist && shasum -a 256 -c "../$archive.sha256")
for member in CrewLink777/mac_x64/CrewLink777.xpl CrewLink777/win_x64/CrewLink777.xpl; do
  unzip -p "$archive" "$member" | cmp - "dist/$member"
done
if ! "$gh" auth status --hostname github.com >/dev/null 2>&1; then
  "$gh" auth login --hostname github.com --git-protocol https --web --skip-ssh-key --clipboard=false
fi
owner="$("$gh" api user --jq .login)"
repo="$owner/CrewLink777"
url="https://github.com/$repo.git"
if ! git remote get-url origin >/dev/null 2>&1; then
  "$gh" repo create "$repo" --private --description 'Experimental two-seat shared cockpit for FlightFactor 777 v2 and selected X-Plane aircraft'
  git remote add origin "$url"
fi
test "$(git remote get-url --push origin)" = "$url"
test "$("$gh" repo view "$repo" --json visibility -q .visibility)" = PRIVATE
git -c credential.helper= -c "credential.helper=!\"$gh\" auth git-credential" push -u origin main
sha=$(git rev-parse main)
test "$("$gh" api "repos/$repo/commits/main" --jq .sha)" = "$sha"
if ! "$gh" release view "$tag" -R "$repo" >/dev/null 2>&1; then
  "$gh" release create "$tag" "$archive" "$archive.sha256" -R "$repo" --target "$sha" --prerelease --title "CrewLink 777 $tag" --notes "Offline test build for Windows x64 and macOS Universal. Includes FF 777 v2, selected Laminar aircraft and a partial ToLiss A321 profile. Use matching protocol 7 builds and follow the offline checklist. Live FF and VATSIM operation remain unverified."
fi
"$gh" release view "$tag" -R "$repo" --json url,assets --jq '{url,assets:[.assets[].name]}'
