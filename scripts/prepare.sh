#!/bin/bash
# Lay a copy of upstream/scummvm into build/, with patches/ over it and src/ in it, and one of upstream/SDL3. Changes made there are lost.
# scripts/build.sh does this.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p build
if [ ! -e build/prepared ] || [ -n "$(find patches upstream.txt scripts/prepare.sh -newer build/prepared)" ]; then
    new=$(mktemp -d "$PWD/build/prepare.XXXXXX")
    trap 'rm -rf "${new:?}"' EXIT
    cp -r upstream/scummvm "$new/"
    for p in patches/scummvm/*.patch; do
        echo "== $p"
        # (as in a folder of its own: git apply passes over files outside the repository it is in without a word)
        GIT_CEILING_DIRECTORIES=$PWD/build git -C "$new/scummvm" apply --whitespace=nowarn "$PWD/$p"
    done
    mkdir -p "$new/scummvm/backends/platform"
    # only files that changed, so that what is built from the others stays
    rsync -rlc --delete --chmod=D755 --executability --exclude=/backends/platform/pogue --exclude=/graphics/fonts/amigafont.cpp "$new/scummvm/" build/scummvm/
    cp -r upstream/SDL3 "$new/"
    for p in patches/SDL3/*.patch; do
        echo "== $p"
        GIT_CEILING_DIRECTORIES=$PWD/build git -C "$new/SDL3" apply --whitespace=nowarn "$PWD/$p"
    done
    rsync -rlEc --delete "$new/SDL3/" build/SDL3/
    touch build/prepared
fi
mkdir -p build/scummvm/backends/platform/pogue
rsync -rlc --delete --exclude=/amigafont.cpp --exclude=/shaders src/ upstream/pogue-overlay/{sdl3/pogue_overlay_sdl3,controllers/pogue_controllers,update/pogue_update}.[ch] \
    upstream/pogue-overlay/update/{zstddeclib.c,tweetnacl.[ch]} upstream/pogue-overlay/examples/pogue_overlay_gl.[ch] upstream/pogue-overlay/include/pogue_overlay.h build/scummvm/backends/platform/pogue/
rsync -c src/amigafont.cpp build/scummvm/graphics/fonts/
