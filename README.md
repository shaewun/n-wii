# n-wii

A Wii port of **N: Way of the Ninja** v2.0 by [Metanet Software](https://www.metanetsoftware.com/). N is Metanet's game; this is a port made with their permission, as reported by the project owner.

In progress. It builds for the Wii and runs in the Dolphin emulator; it has not been run on a real Wii. See [docs/STATUS.md](docs/STATUS.md).

The game's levels, sounds and art are not included. Put your own copy of N v2.0 in `original/` (see [original/README.md](original/README.md)).

## Build for the Wii

Linux x86-64, with Python 3 and ffmpeg.

```sh
tools/setup.sh
tools/build_wii.sh
```

Copy `build/wii/n-wii` to `apps/` on the SD card. The built program contains data from your copy of N, so do not share it.

## Test on a PC

Needs Python 3 and a C++17 compiler.

```sh
tools/test.sh
```

## Layout

- `src/core`: simulation (bit-exact with the original), drawing and menus, with no engine or console code
- `src/wii`: the Wii side: video, sound, saves, controllers
- `tests`: comparison with the original, menus, controllers
- `tools`: Wii toolchain setup, data extraction, tests
- `reference`: Metanet's published tutorial source
