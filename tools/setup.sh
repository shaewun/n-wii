#!/bin/bash
# Fetches the toolchain, engine and Flash decompiler into n-wii/.deps (Linux x86-64).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"; D="$ROOT/.deps"; mkdir -p "$D"; cd "$D"
OCTAVE=$(cat "$ROOT/tools/octave.commit")
[ -x root/opt/devkitpro/devkitPPC/bin/powerpc-eabi-gcc ] || python3 -I "$ROOT/tools/pull_image.py" devkitpro/devkitppc 20261102 root
[ -d octave ] || { git clone https://github.com/mholtkamp/octave.git octave; git -C octave checkout -q "$OCTAVE"; }
[ -f ffdec/ffdec.jar ] || { curl -fL -o ffdec.zip https://github.com/jindrapetrik/jpexs-decompiler/releases/download/version26.6.0/ffdec_26.6.0.zip; unzip -q ffdec.zip -d ffdec; rm ffdec.zip; }
export DEVKITPRO="$D/root/opt/devkitpro" DEVKITPPC="$D/root/opt/devkitpro/devkitPPC"
cd octave/Standalone; mkdir -p Generated; cp -n Embedded*.cpp Embedded*.h Generated/
make -f Makefile_Wii -j"$(nproc)"
