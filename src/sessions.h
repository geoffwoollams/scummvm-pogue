// Games that others have opened, for the engines that can play over a network.
// (plain types only: the engines read this)
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace pogue {
namespace sessions {

struct Session
{
  uint32_t id;     // made up by the host, over 0
  char host[16];   // its address
  int port;
  char name[64];
  int players;
  bool map;        // it has a map of its own, to be asked for
};

// The setting
bool Allowed();
// The ports a game can be opened at
constexpr int FIRST_PORT = 47770, PORTS = 8;

// What the host tells whoever asks. players 0: it answers nobody
void Describe(const char* game, const char* version, const char* name, int players, bool map);
// The answer to a message at the host's port, its length; 0: it wasn't a question of ours, or gets no answer. *ours: it isn't for
// the game
size_t Answer(const uint8_t* message, size_t size, uint8_t* answer, size_t room, bool* ours);

bool StartSearch(const char* game, const char* version);
void StopSearch();
bool Searching();
// To be called often: asks around, and gives the next answer that has come. One game may answer many times, always with its best address
bool Next(Session* found);

// What to tell the player, in the menu's language
const char* LostHost();
const char* CantJoin();
const char* CantCreate();

} // namespace sessions

namespace link {

// A game with another computer is going on: this one can't stop then
void SetLinked(bool linked);

} // namespace link
} // namespace pogue
