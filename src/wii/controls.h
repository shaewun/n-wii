// Reads every controller the console has and hands the game the one that is playing.
#pragma once
#include "../core/pads.h"

namespace Controls {
void Start();
const n::Pad& Read();                // once per frame, after the engine's own scan
}
