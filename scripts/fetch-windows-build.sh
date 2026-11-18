#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
#
# Downloads the Windows VST3 built by GitHub Actions (workflow "Plugin") and
# copies it into builds/Windows/. Needs the GitHub CLI (`gh`), logged in.
#
#   scripts/fetch-windows-build.sh            latest successful run on this branch
#   scripts/fetch-windows-build.sh <run-id>   a specific run
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
out="$root/builds/Windows"
branch=$(git -C "$root" rev-parse --abbrev-ref HEAD)

run=${1:-}
if [[ -z "$run" ]]; then
    run=$(gh run list --workflow plugin.yml --branch "$branch" --status success --limit 1 \
        --json databaseId --jq '.[0].databaseId // empty')
fi
[[ -n "$run" ]] || { echo "No successful 'Plugin' workflow run on $branch yet. Push the source and wait for it."; exit 1; }
commit=$(gh run view "$run" --json headSha --jq '.headSha[0:7]')

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
echo "== Downloading the Windows build of run $run (commit $commit)"
gh run download "$run" --name AudioTrackCast-Windows --dir "$tmp/zip"
unzip -q "$tmp"/zip/*.zip -d "$tmp/unzipped"
vst=$(find "$tmp/unzipped" -type d -name AudioTrackCast.vst3 -prune | head -1)
[[ -f "$vst/Contents/x86_64-win/AudioTrackCast.vst3" ]] || { echo "Unexpected archive layout"; exit 1; }

mkdir -p "$out"
rm -rf "$out/AudioTrackCast.vst3"
cp -R "$vst" "$out/AudioTrackCast.vst3"

version=$(sed -n 's/^project(AudioTrackCast VERSION \([0-9.]*\).*/\1/p' "$root/plugin/CMakeLists.txt")
printf 'version=%s\nsource-commit=%s\nbuilt=%s\nbuilt-by=GitHub Actions run %s\n' \
    "$version" "$commit" "$(date -u +%Y-%m-%d)" "$run" > "$out/BUILD-INFO.txt"
echo "Done: builds/Windows (version $version, from commit $commit)"
