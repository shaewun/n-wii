#!/bin/bash
# Builds build/wii/n-wii/boot.dol. Run tools/setup.sh once first, and put your
# copy of the game at original/Nv2.swf. DEPS overrides where setup.sh put things.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"; cd "$ROOT"
DEPS="${DEPS:-$ROOT/.deps}"
export DEVKITPRO="${DEVKITPRO:-$DEPS/root/opt/devkitpro}"
export DEVKITPPC="${DEVKITPPC:-$DEVKITPRO/devkitPPC}"
OCT="${OCTAVE:-$DEPS/octave}"
D=build/data; O=build/wii/obj; OUT=build/wii/n-wii
mkdir -p $D $O $OUT
[ -f $D/levels.bin ] || python3 -I tools/extract.py original/Nv2.swf $D
[ $D/art.bin -nt tools/build_art.py ] || python3 -I tools/build_art.py original/Nv2.swf $D/art.bin
[ $D/sounds.bin -nt tools/build_sounds.py ] || python3 -I tools/build_sounds.py original/Nv2.swf $D/sounds.bin

CXX="$DEVKITPPC/bin/powerpc-eabi-g++"
MACH="-DGEKKO -mrvl -mcpu=750 -meabi -mhard-float"
BASE="-O2 -g $MACH -std=c++17 -MMD"
ENGINE="-DPLATFORM_WII=1 -DPLATFORM_DOLPHIN=1 -DAPI_GX=1 -I$OCT/Engine/Source -I$OCT/Engine/Source/Engine -I$OCT/External -I$OCT/External/Bullet -I$OCT/External/Lua -I$DEVKITPRO/libogc/include"
job() { # source, flags
    local obj="$O/$(basename "${1%.*}").o"
    [ "$obj" -nt "$1" ] && [ "$obj" -nt "$0" ] && [ -f "${obj%.o}.d" ] && ! sed 's/^[^:]*://; s/\\$//' "${obj%.o}.d" | xargs -r -n1 | while read -r h; do [ "$h" -nt "$obj" ] && echo stale; done | grep -q . && return
    echo "  $1"; "$CXX" $BASE $2 -c "$1" -o "$obj"
}
export -f job; export CXX BASE O
{
    # The simulation must give the same bits as on a PC: no fused multiply-add.
    for f in src/core/*.cpp; do printf '%s\0%s\0' "$f" "-Wall -Wextra -ffp-contract=off"; done
    for f in src/wii/*.cpp; do printf '%s\0%s\0' "$f" "-Wall $ENGINE"; done
} | xargs -0 -n2 -P"$(nproc)" bash -c 'job "$1" "$2"' build
"$CXX" $MACH -c src/wii/data.s -Wa,-I$D -o $O/data_blob.o
"$CXX" -g $MACH $O/*.o -Wl,-Map,build/wii/n-wii.map -L"$OCT/Engine/Build/Wii" -L"$OCT/External/Bullet/Build/Wii" -L"$DEVKITPRO/libogc/lib/wii" \
    -lEngine -lBullet -lwiiuse -lbte -lasnd -lfat -logc -lm -o build/wii/n-wii.elf
"$DEVKITPRO/tools/bin/elf2dol" build/wii/n-wii.elf $OUT/boot.dol
cp src/wii/meta.xml $OUT/
ls -la $OUT/boot.dol
