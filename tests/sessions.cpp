// Tests how copies of a game find each other (src/link.cpp, net.cpp, peers.c) without a game: one half answers as a host does, the
// other searches, and both get messages that make no sense. tests/run.sh builds and runs it, in a network of its own.
#include "../src/common.h"
#include "../src/link.h"
#include "../src/net.h"
#include "../src/sessions.h"
#include "../src/settings.h"

#include <arpa/inet.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <map>
#include <random>

namespace pogue {

void Log(const char*, ...) {}
bool On(const std::string&) { return true; }
const std::string& Get(const std::string&) { static const std::string none; return none; }

} // namespace pogue

using namespace pogue;

int g_failed;
void Check(bool good, const char* what)
{
  if (!good) ++g_failed, std::printf("FAILED: sessions: %s\n", what);
}

struct Host
{
  explicit Host(int port)
  {
    file = socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK, 0);
    sockaddr_in at{};
    at.sin_family = AF_INET, at.sin_port = htons(uint16_t(port));
    Check(!bind(file, reinterpret_cast<sockaddr*>(&at), sizeof at), "a host's port");
  }
  ~Host() { close(file); }
  void Turn(bool lies)
  {
    uint8_t in[2048], out[256];
    sockaddr_in from{};
    socklen_t size = sizeof from;
    for (ssize_t got; (got = recvfrom(file, in, sizeof in, 0, reinterpret_cast<sockaddr*>(&from), &size)) >= 0;)
    {
      bool ours;
      const size_t answer = sessions::Answer(in, size_t(got), out, sizeof out, &ours);
      Check(ours, "a question isn't known as one");
      if (answer) sendto(file, out, answer, 0, reinterpret_cast<sockaddr*>(&from), size), ++answers;
      // and what somebody else might send: parts of it, changed
      if (answer && lies)
        for (int i = 0; i < 40; ++i)
        {
          uint8_t bad[300];
          std::memcpy(bad, out, answer);
          for (int changes = int(random() % 4); changes >= 0; --changes) bad[random() % answer] = uint8_t(random());
          sendto(file, bad, 1 + random() % answer, 0, reinterpret_cast<sockaddr*>(&from), size);
        }
    }
  }
  int file, answers = 0;
  std::mt19937 random{7};
};

// What a search finds in so many milliseconds, by id
std::map<uint32_t, sessions::Session> Look(Host& host, bool lies, int milliseconds)
{
  std::map<uint32_t, sessions::Session> all;
  for (int i = 0; i < milliseconds / 5; ++i)
  {
    host.Turn(lies);
    for (sessions::Session found; sessions::Next(&found);) all[found.id] = found;
    usleep(5000);
  }
  return all;
}

int main()
{
  Host host(sessions::FIRST_PORT);
  Check(sessions::StartSearch("game", "1.0"), "a search starts");
  Check(Look(host, false, 300).empty(), "nothing is hosted, and something is found");
  sessions::Describe("game", "1.0", "Somebody's \"game\"\n", 1, true);
  auto all = Look(host, false, 600);
  Check(all.size() == 1, "one game is hosted, and it isn't one that is found");
  if (!all.empty())
  {
    const sessions::Session& one = all.begin()->second;
    Check(!std::strcmp(one.name, "Somebody's \"game\" ") && one.players == 1 && one.map && one.port == sessions::FIRST_PORT, "what is said of it");
  }
  const uint32_t id = all.empty() ? 0 : all.begin()->first;
  all = Look(host, true, 600);
  Check(all.count(id) == 1, "it is lost among noise");
  for (const auto& [_, each] : all)
    Check(each.players > 0 && each.players <= 16 && std::memchr(each.name, 0, sizeof each.name) && std::memchr(each.host, 0, sizeof each.host), "noise gets through");
  sessions::Describe("game", "1.1", "x", 1, false);
  sessions::StopSearch();
  Check(!sessions::Searching(), "a search ends");
  sessions::StartSearch("game", "1.0");
  Check(Look(host, false, 300).empty(), "another version is found");
  sessions::Describe("game", "1.0", "x", 0, false);
  Check(Look(host, false, 300).empty(), "a game that is closed is found");
  // Any message at all may come to a host
  sessions::Describe("game", "1.0", std::string(500, 'n').c_str(), 1, false);
  std::mt19937 random(3);
  for (int i = 0; i < 300000; ++i)
  {
    uint8_t in[80], out[256];
    const size_t size = random() % sizeof in;
    for (size_t j = 0; j < size; ++j) in[j] = uint8_t(random());
    if (i % 2 && size > 6) std::memcpy(in, "PGSC\1\1", 6);
    bool ours;
    Check(sessions::Answer(in, size, out, sizeof out, &ours) <= sizeof out, "an answer is too long");
  }
  std::printf("%d failed\n", g_failed);
  return g_failed != 0;
}
