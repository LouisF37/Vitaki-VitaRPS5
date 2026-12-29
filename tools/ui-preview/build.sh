#!/usr/bin/env bash
# Builds the menus of VitaPlay for a PC, to look at the screens and to walk through them without a Vita.
#
#   ./tools/ui-preview/build.sh            then: build-ui-preview/preview <scenario> <folder> [consoles]
#
# The screens are the app's own code (vita/src/ui); vita2d is drawn by vita2d_shim.c, the buttons and the
# clock come from preview.c, and what needs a network or a console is replaced by a stub. The assets are
# those the VPK holds (the FILE lines of vita/CMakeLists.txt), so a picture missing from it is missed here.
# Needs gcc, libpng, freetype and python3. The headers of the Vita's system are fetched once.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
HERE="$ROOT/tools/ui-preview"
export OUT="$ROOT/build-ui-preview"
HEADERS_COMMIT=c00157c2abd6dfa05c126e7f2f4efb29e8431ba6
VITA2D_COMMIT=a8f15ab09d5233f0a4e4ad0e8f6ade0da888cbed
mkdir -p "$OUT/obj" "$OUT/deps"

fetch() { # folder, address, commit
    [ -d "$OUT/deps/$1/.git" ] && [ "$(git -C "$OUT/deps/$1" rev-parse HEAD)" = "$3" ] && return
    rm -rf "${OUT:?}/deps/$1"
    git init -q "$OUT/deps/$1"
    git -C "$OUT/deps/$1" fetch -q --depth 1 "$2" "$3"
    git -C "$OUT/deps/$1" checkout -q FETCH_HEAD
}
fetch vita-headers https://github.com/vitasdk/vita-headers.git "$HEADERS_COMMIT"
fetch libvita2d https://github.com/xerpi/libvita2d.git "$VITA2D_COMMIT"
V2D="$OUT/deps/libvita2d/libvita2d"
git -C "$ROOT" submodule update --init vita/third_party/tomlc99 2>/dev/null || true

SAN="-fsanitize=address,undefined -fno-sanitize=alignment,shift -fno-omit-frame-pointer"
export CFLAGS="-O1 -g -std=gnu11 -w $SAN -include stddef.h -include stdbool.h -D__vita__ -D__PSVITA__ \
 -DVITA=1 -DCHIAKI_IS_VITA=1 -DCHIAKI_VERSION=\"preview\" -DVITARPS5_DEBUG_TOOLS=0 \
 -I$OUT/deps/vita-headers/include -I$V2D/include -I$ROOT/vita/include -I$ROOT/vita/src \
 -I$ROOT/lib/include -I$ROOT/vita/third_party $(pkg-config --cflags freetype2 libpng) \
 -idirafter $ROOT/third-party/libvita2d/include"

one() {
    gcc $CFLAGS -c "$1" -o "$OUT/obj/$(echo "${1#"$ROOT"/}" | tr '/' '_' | sed 's/\.c$/.o/')"
}
export -f one
export ROOT
rm -f "$OUT"/obj/*
cd "$ROOT"
# main.c, the network parts and what needs Opus are left out: stubs answer for them.
{
    ls vita/src/*.c vita/src/ui/*.c |
        grep -v -E '/(main|mic|audio_light|psn_auth|vita_dns|log_server|update_check|vita_radio|vita_battery|debug_[a-z_]+|input_test_click|ui_draw_stats|low_delay_stub)\.c$'
    echo vita/third_party/qrcodegen/qrcodegen.c
    echo vita/third_party/tomlc99/toml.c
    echo lib/src/base64.c
    echo lib/src/log.c
    echo tools/ui-preview/preview.c
    echo tools/ui-preview/sdk_shim.c
} | xargs -P "$(nproc)" -I{} bash -c 'one "$ROOT/{}"'
# The painting is ours and heavy: fast, and without the checks.
gcc ${CFLAGS/$SAN/} -O3 -ffast-math -c tools/ui-preview/vita2d_shim.c -o "$OUT/obj/vita2d_shim.o"
for f in bin_packing_2d int_htab; do gcc $CFLAGS -c "$V2D/source/$f.c" -o "$OUT/obj/v2d_$f.o"; done
for f in vita2d_font texture_atlas; do
    gcc $CFLAGS -I"$V2D/source" -c "third-party/libvita2d/$f.c" -o "$OUT/obj/v2d_$f.o"
done

LINK="$SAN -Wl,--wrap=host_input_quick_menu -lpng -lfreetype -lm"
python3 "$HERE/mkstubs.py" "$OUT/obj" "$OUT/stubs.c" $LINK
gcc -w $SAN -fno-builtin -c "$OUT/stubs.c" -o "$OUT/obj/stubs.o"
gcc -o "$OUT/preview" "$OUT"/obj/*.o $LINK

# app0: as in the VPK.
rm -rf "$OUT/app0:" "$OUT/ux0:data"
grep -oE '^ *FILE +[^ ]+ +[^ )]+' vita/CMakeLists.txt | while read -r _ from to; do
    [ -f "vita/$from" ] || continue
    mkdir -p "$OUT/app0:/$(dirname "$to")"
    cp "vita/$from" "$OUT/app0:/$to"
done
echo "built: $OUT/preview"
