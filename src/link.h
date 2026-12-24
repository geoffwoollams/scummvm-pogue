// Playing together over a network, in the few games that have it.
#pragma once

#include "library.h"

namespace pogue {

// By what the engine says of the game
bool CanLink(const Game& game);

namespace link {

// A game with another computer is going on: this one can't stop then
bool Linked();
void SetLinked(bool linked);

} // namespace link
} // namespace pogue
