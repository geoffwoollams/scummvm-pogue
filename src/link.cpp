#include "link.h"

#include "net.h"
#include "sessions.h"
#include "settings.h"

#include <arpa/inet.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <map>
#include <random>
#include <set>

namespace pogue {

namespace link {

static std::atomic<bool> s_linked;

bool Linked() { return s_linked; }

void SetLinked(bool linked)
{
  if (s_linked.exchange(linked) != linked) Log("network: %s", linked ? "in a game" : "no game");
}

} // namespace link

bool CanLink(const Game& game)
{
  // (the others of their maker meet only through a server)
  static const std::set<std::string> games = {"moonbase", "football2002"};
  return game.engine == "scumm" && games.count(game.game);
}

namespace sessions {

namespace {

using Clock = std::chrono::steady_clock;

constexpr uint32_t MARK = 0x43534750; // PGSC
constexpr uint8_t VERSION = 1, QUESTION = 1, ANSWER = 2;

struct Host
{
  std::string game, version, name;
  int players = 0;
  bool map = false;
  uint32_t id = 0;
} s_host;

struct Known
{
  net::Address at;
  int nearness;
  Clock::time_point seen;
};

std::string s_game, s_version;
uint32_t s_question; // in each answer, so that only who was asked can give one
std::map<uint32_t, Known> s_known;
Clock::time_point s_next_round, s_next_known;

uint32_t Random()
{
  static std::random_device random;
  return random() & 0x7FFFFFFF ? random() & 0x7FFFFFFF : 1;
}

void PutText(net::Writer& to, const std::string& text)
{
  const size_t size = std::min<size_t>(text.size(), 63);
  to.Put(uint8_t(size));
  to.data.insert(to.data.end(), text.begin(), text.begin() + ptrdiff_t(size));
}

bool GetText(net::Reader& from, std::string* text)
{
  const size_t size = from.Get<uint8_t>();
  if (!from.Good() || size > 63 || size > from.Left()) return false;
  text->clear();
  for (size_t i = 0; i < size; ++i)
  {
    const char c = char(from.Get<uint8_t>());
    text->push_back(uint8_t(c) < ' ' || c == 0x7F ? ' ' : c);
  }
  return true;
}

// What both kinds begin with
bool Begins(net::Reader& from, uint8_t kind, uint32_t* question, std::string* game, std::string* version)
{
  if (from.Get<uint32_t>() != MARK || from.Get<uint8_t>() != VERSION || from.Get<uint8_t>() != kind) return false;
  *question = from.Get<uint32_t>();
  return GetText(from, game) && GetText(from, version);
}

} // namespace

bool Allowed() { return On("lan_play"); }

void Describe(const char* game, const char* version, const char* name, int players, bool map)
{
  if (!players) { s_host = {}; return; }
  if (!s_host.id) s_host.id = Random();
  s_host.game = game, s_host.version = version, s_host.name = name, s_host.players = players, s_host.map = map;
}

size_t Answer(const uint8_t* message, size_t size, uint8_t* answer, size_t room, bool* ours)
{
  *ours = false;
  if (size < 6 || size > net::MOST) return 0;
  const std::vector<uint8_t> data(message, message + size);
  net::Reader from(data);
  if (from.Get<uint32_t>() != MARK) return 0;
  *ours = true;
  net::Reader again(data);
  uint32_t question;
  std::string game, version;
  if (!Begins(again, QUESTION, &question, &game, &version) || again.Left()) return 0;
  if (!s_host.players || game != s_host.game || version != s_host.version) return 0;
  net::Writer to;
  to.Put(MARK).Put(VERSION).Put(ANSWER).Put(question);
  PutText(to, game), PutText(to, version);
  to.Put(s_host.id);
  PutText(to, s_host.name);
  to.Put(uint8_t(s_host.players)).Put(uint8_t(s_host.map));
  if (to.data.size() > room) return 0;
  std::memcpy(answer, to.data.data(), to.data.size());
  return to.data.size();
}

bool StartSearch(const char* game, const char* version)
{
  if (!Allowed()) return false;
  if (net::IsOpen()) return true;
  if (!net::Open(Get("lan_peers"))) return false;
  s_game = game, s_version = version, s_question = Random();
  s_known.clear();
  s_next_round = s_next_known = {};
  return true;
}

void StopSearch()
{
  if (net::IsOpen()) net::Close();
  s_known.clear();
}

bool Searching() { return net::IsOpen(); }

bool Next(Session* found)
{
  if (!net::IsOpen()) return false;
  const Clock::time_point now = Clock::now();
  if (now >= s_next_round)
  {
    s_next_round = now + std::chrono::milliseconds(100);
    net::Writer question;
    question.Put(MARK).Put(VERSION).Put(QUESTION).Put(s_question);
    PutText(question, s_game), PutText(question, s_version);
    net::SendToAll(question.data);
    // Going round a large network takes a while, so those that are known are asked again by themselves
    if (now >= s_next_known)
    {
      s_next_known = now + std::chrono::milliseconds(400);
      for (auto each = s_known.begin(); each != s_known.end();)
      {
        if (now - each->second.seen > std::chrono::seconds(20)) { each = s_known.erase(each); continue; }
        net::Send(each->second.at, question.data);
        ++each;
      }
    }
  }
  std::vector<uint8_t> message;
  net::Address at;
  for (int tries = 0; tries < 64 && net::Receive(&message, &at); ++tries)
  {
    net::Reader from(message);
    uint32_t question;
    std::string game, version, name;
    if (!Begins(from, ANSWER, &question, &game, &version) || question != s_question || game != s_game || version != s_version) continue;
    const uint32_t id = from.Get<uint32_t>();
    if (!GetText(from, &name)) continue;
    const int players = from.Get<uint8_t>();
    const bool map = from.Get<uint8_t>() == 1;
    if (!from.Good() || !id || id > 0x7FFFFFFF || !players || players > 16) continue;
    // One computer can be reached in several ways: the nearest is kept, while it answers
    const int nearness = net::Nearness(at);
    const auto known = s_known.find(id);
    if (known == s_known.end())
    {
      if (s_known.size() >= 64) continue;
      s_known[id] = {at, nearness, now};
    }
    else if (net::Same(known->second.at, at)) known->second.seen = now;
    else if (nearness > known->second.nearness || now - known->second.seen > std::chrono::seconds(3)) known->second = {at, nearness, now};
    *found = {};
    const net::Address& best = s_known[id].at;
    found->id = id, found->players = players, found->map = map, found->port = ntohs(best.sin_port);
    inet_ntop(AF_INET, &best.sin_addr, found->host, sizeof found->host);
    std::snprintf(found->name, sizeof found->name, "%s", name.c_str());
    return true;
  }
  return false;
}

} // namespace sessions
} // namespace pogue
