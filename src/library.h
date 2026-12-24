// Which games there are in a folder, by ScummVM's own detection.
#pragma once

#include "common.h"

namespace pogue {

struct Problem
{
  std::string code, message;
};

enum class Support { Full, Testing, Unstable, Unsupported };

struct Game
{
  fs::path path;             // its folder
  std::string id;            // what its saves are kept under
  std::string engine, game;  // ScummVM's names for them
  std::string name;          // without the version
  std::string version;       // "CD", "Demo", "v1.2"... or nothing
  std::string language, platform; // ScummVM's codes, or nothing
  std::string options;       // what the engine says of this version
  Support support = Support::Full;
  bool known = true;         // false: a version nobody has seen, by files that look like the game's
  bool addon = false;
  std::string needs;         // a data file the engine can't do without and that isn't there
  std::vector<std::pair<std::string, std::string>> extra;
};

// Everything there is in a folder that is a game, the best match first; if it is none itself, in the folders in it
std::vector<Game> FindGames(const fs::path& path, Problem* problem);
// Out of what was found at one place: by its id, or the best. False if there are games of several places
bool ChooseGame(const std::vector<Game>& games, const std::string& id, Game* chosen, Problem* problem);

// The folder in "saves" for it, which a few games that hand something on to the next have together
std::string SavesFolder(const Game& game);

int PrintGames(const std::string& path);
int PrintSaves(const std::string& path, const std::string& id);

} // namespace pogue
