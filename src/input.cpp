#include "input.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <map>
#include <set>
#include <tuple>

namespace pogue {

namespace {

constexpr int PLAYERS = 8;

struct Device
{
  SDL_Gamepad* gamepad = nullptr; // null: the keyboard
  std::string id;
};

std::set<std::string> s_players; // the ids of the devices --player names
std::map<SDL_JoystickID, Device> s_devices; // 0: the keyboard
bool s_only; // the devices of s_players, and no others
PogueOverlaySDL3* s_helper;

// Every controller seen since the start, also one that is unplugged now: its id waits for it
struct Known
{
  std::string id, model;
  std::string serial; // empty: it has none
  std::string place;  // where it is plugged in; empty: the system doesn't say
  SDL_JoystickID joystick = 0; // 0: unplugged
  bool gone = false; // unplugged, and SDL will only say so later
};
std::vector<Known> s_known;
std::vector<Known> s_unsure; // plugged in, and it can't be told yet which of several that are away each is

// The line that starts with `name`, without it
std::string Line(const fs::path& path, const std::string& name = "")
{
  std::ifstream file(path);
  for (std::string line; std::getline(file, line);)
    if (line.compare(0, name.size(), name) == 0) return line.substr(name.size());
  return {};
}

// What the system says of a controller without opening it. Its number there changes each time it is plugged in, and the order
// SDL finds them in can too, but not these
Known Look(SDL_JoystickID joystick)
{
  Known known;
  known.joystick = joystick;
  const SDL_GUID model = SDL_GetJoystickGUIDForID(joystick);
  if (known.gone = std::all_of(std::begin(model.data), std::end(model.data), [](Uint8 byte) { return !byte; }); known.gone) return known;
  char guid[33];
  SDL_GUIDToString(model, guid, sizeof guid);
  known.model = guid;
  const char* path = SDL_GetJoystickPathForID(joystick);
  const std::string node = path ? fs::path(path).filename().string() : "";
  fs::path device;
  if (node.compare(0, 5, "event") == 0)
  {
    device = fs::path("/sys/class/input") / node / "device";
    known.serial = Line(device / "uniq");
    known.place = Line(device / "phys");
  }
  else if (node.compare(0, 6, "hidraw") == 0)
  {
    device = fs::path("/sys/class/hidraw") / node / "device";
    known.serial = Line(device / "uevent", "HID_UNIQ=");
    known.place = Line(device / "uevent", "HID_PHYS=");
  }
  if (known.serial.find_first_not_of("0:-. ") == known.serial.npos) known.serial.clear(); // it has none, and says 000000
  if (device.empty()) return known;
  // Else it would take a number here and not in another copy
  std::error_code error;
  known.gone = fs::exists(device.parent_path().parent_path(), error) && !fs::exists(device, error);
  // Several on one receiver have the same place, and an interface each: 1-2:1.0
  for (const fs::path& part : fs::canonical(device, error))
  {
    const std::string name = part.string();
    if (std::isdigit(uint8_t(name[0])) && name.find('-') != name.npos && name.find(':') != name.npos) known.place += " " + name;
  }
  return known;
}

// Which of the controllers that were unplugged this one is, or null
Known* Returned(const Known& now)
{
  const auto only = [&](auto fits) {
    Known* found = nullptr;
    int count = 0;
    for (Known& each : s_known)
      if (!each.joystick && each.model == now.model && fits(each)) found = &each, ++count;
    return count == 1 ? found : nullptr;
  };
  if (Known* same = only([&](const Known& k) { return k.serial == now.serial && k.place == now.place && !(k.serial + k.place).empty(); })) return same;
  if (!now.serial.empty())
    if (Known* moved = only([&](const Known& k) { return k.serial == now.serial; })) return moved;
  // In another socket. With two of them away there is no telling which it is
  if (Known* moved = now.serial.empty() ? only([](const Known&) { return true; }) : nullptr; moved && moved->serial.empty()) return moved;
  if (s_only) return nullptr;
  const auto any = std::find_if(s_known.begin(), s_known.end(), [&](const Known& k) { return !k.joystick && k.model == now.model; });
  return any == s_known.end() ? nullptr : &*any;
}

// The controller's model, and which of several alike it is
const Known& Name(const Known& now)
{
  if (Known* before = Returned(now))
  {
    const std::string id = before->id;
    *before = now;
    before->id = id;
    return *before;
  }
  Known known = now;
  known.id = now.model;
  for (int count = 2; std::any_of(s_known.begin(), s_known.end(), [&](const Known& k) { return k.id == known.id; }); ++count)
    known.id = now.model + "#" + std::to_string(count);
  s_known.push_back(known);
  return s_known.back();
}

// An order that is the same in every program that looks now
bool Before(const Known& a, const Known& b) { return std::tie(a.model, a.serial, a.place) < std::tie(b.model, b.serial, b.place); }

// The ones that are away and could be this one, as far as can be told
std::vector<Known*> Away(const Known& now)
{
  std::vector<Known*> away;
  for (Known& k : s_known)
    if (!k.joystick && k.model == now.model && k.serial == now.serial) away.push_back(&k);
  return away;
}

// All that are plugged in, in that order
std::vector<Known> LookAtAll()
{
  std::vector<Known> all;
  int count = 0;
  SDL_JoystickID* ids = SDL_GetGamepads(&count);
  for (int i = 0; i < count; ++i)
    if (const Known now = Look(ids[i]); !now.gone) all.push_back(now);
  SDL_free(ids);
  std::stable_sort(all.begin(), all.end(), Before);
  return all;
}

// Opens it, if it is for this copy
void Use(const Known& now, const std::string& id)
{
  const char* name = SDL_GetGamepadNameForID(now.joystick);
  // Of a Bluetooth one, which has a serial number, it is this computer's address: not for a log
  const std::string at = now.serial.empty() && !now.place.empty() ? "; at " + now.place : "";
  if (s_only && !s_players.count(id))
  {
    // Not opened, so nothing comes from it and nothing goes to it
    Log("controller: %s, %s, not for this copy%s", id.c_str(), name ? name : "", at.c_str());
    return;
  }
  Device device;
  device.gamepad = SDL_OpenGamepad(now.joystick);
  if (!device.gamepad)
  {
    Log("warning controller: %s can't be opened: %s", id.c_str(), SDL_GetError());
    return;
  }
  device.id = id;
  Log("controller: %s, %s%s", id.c_str(), name ? name : "", at.c_str());
  s_devices[now.joystick] = device;
}

// Once as many are back as were away they are what they were, in the same order
void Settle(const Known& last)
{
  std::vector<Known*> away = Away(last);
  std::vector<Known> back;
  for (const Known& k : s_unsure)
    if (k.model == last.model && k.serial == last.serial) back.push_back(k);
  if (back.empty() || back.size() < away.size()) return;
  s_unsure.erase(std::remove_if(s_unsure.begin(), s_unsure.end(), [&](const Known& k) { return k.model == last.model && k.serial == last.serial; }), s_unsure.end());
  std::stable_sort(away.begin(), away.end(), [](const Known* a, const Known* b) { return Before(*a, *b); });
  std::stable_sort(back.begin(), back.end(), Before);
  std::vector<std::string> ids;
  for (size_t i = 0; i < away.size(); ++i)
  {
    ids.push_back(away[i]->id);
    *away[i] = back[i];
    away[i]->id = ids[i];
  }
  for (size_t i = 0; i < back.size(); ++i)
  {
    Use(back[i], i < ids.size() ? ids[i] : std::string(Name(back[i]).id));
    // The menu wasn't told of it before
    SDL_Event event{};
    event.type = SDL_EVENT_GAMEPAD_ADDED;
    event.gdevice.which = back[i].joystick;
    if (s_devices.count(back[i].joystick)) SDL_PushEvent(&event);
  }
}

void Add(const Known& now)
{
  const auto same = [&](const Known& k) { return k.joystick == now.joystick; };
  if (now.gone || std::any_of(s_known.begin(), s_known.end(), same) || std::any_of(s_unsure.begin(), s_unsure.end(), same)) return;
  if (s_only && !Returned(now) && !Away(now).empty())
  {
    Log("controller: %s, which of those that are away isn't known yet", now.model.c_str());
    s_unsure.push_back(now);
  }
  else Use(now, std::string(Name(now).id));
  Settle(now);
}

} // namespace

bool AddPlayer(const std::string& value)
{
  const size_t equals = value.rfind('=');
  if (equals == value.npos || !equals || equals + 2 != value.size()) return false;
  const int player = value[equals + 1] - '0';
  if (player < 1 || player > PLAYERS) return false;
  s_players.insert(value.substr(0, equals));
  return true;
}

void OnlyPlayers() { s_only = true; }

int PrintControllers()
{
  SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
  if (!SDL_Init(SDL_INIT_GAMEPAD)) return Fail("controllers-failed", std::string("the controllers can't be read: ") + SDL_GetError());
  Json json;
  json.Open('[');
  for (const Known& each : LookAtAll())
  {
    const char* name = SDL_GetGamepadNameForID(each.joystick);
    json.Open('{').Key("id").Text(Name(each).id).Key("name").Text(name ? name : "").Close('}');
  }
  json.Close(']').Print();
  SDL_Quit();
  return 0;
}

namespace input {

void Prepare()
{
  // The window of another copy may be the one in front
  if (s_only) SDL_SetHintWithPriority(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1", SDL_HINT_OVERRIDE);
}

void Share(PogueOverlaySDL3* helper)
{
  s_helper = helper;
  if (!s_only) return;
  std::vector<const char*> ids;
  for (const auto& id : s_players) ids.push_back(id.c_str());
  static const char* none;
  pogue_overlay_sdl3_give(helper, ids.empty() ? &none : ids.data(), int(ids.size()));
}

void Open()
{
  if (HasKeyboard()) s_devices[0].id = "keyboard";
  for (const Known& each : LookAtAll()) Add(each);
}

void Close()
{
  for (auto& [id, device] : s_devices)
    if (device.gamepad) SDL_CloseGamepad(device.gamepad);
  s_devices.clear();
}

bool HasKeyboard() { return !s_only || s_players.count("keyboard"); }

bool Ours(const SDL_Event& event)
{
  if (!s_only) return true;
  if ((event.type >= SDL_EVENT_KEY_DOWN && event.type < SDL_EVENT_JOYSTICK_AXIS_MOTION) ||
      (event.type >= SDL_EVENT_FINGER_DOWN && event.type <= SDL_EVENT_FINGER_CANCELED) ||
      (event.type >= SDL_EVENT_PEN_PROXIMITY_IN && event.type <= SDL_EVENT_PEN_AXIS) || event.type == SDL_EVENT_WINDOW_HIT_TEST)
    return HasKeyboard();
  // `which` is at the same place in all of them
  if (event.type >= SDL_EVENT_JOYSTICK_AXIS_MOTION && event.type < SDL_EVENT_FINGER_DOWN)
    return event.type == SDL_EVENT_GAMEPAD_REMOVED || s_devices.count(event.gdevice.which);
  return true;
}

void Event(const SDL_Event& event)
{
  switch (event.type)
  {
    case SDL_EVENT_GAMEPAD_ADDED:
      if (SDL_IsGamepad(event.gdevice.which)) Add(Look(event.gdevice.which));
      break;
    case SDL_EVENT_GAMEPAD_REMOVED:
      for (Known& each : s_known)
        if (each.joystick == event.gdevice.which) each.joystick = 0;
      s_unsure.erase(std::remove_if(s_unsure.begin(), s_unsure.end(), [&](const Known& k) { return k.joystick == event.gdevice.which; }), s_unsure.end());
      if (const auto it = s_devices.find(event.gdevice.which); it != s_devices.end())
      {
        SDL_CloseGamepad(it->second.gamepad);
        s_devices.erase(it);
      }
      break;
    default: break;
  }
}

bool HasController()
{
  return std::any_of(s_devices.begin(), s_devices.end(), [](const auto& each) { return each.second.gamepad; });
}

float Axis(SDL_GamepadAxis axis)
{
  int most = 0;
  for (const auto& [id, device] : s_devices)
    if (const int value = device.gamepad && pogue_overlay_sdl3_hears(s_helper, id) ? SDL_GetGamepadAxis(device.gamepad, axis) : 0; std::abs(value) > std::abs(most)) most = value;
  return float(most) / 32767;
}

} // namespace input
} // namespace pogue
