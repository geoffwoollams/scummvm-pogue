#!/bin/bash
# Build the libraries of upstream/ that the engines use into FOLDER, to be linked in. scripts/build.sh runs it in the container.
# usage: scripts/libraries.sh FOLDER JOBS [TARGET]    TARGET: aarch64-linux-gnu, for that machine
set -euo pipefail
cd "$(dirname "$0")/.."
here=$PWD out=$PWD/$1 jobs=$2 target=${3:-}
work=$out/build
mkdir -p "$work" "$out/log"
export PKG_CONFIG_LIBDIR=$out/lib/pkgconfig PATH=/opt/cargo/bin:$PATH
flags="-O2 -fPIC -ffunction-sections -fdata-sections -ffile-prefix-map=$here/="
more=() host=() cross=
if [ -n "$target" ]; then more=("-DCMAKE_TOOLCHAIN_FILE=$here/docker/aarch64/toolchain.cmake") host=("--host=$target") cross=$target-; fi
logged() { # NAME COMMAND...
    local name=$1; shift
    [ ! -e "$out/log/$name.done" ] || return 0
    echo "$name"
    if ! "$@" > "$out/log/$name.txt" 2>&1; then echo "$name failed:"; tail -40 "$out/log/$name.txt"; exit 1; fi
    touch "$out/log/$name.done"
}
with_cmake() { # NAME SOURCE OPTION...
    local name=$1 source=$2; shift 2
    rm -rf "${work:?}/$name"
    cmake -S "$source" -B "$work/$name" -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_C_FLAGS=$flags" "-DCMAKE_CXX_FLAGS=$flags" "${more[@]}" \
        -DCMAKE_INSTALL_PREFIX="$out" -DCMAKE_INSTALL_LIBDIR=lib -DCMAKE_PREFIX_PATH="$out" "-DCMAKE_FIND_ROOT_PATH=$out;/usr/aarch64-linux-gnu" \
        -DBUILD_SHARED_LIBS=OFF -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DCMAKE_POLICY_VERSION_MINIMUM=3.5 "$@" &&
        nice ninja -j "$jobs" -C "$work/$name" ${only:-install} && ${after:-true} && rm -r "${work:?}/$name"
}
jpeg_installed() { cp "$work/jpeg/libjpeg.a" "$out/lib/" && cp "$work/jpeg/jconfig.h" upstream/libjpeg-turbo/src/{jpeglib,jmorecfg,jerror}.h "$out/include/"; }
empty_folders() { # in place of those of tests and documents that aren't in upstream/
    local each
    for each in $(grep -hoE '[A-Za-z0-9_./+-]+/Makefile' configure.ac configure.in 2> /dev/null | sort -u); do
        [ -e "$each.am" ] || [ -e "$each.in" ] || { mkdir -p "${each%/*}" && : > "$each.am"; }
    done
    [ ! -d doc ] || [ -e doc/Doxyfile.in ] || ! grep -q doc/Doxyfile configure.ac || : > doc/Doxyfile.in
}
with_configure() { # NAME OPTION...    in a copy, as it writes beside the source
    local name=$1; shift
    rm -rf "${work:?}/$name" && cp -r "upstream/$name" "$work/$name" && cd "$work/$name" && mkdir -p m4 && empty_folders && autoreconf -fi &&
        ./configure --prefix="$out" --disable-shared --enable-static "${host[@]}" CFLAGS="$flags" "$@" &&
        nice make -j "$jobs" && make install && cd "$here" && rm -r "${work:?}/$name"
}
zlib() {
    rm -rf "${work:?}/zlib" && cp -r upstream/zlib "$work/zlib" && cd "$work/zlib" && CHOST=$target CFLAGS=$flags ./configure --static --prefix="$out" &&
        nice make -j "$jobs" libz.a && make install && cd "$here" && rm -r "${work:?}/zlib"
}
mikmod() { # (its documents aren't in upstream/)
    rm -rf "$work/mikmod-source" && cp -r upstream/libmikmod/libmikmod "$work/mikmod-source" && mkdir -p "$work/mikmod-source/docs" &&
        : > "$work/mikmod-source/docs/CMakeLists.txt" && with_cmake mikmod "$work/mikmod-source" "$@" && rm -r "$work/mikmod-source"
}
giflib() {
    mkdir -p "$work/giflib" && cd "$work/giflib" && for c in dgif_lib egif_lib gifalloc gif_err gif_hash openbsd-reallocarray; do
        # shellcheck disable=SC2086
        ${cross}gcc -std=gnu99 $flags -c "$here/upstream/giflib/$c.c" -o $c.o || return 1
    done && ${cross}ar rcs "$out/lib/libgif.a" ./*.o && cp "$here/upstream/giflib/gif_lib.h" "$out/include/" && cd "$here"
}
system=/usr/lib/${target:-x86_64-linux-gnu}/pkgconfig:/usr/share/pkgconfig
mkdir -p "$out/lib" "$out/include"
# with the system's own for the desktop and sound, which are only looked at here and opened where they are when it runs
PKG_CONFIG_LIBDIR=$system logged sdl with_cmake sdl build/SDL3 -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF -DSDL_CAMERA=OFF -DSDL_GPU=OFF -DSDL_RENDER=OFF
for each in 'SDL_X11 ' 'SDL_WAYLAND ' 'SDL_PULSEAUDIO ' 'SDL_PIPEWIRE ' 'SDL_ALSA ' 'SDL_LIBUDEV ' 'SDL_DBUS '; do
    grep -qE "^--   $each.*: ON" "$out/log/sdl.txt" || { echo "SDL was built without $each" >&2; rm -f "$out/log/sdl.done"; exit 1; }
done
logged zlib zlib
logged libpng with_cmake libpng upstream/libpng -DPNG_SHARED=OFF -DPNG_TESTS=OFF -DPNG_TOOLS=OFF
# (its install wants the documents)
only=jpeg-static after=jpeg_installed logged jpeg with_cmake jpeg upstream/libjpeg-turbo -DENABLE_SHARED=OFF -DWITH_TURBOJPEG=OFF -DWITH_TOOLS=OFF -DWITH_TESTS=OFF
logged giflib giflib
logged freetype with_cmake freetype upstream/freetype -DFT_DISABLE_HARFBUZZ=ON -DFT_DISABLE_BROTLI=ON -DFT_DISABLE_BZIP2=ON -DFT_REQUIRE_ZLIB=ON -DFT_REQUIRE_PNG=ON
logged fribidi with_configure fribidi --disable-deprecated
logged ogg with_cmake ogg upstream/ogg -DBUILD_TESTING=OFF -DINSTALL_DOCS=OFF
logged vorbis with_cmake vorbis upstream/vorbis -DBUILD_TESTING=OFF
logged theora with_configure theora --disable-examples --disable-encode --disable-spec --disable-doc --with-ogg="$out"
logged flac with_cmake flac upstream/flac -DBUILD_CXXLIBS=OFF -DBUILD_PROGRAMS=OFF -DBUILD_EXAMPLES=OFF -DBUILD_TESTING=OFF -DBUILD_DOCS=OFF -DINSTALL_MANPAGES=OFF
logged libmad with_cmake libmad upstream/libmad -DEXAMPLE=OFF
logged mikmod mikmod -DENABLE_SHARED=OFF -DENABLE_STATIC=ON -DENABLE_DOC=OFF -DENABLE_PULSE=OFF -DENABLE_ALSA=OFF -DENABLE_OSS=OFF -DENABLE_PIPE=OFF
logged a52dec with_configure a52dec --disable-oss
logged libmpeg2 with_configure libmpeg2 --disable-sdl --without-x
logged fluidsynth with_cmake fluidsynth upstream/fluidsynth -Dosal=cpp11 -Denable-floats=ON -Denable-alsa=OFF -Denable-aufile=OFF -Denable-dbus=OFF \
    -Denable-ipv6=OFF -Denable-jack=OFF -Denable-ladspa=OFF -Denable-libinstpatch=OFF -Denable-libsndfile=OFF -Denable-midishare=OFF -Denable-network=OFF \
    -Denable-openmp=OFF -Denable-oss=OFF -Denable-pipewire=OFF -Denable-portaudio=OFF -Denable-pulseaudio=OFF -Denable-readline=OFF -Denable-sdl3=OFF \
    -Denable-systemd=OFF -Denable-threads=OFF -Denable-native-dls=OFF -DDEFAULT_SOUNDFONT=/usr/share/soundfonts/default.sf2
# all of it is linked in, so whoever uses one has to be told of what that one uses
rm -f "$out"/lib/*.la
for each in "$out"/lib/pkgconfig/*.pc; do
    [ -L "$each" ] || awk -F: '
        /^(Libs|Requires)(\.private)?:/ { kind = $1; sub(/\.private/, "", kind); sub(/^[^:]*:/, ""); all[kind] = all[kind] " " $0; next }
        { print } END { for (kind in all) print kind ":" all[kind] }' "$each" > "$each.new" && { [ -L "$each" ] || mv "$each.new" "$each"; }
done
