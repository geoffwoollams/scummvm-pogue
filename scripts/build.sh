#!/bin/bash
# Build dist/scummvm-pogue/ (x86-64) and dist/aarch64/scummvm-pogue/ (ARM64) in containers (docker/), so they run on glibc 2.35 and later:
# the program, and data/ with what the engines read. The source is all here (upstream.txt): only the containers' own packages are
# downloaded, once.
# usage: scripts/build.sh [--x86_64 | --aarch64]
# JOBS=4 for a computer that is busy.
set -euo pipefail
cd "$(dirname "$0")/.."
machines='x86_64 aarch64'
for option; do
    case $option in
        --x86_64 | --aarch64) machines=${option#--} ;;
        *) sed -n 2,7p "$0" >&2; exit 2 ;;
    esac
done
jobs=${JOBS:-$(nproc)}
version=$(cat VERSION 2>/dev/null || git describe --tags --always --dirty 2>/dev/null || echo dev)
scripts/prepare.sh
# an image is made again when its Dockerfile, or the image it starts from, is newer
image() { # NAME FOLDER STAMP OLDER-THAN...
    local name=$1 folder=$2 stamp=$3 each; shift 3
    if docker image inspect "$name" > /dev/null 2>&1 && [ -e "$stamp" ]; then
        for each; do [ "$each" -nt "$stamp" ] && break; each=; done
        [ -n "$each" ] || return 0
    fi
    docker build -q -t "$name" "$folder" > /dev/null && touch "$stamp"
}
image scummvm-pogue-build docker build/image docker/Dockerfile
mkdir -p build/cargo
printf '[source.crates-io]\nreplace-with = "upstream"\n[source.upstream]\ndirectory = "%s"\n' "$PWD/upstream/crates" > build/cargo/config.toml
libraries=$(sed '/^scummvm /,/^[^[:space:]#]/{/^scummvm /d;/^[[:space:]]/d}' upstream.txt | cat - scripts/libraries.sh patches/SDL3/*.patch | sha256sum | cut -c1-12)
inside() { # IMAGE COMMANDS
    docker run --rm --init --network none -u "$(id -u):$(id -g)" -e HOME=/tmp -e CARGO_HOME="$PWD/build/cargo" -e CARGO_NET_OFFLINE=true \
        -e CARGO_BUILD_JOBS="$jobs" -e RUSTFLAGS="--remap-path-prefix=$PWD/=" -v "$PWD:$PWD" -v "$PWD/upstream:$PWD/upstream:ro" -w "$PWD" "$1" bash -euo pipefail -c "$2"
}
for machine in $machines; do
    if [ "$machine" = x86_64 ]; then
        name=scummvm-pogue-build to=dist/scummvm-pogue target= tool= cargo=
    else
        name=scummvm-pogue-build-aarch64 to=dist/aarch64/scummvm-pogue target=aarch64-linux-gnu tool=aarch64-linux-gnu- cargo=aarch64-unknown-linux-gnu
        image $name docker/aarch64 build/image-aarch64 docker/aarch64/Dockerfile build/image
    fi
    out=$PWD/build/$machine lib=${LIBRARIES:-build/libraries-$machine-$libraries}
    mkdir -p "$out"
    inside $name "
    export PATH=/opt/cargo/bin:\$PATH
    scripts/libraries.sh $lib $jobs $target
    CARGO_TARGET_AARCH64_UNKNOWN_LINUX_GNU_LINKER=${tool}gcc nice cargo build -q --locked --release --lib ${cargo:+--target $cargo} \
        --manifest-path upstream/pogue-overlay/core/Cargo.toml --target-dir $out/cargo
    cp $out/cargo/$cargo/release/libpogue_overlay.a $PWD/$lib/lib/
    cd $out
    export PKG_CONFIG_LIBDIR=$PWD/$lib/lib/pkgconfig
    if ! grep -qs '$PWD/$lib/' config.mk || [ $PWD/scripts/build.sh -nt config.mk ] || [ $PWD/build/prepared -nt config.mk ]; then
        CXX=${tool}g++ CXXFLAGS='-I$PWD/$lib/include -ffile-prefix-map=$PWD/= -ffunction-sections -fdata-sections' LDFLAGS='-L$PWD/$lib/lib -static-libstdc++ -static-libgcc -Wl,--gc-sections -Wl,-z,relro,-z,now' ../scummvm/configure ${target:+--host=$target} --backend=pogue \
            --enable-release --disable-debug --enable-optimizations --enable-vkeybd \
            --opengl-mode=gl --disable-tts --disable-updates --disable-cloud --disable-libcurl --disable-sdlnet --disable-eventrecorder \
            --disable-imgui --disable-alsa --disable-seq-midi --disable-sndio --disable-timidity --disable-discord --disable-gtk --disable-system-dialogs \
            --enable-enet --enable-fluidsynth --enable-mt32emu --enable-freetype2 --enable-fribidi --enable-mikmod --enable-a52 --enable-mpeg2 --disable-system-printing --with-mikmod-prefix=$PWD/$lib \
            > configure.log 2>&1 || { tail -40 configure.log; exit 1; }
        touch config.mk
    fi
    grep -q '\"$version\"' version-pogue.h 2> /dev/null || echo '#define SCUMMVM_POGUE_VERSION \"$version\"' > version-pogue.h
    nice make -k -j $jobs CC=${tool}gcc scummvm > make.log 2>&1 || { grep -m 40 -E ' error: |undefined reference|^make' make.log; tail -15 make.log; exit 1; }
    ${tool}strip -o $out/scummvm-pogue scummvm"
    ! grep -qaF "$PWD" "$out/scummvm-pogue" || { echo "the program has the name of this folder in it" >&2; exit 1; }
    # what the engines read
    rm -rf "${to:?}"; mkdir -p "$to/data"
    cp "$out/scummvm-pogue" "$to/"
    cp build/scummvm/dists/engine-data/*.{dat,cpt,tbl,zip,lab} build/scummvm/dists/pred.dic build/scummvm/gui/themes/{translations.dat,scummremastered.zip} \
        build/scummvm/backends/vkeybd/packs/vkeybd_default.zip "$to/data/"
    cp -r build/scummvm/dists/engine-data/patches "$to/data/"
    cp upstream/generaluser-gs/GeneralUser-GS.sf2 "$to/data/soundfont.sf2"
    (cd src/shaders && TZ=UTC zip -qX "$OLDPWD/$to/data/shaders.dat" ./*)
    du -sh "$to"
done
