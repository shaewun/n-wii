#!/bin/bash
# Fetches the toolchain, engine and Flash decompiler into n-wii/.deps (Linux x86-64).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"; D="$ROOT/.deps"; mkdir -p "$D"; cd "$D"
OCTAVE=$(cat "$ROOT/tools/octave.commit")
[ -x root/opt/devkitpro/devkitPPC/bin/powerpc-eabi-gcc ] || python3 -I "$ROOT/tools/pull_image.py" devkitpro/devkitppc 20261102 root
[ -d octave ] || { git clone https://github.com/mholtkamp/octave.git octave; git -C octave checkout -q "$OCTAVE"; }
[ -f ffdec/ffdec.jar ] || { curl -fL -o ffdec.zip https://github.com/jindrapetrik/jpexs-decompiler/releases/download/version26.6.0/ffdec_26.6.0.zip; unzip -q ffdec.zip -d ffdec; rm ffdec.zip; }
export DEVKITPRO="$D/root/opt/devkitpro" DEVKITPPC="$D/root/opt/devkitpro/devkitPPC"
# Our few engine fixes: SD card only at start-up, no crash without 3D assets, and pads read once.
git -C octave apply --reverse --check "$ROOT/tools/octave.patch" 2>/dev/null || git -C octave apply "$ROOT/tools/octave.patch"
(cd octave/External/Bullet && make -f Makefile_Wii -j"$(nproc)")
(cd octave/Engine && make -f Makefile_Wii -j"$(nproc)")
command -v ffmpeg >/dev/null || echo "Install ffmpeg before running tools/build_wii.sh."
