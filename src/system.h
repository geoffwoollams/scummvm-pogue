// What the engines run on: ScummVM's interface to the computer.
#pragma once

#include "scummvm.h"

#include "common.h"
#include "library.h"

namespace pogue {

// The engines and their lists of games, for detection. Nothing is shown yet
void StartSystem();
// There is a window: the rest of it, for a game to run on
void StartPlaying();

// A game as ScummVM's settings have it, and its settings the current ones
void MakeTarget(const Game& game);

// Beside the program: what the engines need and the games don't bring
fs::path ProgramData();

// Text the engines show, with this program's name
std::string Renamed(std::string text);

} // namespace pogue
