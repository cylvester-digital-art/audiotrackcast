#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
#
# Builds the macOS plug-ins (VST3 + AU, universal: Apple Silicon + Intel),
# runs the self-test, and copies the plug-ins into builds/macOS/ so they can
# be committed. Run it after changing the plugin; see docs/releasing.md.
#
#   scripts/build-macos.sh
#
# Needs CMake 3.22+ and Apple's command line tools (or Xcode). If Xcode is
# installed but its licence is not accepted, run with
#   DEVELOPER_DIR=/Library/Developer/CommandLineTools scripts/build-macos.sh
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
build="$root/plugin/build-dist"
out="$root/builds/macOS"
artefacts="$build/AudioTrackCast_artefacts/Release"

cmake -S "$root/plugin" -B "$build" -DCMAKE_BUILD_TYPE=Release -DAUDIOTRACKCAST_COPY_AFTER_BUILD=OFF
cmake --build "$build" --config Release --parallel \
    --target AudioTrackCast_VST3 AudioTrackCast_AU AudioTrackCastCli

echo "== Self-test"
"$build/AudioTrackCastCli_artefacts/Release/AudioTrackCastCli" --selftest

echo "== Copying to builds/macOS"
mkdir -p "$out"
rm -rf "$out/AudioTrackCast.vst3" "$out/AudioTrackCast.component"
ditto "$artefacts/VST3/AudioTrackCast.vst3" "$out/AudioTrackCast.vst3"
ditto "$artefacts/AU/AudioTrackCast.component" "$out/AudioTrackCast.component"

echo "== Checking"
for bundle in "$out/AudioTrackCast.vst3" "$out/AudioTrackCast.component"; do
    binary="$bundle/Contents/MacOS/AudioTrackCast"
    archs=$(lipo -archs "$binary")
    [[ "$archs" == *arm64* && "$archs" == *x86_64* ]] || { echo "Not universal: $binary ($archs)"; exit 1; }
    codesign --verify "$bundle"
    # The binaries must not contain the build machine's home folder.
    if strings -a "$binary" | grep -qF "$HOME"; then
        echo "Found '$HOME' in $binary. Remove it before committing."; exit 1
    fi
    echo "ok  $(basename "$bundle")  ($archs)"
done

version=$(sed -n 's/^project(AudioTrackCast VERSION \([0-9.]*\).*/\1/p' "$root/plugin/CMakeLists.txt")
commit=$(git -C "$root" rev-parse --short HEAD 2>/dev/null || echo unknown)
printf 'version=%s\nsource-commit=%s\nbuilt=%s\nmacos-minimum=11.0\n' \
    "$version" "$commit" "$(date -u +%Y-%m-%d)" > "$out/BUILD-INFO.txt"
echo "Done: builds/macOS (version $version, from commit $commit)"
