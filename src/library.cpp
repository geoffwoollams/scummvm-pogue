#include "library.h"

#include "link.h"
#include "settings.h"
#include "system.h"

#include "base/plugins.h"
#include "common/config-manager.h"
#include "common/fs.h"
#include "engines/engine.h"
#include "engines/game.h"
#include "engines/metaengine.h"

#include <algorithm>
#include <fstream>
#include <map>
#include <set>

namespace pogue {

namespace {

constexpr int DEEPEST = 2;          // folders in the folder that are looked into
constexpr size_t MOST_FOLDERS = 4000;

// An engine for games of many makers knows its games by their files' insides, so a game it was never told of is still its
// own. The others go by names alone where the contents are new to them, and those can be anybody's
const std::set<std::string> KNOWS_BY_CONTENT = {"ags", "wintermute", "sci", "agi", "sludge", "scumm"};

// Games that take over a character from the one before it: ScummVM looks for the file among the saves
const std::map<std::string, std::string> SERIES = {
  {"qfg1", "qfg"}, {"qfg1vga", "qfg"}, {"qfg2", "qfg"}, {"qfg3", "qfg"}, {"qfg4", "qfg"}};

struct Found
{
  Game game;
  std::vector<std::string> files; // that it was recognised by, in small letters
};

bool IsImage(const fs::path& path)
{
  static const std::set<std::string> kinds = {".iso", ".cue", ".bin", ".img", ".chd", ".mdf", ".mds", ".nrg", ".ccd", ".toast", ".cdr"};
  return kinds.count(Lower(path.extension().string()));
}

Support SupportOf(const DetectedGame& game)
{
  switch (game.gameSupportLevel)
  {
    case kStableGame: return Support::Full;
    case kTestingGame: case kWarningGame: return Support::Testing;
    case kUnstableGame: return Support::Unstable;
    default: return Support::Unsupported;
  }
}

// Files that some engines read what the games lack from, and that don't come with this program
std::string Needs(const Game& game)
{
  static const std::map<std::string, std::string> files = {
    {"cryomni3d", "cryomni3d.dat"}, {"freescape", "freescape.dat"}, {"kyra", "kyra.dat"}, {"macventure", "macventure.dat"},
    {"mm", "mm.dat"}, {"mortevielle", "mort.dat"}, {"myst3", "myst3.dat"}, {"nancy", "nancy.dat"}, {"neverhood", "neverhood.dat"}, {"teenagent", "teenagent.dat"},
    {"titanic", "titanic.dat"}, {"toon", "toon.dat"}, {"ultima", "ultima.dat"}};
  std::string file;
  if (const auto it = files.find(game.engine); it != files.end()) file = it->second;
  if (game.engine == "ultima" && (game.game == "ultima8" || game.game == "remorse" || game.game == "regret")) file.clear();
  if (game.engine == "darkseed" && game.language.compare(0, 2, "zh") == 0) file = "darkseed.dat";
  if (file.empty()) return file;
  std::error_code error;
  for (const fs::path& folder : {ProgramData(), fs::path(Get("extra_data")), game.path})
    if (!folder.empty() && fs::exists(folder / file, error)) return {};
  return file;
}

// SCUMM's versions that nobody has listed go by the names of files alone: whether one of those begins as its index does
bool HasScummIndex(const fs::path& folder)
{
  static const std::set<std::string> kinds = {".000", ".lfl", ".la0", ".he0", ".sm0", ".d64", ".nes", ".prg"};
  static const std::set<std::string> blocks = {"RNAM", "MAXS", "DROO", "DCHR", "LECF"};
  std::error_code error;
  for (fs::directory_iterator it(folder, error), end; !error && it != end; it.increment(error))
  {
    if (!kinds.count(Lower(it->path().extension().string()))) continue;
    std::ifstream file(it->path(), std::ios::binary);
    char start[8] = {};
    file.read(start, sizeof start);
    for (const uint8_t key : {0x00, 0x69, 0xff})
    {
      std::string plain;
      for (const char c : start) plain += char(uint8_t(c) ^ key);
      // (the older ones have the length first and a block's name in two letters, or a number)
      if (blocks.count(plain.substr(0, 4)) || plain.substr(4, 2) == "RN") return true;
      if (key == 0xff && (plain.substr(0, 2) == std::string("\x00\x01", 2) || plain.substr(0, 2) == "\x31\x0a")) return true;
    }
  }
  return false;
}

std::string Text(const Common::String& text) { return {text.c_str(), text.size()}; }

std::vector<Found> Detect(const fs::path& folder)
{
  Common::FSNode node(Common::Path(folder.c_str(), Common::Path::kNativeSeparator));
  Common::FSList files;
  if (!node.getChildren(files, Common::FSNode::kListAll, true) || files.empty()) return {};
  std::vector<Found> all;
  const DetectionResults results = EngineMan.detectGames(files, 0, true);
  for (const DetectedGame& each : results.listDetectedGames())
  {
    if (each.engineId.empty() || each.gameId.empty()) continue;
    Found found;
    Game& game = found.game;
    game.path = folder;
    game.engine = Text(each.engineId), game.game = Text(each.gameId);
    const std::string target = Text(each.preferredTarget);
    game.known = !each.hasUnknownFiles && target.find("-fallback") == target.npos;
    if (!game.known && (!each.canBeAdded || !KNOWS_BY_CONTENT.count(game.engine))) continue;
    if (!game.known && game.engine == "scumm" && !HasScummIndex(folder)) continue;
    game.id = game.engine + "-" + target;
    for (char& c : game.id)
      if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.')) c = c >= 'A' && c <= 'Z' ? char(c + 32) : '_';
    const Plugin* plugin = EngineMan.findDetectionPlugin(each.engineId);
    const PlainGameDescriptor plain = plugin ? plugin->get<MetaEngineDetection>().findGame(each.gameId.c_str()) : PlainGameDescriptor::empty();
    game.name = game.known && plain.description && *plain.description ? plain.description : Text(each.description);
    game.version = Text(each.extra);
    if (each.language != Common::UNK_LANG) game.language = Common::getLanguageCode(each.language);
    if (each.platform != Common::kPlatformUnknown) game.platform = Common::getPlatformCode(each.platform);
    game.options = Text(each.getGUIOptions());
    game.support = SupportOf(each);
    game.addon = each.isAddOn;
    game.needs = Needs(game);
    for (const auto& entry : each._extraConfigEntries) game.extra.emplace_back(Text(entry._key), Text(entry._value));
    for (const auto& file : each.matchedFiles) found.files.push_back(Lower(fs::path(file._key.toString('/').c_str()).filename().string()));
    if (std::none_of(all.begin(), all.end(), [&](const Found& f) { return f.game.id == game.id; })) all.push_back(std::move(found));
  }
  // A version that is known is better than a guess, and one that works better than one that doesn't
  std::stable_sort(all.begin(), all.end(), [](const Found& a, const Found& b) {
    const auto rank = [](const Game& g) { return (g.known ? 0 : 100) + (g.addon ? 10 : 0) + int(g.support); };
    return rank(a.game) < rank(b.game);
  });
  if (!all.empty() && all[0].game.known)
    all.erase(std::remove_if(all.begin(), all.end(), [](const Found& f) { return !f.game.known; }), all.end());
  return all;
}

// An engine's options of its own are only for its own kind
struct Options : MetaEngine
{
  static ExtraGuiOptions Of(const MetaEngine& engine, const Common::String& target) { return (engine.*(&Options::getExtraGuiOptions))(target); }
};

void Append(std::vector<Game>* games, const std::vector<Found>& found)
{
  for (const Found& each : found) games->push_back(each.game);
}

// The folders in it, and whether it has disc images
std::vector<fs::path> Folders(const fs::path& folder, bool* images)
{
  std::vector<fs::path> all;
  std::error_code error;
  for (fs::directory_iterator it(folder, fs::directory_options::skip_permission_denied, error), end; !error && it != end; it.increment(error))
  {
    std::error_code each;
    if (it->is_directory(each)) all.push_back(it->path());
    else if (IsImage(it->path())) *images = true;
  }
  std::sort(all.begin(), all.end());
  return all;
}

void Search(const fs::path& folder, int depth, size_t* left, bool* images, std::vector<Game>* games)
{
  for (const fs::path& each : Folders(folder, images))
  {
    if (!*left) return;
    --*left;
    if (const std::vector<Found> found = Detect(each); !found.empty()) Append(games, found);
    else if (depth > 1) Search(each, depth - 1, left, images, games);
  }
}

fs::path Full(const fs::path& path)
{
  std::error_code error;
  const fs::path full = fs::absolute(path, error).lexically_normal();
  return full.has_filename() ? full : full.parent_path();
}

const char* Name(Support support)
{
  switch (support)
  {
    case Support::Full: return "full";
    case Support::Testing: return "testing";
    case Support::Unstable: return "unstable";
    default: return "unsupported";
  }
}

} // namespace

std::vector<Game> FindGames(const fs::path& given, Problem* problem)
{
  const fs::path path = Full(given);
  std::error_code error;
  const fs::file_status status = fs::status(path, error);
  std::vector<Game> games;
  if (!fs::exists(status))
  {
    *problem = {"missing", "there is no " + path.string()};
    return games;
  }
  static const char IMAGE[] = "a game can't be run from a disc image: the files on it have to be copied into a folder";
  if (!fs::is_directory(status))
  {
    // One of a game's files stands for the game
    const std::string name = Lower(path.filename().string()), kind = Lower(path.extension().string());
    const bool program = kind == ".exe" || kind == ".com" || kind == ".bat";
    for (const Found& each : Detect(path.parent_path()))
      if (std::count(each.files.begin(), each.files.end(), name) || (program && each.game.known) || !each.game.known) games.push_back(each.game);
    if (games.empty())
      *problem = IsImage(path) ? Problem{"unsupported-image", IMAGE} : Problem{"not-a-game", "not a file of a game that can be run: " + path.string()};
    return games;
  }
  if (!fs::is_empty(path, error) && error)
  {
    *problem = {"missing", "can't be read: " + path.string()};
    return games;
  }
  Append(&games, Detect(path));
  if (!games.empty()) return games;
  bool images = false;
  size_t left = MOST_FOLDERS;
  Search(path, DEEPEST, &left, &images, &games);
  if (games.empty()) *problem = images ? Problem{"unsupported-image", IMAGE} : Problem{"not-a-game", "no game that can be run: " + path.string()};
  return games;
}

bool ChooseGame(const std::vector<Game>& games, const std::string& id, Game* chosen, Problem* problem)
{
  const std::string& language = Get("language");
  std::vector<const Game*> fit;
  for (const Game& each : games)
    if (id.empty() || each.id == id) fit.push_back(&each);
  if (fit.empty())
  {
    *problem = {"not-a-game", "there is no game " + id + " there"};
    return false;
  }
  if (std::any_of(fit.begin(), fit.end(), [&](const Game* each) { return each->path != fit[0]->path; }))
  {
    *problem = {"several-games", "there are several games there: info gives the path of each"};
    return false;
  }
  const auto spoken = std::find_if(fit.begin(), fit.end(), [&](const Game* each) { return !language.empty() && each->language == language; });
  *chosen = spoken == fit.end() ? *fit[0] : **spoken;
  return true;
}

std::string SavesFolder(const Game& game)
{
  const auto series = game.engine == "sci" ? SERIES.find(game.game) : SERIES.end();
  return series == SERIES.end() ? game.id : series->second;
}

int PrintGames(const std::string& path)
{
  StartSystem();
  Problem problem;
  const std::vector<Game> games = FindGames(path, &problem);
  std::error_code error;
  // Any folder may be asked about
  if (games.empty() && !fs::is_directory(path, error)) return Fail(problem.code.c_str(), problem.message);
  Json json;
  json.Open('[');
  for (const Game& game : games)
  {
    json.Open('{').Key("system").Text("adventure").Key("path").Text(game.path.string()).Key("name").Text(game.name).Key("id").Text(game.id);
    json.Key("engine").Text(game.engine).Key("game").Text(game.game).Key("version").Text(game.version);
    json.Key("language").Text(game.language).Key("platform").Text(game.platform);
    json.Key("support").Text(game.known ? Name(game.support) : "unknown");
    if (!game.needs.empty()) json.Key("needs").Text(game.needs);
    json.Key("network").Bool(CanLink(game));
    json.Key("options").Open('[');
    MakeTarget(game);
    if (const Plugin* engine = PluginMan.findEnginePlugin(game.engine.c_str()))
      for (const ExtraGuiOption& option : Options::Of(engine->get<MetaEngine>(), game.id.c_str()))
        json.Open('{').Key("name").Text(std::string("engine.") + option.configOption).Key("default").Text(option.defaultState ? "true" : "false")
          .Key("about").Text(Renamed(option.label)).Key("more").Text(Renamed(option.tooltip)).Close('}');
    json.Close(']').Close('}');
  }
  json.Close(']').Print();
  return 0;
}

int PrintSaves(const std::string& path, const std::string& id)
{
  StartSystem();
  Problem problem;
  Game game;
  const std::vector<Game> games = FindGames(path, &problem);
  if (games.empty() || !ChooseGame(games, id, &game, &problem)) return Fail(problem.code.c_str(), problem.message);
  const std::string folder = SavesFolder(game);
  const bool shared = folder != game.id;
  std::vector<std::string> files;
  std::error_code error;
  for (fs::directory_iterator it(DataFolder() / "saves" / folder, error), end; !error && it != end; it.increment(error))
    if (it->path().extension() != ".tmp") files.push_back("saves/" + folder + "/" + it->path().filename().string());
  std::sort(files.begin(), files.end());
  Json json;
  json.Open('{').Key("saves").Open('[');
  for (const std::string& file : files) json.Text(file);
  json.Close(']').Key("shared").Bool(shared).Close('}').Print();
  return 0;
}

} // namespace pogue
