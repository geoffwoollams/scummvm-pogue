// The player's input, for the engines.
#pragma once

#include "scummvm.h"

#include "common/events.h"
#include "common/rect.h"

#include <SDL3/SDL.h>

namespace Common {
class HardwareInputSet;
}

namespace pogue::events {

// The next event for the game. All else is done here: the window, the menu, controllers that come and go
bool Next(Common::Event* event);
// Waits that long, and the window goes on
void Wait(unsigned milliseconds);
// An event of SDL's that is for the game
void Add(const SDL_Event& event);
void Add(const Common::Event& event);
// Every key and button that the game thinks is held is let go
void LetGo();
Common::HardwareInputSet* Devices();

bool LockMouse(bool lock);
void WarpMouse(int x, int y, const Common::Point& place);
void ShowDesktopPointer(bool show);
// The menu is open: the desktop's pointer is to be seen
void InMenu(bool menu);

} // namespace pogue::events
