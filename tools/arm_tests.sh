#!/usr/bin/env bash
# Runs the code that only exists on ARM (lib/src/gkcrypt_neon.c, the NEON parts of vita/src/pcm_convert.c)
# on a PC, through qemu: once in Thumb-2, which is what the VitaSDK compiles, once in ARM code.
# Usage: ./tools/arm_tests.sh   (Debian/Ubuntu: gcc-arm-linux-gnueabihf qemu-user)
# With ARM_OPENSSL=<an OpenSSL source tree built for ARM, libcrypto.a in it>, gkcrypt.c itself is also
# run with and without its NEON code (test/arm/gkcrypt_tests.c). CI does not: the app makes the same
# comparison on the Vita each time it is started with the option on.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/build-arm-tests"
CC="${ARM_CC:-arm-linux-gnueabihf-gcc}"
QEMU="$(command -v qemu-arm || command -v qemu-arm-static)"
FLAGS="-std=gnu11 -O2 -Wall -Werror -march=armv7-a -mtune=cortex-a9 -mfpu=neon -mfloat-abi=hard -static"
mkdir -p "$OUT"

for mode in thumb arm; do
    $CC $FLAGS -m$mode -I"$ROOT/lib/src" -I"$ROOT/test/arm" -o "$OUT/gkcrypt_neon_$mode" \
        "$ROOT/test/arm/gkcrypt_neon_tests.c" "$ROOT/lib/src/gkcrypt_neon.c" "$ROOT/lib/src/gkcrypt_neon_asm.S"
    echo "[$mode]"
    "$QEMU" -cpu cortex-a9 "$OUT/gkcrypt_neon_$mode"
    $CC $FLAGS -m$mode -I"$ROOT/vita/include" -o "$OUT/pcm_convert_$mode" \
        "$ROOT/test/pcm_convert_tests.c" "$ROOT/vita/src/pcm_convert.c" -lm
    "$QEMU" -cpu cortex-a9 "$OUT/pcm_convert_$mode"
done

if [ -n "${ARM_OPENSSL:-}" ]; then
    $CC $FLAGS -mthumb -Wno-deprecated-declarations -Wl,--no-warnings -I"$ROOT/lib/src" -I"$ROOT/lib/include" \
        -I"$ROOT/test/stubs" -I"$ARM_OPENSSL/include" -o "$OUT/gkcrypt" "$ROOT/test/arm/gkcrypt_tests.c" \
        "$ROOT"/lib/src/{gkcrypt,gkcrypt_neon,thread,time,log,redact}.c "$ROOT/lib/src/gkcrypt_neon_asm.S" \
        "$ARM_OPENSSL/libcrypto.a" -lpthread -ldl
    "$QEMU" -cpu cortex-a9 "$OUT/gkcrypt"
fi
