#include "video.h"

#include "watch.h"

#include <SDL3/SDL_opengl.h>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstring>

// SDL's own pointer to the function in libdecor, which draws the window's frame where the desktop doesn't. Null without libdecor
struct libdecor;
extern "C" int (*WAYLAND_libdecor_dispatch)(libdecor*, int timeout);

namespace pogue::video {

namespace {

SDL_Window* s_window;
SDL_GLContext s_context;
bool s_accelerated;

// OpenGL's own functions. Those before version 1.2 too, as a program can't count on a library that has them
#define FUNCTIONS(DO)                                                                                                         \
  DO(void, BindFramebuffer, (GLenum, GLuint))                                                                                 \
  DO(void, GenFramebuffers, (GLsizei, GLuint*))                                                                               \
  DO(void, FramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint))                                                     \
  DO(void, FramebufferRenderbuffer, (GLenum, GLenum, GLenum, GLuint))                                                         \
  DO(GLenum, CheckFramebufferStatus, (GLenum))                                                                                \
  DO(void, BlitFramebuffer, (GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum))                      \
  DO(void, DeleteFramebuffers, (GLsizei, const GLuint*))                                                                       \
  DO(void, GenRenderbuffers, (GLsizei, GLuint*))                                                                              \
  DO(void, BindRenderbuffer, (GLenum, GLuint))                                                                                \
  DO(void, RenderbufferStorage, (GLenum, GLenum, GLsizei, GLsizei))                                                           \
  DO(void, DeleteRenderbuffers, (GLsizei, const GLuint*))                                                                      \
  DO(void, BindBuffer, (GLenum, GLuint))                                                                                      \
  DO(void, GenTextures, (GLsizei, GLuint*))                                                                                   \
  DO(void, BindTexture, (GLenum, GLuint))                                                                                     \
  DO(void, DeleteTextures, (GLsizei, const GLuint*))                                                                           \
  DO(void, TexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void*))                           \
  DO(void, TexParameteri, (GLenum, GLenum, GLint))                                                                            \
  DO(void, Enable, (GLenum))                                                                                                  \
  DO(void, Disable, (GLenum))                                                                                                 \
  DO(GLboolean, IsEnabled, (GLenum))                                                                                          \
  DO(void, Clear, (GLbitfield))                                                                                               \
  DO(void, ClearColor, (GLfloat, GLfloat, GLfloat, GLfloat))                                                                  \
  DO(void, ColorMask, (GLboolean, GLboolean, GLboolean, GLboolean))                                                           \
  DO(void, DrawBuffer, (GLenum))                                                                                              \
  DO(void, ReadBuffer, (GLenum))                                                                                              \
  DO(void, GetIntegerv, (GLenum, GLint*))                                                                                     \
  DO(void, GetFloatv, (GLenum, GLfloat*))                                                                                     \
  DO(void, GetBooleanv, (GLenum, GLboolean*))                                                                                 \
  DO(const GLubyte*, GetString, (GLenum))                                                                                     \
  DO(void, PixelStorei, (GLenum, GLint))                                                                                      \
  DO(void, ReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void*))

struct
{
#define MEMBER(result, name, arguments) result(APIENTRY* name) arguments;
  FUNCTIONS(MEMBER)
#undef MEMBER
} gl;

struct Target
{
  GLuint frame, texture, depth;
  int width, height;
} s_target;

// What the engines have bound, by what they call it: 0 is the target
void APIENTRY BindForEngine(GLenum target, GLuint frame) { gl.BindFramebuffer(target, frame ? frame : s_target.frame); }
GLenum BufferForEngine(GLenum buffer)
{
  switch (buffer)
  {
    case GL_BACK: case GL_FRONT: case GL_BACK_LEFT: case GL_FRONT_LEFT: case GL_FRONT_AND_BACK: case GL_LEFT: return GL_COLOR_ATTACHMENT0;
    default: return buffer;
  }
}
void APIENTRY DrawBufferForEngine(GLenum buffer) { gl.DrawBuffer(BufferForEngine(buffer)); }
void APIENTRY ReadBufferForEngine(GLenum buffer) { gl.ReadBuffer(BufferForEngine(buffer)); }
void APIENTRY GetForEngine(GLenum what, GLint* values)
{
  gl.GetIntegerv(what, values);
  if ((what == GL_DRAW_FRAMEBUFFER_BINDING || what == GL_READ_FRAMEBUFFER_BINDING) && GLuint(*values) == s_target.frame) *values = 0;
}

bool LoadFunctions()
{
  bool all = true;
#define LOAD(result, name, arguments)                                                                                         \
  gl.name = reinterpret_cast<decltype(gl.name)>(SDL_GL_GetProcAddress("gl" #name));                                           \
  all = all && gl.name;
  FUNCTIONS(LOAD)
#undef LOAD
  return all;
}

// What of the engines' state is changed while the window is drawn
struct State
{
  GLint draw, read;
  GLboolean scissor, srgb, mask[4];
  GLfloat clear[4];
} s_state;

void Keep()
{
  gl.GetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &s_state.draw);
  gl.GetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &s_state.read);
  gl.GetBooleanv(GL_COLOR_WRITEMASK, s_state.mask);
  gl.GetFloatv(GL_COLOR_CLEAR_VALUE, s_state.clear);
  s_state.scissor = gl.IsEnabled(GL_SCISSOR_TEST);
  s_state.srgb = gl.IsEnabled(GL_FRAMEBUFFER_SRGB);
  gl.Disable(GL_SCISSOR_TEST);
  gl.Disable(GL_FRAMEBUFFER_SRGB);
  gl.ColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
  gl.ClearColor(0, 0, 0, 1);
}

void PutBack()
{
  gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, GLuint(s_state.draw));
  gl.BindFramebuffer(GL_READ_FRAMEBUFFER, GLuint(s_state.read));
  gl.ColorMask(s_state.mask[0], s_state.mask[1], s_state.mask[2], s_state.mask[3]);
  gl.ClearColor(s_state.clear[0], s_state.clear[1], s_state.clear[2], s_state.clear[3]);
  if (s_state.scissor) gl.Enable(GL_SCISSOR_TEST);
  if (s_state.srgb) gl.Enable(GL_FRAMEBUFFER_SRGB);
}

const char* Parent()
{
  const char* parent = std::getenv("POGUE_WINDOW_PARENT");
  return parent && *parent ? parent : nullptr;
}

struct WindowError // Xlib's XErrorEvent
{
  int type;
  void* display;
  unsigned long id, serial;
  unsigned char code, request, minor;
};
std::atomic<unsigned long> s_inside_as;
std::atomic<bool> s_not_put_in, s_gone;

// The other program is gone, and this window with it: the game ends as if it was told to
void WindowIsGone()
{
  s_gone = true;
  watch::End();
}

int WindowFailed(void*, WindowError* error)
{
  constexpr int BAD_WINDOW = 3, BAD_DRAWABLE = 9;
  const unsigned long ours = s_inside_as;
  if (!ours) s_not_put_in = true;
  else if (error->id == ours && (error->code == BAD_WINDOW || error->code == BAD_DRAWABLE)) WindowIsGone();
  return 0;
}

struct WindowGone // Xlib's XDestroyWindowEvent
{
  int type;
  unsigned long serial;
  int sent;
  void* display;
  unsigned long told, window;
};

// Drawing into a window that is gone needn't fail
bool WindowEvent(void*, XEvent* event)
{
  constexpr int DESTROY_NOTIFY = 17;
  const auto* gone = reinterpret_cast<const WindowGone*>(event);
  if (gone->type == DESTROY_NOTIFY && gone->window == s_inside_as) WindowIsGone();
  return true;
}

// Puts the window into the other program's before it is ever seen
bool EnterParent()
{
  using Id = unsigned long;
  char* end = nullptr;
  const Id parent = std::strtoul(Parent(), &end, 10);
  if (!parent || *end) return SDL_SetError("POGUE_WINDOW_PARENT isn't a window's number: %s", Parent());
  const SDL_PropertiesID all = SDL_GetWindowProperties(s_window);
  void* display = SDL_GetPointerProperty(all, SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr);
  const Id window = Id(SDL_GetNumberProperty(all, SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0));
  if (!display) return SDL_SetError("POGUE_WINDOW_PARENT is for X11 only");
  SDL_SharedObject* library = SDL_LoadObject("libX11.so.6"); // SDL has it open too
  const auto find = [&](const char* name) { return library ? SDL_LoadFunction(library, name) : nullptr; };
  using Handler = int (*)(void*, WindowError*);
  const auto handle = reinterpret_cast<Handler (*)(Handler)>(find("XSetErrorHandler"));
  const auto measure = reinterpret_cast<int (*)(void*, Id, Id*, int*, int*, unsigned*, unsigned*, unsigned*, unsigned*)>(find("XGetGeometry"));
  const auto move = reinterpret_cast<int (*)(void*, Id, Id, int, int)>(find("XReparentWindow"));
  const auto sync = reinterpret_cast<int (*)(void*, int)>(find("XSync"));
  if (!handle || !measure || !move || !sync) return SDL_SetError("libX11.so.6 can't be used");
  sync(display, 0);
  handle(WindowFailed);
  Id root;
  int x, y;
  unsigned width, height, border, depth;
  if (!measure(display, parent, &root, &x, &y, &width, &height, &border, &depth)) s_not_put_in = true;
  else move(display, window, parent, 0, 0);
  sync(display, 0);
  if (s_not_put_in) return SDL_SetError("there is no window %lu to be in", parent);
  s_inside_as = window;
  SDL_SetX11EventHook(WindowEvent, nullptr);
  // Its size is only known once it is there
  SDL_ShowWindow(s_window);
  SDL_SyncWindow(s_window);
  SDL_GetWindowSizeInPixels(s_window, &x, &y);
  Log("window: in %lu, %dx%d", parent, x, y);
  return true;
}

// From the framebuffer that is bound to be read; `y` counts from the bottom, as OpenGL does
bool SavePixels(int x, int y, int width, int height, const fs::path& path)
{
  if (width <= 0 || height <= 0) return false;
  std::vector<uint8_t> pixels(size_t(width) * size_t(height) * 3), turned(pixels.size());
  GLint buffer, alignment, row_length;
  gl.GetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &buffer);
  gl.GetIntegerv(GL_PACK_ALIGNMENT, &alignment);
  gl.GetIntegerv(GL_PACK_ROW_LENGTH, &row_length);
  gl.BindBuffer(GL_PIXEL_PACK_BUFFER, 0);
  gl.PixelStorei(GL_PACK_ALIGNMENT, 1);
  gl.PixelStorei(GL_PACK_ROW_LENGTH, 0);
  gl.ReadPixels(x, y, width, height, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
  gl.BindBuffer(GL_PIXEL_PACK_BUFFER, GLuint(buffer));
  gl.PixelStorei(GL_PACK_ALIGNMENT, alignment);
  gl.PixelStorei(GL_PACK_ROW_LENGTH, row_length);
  const size_t row = size_t(width) * 3;
  for (size_t i = 0; i < size_t(height); ++i) std::memcpy(&turned[i * row], &pixels[(size_t(height) - 1 - i) * row], row);
  SDL_Surface* surface = SDL_CreateSurfaceFrom(width, height, SDL_PIXELFORMAT_RGB24, turned.data(), int(row));
  const bool saved = surface && SDL_SavePNG(surface, path.c_str());
  SDL_DestroySurface(surface);
  return saved;
}

int (*s_libdecor_dispatch)(libdecor*, int);

// SDL waits here for the window's first event without a time limit. When SDL's thread for the pointer has read that event already,
// libdecor handles it and then waits for another, which doesn't come. SDL looks again each time this returns
int DispatchLibdecor(libdecor* context, int timeout) { return s_libdecor_dispatch(context, timeout < 0 ? 50 : timeout); }

void LimitLibdecor()
{
  if (!WAYLAND_libdecor_dispatch || WAYLAND_libdecor_dispatch == DispatchLibdecor) return;
  s_libdecor_dispatch = WAYLAND_libdecor_dispatch;
  WAYLAND_libdecor_dispatch = DispatchLibdecor;
}

SDL_GLContext MakeContext()
{
  // The older 3D engines use what the core profile leaves out
  for (const int profile : {SDL_GL_CONTEXT_PROFILE_COMPATIBILITY, SDL_GL_CONTEXT_PROFILE_CORE})
  {
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, profile);
    if (SDL_GLContext context = SDL_GL_CreateContext(s_window))
    {
      if (profile == SDL_GL_CONTEXT_PROFILE_CORE) Log("warning graphics: no compatibility profile, some 3D games will not work");
      return context;
    }
  }
  return nullptr;
}

} // namespace

bool Open(const std::string& title, bool windowed, SDL_WindowFlags flags)
{
  LimitLibdecor();
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
  // Two thirds of the display, where 720 lines are too few or too many
  int height = 720;
  SDL_Rect display;
  if (SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &display)) height = std::clamp(display.h * 2 / 3, 240, 1440);
  s_window = SDL_CreateWindow(title.c_str(), height * 4 / 3, height, SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY |
                              (Inside() ? SDL_WINDOW_HIDDEN | SDL_WINDOW_BORDERLESS : windowed ? 0 : SDL_WINDOW_FULLSCREEN) | flags);
  if (!s_window) return false;
  if (Inside() && !EnterParent())
  {
    Close();
    return false;
  }
  s_context = MakeContext();
  if (!s_context || !LoadFunctions())
  {
    Close();
    return false;
  }
  const std::string card = reinterpret_cast<const char*>(gl.GetString(GL_RENDERER));
  s_accelerated = card.find("llvmpipe") == card.npos && card.find("softpipe") == card.npos && card.find("SWR") == card.npos;
  Log("graphics: %s, OpenGL %s, %s", card.c_str(), reinterpret_cast<const char*>(gl.GetString(GL_VERSION)), SDL_GetCurrentVideoDriver());
  SDL_GL_SetSwapInterval(0);
  gl.ClearColor(0, 0, 0, 1);
  gl.Clear(GL_COLOR_BUFFER_BIT);
  return true;
}

void Close()
{
  if (s_context) SDL_GL_DestroyContext(s_context);
  // (SDL would wait for ever for word that it is hidden)
  if (s_window && !s_gone) SDL_DestroyWindow(s_window);
  s_context = nullptr, s_window = nullptr;
}

SDL_Window* Window() { return s_window; }
bool Inside() { return Parent(); }
bool Gone() { return s_gone; }
bool Accelerated() { return s_accelerated; }

void* Function(const char* name)
{
  const std::string_view wanted = name;
  if (wanted == "glBindFramebuffer" || wanted == "glBindFramebufferEXT") return reinterpret_cast<void*>(BindForEngine);
  if (wanted == "glDrawBuffer") return reinterpret_cast<void*>(DrawBufferForEngine);
  if (wanted == "glReadBuffer") return reinterpret_cast<void*>(ReadBufferForEngine);
  if (wanted == "glGetIntegerv") return reinterpret_cast<void*>(GetForEngine);
  return reinterpret_cast<void*>(SDL_GL_GetProcAddress(name));
}

bool SizeTarget(int width, int height)
{
  width = std::max(width, 1), height = std::max(height, 1);
  if (!s_context || (width == s_target.width && height == s_target.height)) return false;
  Keep();
  GLint texture, renderbuffer, unpack;
  gl.GetIntegerv(GL_TEXTURE_BINDING_2D, &texture);
  gl.GetIntegerv(GL_RENDERBUFFER_BINDING, &renderbuffer);
  gl.GetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &unpack);
  Target now{0, 0, 0, width, height};
  gl.GenTextures(1, &now.texture);
  gl.BindTexture(GL_TEXTURE_2D, now.texture);
  gl.BindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
  gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
  gl.BindBuffer(GL_PIXEL_UNPACK_BUFFER, GLuint(unpack));
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  gl.GenRenderbuffers(1, &now.depth);
  gl.BindRenderbuffer(GL_RENDERBUFFER, now.depth);
  gl.RenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, width, height);
  gl.GenFramebuffers(1, &now.frame);
  gl.BindFramebuffer(GL_FRAMEBUFFER, now.frame);
  gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, now.texture, 0);
  gl.FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, now.depth);
  if (gl.CheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) Log("error graphics: no target of %dx%d", width, height);
  gl.Clear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
  if (s_target.frame)
  {
    gl.BindFramebuffer(GL_READ_FRAMEBUFFER, s_target.frame);
    gl.BlitFramebuffer(0, 0, s_target.width, s_target.height, 0, 0, width, height, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    if (GLuint(s_state.draw) == s_target.frame) s_state.draw = GLint(now.frame);
    if (GLuint(s_state.read) == s_target.frame) s_state.read = GLint(now.frame);
    gl.DeleteFramebuffers(1, &s_target.frame);
    gl.DeleteRenderbuffers(1, &s_target.depth);
    gl.DeleteTextures(1, &s_target.texture);
  }
  else s_state.draw = s_state.read = GLint(now.frame);
  s_target = now;
  gl.BindTexture(GL_TEXTURE_2D, GLuint(texture));
  gl.BindRenderbuffer(GL_RENDERBUFFER, GLuint(renderbuffer));
  PutBack();
  return true;
}

void Begin(const Rect& where)
{
  int height;
  SDL_GetWindowSizeInPixels(s_window, nullptr, &height);
  Keep();
  gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
  gl.Clear(GL_COLOR_BUFFER_BIT);
  if (!s_target.frame) return;
  gl.BindFramebuffer(GL_READ_FRAMEBUFFER, s_target.frame);
  const int bottom = height - where.y - where.height;
  gl.BlitFramebuffer(0, 0, s_target.width, s_target.height, where.x, bottom, where.x + where.width, bottom + where.height, GL_COLOR_BUFFER_BIT, GL_NEAREST);
  gl.BindFramebuffer(GL_FRAMEBUFFER, 0);
  // What the engines leave in the alpha channel isn't for the desktop
  gl.ColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_TRUE);
  gl.Clear(GL_COLOR_BUFFER_BIT);
  gl.ColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
}

void End() { PutBack(); }

void Show() { SDL_GL_SwapWindow(s_window); }

void SetVsync(bool on)
{
  if (!SDL_GL_SetSwapInterval(on)) Log("warning vsync: %s", SDL_GetError());
}

bool SavePicture(const Rect& part, const fs::path& path)
{
  if (!s_target.frame) return false;
  Keep();
  gl.BindFramebuffer(GL_READ_FRAMEBUFFER, s_target.frame);
  const int x = std::clamp(part.x, 0, s_target.width), y = std::clamp(part.y, 0, s_target.height);
  const int width = std::min(part.width, s_target.width - x), height = std::min(part.height, s_target.height - y);
  const bool saved = SavePixels(x, s_target.height - y - height, width, height, path);
  PutBack();
  return saved;
}

bool SaveWindow(const fs::path& path)
{
  int width, height;
  SDL_GetWindowSizeInPixels(s_window, &width, &height);
  Keep();
  gl.BindFramebuffer(GL_READ_FRAMEBUFFER, 0);
  const bool saved = SavePixels(0, 0, width, height, path);
  PutBack();
  return saved;
}

} // namespace pogue::video
