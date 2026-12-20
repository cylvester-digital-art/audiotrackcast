#!/usr/bin/env bash
# Checks that the macOS plug-in binaries export only their entry points
# (plugin/cmake/exports-*.txt). Anything else, above all weak symbols of the
# bundled libraries, could be merged by dyld with another plug-in's copy and
# crash the DAW (CHANGELOG 0.2.1).
#
#   scripts/check-exports.sh <folder with AudioTrackCast.vst3 / .component>
set -euo pipefail

dir=${1:?usage: check-exports.sh <folder>}
root=$(cd "$(dirname "$0")/.." && pwd)
status=0

check() { # bundle, export list
    local bin="$1/Contents/MacOS/AudioTrackCast" list=$2 arch want got
    [ -f "$bin" ] || { echo "missing: $bin"; status=1; return; }
    want=$(grep -v '^#' "$list" | grep . | sort)
    for arch in $(lipo -archs "$bin"); do
        got=$(nm -gUj -arch "$arch" "$bin" | sort)
        if [ "$got" = "$want" ]; then
            echo "ok   $(basename "$1") $arch: $(echo "$got" | tr '\n' ' ')"
        else
            echo "FAIL $(basename "$1") $arch exports $(echo "$got" | wc -l | tr -d ' ') symbols, expected:" $want
            echo "$got" | grep -vxF "$want" | head -20
            status=1
        fi
    done
}

vst=$(find "$dir" -type d -name AudioTrackCast.vst3 -prune | head -1)
au=$(find "$dir" -type d -name AudioTrackCast.component -prune | head -1)
[ -n "$vst" ] && check "$vst" "$root/plugin/cmake/exports-vst3.txt" || { echo "no AudioTrackCast.vst3 in $dir"; status=1; }
[ -n "$au" ] && check "$au" "$root/plugin/cmake/exports-au.txt" || { echo "no AudioTrackCast.component in $dir"; status=1; }
exit $status
