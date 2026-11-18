#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
#
# Refreshes builds/ with the plug-ins built by GitHub Actions (workflow
# "Plugin"): the macOS VST3 + Audio Unit (universal) and the Windows VST3,
# both from the same source commit. Run it on a Mac with the GitHub CLI
# (`gh`) logged in. See docs/releasing.md.
#
#   scripts/fetch-builds.sh            latest successful run on this branch
#   scripts/fetch-builds.sh <run-id>   a specific run
#
# The builds come from GitHub Actions rather than from your own computer, so
# both platforms match and no local folder paths (which contain your user
# name) end up in the binaries.
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
branch=$(git -C "$root" rev-parse --abbrev-ref HEAD)

run=${1:-}
if [[ -z "$run" ]]; then
    run=$(gh run list --workflow plugin.yml --branch "$branch" --status success --limit 1 \
        --json databaseId --jq '.[0].databaseId // empty')
fi
[[ -n "$run" ]] || { echo "No successful 'Plugin' workflow run on $branch yet. Push the source and wait for it."; exit 1; }
commit=$(gh run view "$run" --json headSha --jq '.headSha[0:7]')
version=$(git -C "$root" show "$commit:plugin/CMakeLists.txt" | sed -n 's/^project(AudioTrackCast VERSION \([0-9.]*\).*/\1/p')

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
echo "== Downloading run $run (commit $commit, version $version)"
gh run download "$run" --name AudioTrackCast-macOS --dir "$tmp/macOS-zip"
gh run download "$run" --name AudioTrackCast-Windows --dir "$tmp/Windows-zip"
ditto -x -k "$tmp"/macOS-zip/*.zip "$tmp/macOS"
ditto -x -k "$tmp"/Windows-zip/*.zip "$tmp/Windows"

find_bundle() { find "$1" -type d -name "$2" -prune | head -1; }
mac_vst=$(find_bundle "$tmp/macOS" AudioTrackCast.vst3)
mac_au=$(find_bundle "$tmp/macOS" AudioTrackCast.component)
win_vst=$(find_bundle "$tmp/Windows" AudioTrackCast.vst3)
win_dll="$win_vst/Contents/x86_64-win/AudioTrackCast.vst3"
[[ -d "$mac_vst" && -d "$mac_au" && -f "$win_dll" ]] || { echo "Unexpected archive layout"; exit 1; }

echo "== Checking"
for bundle in "$mac_vst" "$mac_au"; do
    archs=$(lipo -archs "$bundle/Contents/MacOS/AudioTrackCast")
    [[ "$archs" == *arm64* && "$archs" == *x86_64* ]] || { echo "Not universal: $bundle ($archs)"; exit 1; }
    # Seal the whole bundle with an ad-hoc signature (no developer certificate).
    codesign --force --sign - --timestamp=none "$bundle"
    codesign --verify --strict "$bundle"
    echo "ok  macOS/$(basename "$bundle")  ($archs, ad-hoc signed)"
done
echo "ok  Windows/AudioTrackCast.vst3"

# No home folder paths in the binaries, except GitHub's build machines.
for binary in "$mac_vst/Contents/MacOS/AudioTrackCast" "$mac_au/Contents/MacOS/AudioTrackCast" "$win_dll"; do
    found=$(strings -a "$binary" | grep -E '/Users/[^/ ]+/|[A-Za-z]:\\Users\\' \
        | grep -vE '/Users/(runner|SH)/|\\Users\\runneradmin\\' || true)
    if [[ -n "$found" ]]; then
        echo "Personal folder path in $binary:"; echo "$found" | head -3; exit 1
    fi
done
echo "ok  no personal folder paths"

echo "== Copying into builds/"
rm -rf "$root/builds/macOS" "$root/builds/Windows"
mkdir -p "$root/builds/macOS" "$root/builds/Windows"
ditto "$mac_vst" "$root/builds/macOS/AudioTrackCast.vst3"
ditto "$mac_au" "$root/builds/macOS/AudioTrackCast.component"
ditto "$win_vst" "$root/builds/Windows/AudioTrackCast.vst3"
for platform in macOS Windows; do
    printf 'version=%s\nsource-commit=%s\nbuilt=%s\nbuilt-by=GitHub Actions run %s\n' \
        "$version" "$commit" "$(date -u +%Y-%m-%d)" "$run" > "$root/builds/$platform/BUILD-INFO.txt"
done
echo "Done: builds/ holds version $version from commit $commit."
