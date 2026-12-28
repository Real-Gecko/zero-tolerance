#!/bin/sh
# Gets the Nuked-SC55 emulator (GPL v2 or later, (C) nukeykt) into
# third_party/nuked-sc55. It is not part of this repository; with it present,
# the build includes SC-55 sound, and the resulting program falls under the GPL.
set -e
cd "$(dirname "$0")/.."
dir=third_party/nuked-sc55
[ -d "$dir/.git" ] || git clone https://github.com/nukeykt/Nuked-SC55 "$dir"
git -C "$dir" checkout -q 0410d61
echo "Nuked-SC55 ready in $dir. To include it: cmake -S . -B build && make"
