#!/bin/sh
# Builds the game code for this computer and tests it: the simulation against
# the original, the menu flow, and the controllers.
set -e
cd "$(dirname "$0")/.."
mkdir -p build
[ -f build/data/levels.bin ] || python3 -I tools/extract.py original/Nv2.swf build/data
[ build/data/art.bin -nt tools/build_art.py ] || python3 -I tools/build_art.py original/Nv2.swf build/data/art.bin
pids=""
for t in sim_test game_test pads_test; do
    ${CXX:-g++} -std=c++17 -O2 -Wall -Wextra -Werror -ffp-contract=off tests/$t.cpp src/core/*.cpp -o build/$t & pids="$pids $!"
done
for p in $pids; do wait $p; done
build/sim_test build/data/levels.bin build/data/replays.bin tests/golden_60hz.txt & sim=$!
build/game_test build/data
build/pads_test
wait $sim
