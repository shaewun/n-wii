#!/bin/sh
# Builds the simulation for this computer and checks it against the original.
set -e
cd "$(dirname "$0")/.."
mkdir -p build
[ -f build/data/levels.bin ] || python3 -I tools/extract.py original/Nv2.swf build/data
${CXX:-g++} -std=c++17 -O2 -Wall -Wextra -Werror -ffp-contract=off tests/sim_test.cpp src/core/*.cpp -o build/sim_test
build/sim_test build/data/levels.bin build/data/replays.bin tests/golden_60hz.txt
