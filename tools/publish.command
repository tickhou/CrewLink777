#!/usr/bin/env bash
# Explicit first release only. No force pushes or replacement uploads.
set -euo pipefail
cd "$(dirname "$0")/.."
tag=v0.17.0-alpha.1
release="${CREW_RELEASE_DIR:-dist/release}"
if [[ ${1:-} != --check && ${1:-} != --publish ]]; then
    echo 'Use --check for local verification or --publish OWNER for a new public repository.'
    exit 2
fi
test "$(git branch --show-current)" = main
test -z "$(git status --porcelain)" || { echo 'Uncommitted work. Review the checkout first.'; exit 1; }
sha=$(git rev-parse HEAD)
python3 tools/release_assets.py check "$release"
if [[ "$1" == --check ]]; then exit 0; fi
owner="${2:?Pass the intended GitHub login}"
[[ "$owner" =~ ^[a-zA-Z0-9-]+$ ]] || exit 2
export GH_HOST=github.com GH_PAGER=cat GH_PROMPT_DISABLED=1
gh="${CREW_GH:-$(command -v gh || true)}"
test -x "$gh" || { echo 'GitHub CLI required.'; exit 1; }
test "$("$gh" api user --jq .login)" = "$owner"
repo="$owner/CrewLink777"
url="https://github.com/$repo.git"
if ! git remote get-url origin >/dev/null 2>&1; then
    "$gh" repo create "$repo" --public --description 'Shared cockpit plugin for X-Plane and a browser FO station for FlightFactor 777 v2. Experimental offline testing on macOS and Windows.'
    git remote add origin "$url"
    git config --local crewlink.created "$repo"
fi
test "$(git config --local --get crewlink.created)" = "$repo"
test "$(git remote get-url --push origin)" = "$url"
test "$("$gh" api "repos/$repo" --jq '.visibility')" = public
export CREW_GH="$gh"
git -c credential.helper= -c 'credential.helper=!"$CREW_GH" auth git-credential' push -u origin main
test "$("$gh" api "repos/$repo/commits/main" --jq .sha)" = "$sha"
assets=()
while read -r hash name; do assets+=("$release/$name"); done < "$release/SHA256SUMS"
"$gh" release create "$tag" -R "$repo" --target "$sha" --prerelease \
    --title "CrewLink 777 $tag · Offline ground testing" --notes-file CHANGELOG.md \
    "$release/SHA256SUMS" "${assets[@]}"
"$gh" release view "$tag" -R "$repo" --json url,assets --jq '{url,assets:[.assets[].name]}'
