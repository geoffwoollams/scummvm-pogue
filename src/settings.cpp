#include "settings.h"

#include <algorithm>
#include <cstdlib>
#include <map>

namespace pogue {

namespace {

struct Setting
{
  const char* name;
  const char* fallback;
  std::vector<const char*> values; // empty: a number from `least` to `most`, or any text if those are both 0
  int least, most;
  const char* about;
};

const std::vector<const char*> SWITCH = {"on", "off"};

const Setting SETTINGS[] = {
  {"screen", "sharp", {"sharp", "smooth", "scanlines"}, 0, 0,
   "How the picture is made larger: even, sharp dots; soft; or like an old monitor"},
  {"correct_shape", "on", SWITCH, 0, 0, "Pictures made for old monitors, whose dots weren't square, have the shape they had there"},
  {"smooth_edges", "off", {"off", "2", "4", "8"}, 0, 0, "Takes the steps out of the edges in 3D games: samples for each dot"},
  {"music", "adlib", {"adlib", "general_midi", "mt32"}, 0, 0,
   "The sound card for games that let one be chosen; mt32 needs mt32_roms. Games that know only one kind get that"},
  {"mt32_roms", "", {}, 0, 0, "The folder with the ROM files of an MT-32 or CM-32L you own, for music=mt32"},
  {"extra_data", "", {}, 0, 0, "The folder with a file that info says a game needs"},
  {"speech", "game", {"game", "voice", "text", "both"}, 0, 0, "For games with voices: as the game has it, voices only, text only, or both"},
  {"language", "", {}, 0, 0, "Where a game has several languages, the one to start: en, fr, de..."},
  {"pointer_speed", "4", {}, 1, 8, "How fast a controller's stick moves the pointer"},
  {"autosave", "on", SWITCH, 0, 0, "The game is saved every five minutes and when it is closed, if it can be, apart from the player's own"},
  {"resume", "off", SWITCH, 0, 0, "Starts where autosave saved last"},
  {"lan_play", "on", SWITCH, 0, 0, "Copies of a game that can be played over a network find each other on the local network and over a VPN"},
  {"lan_peers", "", {}, 0, 0, "Other computers to look for with lan_play that aren't found by themselves: addresses or names, with commas between"},
  {"volume", "last", {}, 0, 100, "0 to 100; without it, as it was last time"},
  {"graphics_card", "auto", {"auto", "fast", "saving"}, 0, 0, "With two of them: the fast one, or the one that saves power; auto: the fast one"},
};

std::map<std::string, std::string> g_set;

const Setting* Find(const std::string& name)
{
  for (const Setting& setting : SETTINGS)
    if (name == setting.name) return &setting;
  return nullptr;
}

} // namespace

std::string Set(const std::string& text)
{
  const size_t equals = text.find('=');
  if (equals == text.npos) return "--set takes NAME=VALUE, not " + text;
  const std::string name = text.substr(0, equals), value = text.substr(equals + 1);
  if (name.compare(0, 7, "engine.") != 0)
  {
    const Setting* setting = Find(name);
    if (!setting) return "there is no setting " + name;
    if (!setting->values.empty())
    {
      if (std::none_of(setting->values.begin(), setting->values.end(), [&](const char* v) { return value == v; }))
        return name + " can't be " + value;
    }
    else if (!setting->most)
    {
      if (value.size() > 4000 || !ValidUtf8(value) || std::any_of(value.begin(), value.end(), [](unsigned char c) { return c < ' '; })) return name + " can't be that";
    }
    else if (value.empty() || value.size() > 3 || value.find_first_not_of("0123456789") != value.npos ||
             std::atoi(value.c_str()) < setting->least || std::atoi(value.c_str()) > setting->most)
      return name + " can't be " + value;
  }
  g_set[name] = value;
  return {};
}

const std::string& Get(const std::string& name)
{
  const auto it = g_set.find(name);
  if (it == g_set.end()) return g_set[name] = Find(name)->fallback;
  return it->second;
}

bool On(const std::string& name) { return Get(name) == "on"; }

std::vector<std::pair<std::string, std::string>> GivenToEngine()
{
  std::vector<std::pair<std::string, std::string>> all;
  for (const auto& [name, value] : g_set)
    if (name.compare(0, 7, "engine.") == 0) all.emplace_back(name.substr(7), value);
  return all;
}

int PrintSettings()
{
  Json json;
  json.Open('[');
  for (const Setting& setting : SETTINGS)
  {
    json.Open('{').Key("name").Text(setting.name).Key("default").Text(setting.fallback);
    if (setting.values.empty() && !setting.most) json.Key("text").Bool(true);
    else if (setting.values.empty()) json.Key("least").Number(setting.least).Key("most").Number(setting.most);
    else
    {
      json.Key("values").Open('[');
      for (const char* value : setting.values) json.Text(value);
      json.Close(']');
    }
    json.Key("about").Text(setting.about).Close('}');
  }
  // Not for --set: a program that lists it takes this option of launch
  json.Open('{').Key("name").Text("--only-players").Key("default").Text("off").Key("option").Bool(true);
  json.Key("about").Text("Devices that --player doesn't name are ignored, the keyboard and mouse included").Close('}');
  json.Close(']').Print();
  return 0;
}

} // namespace pogue
