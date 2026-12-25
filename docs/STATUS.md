# N for Wii: status

Approach: decompile N v2.0 (Flash) and reimplement it in C++ on the [Octave engine](https://github.com/mholtkamp/octave). The simulation is plain C++ with no engine code in it (`src/core`), so it can be tested on a PC.

"Confirmed by a human" is only filled in with the project owner's own words.

| Item | Implemented | Built | Tested (where) | Confirmed by a human |
|---|---|---|---|---|
| Wii toolchain (devkitPPC, GCC 16.2) | yes | yes | builds the game `.dol` | no |
| Octave engine with our fixes (`tools/octave.patch`: SD card only, no 3D assets needed, game reads GameCube pads) | yes | Wii | Dolphin | no |
| `tools/setup.sh` | yes | n/a | no: the steps were run by hand, not the script | no |
| `tools/build_wii.sh` | yes | yes | Linux | no |
| `tools/extract.py`, `build_art.py`, `build_sounds.py` (data from your SWF) | yes | n/a | Linux; level data byte-identical to FFDec's extraction; art not compared with FFDec renders | no |
| Physics, ninja, all enemies and objects, level loading, co-op simulation | yes | Linux, Wii | Linux: bit-exact against the original, see below | no |
| Ragdoll | yes | Linux, Wii | runs without error; not compared with the original (it uses Flash's own random numbers) | no |
| Rendering (GX display lists) | yes | Wii | Dolphin: title, episodes, level, pause; 0 invalid memory reads | no |
| Menus, episodes, timer, gold (own layout, not the original's) | yes | Wii | Linux `game_test`; Dolphin: into a level and pause. Not covered: winning an episode | no |
| Saves (`sd:/apps/n-wii/save.bin`) | yes | Wii | Linux: save format. Writing to SD not tested | no |
| Sound | yes | Wii | Dolphin: audio output not silent; which sound plays when not checked, nobody has listened | no |
| Input: GameCube pad | yes | Wii | Dolphin, one virtual pad | no |
| Input: Wii Remote, Nunchuk, Classic Controller | yes | Wii | Linux: button mapping only; never run with one | no |
| Input: USB pads (DualShock 3/4, DualSense, Switch Pro, Xbox 360/One) | yes | Wii | Linux: DualShock 4 and Xbox 360 report reading only; driver never run with a pad. No switch to turn USB pads off yet | no |
| Any controller takes over: from the frame after the current one goes quiet | yes | Wii | Linux `pads_test`; Dolphin with one pad only | no |
| Two players: how to switch them on | menu item on the title | Wii | not tested in Dolphin. The original uses drop-in (player 2 presses jump); which to keep is the owner's call | no |

## The accuracy test

`tools/test.sh` also runs the menu and controller tests. Its main part runs 1,279 games (1.1 million ticks) and compares the complete state of the players and every object, each tick, with N v2.0's own code. The expected values in `tests/golden_60hz.txt` were made by translating Metanet's ActionScript to JavaScript mechanically and running it outside Flash; they are hashes and contain no game data.

- 79 are the original's attract-mode recordings. All of them end in the player's death; that is how they were recorded.
- 1,200 are scripted random input on all 600 built-in levels, one and two players, with an invincible player so that runs go on long enough to meet things.
- Last result (2026-12-25, Linux): 0 mismatches. Deliberately altering the running acceleration by one part in a million, or the door delay by one tick, is caught. Altering the wall tie-break (0.1 to 0.09) is not, so that value rests on reading the code.
- Not covered: the ragdoll after death. This comparison has only run on Linux, not on a Wii or an emulator.

## Tick rate

60 ticks per second. That is the original's own rate: N v2.0 sets `sim_rate = 60` and scales gravity, drag, speeds and most timers for it (the class default of 40 is older). One tick per video frame on a 60 Hz Wii. On a PAL Wii at 50 Hz the game runs six ticks every five frames (not tested).

Two timers are not scaled in v2.0 and are kept as they are: the laser's 80-tick beam and the regular door's 5-tick close delay.

## Performance ideas

| Idea | State |
|---|---|
| Keep tiles and still objects in GX display lists, rebuilt only when they change | in use; not measured on hardware |
| Run the USB pad driver on its own thread, so finding a pad never stalls a frame | in use; never run with a pad |
| Leave Octave's Bullet physics unused: N needs its own 2D physics, and that costs less | in use |
| Keep N's own grid (one cell per tile) so collision checks stay local | in use |
| Walk wall segments in place instead of copying a list for each query, as the original does | in use |
| Preallocate particles; no allocation during play | proposed |
| One tick per frame at 60 Hz: no interpolation, no second copy of the state | in use in the design |
| Measure `sqrt` on the Wii: its CPU has no square root instruction, so the library version may be the hot spot | to measure on hardware |

## Sources and terms

- N v2.0 by Metanet Software. Its `license.txt` forbids decompiling and modification without permission. The project owner reports having Metanet's permission for this project (2026-12-25).
- Not in this repository, pending confirmation that the permission covers republishing them: the SWF, decompiled ActionScript, levels, recordings, sounds, art. The build takes them from your own copy in `original/`.
- `reference/`: Metanet's tutorial A and B source, from https://www.metanetsoftware.com/technique/ (tutB_demo04.swf from the edelkas.github.io/n mirror). Terms on those pages: "You are free to use this code however you'd like, provided you notify us if it's for commercial use; a link to our site would also be appreciated."

## Lessons

- Read a download's licence as its own step, before running any tool on the contents.
- Check what test data means before trusting it. The recorded runs were assumed to be wins; they are deaths, so a perfect port "failed" all 79. Running the original code on the same input settled it.
- Check the value a program sets at start-up, not the class default (tick rate 40 vs 60).
- The engine reads the GameCube pads itself and each sample is handed out once, so a second reader sees nothing. One reader only.
- Octave only draws nodes that return themselves from `GetDrawData`; a bare `Widget` subclass is skipped.
- Octave assumes its default 3D meshes exist; a game without them must not dereference them at start-up.
- No automated emulator test yet guards the three points above.
