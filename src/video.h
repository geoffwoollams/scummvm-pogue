// The window, and what is drawn in it: the engines' picture, which they draw into a target of its own, under the title bar
// and the menu.
#pragma once

#include "common.h"

#include <SDL3/SDL.h>

namespace pogue::video {

struct Rect
{
  int x, y, width, height;
};

// Makes the window; `flags` are added to its own. Returns false if there can't be one, or no OpenGL.
// With POGUE_WINDOW_PARENT it is inside that window of another program, which decides its place and size: `windowed` means nothing then.
bool Open(const std::string& title, bool windowed, SDL_WindowFlags flags);
void Close();
SDL_Window* Window();
bool Inside();
// Whether the window was destroyed from outside. SDL can't take it down any more, so SDL_Quit has to be left out
bool Gone();
// Whether a graphics card draws, not the processor pretending to be one
bool Accelerated();

// The engines' OpenGL functions. What they take for the window's framebuffer is the target
void* Function(const char* name);
// Makes the target that large, with the last picture in it. Returns whether anything changed
bool SizeTarget(int width, int height);

// Draws the target into `where` of the window, and black around it. The engines' state of OpenGL stays as it is, but for what
// End puts back
void Begin(const Rect& where);
void End();
void Show();
// Every frame of the display, or at once
void SetVsync(bool on);

// The part of the target that the game's picture is in, from the top left
bool SavePicture(const Rect& part, const fs::path& path);
// Everything in the window, for tests
bool SaveWindow(const fs::path& path);

} // namespace pogue::video
