// The tables of keys, and what character a key gives, are from ScummVM's own back end for SDL (backends/events/sdl), under its licence.
#include "events.h"

#include "input.h"
#include "play.h"
#include "screen.h"
#include "settings.h"
#include "video.h"
#include "watch.h"

#include "backends/keymapper/hardware-input.h"
#include "common/system.h"

#include <deque>
#include <map>
#include <set>

namespace pogue::events {

namespace {

std::deque<Common::Event> s_waiting;
int s_screen_change;
bool s_scroll_lock;
bool s_locked, s_menu, s_pointer_shown = true;
std::map<Common::KeyCode, Common::KeyState> s_keys;
std::set<int> s_buttons;
std::set<int> s_mouse;
std::map<int, int> s_axes;

Common::KeyCode KeyOf(const SDL_Keycode key) {
  switch (key) {
  case SDLK_BACKSPACE: return Common::KEYCODE_BACKSPACE;
  case SDLK_TAB: return Common::KEYCODE_TAB;
  case SDLK_CLEAR: return Common::KEYCODE_CLEAR;
  case SDLK_RETURN: return Common::KEYCODE_RETURN;
  case SDLK_PAUSE: return Common::KEYCODE_PAUSE;
  case SDLK_ESCAPE: return Common::KEYCODE_ESCAPE;
  case SDLK_SPACE: return Common::KEYCODE_SPACE;
  case SDLK_EXCLAIM: return Common::KEYCODE_EXCLAIM;
  case SDLK_DBLAPOSTROPHE: return Common::KEYCODE_QUOTEDBL;
  case SDLK_HASH: return Common::KEYCODE_HASH;
  case SDLK_DOLLAR: return Common::KEYCODE_DOLLAR;
  case SDLK_AMPERSAND: return Common::KEYCODE_AMPERSAND;
  case SDLK_APOSTROPHE: return Common::KEYCODE_QUOTE;
  case SDLK_LEFTPAREN: return Common::KEYCODE_LEFTPAREN;
  case SDLK_RIGHTPAREN: return Common::KEYCODE_RIGHTPAREN;
  case SDLK_ASTERISK: return Common::KEYCODE_ASTERISK;
  case SDLK_PLUS: return Common::KEYCODE_PLUS;
  case SDLK_COMMA: return Common::KEYCODE_COMMA;
  case SDLK_MINUS: return Common::KEYCODE_MINUS;
  case SDLK_PERIOD: return Common::KEYCODE_PERIOD;
  case SDLK_SLASH: return Common::KEYCODE_SLASH;
  case SDLK_0: return Common::KEYCODE_0;
  case SDLK_1: return Common::KEYCODE_1;
  case SDLK_2: return Common::KEYCODE_2;
  case SDLK_3: return Common::KEYCODE_3;
  case SDLK_4: return Common::KEYCODE_4;
  case SDLK_5: return Common::KEYCODE_5;
  case SDLK_6: return Common::KEYCODE_6;
  case SDLK_7: return Common::KEYCODE_7;
  case SDLK_8: return Common::KEYCODE_8;
  case SDLK_9: return Common::KEYCODE_9;
  case SDLK_COLON: return Common::KEYCODE_COLON;
  case SDLK_SEMICOLON: return Common::KEYCODE_SEMICOLON;
  case SDLK_LESS: return Common::KEYCODE_LESS;
  case SDLK_EQUALS: return Common::KEYCODE_EQUALS;
  case SDLK_GREATER: return Common::KEYCODE_GREATER;
  case SDLK_QUESTION: return Common::KEYCODE_QUESTION;
  case SDLK_AT: return Common::KEYCODE_AT;
  case SDLK_LEFTBRACKET: return Common::KEYCODE_LEFTBRACKET;
  case SDLK_BACKSLASH: return Common::KEYCODE_BACKSLASH;
  case SDLK_RIGHTBRACKET: return Common::KEYCODE_RIGHTBRACKET;
  case SDLK_CARET: return Common::KEYCODE_CARET;
  case SDLK_UNDERSCORE: return Common::KEYCODE_UNDERSCORE;
  case SDLK_GRAVE: return Common::KEYCODE_BACKQUOTE;
  case SDLK_A: return Common::KEYCODE_a;
  case SDLK_B: return Common::KEYCODE_b;
  case SDLK_C: return Common::KEYCODE_c;
  case SDLK_D: return Common::KEYCODE_d;
  case SDLK_E: return Common::KEYCODE_e;
  case SDLK_F: return Common::KEYCODE_f;
  case SDLK_G: return Common::KEYCODE_g;
  case SDLK_H: return Common::KEYCODE_h;
  case SDLK_I: return Common::KEYCODE_i;
  case SDLK_J: return Common::KEYCODE_j;
  case SDLK_K: return Common::KEYCODE_k;
  case SDLK_L: return Common::KEYCODE_l;
  case SDLK_M: return Common::KEYCODE_m;
  case SDLK_N: return Common::KEYCODE_n;
  case SDLK_O: return Common::KEYCODE_o;
  case SDLK_P: return Common::KEYCODE_p;
  case SDLK_Q: return Common::KEYCODE_q;
  case SDLK_R: return Common::KEYCODE_r;
  case SDLK_S: return Common::KEYCODE_s;
  case SDLK_T: return Common::KEYCODE_t;
  case SDLK_U: return Common::KEYCODE_u;
  case SDLK_V: return Common::KEYCODE_v;
  case SDLK_W: return Common::KEYCODE_w;
  case SDLK_X: return Common::KEYCODE_x;
  case SDLK_Y: return Common::KEYCODE_y;
  case SDLK_Z: return Common::KEYCODE_z;
  case SDLK_DELETE: return Common::KEYCODE_DELETE;
  case SDLK_KP_PERIOD: return Common::KEYCODE_KP_PERIOD;
  case SDLK_KP_DIVIDE: return Common::KEYCODE_KP_DIVIDE;
  case SDLK_KP_MULTIPLY: return Common::KEYCODE_KP_MULTIPLY;
  case SDLK_KP_MINUS: return Common::KEYCODE_KP_MINUS;
  case SDLK_KP_PLUS: return Common::KEYCODE_KP_PLUS;
  case SDLK_KP_ENTER: return Common::KEYCODE_KP_ENTER;
  case SDLK_KP_EQUALS: return Common::KEYCODE_KP_EQUALS;
  case SDLK_UP: return Common::KEYCODE_UP;
  case SDLK_DOWN: return Common::KEYCODE_DOWN;
  case SDLK_RIGHT: return Common::KEYCODE_RIGHT;
  case SDLK_LEFT: return Common::KEYCODE_LEFT;
  case SDLK_INSERT: return Common::KEYCODE_INSERT;
  case SDLK_HOME: return Common::KEYCODE_HOME;
  case SDLK_END: return Common::KEYCODE_END;
  case SDLK_PAGEUP: return Common::KEYCODE_PAGEUP;
  case SDLK_PAGEDOWN: return Common::KEYCODE_PAGEDOWN;
  case SDLK_F1: return Common::KEYCODE_F1;
  case SDLK_F2: return Common::KEYCODE_F2;
  case SDLK_F3: return Common::KEYCODE_F3;
  case SDLK_F4: return Common::KEYCODE_F4;
  case SDLK_F5: return Common::KEYCODE_F5;
  case SDLK_F6: return Common::KEYCODE_F6;
  case SDLK_F7: return Common::KEYCODE_F7;
  case SDLK_F8: return Common::KEYCODE_F8;
  case SDLK_F9: return Common::KEYCODE_F9;
  case SDLK_F10: return Common::KEYCODE_F10;
  case SDLK_F11: return Common::KEYCODE_F11;
  case SDLK_F12: return Common::KEYCODE_F12;
  case SDLK_F13: return Common::KEYCODE_F13;
  case SDLK_F14: return Common::KEYCODE_F14;
  case SDLK_F15: return Common::KEYCODE_F15;
  case SDLK_CAPSLOCK: return Common::KEYCODE_CAPSLOCK;
  case SDLK_RSHIFT: return Common::KEYCODE_RSHIFT;
  case SDLK_LSHIFT: return Common::KEYCODE_LSHIFT;
  case SDLK_RCTRL: return Common::KEYCODE_RCTRL;
  case SDLK_LCTRL: return Common::KEYCODE_LCTRL;
  case SDLK_RALT: return Common::KEYCODE_RALT;
  case SDLK_LALT: return Common::KEYCODE_LALT;
  case SDLK_MODE: return Common::KEYCODE_MODE;
  case SDLK_HELP: return Common::KEYCODE_HELP;
  case SDLK_SYSREQ: return Common::KEYCODE_SYSREQ;
  case SDLK_MENU: return Common::KEYCODE_MENU;
  case SDLK_POWER: return Common::KEYCODE_POWER;
  case SDLK_UNDO: return Common::KEYCODE_UNDO;
  case SDLK_SCROLLLOCK: return Common::KEYCODE_SCROLLOCK;
  case SDLK_NUMLOCKCLEAR: return Common::KEYCODE_NUMLOCK;
  case SDLK_LGUI: return Common::KEYCODE_LSUPER;
  case SDLK_RGUI: return Common::KEYCODE_RSUPER;
  case SDLK_PRINTSCREEN: return Common::KEYCODE_PRINT;
  case SDLK_APPLICATION: return Common::KEYCODE_COMPOSE;
  case SDLK_KP_0: return Common::KEYCODE_KP0;
  case SDLK_KP_1: return Common::KEYCODE_KP1;
  case SDLK_KP_2: return Common::KEYCODE_KP2;
  case SDLK_KP_3: return Common::KEYCODE_KP3;
  case SDLK_KP_4: return Common::KEYCODE_KP4;
  case SDLK_KP_5: return Common::KEYCODE_KP5;
  case SDLK_KP_6: return Common::KEYCODE_KP6;
  case SDLK_KP_7: return Common::KEYCODE_KP7;
  case SDLK_KP_8: return Common::KEYCODE_KP8;
  case SDLK_KP_9: return Common::KEYCODE_KP9;
  case SDLK_PERCENT: return Common::KEYCODE_PERCENT;
  case SDL_SCANCODE_TO_KEYCODE(SDL_SCANCODE_GRAVE): return Common::KEYCODE_TILDE;
  case SDLK_F16: return Common::KEYCODE_F16;
  case SDLK_F17: return Common::KEYCODE_F17;
  case SDLK_F18: return Common::KEYCODE_F18;
  case SDLK_SLEEP: return Common::KEYCODE_SLEEP;
  case SDLK_VOLUMEUP: return Common::KEYCODE_VOLUMEUP;
  case SDLK_VOLUMEDOWN: return Common::KEYCODE_VOLUMEDOWN;
  case SDLK_MEDIA_EJECT: return Common::KEYCODE_EJECT;
  case SDLK_MEDIA_NEXT_TRACK: return Common::KEYCODE_AUDIONEXT;
  case SDLK_MEDIA_PREVIOUS_TRACK: return Common::KEYCODE_AUDIOPREV;
  case SDLK_MEDIA_STOP: return Common::KEYCODE_AUDIOSTOP;
  case SDLK_MEDIA_PLAY: return Common::KEYCODE_AUDIOPLAYPAUSE;
  case SDLK_MUTE: return Common::KEYCODE_AUDIOMUTE;
  case SDLK_CUT: return Common::KEYCODE_CUT;
  case SDLK_COPY: return Common::KEYCODE_COPY;
  case SDLK_PASTE: return Common::KEYCODE_PASTE;
  case SDLK_SELECT: return Common::KEYCODE_SELECT;
  case SDLK_CANCEL: return Common::KEYCODE_CANCEL;
  case SDLK_AC_SEARCH: return Common::KEYCODE_AC_SEARCH;
  case SDLK_AC_HOME: return Common::KEYCODE_AC_HOME;
  case SDLK_AC_BACK: return Common::KEYCODE_AC_BACK;
  case SDLK_AC_FORWARD: return Common::KEYCODE_AC_FORWARD;
  case SDLK_AC_STOP: return Common::KEYCODE_AC_STOP;
  case SDLK_AC_REFRESH: return Common::KEYCODE_AC_REFRESH;
  case SDLK_AC_BOOKMARKS: return Common::KEYCODE_AC_BOOKMARKS;
  case SDLK_MEDIA_REWIND: return Common::KEYCODE_AUDIOREWIND;
  case SDLK_MEDIA_FAST_FORWARD: return Common::KEYCODE_AUDIOFASTFORWARD;
  default: return Common::KEYCODE_INVALID;
  }
}

int Character(SDL_Keycode sdlKey, SDL_Keymod mod, uint32 unicode) {
  Common::KeyCode key = KeyOf(sdlKey);

  // Keep unicode in case it's regular ASCII text, Hebrew or in case we didn't get a valid keycode
  //
  // We need to use unicode in those cases, simply because SDL1.x passes us non-layout-adjusted keycodes.
  // So unicode is the only way to get layout-adjusted keys.
  if (unicode < 0x20) {
    // don't use unicode, in case it's control characters
    unicode = 0;
  } else {
    // Use unicode, in case keycode is invalid.
    // Umlauts and others will set KEYCODE_INVALID on SDL2, so in such a case always keep unicode.
    if (key != Common::KEYCODE_INVALID) {
      // keycode is valid, check further also depending on modifiers
      if (mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT)) {
        // Ctrl and/or Alt is active
        //
        // We need to restrict unicode to only up to 0x7E, because on macOS the option/alt key will switch to
        // an alternate keyboard, which will cause us to receive Unicode characters for some keys, which are outside
        // of the ASCII range (e.g. alt-x will get us U+2248). We need to return 'x' for alt-x, so using unicode
        // in that case would break alt-shortcuts.
        if (unicode > 0x7E)
          unicode = 0; // do not allow any characters above 0x7E
      } else {
        // We allow Hebrew characters
        if (unicode >= 0x05D0 && unicode <= 0x05EA)
          return unicode;

        // Cyrillic
        if (unicode >= 0x0400 && unicode <= 0x045F)
          return unicode;

        // We must not restrict as much as when Ctrl/Alt-modifiers are active, otherwise
        // we wouldn't let umlauts through for SDL1. For SDL1 umlauts may set for example KEYCODE_QUOTE, KEYCODE_MINUS, etc.
        if (unicode > 0xFF)
          unicode = 0; // do not allow any characters above 0xFF
      }
    }
  }

  if (key >= Common::KEYCODE_F1 && key <= Common::KEYCODE_F9) {
    return key - Common::KEYCODE_F1 + Common::ASCII_F1;
  } else if (key >= Common::KEYCODE_KP0 && key <= Common::KEYCODE_KP9) {
    if ((mod & SDL_KMOD_NUM) == 0)
      return 0; // In case Num-Lock is NOT enabled, return 0 for ascii, so that directional keys on numpad work
    return key - Common::KEYCODE_KP0 + '0';
  } else if (key >= Common::KEYCODE_UP && key <= Common::KEYCODE_PAGEDOWN) {
    return key;
  } else if (unicode) {
    // Return unicode in case it's still set and wasn't filtered.
    return unicode;
  } else if (key >= 'a' && key <= 'z' && (mod & SDL_KMOD_SHIFT)) {
    return key & ~0x20;
  } else if (key >= Common::KEYCODE_NUMLOCK && key < Common::KEYCODE_LAST) {
    return 0;
  } else {
    return key;
  }
}

byte Modifiers(SDL_Keymod held)
{
  byte flags = 0;
  if (held & SDL_KMOD_GUI) flags |= Common::KBD_META;
  if (held & SDL_KMOD_SHIFT) flags |= Common::KBD_SHIFT;
  if (held & SDL_KMOD_ALT) flags |= Common::KBD_ALT;
  if (held & SDL_KMOD_CTRL) flags |= Common::KBD_CTRL;
  if (held & SDL_KMOD_NUM) flags |= Common::KBD_NUM;
  if (held & SDL_KMOD_CAPS) flags |= Common::KBD_CAPS;
  if (s_scroll_lock) flags |= Common::KBD_SCRL;
  return flags;
}

uint32 FirstCharacter(const char* text)
{
  const char* at = text;
  return text && *text ? SDL_StepUTF8(&at, nullptr) : 0;
}

// The character of a key that was pressed comes as an event of its own after it
uint32 TakeCharacter()
{
  SDL_PumpEvents();
  SDL_Event next[2];
  const int count = SDL_PeepEvents(next, 2, SDL_PEEKEVENT, SDL_EVENT_KEY_DOWN, SDL_EVENT_TEXT_INPUT);
  const bool its = (count > 0 && next[0].type == SDL_EVENT_TEXT_INPUT) ||
                   (count > 1 && next[0].type != SDL_EVENT_KEY_DOWN && next[1].type == SDL_EVENT_TEXT_INPUT);
  if (!its || SDL_PeepEvents(next, 1, SDL_GETEVENT, SDL_EVENT_TEXT_INPUT, SDL_EVENT_TEXT_INPUT) < 1) return 0;
  return FirstCharacter(next[0].text.text);
}

int ButtonOf(int button)
{
  using namespace Common;
  static const int buttons[] = {
    JOYSTICK_BUTTON_A, JOYSTICK_BUTTON_B, JOYSTICK_BUTTON_X, JOYSTICK_BUTTON_Y, JOYSTICK_BUTTON_BACK, JOYSTICK_BUTTON_GUIDE,
    JOYSTICK_BUTTON_START, JOYSTICK_BUTTON_LEFT_STICK, JOYSTICK_BUTTON_RIGHT_STICK, JOYSTICK_BUTTON_LEFT_SHOULDER,
    JOYSTICK_BUTTON_RIGHT_SHOULDER, JOYSTICK_BUTTON_DPAD_UP, JOYSTICK_BUTTON_DPAD_DOWN, JOYSTICK_BUTTON_DPAD_LEFT, JOYSTICK_BUTTON_DPAD_RIGHT};
  return button >= 0 && button < int(ARRAYSIZE(buttons)) ? buttons[button] : -1;
}

Common::EventType MouseEvent(int button, bool down)
{
  switch (button)
  {
    case SDL_BUTTON_LEFT: return down ? Common::EVENT_LBUTTONDOWN : Common::EVENT_LBUTTONUP;
    case SDL_BUTTON_RIGHT: return down ? Common::EVENT_RBUTTONDOWN : Common::EVENT_RBUTTONUP;
    case SDL_BUTTON_MIDDLE: return down ? Common::EVENT_MBUTTONDOWN : Common::EVENT_MBUTTONUP;
    case SDL_BUTTON_X1: return down ? Common::EVENT_X1BUTTONDOWN : Common::EVENT_X1BUTTONUP;
    case SDL_BUTTON_X2: return down ? Common::EVENT_X2BUTTONDOWN : Common::EVENT_X2BUTTONUP;
    default: return Common::EVENT_INVALID;
  }
}

bool MoveTo(float x, float y, Common::Point* place)
{
  const float density = SDL_GetWindowPixelDensity(video::Window());
  const video::Rect area = PictureArea();
  return Screen::Get()->MoveMouse(x * density - float(area.x), y * density - float(area.y), place);
}

void Button(int button, bool down, const Common::Point& place)
{
  Common::Event event;
  event.type = MouseEvent(button, down);
  event.mouse = place;
  if (event.type == Common::EVENT_INVALID) return;
  if (down) s_mouse.insert(button);
  else if (!s_mouse.erase(button)) return;
  Add(event);
}

void UpdatePointer()
{
  if (s_pointer_shown || s_menu) SDL_ShowCursor();
  else SDL_HideCursor();
}

// A finger is the left button, and a second one the right
SDL_FingerID s_first, s_second;

void Finger(const SDL_TouchFingerEvent& finger)
{
  int width, height;
  SDL_GetWindowSize(video::Window(), &width, &height);
  Common::Point place;
  if (finger.type == SDL_EVENT_FINGER_DOWN && s_first)
  {
    if (s_second) return;
    s_second = finger.fingerID;
    Button(SDL_BUTTON_LEFT, false, Screen::Get()->Mouse());
    Button(SDL_BUTTON_RIGHT, true, Screen::Get()->Mouse());
    return;
  }
  if (finger.fingerID == s_second && finger.type != SDL_EVENT_FINGER_MOTION)
  {
    s_second = 0;
    Button(SDL_BUTTON_RIGHT, false, Screen::Get()->Mouse());
    return;
  }
  if (finger.type != SDL_EVENT_FINGER_DOWN && finger.fingerID != s_first) return;
  if (MoveTo(finger.x * float(width), finger.y * float(height), &place))
  {
    Common::Event event;
    event.type = Common::EVENT_MOUSEMOVE;
    event.mouse = place;
    Add(event);
  }
  else place = Screen::Get()->Mouse();
  if (finger.type == SDL_EVENT_FINGER_DOWN) s_first = finger.fingerID, Button(SDL_BUTTON_LEFT, true, place);
  else if (finger.type != SDL_EVENT_FINGER_MOTION) s_first = 0, Button(SDL_BUTTON_LEFT, false, place);
}

} // namespace

void Add(const Common::Event& event) { s_waiting.push_back(event); }

void Add(const SDL_Event& from)
{
  Common::Event event;
  switch (from.type)
  {
    case SDL_EVENT_KEY_DOWN: case SDL_EVENT_KEY_UP:
    {
      const bool down = from.type == SDL_EVENT_KEY_DOWN;
      const Common::KeyCode key = KeyOf(from.key.key);
      if (down && key == Common::KEYCODE_SCROLLOCK && !from.key.repeat) s_scroll_lock = !s_scroll_lock;
      const uint32 character = down ? TakeCharacter() : 0;
      event.type = down ? Common::EVENT_KEYDOWN : Common::EVENT_KEYUP;
      event.kbd.keycode = key;
      event.kbd.flags = Modifiers(from.key.mod);
      event.kbd.ascii = uint16(Character(from.key.key, from.key.mod, character));
      event.kbdRepeat = down && from.key.repeat;
      if (down) s_keys[key] = event.kbd;
      else if (!s_keys.erase(key)) return; // it was let go when the menu opened
      break;
    }
    case SDL_EVENT_TEXT_INPUT:
      // Without a key of its own, as from an input method
      event.type = Common::EVENT_KEYDOWN;
      event.kbd = Common::KeyState(Common::KEYCODE_INVALID, uint16(FirstCharacter(from.text.text)), Modifiers(SDL_GetModState()));
      if (!event.kbd.ascii) return;
      Add(event);
      event.type = Common::EVENT_KEYUP;
      break;
    case SDL_EVENT_MOUSE_MOTION:
      if (from.motion.which == SDL_TOUCH_MOUSEID) return;
      event.type = Common::EVENT_MOUSEMOVE;
      event.relMouse = Common::Point(int16(from.motion.xrel), int16(from.motion.yrel));
      if (s_locked)
      {
        // Parts of a dot add up
        static float x, y;
        x += from.motion.xrel, y += from.motion.yrel;
        event.relMouse = Common::Point(int16(x), int16(y));
        x -= float(event.relMouse.x), y -= float(event.relMouse.y);
        if (!event.relMouse.x && !event.relMouse.y) return;
        event.mouse = Screen::Get()->Mouse();
      }
      else if (!MoveTo(from.motion.x, from.motion.y, &event.mouse)) return;
      break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN: case SDL_EVENT_MOUSE_BUTTON_UP:
    {
      if (from.button.which == SDL_TOUCH_MOUSEID) return;
      Common::Point place;
      if (s_locked || !MoveTo(from.button.x, from.button.y, &place))
      {
        if (!s_locked && from.button.down) return;
        place = Screen::Get()->Mouse();
      }
      Button(from.button.button, from.button.down, place);
      return;
    }
    case SDL_EVENT_MOUSE_WHEEL:
      event.type = from.wheel.integer_y > 0 ? Common::EVENT_WHEELUP : Common::EVENT_WHEELDOWN;
      event.mouse = Screen::Get()->Mouse();
      for (int i = 0; i < std::min(std::abs(from.wheel.integer_y), 10); ++i) Add(event);
      return;
    case SDL_EVENT_FINGER_DOWN: case SDL_EVENT_FINGER_UP: case SDL_EVENT_FINGER_MOTION: case SDL_EVENT_FINGER_CANCELED:
      Finger(from.tfinger);
      return;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN: case SDL_EVENT_GAMEPAD_BUTTON_UP:
    {
      const int button = ButtonOf(from.gbutton.button);
      if (button < 0) return;
      event.type = from.gbutton.down ? Common::EVENT_JOYBUTTON_DOWN : Common::EVENT_JOYBUTTON_UP;
      event.joystick.button = byte(button);
      if (from.gbutton.down) s_buttons.insert(button);
      else if (!s_buttons.erase(button)) return;
      break;
    }
    case SDL_EVENT_GAMEPAD_AXIS_MOTION:
      event.type = Common::EVENT_JOYAXIS_MOTION;
      event.joystick.axis = from.gaxis.axis;
      event.joystick.position = int16(input::Axis(SDL_GamepadAxis(from.gaxis.axis)) * 32767);
      if (s_axes[event.joystick.axis] == event.joystick.position) return;
      s_axes[event.joystick.axis] = event.joystick.position;
      break;
    case SDL_EVENT_WINDOW_FOCUS_GAINED: event.type = Common::EVENT_FOCUS_GAINED; break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
      LetGo();
      event.type = Common::EVENT_FOCUS_LOST;
      break;
    case SDL_EVENT_CLIPBOARD_UPDATE: event.type = Common::EVENT_CLIPBOARD_UPDATE; break;
    default: return;
  }
  Add(event);
}

void LetGo()
{
  // (the menu keeps to itself that a finger was lifted)
  s_first = s_second = 0;
  Common::Event event;
  event.type = Common::EVENT_KEYUP;
  for (const auto& [key, state] : s_keys)
  {
    event.kbd = state;
    event.kbd.ascii = 0;
    Add(event);
  }
  s_keys.clear();
  event = Common::Event();
  event.type = Common::EVENT_JOYBUTTON_UP;
  for (const int button : s_buttons) event.joystick.button = button, Add(event);
  s_buttons.clear();
  event = Common::Event();
  event.type = Common::EVENT_JOYAXIS_MOTION;
  for (auto& [axis, position] : s_axes)
    if (position) event.joystick.axis = axis, event.joystick.position = position = 0, Add(event);
  event = Common::Event();
  event.mouse = Screen::Get()->Mouse();
  for (const int button : s_mouse) event.type = MouseEvent(button, false), Add(event);
  s_mouse.clear();
}

bool Next(Common::Event* event)
{
  const Here here;
  Update();
  // What is drawn has another size
  if (const int change = g_system->getScreenChangeID(); change != s_screen_change)
  {
    s_screen_change = change;
    *event = Common::Event();
    event->type = Common::EVENT_SCREEN_CHANGED;
    return true;
  }
  if (const bool quit = WantsQuit(); quit || WantsMenu())
  {
    *event = Common::Event();
    event->type = quit ? Common::EVENT_QUIT : Common::EVENT_MAINMENU;
    return true;
  }
  if (s_waiting.empty()) return false;
  *event = s_waiting.front();
  s_waiting.pop_front();
  return true;
}

void Wait(unsigned milliseconds)
{
  const Here here;
  // Not on the main thread, or a game that waits for a whole second: the window must not
  const uint64_t end = SDL_GetTicksNS() + uint64_t(milliseconds) * 1'000'000;
  while (here.main)
  {
    const uint64_t now = SDL_GetTicksNS();
    if (now + 20'000'000 >= end) break;
    SDL_Delay(10);
    Update();
  }
  if (const uint64_t now = SDL_GetTicksNS(); now < end) SDL_DelayNS(end - now);
}

Common::HardwareInputSet* Devices()
{
  auto* set = new Common::CompositeHardwareInputSet();
  set->addHardwareInputSet(new Common::MouseHardwareInputSet(Common::defaultMouseButtons));
  set->addHardwareInputSet(new Common::KeyboardHardwareInputSet(Common::defaultKeys, Common::defaultModifiers));
  set->addHardwareInputSet(new Common::JoystickHardwareInputSet(Common::defaultJoystickButtons, Common::defaultJoystickAxes));
  return set;
}

bool LockMouse(bool lock)
{
  const bool was = s_locked;
  s_locked = lock;
  SDL_SetWindowRelativeMouseMode(video::Window(), lock && !s_menu);
  return was;
}

void WarpMouse(int x, int y, const Common::Point& place)
{
  Common::Event event;
  event.type = Common::EVENT_MOUSEMOVE;
  event.mouse = place;
  Add(event);
  // Only if it is over the window: it isn't taken from another program
  if (s_locked || s_menu || !input::HasKeyboard() || SDL_GetMouseFocus() != video::Window()) return;
  const float density = SDL_GetWindowPixelDensity(video::Window());
  const video::Rect area = PictureArea();
  SDL_WarpMouseInWindow(video::Window(), (float(area.x + x) + 0.5f) / density, (float(area.y + y) + 0.5f) / density);
}

void ShowDesktopPointer(bool show)
{
  if (show == s_pointer_shown) return;
  s_pointer_shown = show;
  UpdatePointer();
}

void InMenu(bool menu)
{
  s_menu = menu;
  UpdatePointer();
  if (s_locked) SDL_SetWindowRelativeMouseMode(video::Window(), !menu);
  if (menu) LetGo();
}

} // namespace pogue::events
