#include "watch.h"

#include "common.h"

#include <SDL3/SDL_events.h>

#include <semaphore.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <ctime>
#include <mutex>
#include <thread>

namespace pogue::watch {

namespace {

constexpr long PATIENCE = 2000;   // milliseconds from the wish to end until it is done by force
constexpr long FOR_SAVE = 6000;    // and at most this much longer for games that are being saved
constexpr uint64_t STUCK = 1000;  // a frame that takes longer
constexpr long LOOK_EVERY = 100;  // while one does

sem_t s_wanted;
std::atomic<bool> s_ending;
std::atomic<int> s_status;
std::atomic<bool> s_saving;
std::atomic<int> s_writing; // files that aren't whole yet

// Held by the main thread, but for when it is Away
std::mutex s_desktop;
std::atomic<uint64_t> s_away_since; // 0: it isn't
std::atomic<bool (*)(uint64_t)> s_wants_out;

static_assert(std::atomic<bool>::is_always_lock_free && std::atomic<int>::is_always_lock_free);

uint64_t Now()
{
  timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return uint64_t(now.tv_sec) * 1000 + uint64_t(now.tv_nsec) / 1'000'000;
}

void Sleep(long milliseconds)
{
  timespec time{milliseconds / 1000, milliseconds % 1000 * 1'000'000};
  while (nanosleep(&time, &time) && errno == EINTR) {}
}

// The main thread may hold any lock there is, malloc's too: only what a signal handler may do from here on
void EndByForce()
{
  static const char log[] = "error the game doesn't answer, and is ended by force\n";
  [[maybe_unused]] const ssize_t wrote = write(LogFile(), log, sizeof log - 1);
  _exit(s_status);
}

void WaitForEnd()
{
  while (sem_wait(&s_wanted)) {}
  // After a save on a slow disk there is still the rest of the end to come
  for (long waited = 0, idle = 0; idle < PATIENCE && waited < PATIENCE + FOR_SAVE; waited += 20)
  {
    Sleep(20);
    idle = s_saving || s_writing > 0 ? 0 : idle + 20;
  }
  EndByForce();
}

// A thread of its own too, as reading events can get stuck where the main thread is
void WatchDesktop()
{
  for (long wait = STUCK;;)
  {
    Sleep(wait);
    // No frame can be stuck before it is this old, and there is nothing to look for until then
    const uint64_t since = s_away_since, now = Now(), age = since && now > since ? now - since : 0;
    wait = age < STUCK ? long(STUCK - age) : LOOK_EVERY;
    if (age < STUCK || s_ending || !s_desktop.try_lock()) continue;
    // Still the same frame? The events stay where they are, for the main thread if it comes back
    const auto wants_out = s_wants_out.load();
    if (s_away_since == since && wants_out)
    {
      SDL_PumpEvents();
      if (wants_out(Now() - since)) End();
    }
    s_desktop.unlock();
  }
}

} // namespace

void Start()
{
  sem_init(&s_wanted, 0, 0);
  s_desktop.lock();
  // Signals are for the other threads
  sigset_t all, before;
  sigfillset(&all);
  for (const int crash : {SIGSEGV, SIGBUS, SIGABRT, SIGFPE, SIGILL}) sigdelset(&all, crash);
  pthread_sigmask(SIG_SETMASK, &all, &before);
  std::thread(WaitForEnd).detach();
  std::thread(WatchDesktop).detach();
  pthread_sigmask(SIG_SETMASK, &before, nullptr);
}

void End(int status)
{
  const int error = errno;
  s_status = status;
  s_ending = true;
  sem_post(&s_wanted);
  errno = error;
}

bool Ending() { return s_ending; }
void Saving(bool saving) { s_saving = saving; }
void Writing(bool writing) { s_writing += writing ? 1 : -1; }

Away::Away()
{
  s_away_since = Now();
  s_desktop.unlock();
}

Away::~Away()
{
  s_desktop.lock();
  s_away_since = 0;
}

void Look(bool (*wants_out)(uint64_t stuck)) { s_wants_out = wants_out; }

} // namespace pogue::watch
