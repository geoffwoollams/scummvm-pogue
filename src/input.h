// The controllers and the keyboard: which are plugged in, and which are this copy's.
#pragma once

#include "common.h"

#include <pogue_overlay_sdl3.h>

#include <SDL3/SDL.h>

namespace pogue {

// --player's DEVICE=N. Returns whether it makes sense. An adventure has one pointer, so it is the same for every player
bool AddPlayer(const std::string& value);
// --only-players: this copy ignores the devices that --player doesn't name
void OnlyPlayers();
int PrintControllers();

namespace input {

// Before SDL starts
void Prepare();
// After that, and before SDL looks for controllers. The helper has SDL keep to those that are this copy's now
void Share(PogueOverlaySDL3* helper);
void Open();
void Close();

// Controllers that come and go
void Event(const SDL_Event& event);
// Whether an event is this copy's: with --only-players those of other devices aren't, for the game or the menu.
// The mouse and a touch screen belong to the keyboard
bool Ours(const SDL_Event& event);
bool HasKeyboard();
bool HasController();
// Of the controller whose stick is furthest out, -1 to 1
float Axis(SDL_GamepadAxis axis);

} // namespace input
} // namespace pogue
