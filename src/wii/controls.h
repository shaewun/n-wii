// Reads every controller the console has and hands the game two players.
#pragma once
#include "../core/pads.h"

namespace Controls {
void Start();
const n::Pad* Read(int players);            // once per frame, after the engine's own scan
}
