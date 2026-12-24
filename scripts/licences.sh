#!/bin/bash
# Print the licences of everything linked into scummvm-pogue or shipped beside it: a release's THIRD-PARTY.
# usage: scripts/licences.sh TAG    after scripts/build.sh. Fails if one is missing.
# Adding a library: a line that shows its licence below, and its name in "known".
set -euo pipefail
cd "$(dirname "$0")/.."
tag=$1 vm=upstream/scummvm up=upstream
show() { # NAME < TEXT
    local text; text=$(cat)
    [ -n "$text" ] || { echo "nothing to show for $1" >&2; exit 1; }
    printf '\n======== %s\n\n%s\n' "$1" "$text"
}
from() { # FOLDER FILE...: each file whole
    local folder=$1 each; shift
    for each; do show "${folder#upstream/}: $each" < "$folder/$each"; done
}
echo "What is in scummvm-pogue besides its own code, and the licences it comes under. scummvm-pogue is under the GNU General Public
License, version 3 or later (LICENSE), as is ScummVM, whose engines it runs. Its own work has an attribution that must be kept
(NOTICE). The source of all of it, as it is built here, is scummvm-pogue-source.tar.xz in the same release, and
https://github.com/geoffwoollams/scummvm-pogue at $tag."
printf '\n======== ScummVM\n\nhttps://www.scummvm.org, under the GNU General Public License, version 3 or later (LICENSE). By:\n\n'
cat $vm/COPYRIGHT
printf '\nIts data files (data/, but for soundfont.sf2 and shaders.dat) are under the same licence, except for the fonts below.\n'
echo "The font files in data/fonts.dat and data/fonts-cjk.dat are under the licences below: Go Mono under the BSD licence, Liberation, Noto and
Source Code Variable under the SIL Open Font License, MS Sans Serif and System (Wine's own fonts of these names, by Huw D M Davies and
Dmitry Timoshkov) under the GNU Lesser General Public License, version 2.1 or later." | show "Fonts"
unzip -p $vm/dists/engine-data/fonts.dat README | show "Fonts: README"
show "VL Gothic" < licences/VL-Gothic.txt
from $vm LICENSES/COPYING.OFL LICENSES/COPYING.BSD LICENSES/COPYING.Apache LICENSES/COPYING.LGPL LICENSES/COPYING.MIT LICENSES/COPYING.ISC \
    LICENSES/COPYING.BSL LICENSES/COPYING.MPL LICENSES/COPYING.GLAD LICENSES/COPYING.LUA LICENSES/COPYING.MKV LICENSES/COPYING.TINYGL \
    LICENSES/CatharonLicense.txt common/lua/COPYRIGHT audio/soundfont/VGMTrans_LICENSE.txt graphics/tinygl/LICENSE graphics/nanosvg/LICENSE.txt \
    video/mkv/LICENSE.TXT graphics/mactoolbox/siphash/LICENSE_CC0 backends/networking/enet/source/LICENSE engines/crab/rapidxml/license.txt
[ ! -e $vm/devtools/create_ultima8/Vera_copyright.txt ] || from $vm devtools/create_ultima8/Vera_copyright.txt
python3 -I scripts/notices.py $vm | show "ScummVM: notices in its source"

from $up/generaluser-gs documentation/LICENSE.txt
scripts/sdl-licences.sh $up/SDL3
from $up/zlib LICENSE
from $up/libpng LICENSE
from $up/libjpeg-turbo LICENSE.md README.ijg
from $up/giflib COPYING
echo "Portions of this software are copyright (C) The FreeType Project (https://freetype.org). All rights reserved." | show "FreeType"
from $up/freetype LICENSE.TXT docs/FTL.TXT src/bdf/README src/pcf/README
printf 'FriBidi, liba52, libmad, libmpeg2 (under the GNU General Public License, version 2 or later, but FriBidi) and FluidSynth: the licence texts follow.\n' | show "Libraries"
from $up/fribidi COPYING
from $up/ogg COPYING
from $up/vorbis COPYING
from $up/theora COPYING LICENSE
from $up/flac COPYING.Xiph
from $up/libmad COPYING COPYRIGHT
from $up/libmikmod libmikmod/COPYING.LESSER
from $up/a52dec COPYING AUTHORS
from $up/libmpeg2 AUTHORS
from $up/fluidsynth LICENSE AUTHORS
from $up/fluidsynth/gcem LICENSE NOTICE.txt
from $up/pogue-overlay THIRD-PARTY.md COPYING.LIB NOTICE
docker run --rm --init --network none scummvm-pogue-build cat /usr/share/doc/libstdc++-11-dev/copyright | show "libstdc++: copyright"

# everything in upstream/ is shown above
known=' a52dec crates flac fluidsynth freetype fribidi generaluser-gs giflib libjpeg-turbo libmad libmikmod libmpeg2 libpng ogg pogue-overlay scummvm SDL3 theora vorbis zlib '
for d in upstream/*/; do d=$(basename "$d"); [[ $known == *" $d "* ]] || { echo "no licence listed for $d" >&2; exit 1; }; done
# pogue-overlay has the crates' licences
for c in upstream/crates/*/; do
    c=$(basename "$c")
    grep -qF "| ${c%-*} | ${c##*-} |" upstream/pogue-overlay/THIRD-PARTY.md || { echo "no licence listed for the crate $c" >&2; exit 1; }
done
if grep -rIlE 'CC[- ]BY-NC|NonCommercial' upstream >&2; then echo "code under a licence the GPL doesn't allow" >&2; exit 1; fi
