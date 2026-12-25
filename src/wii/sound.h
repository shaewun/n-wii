// Plays the original's sounds through the console's mixer.
#pragma once
#include "../core/game.h"

namespace Sound {
void Start();                               // after the engine has started audio
void Update(const n::Game& game);           // once per tick, after Game::Tick
}
