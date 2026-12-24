// The settings --set takes. A few have names of their own, for players; engine.NAME is any of a game's own.
#pragma once

#include "common.h"

namespace pogue {

// Takes NAME=VALUE; returns what is wrong with it, or nothing
std::string Set(const std::string& text);
const std::string& Get(const std::string& name);
bool On(const std::string& name);
// The game's own settings that were given
std::vector<std::pair<std::string, std::string>> GivenToEngine();
int PrintSettings();

} // namespace pogue
