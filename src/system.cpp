#include "system.h"

#include "events.h"
#include "play.h"
#include "screen.h"
#include "settings.h"
#include "sound.h"
#include "video.h"
#include "watch.h"

#include "backends/events/default/default-events.h"
#include "backends/fs/posix/posix-fs-factory.h"
#include "backends/keymapper/hardware-input.h"
#include "backends/modular-backend.h"
#include "backends/saves/default/default-saves.h"
#include "backends/timer/default/default-timer.h"
#include "base/commandLine.h"
#include "base/plugins.h"
#include "common/config-manager.h"
#include "common/fs.h"
#include "common/mutex.h"
#include "engines/engine.h"

#include <SDL3/SDL.h>

#include <unistd.h>

#include <ctime>
#include <mutex>
#include <set>

namespace pogue {

namespace {

class Mutex final : public Common::MutexInternal
{
public:
  ~Mutex() override { SDL_DestroyMutex(mutex_); }
  bool lock() override { return SDL_LockMutex(mutex_), true; }
  bool unlock() override { return SDL_UnlockMutex(mutex_), true; }

private:
  SDL_Mutex* mutex_ = SDL_CreateMutex();
};

// Looks every 10 ms while the game has a timer, and hardly ever while it has none
class Timers final : public DefaultTimerManager
{
public:
  Timers() { Start(); }
  ~Timers() override { SDL_RemoveTimer(timer_); }

  bool installTimerProc(TimerProc proc, int32 interval, void* data, const Common::String& id) override
  {
    {
      // before it can run, as it may remove itself
      const std::lock_guard<std::mutex> lock(changing_);
      procs_.insert(proc);
    }
    const bool installed = DefaultTimerManager::installTimerProc(proc, interval, data, id);
    const std::lock_guard<std::mutex> lock(changing_);
    if (resting_)
    {
      SDL_RemoveTimer(timer_);
      Start();
    }
    return installed;
  }

  void removeTimerProc(TimerProc proc) override
  {
    DefaultTimerManager::removeTimerProc(proc);
    const std::lock_guard<std::mutex> lock(changing_);
    procs_.erase(proc);
  }

private:
  static constexpr Uint32 EVERY = 10;
  static constexpr Uint32 RESTING = 500; // getMillis has to be asked more often than every 2000

  void Start()
  {
    resting_ = false;
    timer_ = SDL_AddTimer(EVERY, [](void* self, SDL_TimerID, Uint32) -> Uint32 { return static_cast<Timers*>(self)->Look(); }, this);
  }

  Uint32 Look()
  {
    handler();
    const std::lock_guard<std::mutex> lock(changing_);
    resting_ = procs_.empty();
    return resting_ ? RESTING : EVERY;
  }

  SDL_TimerID timer_;
  std::mutex changing_; // never held while the game's timers run
  std::set<TimerProc> procs_;
  bool resting_;
};

std::string s_last_error;

class System final : public ModularMixerBackend, public ModularGraphicsBackend, Common::EventSource
{
public:
  System() { _fsFactory = new POSIXFilesystemFactory(); }

  void initBackend() override
  {
    _timerManager = new Timers();
    _savefileManager = new DefaultSaveFileManager();
    _eventManager = new DefaultEventManager(this);
    _graphicsManager = new Screen();
    _mixerManager = new Sound();
    _mixerManager->init();
    BaseBackend::initBackend();
  }

  bool hasFeature(Feature feature) override
  {
    switch (feature)
    {
      case kFeatureFullscreenMode: case kFeatureVSync: case kFeatureNoQuit: case kFeatureOpenUrl: case kFeatureIconifyWindow: return false;
      case kFeatureClipboardSupport: case kFeatureKbdMouseSpeed: case kFeatureJoystickDeadzone: return true;
      case kFeatureTouchscreen: return false;
      default: return ModularGraphicsBackend::hasFeature(feature);
    }
  }

  bool pollEvent(Common::Event& event) override { return events::Next(&event); }

  Common::MutexInternal* createMutex() override { return new Mutex(); }
  // The games' clock. The timer asks for it twice a second at least, so a long time without a question is one in which the program was
  // stopped as a whole, and for the game that time wasn't
  uint32 getMillis(bool) override
  {
    static std::mutex mutex;
    static uint64_t asked, lost;
    const std::lock_guard<std::mutex> lock(mutex);
    const uint64_t now = SDL_GetTicks();
    if (asked && now - asked > 2000) lost += now - asked;
    asked = now;
    return uint32(now - lost);
  }
  void delayMillis(uint milliseconds) override { events::Wait(milliseconds); }
  void getTimeAndDate(TimeDate& date, bool) const override
  {
    const std::time_t now = std::time(nullptr);
    std::tm time{};
    localtime_r(&now, &time);
    date.tm_sec = time.tm_sec, date.tm_min = time.tm_min, date.tm_hour = time.tm_hour, date.tm_mday = time.tm_mday;
    date.tm_mon = time.tm_mon, date.tm_year = time.tm_year, date.tm_wday = time.tm_wday;
  }

  void quit() override { LeftByEngine(); fatalError(); }
  void fatalError() override { FailedInEngine(s_last_error); }

  void logMessage(LogMessageType::Type type, const char* message) override
  {
    std::string text = message;
    while (!text.empty() && (text.back() == '\n' || text.back() == ' ')) text.pop_back();
    if (type == LogMessageType::kError) s_last_error = text;
    // Without a window it only says what is where, and what it makes of the files is of no interest
    if (text.empty() || (!video::Window() && type != LogMessageType::kError)) return;
    Log("%s%s", type == LogMessageType::kError ? "error engine: " : type == LogMessageType::kWarning ? "warning engine: " : "engine: ", text.c_str());
  }

  void addSysArchivesToSearchSet(Common::SearchSet& set, int priority) override
  {
    const Common::Path folder(ProgramData().c_str(), Common::Path::kNativeSeparator);
    set.add("pogue-data", new Common::FSDirectory(folder, 4), priority);
  }

  Common::HardwareInputSet* getHardwareInputSet() override { return events::Devices(); }
  void* getOpenGLProcAddress(const char* name) const override { return video::Function(name); }
  OpenGL::ContextType getOpenGLType() const override { return OpenGL::kContextGL; }
  Common::Array<uint> getSupportedAntiAliasingLevels() const override
  {
    Common::Array<uint> levels;
    for (const uint each : {2, 4, 8}) levels.push_back(each);
    return levels;
  }

  bool hasTextInClipboard() override { return SDL_HasClipboardText(); }
  Common::U32String getTextFromClipboard() override
  {
    char* text = SDL_GetClipboardText();
    const Common::U32String result(text ? text : "");
    SDL_free(text);
    return result;
  }
  bool setTextInClipboard(const Common::U32String& text) override { return SDL_SetClipboardText(text.encode().c_str()); }

  Common::Path getDefaultConfigFileName() override
  {
    return Common::Path((DataFolder() / "settings.ini").c_str(), Common::Path::kNativeSeparator);
  }
};

void Default(const char* name, const fs::path& path)
{
  ConfMan.registerDefault(name, Common::Path(path.c_str(), Common::Path::kNativeSeparator));
}

} // namespace

fs::path ProgramData()
{
  std::error_code error;
  static const fs::path folder = fs::read_symlink("/proc/self/exe", error).parent_path() / "data";
  return folder;
}

void StartSystem()
{
  if (g_system) return;
  g_system = new System();
  Base::registerDefaults();
  Default("savepath", DataFolder() / "saves");
  Default("soundfont", "soundfont.sf2");
  ConfMan.registerDefault("enable_unsupported_game_warning", false);
  ConfMan.registerDefault("enable_unsupported_addon_warning", false);
  ConfMan.registerDefault("always_run_fallback_detection_extern", true);
  PluginManager::instance().init();
  PluginManager::instance().loadAllPlugins();
  PluginManager::instance().loadDetectionPlugin();
}

void StartPlaying() { g_system->initBackend(); }

void MakeTarget(const Game& game)
{
  const Common::String target = game.id.c_str();
  ConfMan.addGameDomain(target);
  ConfMan.setActiveDomain(target);
  const auto set = [&](const std::string& name, const std::string& value) {
    if (value.empty()) ConfMan.removeKey(name.c_str(), target);
    else ConfMan.set(name.c_str(), value.c_str(), target);
  };
  set("engineid", game.engine);
  set("gameid", game.game);
  set("description", game.name);
  set("extra", game.version);
  set("language", game.language);
  set("platform", game.platform);
  set("guioptions", game.options);
  for (const auto& [name, value] : game.extra) set(name, value);
  ConfMan.setPath("path", Common::Path(game.path.c_str(), Common::Path::kNativeSeparator), target);
}

std::string Renamed(std::string text)
{
  static const std::string name = "ScummVM";
  for (size_t at = 0; (at = text.find(name, at)) != text.npos;) text.replace(at, name.size(), "Pogue"), at += 5;
  return text;
}

} // namespace pogue
