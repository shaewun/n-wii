# n-wii

A Wii port of **N: Way of the Ninja** v2.0 by [Metanet Software](https://www.metanetsoftware.com/). N is Metanet's game; this is a port made with their permission, as reported by the project owner.

In progress, not playable yet. See [docs/STATUS.md](docs/STATUS.md).

The game's levels, sounds and art are not included. Put your own copy of N v2.0 in `original/` (see [original/README.md](original/README.md)).

## Test the simulation on a PC

Needs Python 3 and a C++17 compiler.

```sh
tools/test.sh
```

## Layout

- `src/core`: the game simulation, a bit-exact C++ port with no engine or console code
- `tests`: comparison with the original
- `tools`: Wii toolchain setup, data extraction, tests
- `reference`: Metanet's published tutorial source
