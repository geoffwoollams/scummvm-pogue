#include "scummvm.h"

#include "play.h"

#include "events.h"
#include "graphics.h"
#include "input.h"
#include "library.h"
#include "link.h"
#include "screen.h"
#include "script.h"
#include "settings.h"
#include "sound.h"
#include "system.h"
#include "watch.h"
#include "words.h"

#include "version-pogue.h"

#include "backends/keymapper/keymapper.h"
#include "base/plugins.h"
#include "base/version.h"
#include "common/archive.h"
#include "common/config-manager.h"
#include "common/debug-channels.h"
#include "common/error.h"
#include "common/fs.h"
#include "common/osd_message_queue.h"
#include "common/translation.h"
#include "engines/engine.h"
#include "engines/metaengine.h"

#include <pogue_overlay_gl.h>
#include <pogue_overlay_sdl3.h>

#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <dlfcn.h>
#include <execinfo.h>
#include <ucontext.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>

namespace pogue {

namespace {

constexpr int SLOTS = 10;
constexpr uint64_t TURN = 1'000'000'000 / 60; // of a script
constexpr uint64_t OFTEN = 15;                // milliseconds between pictures of the menu alone
constexpr uint64_t HELD_BACK = 1'500;         // of slow pictures in a row, in which there may be one hitch or another
constexpr uint64_t ANSWER_WITHIN = 10'000;    // for a save asked of an engine that is busy

std::string s_hang; // for tests: where the main thread gets stuck, as by a mistake in an engine or a driver
int s_hang_seconds; // 0: for ever

struct Runner
{
  PogueOverlay* overlay = nullptr;
  PogueOverlaySDL3* helper = nullptr;
  PogueOverlayGL* gl = nullptr;
  std::string name; // for screenshots
  Game game;
  bool menu = true;         // there is one
  bool wants_pause = false; // it does
  bool in_menu = false;     // Menu is running, or ChooseSave
  bool choosing = false;
  bool quit = false, quit_told = false;
  uint64_t quit_at = 0, asked_at = 0;
  int save = -1, load = -1; // the menu's slots, that wait for the engine
  int start_with = 0; // the save the game is started again with
  uint64_t waiting_since = 0;
  int check = -1;           // the slot an engine is saving into by itself, or later than it says
  bool check_answers = false; // the menu waits for it
  int64_t check_before = 0;
  uint64_t check_at = 0;
  bool dirty = false;       // the menu has changed
  uint64_t shown_at = 0;
  uint64_t turn_at = 0; // the display's last turn that a picture took, in nanoseconds
  bool vsync = false;
  bool held_back = false; // so it goes without the display's rhythm
  uint64_t slow = 0;      // milliseconds
  int pictures = 0;
  uint64_t counted_at = 0;
  uint64_t looked_at = 0;
  bool updating = false;
};
Runner r;

std::optional<watch::Away> s_away;
int s_here;
bool s_in_engine;

// For a crash's lines in log.txt. Only what a signal handler may do: no printf
char* Put(char* at, const char* text, size_t most = 60)
{
  while (*text && most--) *at++ = *text++;
  return at;
}

char* PutNumber(char* at, uint64_t number, unsigned base = 16)
{
  if (base == 16) at = Put(at, "0x");
  char digits[24];
  int count = 0;
  do digits[count++] = "0123456789abcdef"[number % base]; while (number /= base);
  while (count) *at++ = digits[--count];
  return at;
}

// The signal, where it happened, and each caller's file and place in it, to be looked up in the program as it was built
void WriteCrash(int number, const siginfo_t* info, const void* context)
{
  const char* const name = number == SIGSEGV ? " SIGSEGV" : number == SIGBUS ? " SIGBUS" : number == SIGILL ? " SIGILL"
                           : number == SIGFPE ? " SIGFPE" : " SIGABRT";
  const mcontext_t& registers = static_cast<const ucontext_t*>(context)->uc_mcontext;
#ifdef __aarch64__
  const uint64_t counter = registers.pc;
#else
  const uint64_t counter = registers.gregs[REG_RIP];
#endif
  char line[200];
  char* end = Put(PutNumber(Put(line, "error crashed: signal "), number, 10), name);
  end = PutNumber(Put(end, " at "), counter);
  // (a signal that was sent, as by abort, has no address)
  if (info->si_code > 0) end = PutNumber(Put(end, ", for the address "), reinterpret_cast<uintptr_t>(info->si_addr));
  *end++ = '\n';
  [[maybe_unused]] ssize_t wrote = write(LogFile(), line, size_t(end - line));
  void* callers[40];
  const int count = backtrace(callers, 40);
  for (int i = 0; i < count; ++i)
  {
    Dl_info where{};
    const bool known = dladdr(callers[i], &where) && where.dli_fname;
    const char* file = known ? where.dli_fname : "?";
    for (const char* c = file; *c; ++c)
      if (*c == '/') file = c + 1;
    end = Put(Put(line, "  "), file);
    *end++ = '+';
    end = PutNumber(end, reinterpret_cast<uintptr_t>(callers[i]) - (known ? reinterpret_cast<uintptr_t>(where.dli_fbase) : 0));
    *end++ = ' ';
    end = Put(end, known && where.dli_sname ? where.dli_sname : "", 90);
    *end++ = '\n';
    wrote = write(LogFile(), line, size_t(end - line));
  }
}

void Crashed(int number, siginfo_t* info, void* context)
{
  // A crash while the lines about one are written ends the program at once
  static thread_local volatile std::sig_atomic_t writing;
  if (writing)
  {
    std::signal(number, SIG_DFL);
    raise(number);
    return;
  }
  if (!watch::Ending()) graphics::TryAnother("its driver crashed");
  static const char log[] = "error crashed: the game's program stopped by mistake\n";
  static const char json[] = "{\"error\": {\"code\": \"crashed\", \"message\": \"the program stopped by mistake\"}}\n";
  [[maybe_unused]] ssize_t wrote = write(LogFile(), log, sizeof log - 1);
  wrote = write(STDOUT_FILENO, json, sizeof json - 1);
  static std::atomic<bool> written;
  if (!written.exchange(true))
  {
    writing = 1;
    // Finding the callers takes the loader's lock: should the crash have left that held, the program still ends
    std::signal(SIGALRM, SIG_DFL);
    alarm(5);
    WriteCrash(number, info, context);
  }
  std::signal(number, SIG_DFL);
  raise(number);
}

void HandleSignals()
{
  struct sigaction end{};
  end.sa_handler = [](int) { watch::End(); };
  for (const int number : {SIGTERM, SIGINT, SIGHUP}) sigaction(number, &end, nullptr);
  struct sigaction late{};
  late.sa_handler = [](int) { if (!watch::Ending()) graphics::TryAnother("its driver doesn't answer"); };
  sigaction(SIGALRM, &late, nullptr);
  // The unwinder is loaded at its first use: that is now, not in the handler
  void* first[1];
  backtrace(first, 1);
  static uint8_t stack[1 << 16];
  const stack_t alternate{stack, 0, sizeof stack};
  sigaltstack(&alternate, nullptr);
  struct sigaction crash{};
  crash.sa_sigaction = Crashed;
  crash.sa_flags = SA_ONSTACK | SA_NODEFER | SA_SIGINFO;
  for (const int number : {SIGSEGV, SIGBUS, SIGABRT, SIGFPE, SIGILL}) sigaction(number, &crash, nullptr);
}

// ---- volume, screenshots

int StoredVolume()
{
  const std::string& chosen = Get("volume");
  if (chosen != "last") return std::atoi(chosen.c_str());
  const auto text = ReadFile(DataFolder() / "volume", 8);
  return text && !text->empty() ? std::clamp(std::atoi(std::string(text->begin(), text->end()).c_str()), 0, 100) : 100;
}

void SetVolume(int percent)
{
  Sound::SetVolume(percent);
  if (Get("volume") != "last") return;
  const std::string text = std::to_string(percent);
  WriteFile(DataFolder() / "volume", text.data(), text.size());
}

bool Screenshot()
{
  const char* folder = SDL_GetUserFolder(SDL_FOLDER_SCREENSHOTS);
  if (!folder) folder = SDL_GetUserFolder(SDL_FOLDER_PICTURES);
  const fs::path in = folder ? fs::path(folder) : DataFolder() / "screenshots";
  std::error_code error;
  fs::create_directories(in, error);
  char time[32];
  const std::time_t now = std::time(nullptr);
  std::strftime(time, sizeof time, " %Y-%m-%d %H-%M-%S", std::localtime(&now));
  std::string name = r.name.substr(0, 200);
  while (!ValidUtf8(name)) name.pop_back();
  for (char& c : name)
    if (c == '/' || uint8_t(c) < ' ') c = '_';
  if (name.empty() || name[0] == '.') name = "Game" + name;
  fs::path path = in / (name + time + ".png");
  for (int i = 2; fs::exists(path, error); ++i) path = in / (name + time + " " + std::to_string(i) + ".png");
  return video::SavePicture(Screen::Get()->Picture(), path);
}

// ---- saves. The menu's slots are the engines' 1 to 10; 0 is for autosave

bool CanSave() { return g_engine && g_engine->hasFeature(Engine::kSupportsSavingDuringRuntime); }
bool CanLoad() { return g_engine && g_engine->hasFeature(Engine::kSupportsLoadingDuringRuntime); }

fs::path SavesPath() { return ConfMan.getPath("savepath").toString('/').c_str(); }

// The file of a slot, by the engine's own word or, where it has names of its own for them, by the number they all end with
fs::path SaveFile(int number)
{
  std::error_code error;
  const fs::path path = SavesPath() / g_engine->getMetaEngine()->getSavegameFile(number, ConfMan.getActiveDomainName().c_str()).c_str();
  if (fs::exists(path, error)) return path;
  for (fs::directory_iterator it(SavesPath(), error), end; !error && it != end; it.increment(error))
  {
    const std::string kind = it->path().extension().string();
    const size_t digits = kind.find_first_of("0123456789");
    if (digits == 1 || digits == 2)
      if (kind.find_first_not_of("0123456789", digits) == kind.npos && kind.size() < 8 && std::atoi(kind.c_str() + digits) == number) return it->path();
  }
  return {};
}

bool HasSave(const MetaEngine& engine, const char* target, int number)
{
  if (engine.querySaveMetaInfos(target, number).isValid()) return true;
  // Not every engine answers that
  for (const SaveStateDescriptor& save : engine.listSaves(target))
    if (save.getSaveSlot() == number) return true;
  return false;
}

// When a slot was saved; 0: it is empty
int64_t SaveTime(int number)
{
  struct stat file;
  if (const fs::path path = SaveFile(number); !path.empty() && !stat(path.c_str(), &file)) return file.st_size ? file.st_mtime : 0;
  return HasSave(*g_engine->getMetaEngine(), ConfMan.getActiveDomainName().c_str(), number);
}

// Changes whenever anything is written among the saves
int64_t Stamp()
{
  uint64_t all = 1;
  std::error_code error;
  for (fs::directory_iterator it(SavesPath(), error), end; !error && it != end; it.increment(error))
  {
    struct stat file;
    if (it->path().extension() != ".tmp" && !stat(it->path().c_str(), &file))
      all += (uint64_t(file.st_mtim.tv_sec) * 1'000'000'007 + uint64_t(file.st_mtim.tv_nsec)) ^ (uint64_t(file.st_ino) * 0x9E3779B97F4A7C15u) ^ uint64_t(file.st_size);
  }
  return int64_t(all);
}

void ShowSlots()
{
  if (!CanSave() || !CanLoad() || !g_engine->getMetaEngine()) return;
  int slots = std::min(SLOTS, g_engine->getMetaEngine()->getMaximumSaveSlot());
  // A few engines save by themselves into one of these
  if (const int own = g_engine->getAutosaveSlot(); own > 0) slots = std::min(slots, own - 1);
  pogue_overlay_set_state_slots(r.overlay, slots);
  for (int slot = 0; slot < slots; ++slot) pogue_overlay_set_slot(r.overlay, slot, SaveTime(slot + 1));
}

void Answer(bool worked)
{
  r.save = r.load = -1;
  pogue_overlay_state_result(r.overlay, worked);
  r.dirty = true;
}

void Save(int slot)
{
  char name[32];
  const std::time_t now = std::time(nullptr);
  std::strftime(name, sizeof name, "%Y-%m-%d %H:%M", std::localtime(&now));
  bool worked = false;
  const uint64_t start = SDL_GetTicks();
  if (CanSave() && g_engine->canSaveGameStateCurrently())
  {
    watch::Saving(true);
    const int64_t before = Stamp();
    const Common::Error error = g_engine->saveGameState(slot + 1, name);
    watch::Saving(false);
    worked = error.getCode() == Common::kNoError;
    // Some engines only take note of it, and write it when they go on
    if (worked && Stamp() == before)
    {
      r.save = -1;
      r.check = slot, r.check_answers = true, r.check_before = before, r.check_at = SDL_GetTicks();
      return;
    }
    Log("save %d: %s in %d ms", slot + 1, worked ? "written" : ("error " + std::string(error.getDesc().c_str())).c_str(), int(SDL_GetTicks() - start));
  }
  else Log("save %d: the game can't be saved now", slot + 1);
  ShowSlots();
  Answer(worked);
}

void Load(int slot)
{
  bool worked = false;
  if (link::Linked()) Log("save %d: not loaded during a game over the network", slot + 1);
  else if (CanLoad() && g_engine->canLoadGameStateCurrently())
  {
    const Common::Error error = g_engine->loadGameState(slot + 1);
    worked = error.getCode() == Common::kNoError;
    Log("save %d: %s", slot + 1, worked ? "loaded" : ("error " + std::string(error.getDesc().c_str())).c_str());
  }
  // In an intro or a game's own first menu: it starts again, with this save
  else if (g_engine->hasFeature(Engine::kSupportsReturnToLauncher) && g_engine->getMetaEngine()->hasFeature(MetaEngine::kSupportsLoadingDuringStartup) &&
           SaveTime(slot + 1))
  {
    r.start_with = slot + 1;
    Common::Event event;
    event.type = Common::EVENT_RETURN_TO_LAUNCHER;
    g_system->getEventManager()->pushEvent(event);
    worked = true;
    Log("save %d: the game starts again with it", slot + 1);
  }
  else Log("save %d: the game can't load now", slot + 1);
  Answer(worked);
}

// ---- the window

bool HasInput() { return pogue_overlay_has_input(r.overlay); }

void DoActions()
{
  PogueOverlayAction action;
  while (pogue_overlay_sdl3_next_action(r.helper, &action))
  {
    r.dirty = true;
    switch (action.type)
    {
      case POGUE_OVERLAY_MENU_OPENED: events::InMenu(true); break;
      case POGUE_OVERLAY_MENU_CLOSED: events::InMenu(false); break;
      case POGUE_OVERLAY_SET_PAUSED: r.wants_pause = action.a; break;
      case POGUE_OVERLAY_SAVE_STATE: r.save = action.a, r.waiting_since = SDL_GetTicks(); break;
      case POGUE_OVERLAY_LOAD_STATE: r.load = action.a, r.waiting_since = SDL_GetTicks(); break;
      case POGUE_OVERLAY_SET_VOLUME: SetVolume(action.a); break;
      case POGUE_OVERLAY_SCREENSHOT: pogue_overlay_screenshot_result(r.overlay, Screenshot()); break;
      case POGUE_OVERLAY_QUIT: r.quit = true; break;
      default: break;
    }
  }
}

void DoEvent(const SDL_Event& event)
{
  if (event.type == SDL_EVENT_GAMEPAD_ADDED || event.type == SDL_EVENT_GAMEPAD_REMOVED)
  {
    input::Event(event);
    Common::Event changed;
    changed.type = Common::EVENT_INPUT_CHANGED;
    events::Add(changed);
  }
  if (!input::Ours(event)) return;
  if (r.held_back && (event.type == SDL_EVENT_WINDOW_FOCUS_GAINED || event.type == SDL_EVENT_WINDOW_RESTORED || event.type == SDL_EVENT_WINDOW_SHOWN))
  {
    // It is seen again
    r.held_back = false, r.vsync = true, r.slow = 0;
    video::SetVsync(true);
    Log("pace: the display's again");
  }
  if (event.type == SDL_EVENT_WINDOW_EXPOSED || event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) r.dirty = true;
  if (event.type == SDL_EVENT_KEY_DOWN && (event.key.scancode == SDL_SCANCODE_F11 ||
                                           (event.key.scancode == SDL_SCANCODE_RETURN && event.key.mod & SDL_KMOD_ALT)))
  {
    if (!event.key.repeat && !video::Inside()) SDL_SetWindowFullscreen(video::Window(), !(SDL_GetWindowFlags(video::Window()) & SDL_WINDOW_FULLSCREEN));
    return;
  }
  if (pogue_overlay_sdl3_event(r.helper, &event))
  {
    r.dirty = true;
    return;
  }
  if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) r.quit = true;
  events::Add(event);
}

void HangHere(const char* place)
{
  if (s_hang != place) return;
  s_hang.clear();
  Log("hang: %s", place);
  const uint64_t until = SDL_GetTicks() + uint64_t(s_hang_seconds) * 1000;
  while (SDL_GetTicks() < until || !s_hang_seconds) {}
}

// For tests: what the player does while the main thread is stuck, and so can't run the script
void DoLater(const std::string& what, double seconds)
{
  static std::string action;
  action = what;
  SDL_AddTimer(Uint32(seconds * 1000), [](void*, SDL_TimerID, Uint32) -> Uint32 {
    SDL_Event event{};
    const SDL_WindowID window = SDL_GetWindowID(video::Window());
    if (action == "close")
    {
      event.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
      event.window.windowID = window;
      SDL_PushEvent(&event);
    }
    else if (action == "keys")
      for (const SDL_Scancode code : {SDL_SCANCODE_LSHIFT, SDL_SCANCODE_ESCAPE})
      {
        event.type = SDL_EVENT_KEY_DOWN;
        event.key.windowID = window;
        event.key.scancode = code;
        event.key.mod = SDL_KMOD_LSHIFT;
        event.key.down = true;
        SDL_PushEvent(&event);
      }
    return 0;
  }, nullptr);
}

// The pointer, at a place in the game's own picture
void PointAt(float x, float y, SDL_Event* event)
{
  const video::Rect area = PictureArea(), picture = Screen::Get()->Picture();
  const float density = SDL_GetWindowPixelDensity(video::Window());
  const float width = float(std::max(1, Screen::Get()->GameWidth())), height = float(std::max(1, Screen::Get()->GameHeight()));
  x = (float(area.x + picture.x) + (x + 0.5f) * float(picture.width) / width) / density;
  y = (float(area.y + picture.y) + (y + 0.5f) * float(picture.height) / height) / density;
  if (event->type == SDL_EVENT_MOUSE_MOTION) event->motion.x = x, event->motion.y = y;
  else event->button.x = x, event->button.y = y;
}

void DoScript(const std::vector<std::string>& words)
{
  const std::string &what = words[0], &value = words.size() > 1 ? words[1] : what;
  const int number = std::atoi(value.c_str());
  if (what == "quit") r.quit = true;
  else if (what == "shot") Log("shot: %s", video::SavePicture(Screen::Get()->Picture(), value) ? "saved" : "error not saved");
  else if (what == "window") r.dirty = true, video::SaveWindow(value);
  else if (what == "save") r.save = number - 1, r.waiting_since = SDL_GetTicks();
  else if (what == "load") r.load = number - 1, r.waiting_since = SDL_GetTicks();
  else if (what == "menu") pogue_overlay_open(r.overlay);
  else if (what == "close") pogue_overlay_close(r.overlay);
  else if (what == "volume") SetVolume(number);
  else if (what == "screenshot") Log("screenshot: %s", Screenshot() ? "saved" : "error not saved");
  else if (what == "size" && words.size() > 2) SDL_SetWindowSize(video::Window(), number, std::atoi(words[2].c_str()));
  else if (what == "fullscreen") SDL_SetWindowFullscreen(video::Window(), value == "on");
  else if (what == "crash") *static_cast<volatile int*>(nullptr) = 0;
  else if (what == "term") raise(SIGTERM);
  else if (what == "hang") s_hang = value, s_hang_seconds = words.size() > 2 ? std::atoi(words[2].c_str()) : 0;
  else if (what == "later" && words.size() > 2) DoLater(words[2], std::atof(value.c_str()));
  else if ((what == "move" || what == "mousedown" || what == "mouseup") && words.size() > 2)
  {
    SDL_Event event{};
    event.type = what == "move" ? SDL_EVENT_MOUSE_MOTION : what == "mousedown" ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    if (what == "move") event.motion.windowID = SDL_GetWindowID(video::Window());
    else
    {
      event.button.windowID = SDL_GetWindowID(video::Window());
      event.button.button = words.size() > 3 && words[3] == "right" ? SDL_BUTTON_RIGHT : SDL_BUTTON_LEFT;
      event.button.down = what == "mousedown";
      event.button.clicks = 1;
    }
    PointAt(std::strtof(value.c_str(), nullptr), std::strtof(words[2].c_str(), nullptr), &event);
    SDL_PushEvent(&event);
  }
  else if (what == "text")
  {
    static std::string text;
    text = value;
    SDL_Event event{};
    event.type = SDL_EVENT_TEXT_INPUT;
    event.text.windowID = SDL_GetWindowID(video::Window());
    event.text.text = text.c_str();
    SDL_PushEvent(&event);
  }
  else if (what == "report")
  {
    const uint64_t now = SDL_GetTicks();
    const Common::Point mouse = Screen::Get()->Mouse();
    Log("report: %.1f pictures a second, pointer at %d,%d, %s, can save %d", double(r.pictures) * 1000 / double(std::max<uint64_t>(1, now - r.counted_at)),
        mouse.x, mouse.y, HasInput() ? "menu" : "game", int(CanSave() && g_engine->canSaveGameStateCurrently()));
    r.pictures = 0, r.counted_at = now;
  }
  else Log("error script: %s?", what.c_str());
}

void RunScript()
{
  static uint64_t next;
  const uint64_t now = SDL_GetTicksNS();
  if (!script::Active() || now < next) return;
  next = now > next + TURN ? now + TURN : next + TURN;
  script::Run(DoScript);
}

// The main thread is stuck, and a second one looks at what the player does. All of it is dealt with as ever if the main
// thread comes back, so this only looks for the wish to end
bool WantsOut(uint64_t stuck)
{
  constexpr uint64_t FROZEN = 10'000; // no disk or driver takes that long, so the menu won't open any more
  constexpr uint64_t FOR_MENU = 2'500;
  constexpr float BAR = 32, BUTTON = 46; // the title bar's, before its scale
  static SDL_Event events[256];
  if (SDL_HasEvent(SDL_EVENT_QUIT) || SDL_HasEvent(SDL_EVENT_WINDOW_CLOSE_REQUESTED)) return true;
  const bool keyboard = input::HasKeyboard();
  int count = !keyboard ? 0 : SDL_PeepEvents(events, int(std::size(events)), SDL_PEEKEVENT, SDL_EVENT_MOUSE_BUTTON_UP, SDL_EVENT_MOUSE_BUTTON_UP);
  int width, height;
  SDL_GetWindowSizeInPixels(video::Window(), &width, &height);
  const float density = SDL_GetWindowPixelDensity(video::Window()), bar = float(pogue_overlay_bar_height(r.overlay));
  for (int i = 0; i < count; ++i)
  {
    const SDL_MouseButtonEvent& button = events[i].button;
    const float x = button.x * density, y = button.y * density;
    if (button.button == SDL_BUTTON_LEFT && x >= float(width) - bar * BUTTON / BAR &&
        pogue_overlay_spot(r.overlay, x, y) == POGUE_OVERLAY_SPOT_BUTTON)
      return true;
  }
  if (!r.menu || stuck < FROZEN) return false;
  // What opens the menu, where quitting is
  const uint64_t now = SDL_GetTicksNS();
  const auto waited = [now](uint64_t at) { return now >= at + FOR_MENU * 1'000'000; };
  count = !keyboard ? 0 : SDL_PeepEvents(events, int(std::size(events)), SDL_PEEKEVENT, SDL_EVENT_KEY_DOWN, SDL_EVENT_KEY_DOWN);
  for (int i = 0; i < count; ++i)
    if (events[i].key.scancode == SDL_SCANCODE_ESCAPE && events[i].key.mod & SDL_KMOD_SHIFT && waited(events[i].key.timestamp)) return true;
  count = SDL_PeepEvents(events, int(std::size(events)), SDL_PEEKEVENT, SDL_EVENT_GAMEPAD_BUTTON_DOWN, SDL_EVENT_GAMEPAD_BUTTON_UP);
  std::map<SDL_JoystickID, unsigned> held;
  for (int i = 0; i < count; ++i)
  {
    const SDL_GamepadButtonEvent& button = events[i].gbutton;
    const unsigned bit = button.button == SDL_GAMEPAD_BUTTON_BACK ? 1 : button.button == SDL_GAMEPAD_BUTTON_EAST ? 2 : 0;
    unsigned& now_held = held[button.which];
    now_held = button.down ? now_held | bit : now_held & ~bit;
    if (now_held == 3 && waited(button.timestamp)) return true;
  }
  return false;
}

bool Ending() { return r.quit || watch::Ending(); }

// ---- the start

bool LockSaves(const std::string& folder)
{
  const int file = open((DataFolder() / "locks" / folder).c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0644);
  return file < 0 || !flock(file, LOCK_EX | LOCK_NB) || errno != EWOULDBLOCK;
}

void MakeOverlay(const Launch& launch)
{
  PogueOverlaySettings settings;
  pogue_overlay_settings_init(&settings);
  if (!launch.title.empty() || !settings.title) settings.title = r.name.c_str();
  else r.name = settings.title;
  r.menu = settings.menu;
  if (video::Inside()) settings.bar = false;
  settings.log = [](void*, const char* line) { Log("menu: %s", line); };
  r.overlay = pogue_overlay_new(&settings);
}

// What the desktop knows the window by: POGUE_OVERLAY_APP_ID, the name of the game's own desktop entry, else "pogue-game".
// Not Pogue's own, as its entry's picture would then stand for every game
const char* AppId()
{
  const char* given = std::getenv("POGUE_OVERLAY_APP_ID");
  const size_t length = given ? std::strlen(given) : 0;
  const auto fine = [](unsigned char c) { return std::isalnum(c) || c == '.' || c == '-' || c == '_'; };
  const bool fits = length && length <= 200 && std::all_of(given, given + length, fine);
  return fits ? given : "pogue-game";
}

void SetIcon()
{
  const char* path = std::getenv("POGUE_OVERLAY_ICON");
  if (SDL_Surface* icon = path && *path ? SDL_LoadPNG(path) : nullptr)
  {
    SDL_SetWindowIcon(video::Window(), icon);
    SDL_DestroySurface(icon);
  }
}

// The language of what ScummVM itself says, from the menu's
std::string EngineLanguage()
{
  static const std::map<std::string, std::string> names = {
    {"de", "de_DE"}, {"fr", "fr_FR"}, {"es", "es_ES"}, {"it", "it_IT"}, {"pl", "pl_PL"}, {"pt", "pt_BR"},
    {"ru", "ru_RU"}, {"uk", "uk_UA"}, {"tr", "tr"}, {"ja", "ja"}, {"ko", "ko"}, {"zh", "zh_Hans"}, {"ar", "ar"}};
  if (Language() == "zh-TW") return "zh_Hant";
  const auto it = names.find(Language().substr(0, 2));
  return it == names.end() ? "en" : it->second;
}

// The game's own settings file: what its engine changes stays there. What is given to launch goes before it
void ReadConfig()
{
  const fs::path path = DataFolder() / "config" / (r.game.id + ".ini");
  const Common::Path file(path.c_str(), Common::Path::kNativeSeparator);
  std::error_code error;
  if (fs::exists(path, error) && !ConfMan.loadConfigFile(file, Common::Path()))
  {
    Log("warning config: %s is damaged, and set aside", path.filename().c_str());
    fs::rename(path, path.string() + ".damaged", error);
  }
  if (!fs::exists(path, error)) ConfMan.loadConfigFile(file, Common::Path());
  MakeTarget(r.game);
}

void Configure()
{
  const auto set = [](const char* name, const std::string& value) { ConfMan.set(name, value.c_str(), Common::ConfigManager::kTransientDomain); };
  ConfMan.setPath("savepath", Common::Path((DataFolder() / "saves" / SavesFolder(r.game)).c_str(), Common::Path::kNativeSeparator),
                  Common::ConfigManager::kTransientDomain);
  if (const std::string& extra = Get("extra_data"); !extra.empty())
    ConfMan.setPath("extrapath", Common::Path(extra.c_str(), Common::Path::kNativeSeparator), Common::ConfigManager::kTransientDomain);
  set("aspect_ratio", On("correct_shape") ? "true" : "false");
  set("filtering", Get("screen") == "smooth" ? "true" : "false");
  set("stretch_mode", "fit");
  set("antialiasing", Get("smooth_edges") == "off" ? "0" : Get("smooth_edges"));
  set("confirm_exit", "false");
  set("gui_return_to_launcher_at_exit", "false");
  set("autosave_period", On("autosave") ? "300" : "0");
  set("gui_language", EngineLanguage());
  set("kbdmouse_speed", std::to_string(std::atoi(Get("pointer_speed").c_str()) - 1));

  const std::string& music = Get("music");
  if (music == "general_midi") set("music_driver", "fluidsynth"), set("gm_device", "fluidsynth");
  else if (music == "mt32")
  {
    set("music_driver", "mt32"), set("mt32_device", "mt32");
  }
  else set("music_driver", "adlib");
  // For music that only knows General MIDI there is only this
  if (music != "mt32") set("gm_device", "fluidsynth");

  const std::string& speech = Get("speech");
  if (speech != "game")
  {
    set("speech_mute", speech == "text" ? "true" : "false");
    set("subtitles", speech == "voice" ? "false" : "true");
  }
  for (const auto& [name, value] : GivenToEngine()) set(name.c_str(), value);
}

void SetUpPicture()
{
  g_system->beginGFXTransaction();
  g_system->setGraphicsMode(ConfMan.get("gfx_mode").c_str());
  g_system->setStretchMode(ConfMan.get("stretch_mode").c_str());
  if (Get("screen") != "smooth") g_system->setShader(Common::Path((Get("screen") == "sharp" ? "sharp.glslp" : "scanlines.glslp")));
  g_system->initSize(320, 200);
  g_system->setFeatureState(OSystem::kFeatureAspectRatioCorrection, ConfMan.getBool("aspect_ratio"));
  g_system->setFeatureState(OSystem::kFeatureFilteringMode, ConfMan.getBool("filtering"));
  if (const auto error = g_system->endGFXTransaction()) Log("warning graphics: settings refused: %x", int(error));
  g_system->applyBackendSettings();
  g_system->fillScreen(0);
}

void SetUpKeys()
{
  Common::Keymapper* mapper = g_system->getEventManager()->getKeymapper();
  mapper->clear();
  mapper->registerHardwareInputSet(g_system->getHardwareInputSet(), g_system->getKeymapperDefaultBindings());
  if (Common::Keymap* keymap = g_system->getEventManager()->getGlobalKeymap()) mapper->addGlobalKeymap(keymap);
}

// The part of ScummVM's own start that runs a game
Common::Error Run()
{
  const Plugin* detection = EngineMan.findDetectionPlugin(r.game.engine.c_str());
  const Plugin* plugin = PluginMan.findEnginePlugin(r.game.engine.c_str());
  if (!detection || !plugin) return Common::kEnginePluginNotFound;
  const Common::String target = ConfMan.getActiveDomainName();
  DetectedGame game;
  const void* descriptor = nullptr;
  Common::Error error = detection->get<MetaEngineDetection>().identifyGame(game, &descriptor);
  if (error.getCode() != Common::kNoError) return error;
  MetaEngine& meta = plugin->get<MetaEngine>();
  DebugMan.addAllDebugChannels(detection->get<MetaEngineDetection>().getDebugChannels());
  meta.registerDefaultSettings(target);
  // Where autosave saved last, if it ever did
  if (r.start_with > 0) ConfMan.setInt("save_slot", std::exchange(r.start_with, 0), Common::ConfigManager::kTransientDomain);
  else if (const int slot = meta.getAutosaveSlot(); On("resume") && slot >= 0 && HasSave(meta, target.c_str(), slot))
    ConfMan.setInt("save_slot", slot, Common::ConfigManager::kTransientDomain);
  Engine* engine = nullptr;
  error = meta.createInstance(g_system, &engine, game, descriptor);
  if (error.getCode() == Common::kNoError && engine && engine->gameTypeHasAddOns()) error = engine->updateAddOns(&meta);
  if (error.getCode() != Common::kNoError || !engine)
  {
    meta.deleteInstance(engine, game, descriptor);
    return error.getCode() == Common::kNoError ? Common::Error(Common::kUnknownError) : error;
  }
  engine->setMetaEngine(&meta);
  engine->initializePath(Common::FSNode(ConfMan.getPath("path")));
  if (ConfMan.hasKey("extrapath")) SearchMan.addDirectory(Common::FSNode(ConfMan.getPath("extrapath")));
  if (Get("music") == "mt32") SearchMan.addDirectory(Common::FSNode(Common::Path(Get("mt32_roms").c_str(), Common::Path::kNativeSeparator)));
  Common::EventManager* events = g_system->getEventManager();
  Common::KeymapArray keymaps = meta.initKeymaps(target.c_str());
  for (Common::Keymap* keymap : keymaps) events->getKeymapper()->addGameKeymap(keymap);
  g_system->applyBackendSettings();
  g_system->engineInit();
  events->purgeKeyboardEvents();
  events->purgeMouseEvents();
  ShowSlots();
  s_in_engine = true;
  s_away.emplace();
  error = engine->run();
  s_away.reset();
  s_in_engine = false;
  g_system->engineDone();
  // It may still write something
  watch::Saving(true);
  events->getKeymapper()->cleanupGameKeymaps();
  meta.deleteInstance(engine, game, descriptor);
  watch::Saving(false);
  ConfMan.removeKey("save_slot", Common::ConfigManager::kTransientDomain);
  events->purgeKeyboardEvents();
  events->purgeMouseEvents();
  SearchMan.clear();
  return error;
}

int End(int status)
{
  watch::End(status);
  HangHere("end");
  input::Close();
  Sound::Close();
  if (r.gl) pogue_overlay_gl_free(r.gl);
  if (r.helper) pogue_overlay_sdl3_detach(r.helper);
  if (r.overlay) pogue_overlay_free(r.overlay);
  video::Close();
  // The engines' own threads and lists go with the program
  std::fflush(nullptr);
  graphics::Works();
  _exit(status);
}

void TellFailure(const std::string& reason)
{
  if (g_engine && s_in_engine) Fail("game-stopped", "the game can't go on: " + reason);
  else Fail("core-failed", "the game can't be started: " + reason);
}

} // namespace

// ---- for the engines

Here::Here() : main(SDL_IsMainThread())
{
  if (main && s_in_engine && !s_here++) s_away.reset();
}

Here::~Here()
{
  if (main && s_in_engine && !--s_here) s_away.emplace();
}

video::Rect PictureArea()
{
  video::Rect area{};
  pogue_overlay_picture_rect(r.overlay, &area.x, &area.y, &area.width, &area.height);
  return area;
}

void Present()
{
  const Here here;
  if (!here.main) return;
  int width, height;
  SDL_GetWindowSizeInPixels(video::Window(), &width, &height);
  video::Begin(PictureArea());
  pogue_overlay_gl_draw(r.gl, r.overlay, width, height);
  video::End();
  const uint64_t before = SDL_GetTicks();
  {
    // A driver that is stuck doesn't keep the player from closing the window
    const watch::Away away;
    HangHere("picture");
    video::Show();
  }
  const uint64_t now = SDL_GetTicks();
  // A window that isn't seen can be held back by the desktop, and the game's clock runs on
  r.slow = now - before > 60 ? r.slow + (now - before) : 0;
  if (r.vsync && r.slow > HELD_BACK) r.vsync = false, r.held_back = true, video::SetVsync(false), Log("pace: without the display's");
  r.shown_at = now;
  r.turn_at = SDL_GetTicksNS();
  r.dirty = false;
  ++r.pictures;
  graphics::Works();
}

void SamePicture()
{
  const Here here;
  if (!here.main || !r.vsync) return;
  const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(video::Window()));
  const uint64_t turn = uint64_t(1e9 / (mode && mode->refresh_rate > 1 ? mode->refresh_rate : 60)), now = SDL_GetTicksNS();
  if (now < r.turn_at + turn) SDL_DelayNS(r.turn_at + turn - now);
  r.turn_at = std::max(r.turn_at + turn, now);
}

void Update()
{
  if (!SDL_IsMainThread() || !r.helper || r.updating) return;
  r.updating = true;
  HangHere("frame");
  RunScript();
  SDL_Event event;
  while (SDL_PollEvent(&event)) DoEvent(event);
  const int32_t change = pogue_overlay_next_change(r.overlay);
  pogue_overlay_sdl3_update(r.helper);
  DoActions();
  if (change >= 0 && change <= int32_t(OFTEN)) r.dirty = true;
  const uint64_t now = SDL_GetTicks();
  if ((r.save >= 0 || r.load >= 0) && !r.in_menu && now - r.waiting_since > ANSWER_WITHIN)
  {
    Log("save: the game was busy for too long");
    Answer(false);
  }
  if (r.check >= 0 && r.looked_at != now / 50)
  {
    r.looked_at = now / 50;
    const bool written = Stamp() != r.check_before;
    if (written || now - r.check_at > 3000)
    {
      ShowSlots();
      if (r.check_answers)
      {
        Log("save %d: %s", r.check + 1, written ? "written" : "error the game didn't write it");
        Answer(written);
      }
      r.check = -1, r.check_answers = false;
    }
  }
  const video::Rect area = PictureArea();
  if (Screen::Get()) Screen::Get()->Resize(area.width, area.height);
  if (r.dirty && now - r.shown_at >= OFTEN) Present();
  r.updating = false;
}

bool WantsMenu()
{
  if (!r.overlay || !g_engine || r.in_menu || r.check_answers || g_engine->isPaused() || Ending()) return false;
  const uint64_t now = SDL_GetTicks();
  const bool wants = r.save >= 0 || r.load >= 0 || (HasInput() && r.wants_pause && !link::Linked());
  if (!wants || now - r.asked_at < 100) return false;
  r.asked_at = now;
  return true;
}

bool WantsQuit()
{
  if (!Ending()) return false;
  const uint64_t now = SDL_GetTicks();
  // (what is saved last would take the place of a save that isn't written yet)
  if (r.check_answers && now - r.check_at < 1000) return false;
  if (!r.quit_told)
  {
    r.quit_told = true;
    if (g_engine && s_in_engine && On("autosave") && !g_engine->isPaused())
    {
      watch::Saving(true);
      g_engine->saveAutosaveIfEnabled();
      watch::Saving(false);
    }
    Log(watch::Ending() ? "told to end" : "closed by the player");
    watch::End();
  }
  else if (now - r.quit_at < 200) return false;
  r.quit_at = now;
  return true;
}

void Menu()
{
  const Here here;
  if (!r.overlay || !g_engine || r.in_menu) return;
  // An engine opens it by itself, for its own key for saving
  const bool pending = r.save >= 0 || r.load >= 0;
  if (!HasInput() && !pending && r.menu) pogue_overlay_open(r.overlay);
  r.in_menu = true;
  ShowSlots();
  {
    PauseToken paused;
    for (;;)
    {
      Update();
      if (Ending() || r.load >= 0) break;
      const bool pause = HasInput() && r.wants_pause && !link::Linked();
      if (pause && !paused.isActive()) paused = g_engine->pauseEngine();
      if (r.save >= 0) Save(r.save);
      if (r.check_answers) break;
      if (!pause) break;
      g_system->updateScreen();
      SDL_Delay(8);
    }
  }
  if (r.load >= 0 && !Ending()) Load(r.load);
  r.in_menu = false;
  events::LetGo();
}

int ChooseSave(bool saving)
{
  const Here here;
  if (!r.overlay || !r.menu || !g_engine || r.in_menu) return -1;
  ShowSlots();
  pogue_overlay_open(r.overlay);
  r.in_menu = true;
  int chosen = -1;
  {
    PauseToken paused = g_engine->pauseEngine();
    const uint64_t start = SDL_GetTicks();
    while (!Ending())
    {
      Update();
      if (saving && r.save >= 0)
      {
        chosen = r.save;
        r.check = chosen, r.check_answers = false, r.check_before = Stamp(), r.check_at = SDL_GetTicks();
      }
      else if (!saving && r.load >= 0) chosen = r.load;
      if (r.save >= 0 || r.load >= 0)
      {
        // The other one was chosen: it can't be done from here
        Answer(chosen >= 0);
        if (chosen >= 0) break;
      }
      if (!HasInput() && SDL_GetTicks() - start > 500) break;
      g_system->updateScreen();
      SDL_Delay(8);
    }
  }
  pogue_overlay_close(r.overlay);
  r.in_menu = false;
  events::LetGo();
  return chosen < 0 ? -1 : chosen + 1;
}

// An engine that leaves from the middle of what it does
void LeftByEngine()
{
  if (!SDL_IsMainThread()) return;
  Log("ended by the game");
  ConfMan.flushToDisk();
  End(0);
}

void FailedInEngine(const std::string& reason)
{
  static std::atomic<bool> already;
  if (already.exchange(true)) for (;;) SDL_Delay(1000);
  TellFailure(Renamed(reason));
  watch::End(1);
  if (SDL_IsMainThread() && !video::Gone()) video::Close();
  _exit(1);
}

int Play(const Launch& launch)
{
  const uint64_t started = SDL_GetTicks();
  std::error_code error;
  const fs::path data = DataFolder();
  StartSystem();
  Problem problem;
  const std::vector<Game> games = FindGames(launch.path, &problem);
  if (games.empty() || !ChooseGame(games, launch.game, &r.game, &problem)) return Fail(problem.code.c_str(), problem.message);
  if (r.game.support == Support::Unsupported) return Fail("unsupported-game", r.game.name + " can't be played");
  if (!r.game.needs.empty()) return Fail("missing-data", r.game.name + " needs the file " + r.game.needs + ", in the folder extra_data names");
  if (!script::Read()) return Fail("bad-script", "SCUMMVM_POGUE_SCRIPT can't be read");
  const std::string saves = SavesFolder(r.game);
  for (const fs::path& folder : {data / "config", data / "locks", data / "saves" / saves})
  {
    fs::create_directories(folder, error);
    if (error || access(folder.c_str(), W_OK)) return Fail("data-folder", "can't write to " + data.string());
  }
  if (!LockSaves(saves)) return Fail("already-running", "the game is running already");
  if (Get("music") == "mt32" && Get("mt32_roms").empty()) return Fail("bad-setting", "music=mt32 needs mt32_roms");
  StartLog(graphics::AnotherTry());
  Log("scummvm-pogue %s, core %s", SCUMMVM_POGUE_VERSION, gScummVMVersion);
  r.name = !launch.title.empty() ? launch.title : r.game.name;

  watch::Start();
  HandleSignals();
  graphics::Choose();
  SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
  SDL_SetHint(SDL_HINT_ENABLE_SCREEN_KEYBOARD, "0");
  SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
  SDL_SetAppMetadata(r.name.c_str(), nullptr, AppId());
  input::Prepare();
  if (!SDL_Init(SDL_INIT_VIDEO)) return Fail("no-window", std::string("no window can be shown: ") + SDL_GetError());
  MakeOverlay(launch);
  if (!video::Open(r.name, launch.windowed, pogue_overlay_sdl3_window_flags(r.overlay)))
  {
    const std::string reason = SDL_GetError();
    graphics::TryAnother(reason.c_str());
    return Fail("no-window", "no window with OpenGL 3.3 can be shown: " + reason), End(1);
  }
  SetIcon();
  r.helper = pogue_overlay_sdl3_attach(r.overlay, video::Window());
  input::Share(r.helper);
  r.gl = pogue_overlay_gl_new(reinterpret_cast<PogueOverlayGLFunction (*)(const char*)>(SDL_GL_GetProcAddress));
  video::Show();
  graphics::Opened();
  if (!video::Accelerated()) graphics::TryAnother("the processor draws in its place");
  r.vsync = video::Accelerated() && !link::Linked();
  video::SetVsync(r.vsync);

  // After the menu, which opens all it finds as it starts, and from here on those it is told of
  if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD)) Log("warning controllers: %s", SDL_GetError());
  script::Start();
  input::Open();
  SDL_StartTextInput(video::Window());

  ReadConfig();
  Configure();
  StartPlaying();
  const int volume = StoredVolume();
  Sound::SetVolume(volume);
  pogue_overlay_set_volume(r.overlay, volume);
  pogue_overlay_set_screenshot(r.overlay, true);
  watch::Look(WantsOut);
  TransMan.setLanguage(ConfMan.get("gui_language"));
  SetUpPicture();
  g_system->getEventManager()->init();
  Common::OSDMessageQueue::instance().registerEventSource();
  SetUpKeys();
  r.counted_at = SDL_GetTicks();
  Log("game: %s, %s, engine %s, %s %s", r.game.id.c_str(), r.game.name.c_str(), r.game.engine.c_str(), r.game.platform.c_str(), r.game.language.c_str());
  Log("started in %d ms", int(SDL_GetTicks() - started));

  Common::Error result = Run();
  while (r.start_with > 0 && !Ending() && result.getCode() == Common::kNoError)
  {
    g_system->getEventManager()->resetReturnToLauncher();
    g_system->getEventManager()->resetQuit();
    result = Run();
  }
  const bool bad = result.getCode() != Common::kNoError && result.getCode() != Common::kUserCanceled;
  Log(bad ? "error ended: %s" : "ended%.0s", result.getDesc().c_str());
  watch::Saving(true);
  ConfMan.flushToDisk();
  watch::Saving(false);
  if (bad && !Ending())
  {
    s_in_engine = false;
    TellFailure(Renamed(result.getDesc().c_str()));
    return End(1);
  }
  return End(0);
}

} // namespace pogue
