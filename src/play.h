// Runs a game until it is closed.
#pragma once

#include "common.h"
#include "video.h"

namespace pogue {

struct Launch
{
  std::string path, title, game;
  bool windowed = false;
};

int Play(const Launch& launch);

// While one lives, an engine has called for something, and the main thread is back from it
struct Here
{
  Here();
  ~Here();
  Here(const Here&) = delete;
  Here& operator=(const Here&) = delete;
  const bool main; // it is the main thread
};

// The window, the menu and the controllers, as often as an engine lets it
void Update();
// Shows what has been drawn
void Present();
// In place of that for a picture like the last one: it takes as long, as an engine may count on
void SamePicture();
// Where in the window the game is
video::Rect PictureArea();
// Whether an engine should come to where it can be saved, loaded or stopped: it is asked for its menu then
bool WantsMenu();
// Whether the game is to end. An engine is told once more now and then
bool WantsQuit();
// An engine can't go on, and says why. Doesn't return
void LeftByEngine();
[[noreturn]] void FailedInEngine(const std::string& reason);

// For the engines, in place of what ScummVM shows: its menu, and the choice of a save. Returns the number, or -1
void Menu();
int ChooseSave(bool saving);

} // namespace pogue
