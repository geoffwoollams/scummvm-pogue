#include "screen.h"

#include "events.h"
#include "play.h"
#include "system.h"

#include "backends/graphics/opengl/texture.h"
#include "graphics/opengl/context.h"

namespace pogue {

namespace {
Screen* s_screen;
}

Screen::Screen()
{
  s_screen = this;
  const video::Rect area = PictureArea();
  video::SizeTarget(area.width, area.height);
  notifyContextCreate(OpenGL::kContextGL, new OpenGL::Backbuffer(), OpenGL::Texture::getRGBPixelFormat(), OpenGL::Texture::getRGBAPixelFormat());
  // (after it, as what this makes is in those formats)
  handleResize(area.width, area.height);
}

Screen* Screen::Get() { return s_screen; }

void Screen::Resize(int width, int height)
{
  if (!video::SizeTarget(width, height) && width == _windowWidth && height == _windowHeight) return;
  handleResize(width, height);
  _forceRedraw = true;
}

bool Screen::MoveMouse(float x, float y, Common::Point* place)
{
  if (_activeArea.drawRect.isEmpty()) return false;
  Common::Point at{int16(CLIP<float>(x, -30000, 30000)), int16(CLIP<float>(y, -30000, 30000))};
  const bool inside = _activeArea.drawRect.contains(at);
  at.x = CLIP<int>(at.x, _activeArea.drawRect.left, _activeArea.drawRect.right - 1);
  at.y = CLIP<int>(at.y, _activeArea.drawRect.top, _activeArea.drawRect.bottom - 1);
  // One last time as it leaves, so that the game's pointer is at the edge. One that isn't shown may matter anywhere
  const bool counts = inside || _cursorLastInActiveArea || !_cursorVisible || SDL_GetMouseState(nullptr, nullptr);
  _cursorLastInActiveArea = inside;
  events::ShowDesktopPointer(!inside);
  if (!counts) return false;
  setMousePosition(at.x, at.y);
  *place = convertWindowToVirtual(at.x, at.y);
  return true;
}

Common::Point Screen::Mouse() const
{
  return _activeArea.drawRect.isEmpty() ? Common::Point() : convertWindowToVirtual(_cursorX, _cursorY);
}

video::Rect Screen::Picture() const
{
  const Common::Rect& rect = _gameDrawRect;
  return {rect.left, rect.top, rect.width(), rect.height()};
}

void Screen::copyRectToScreen(const void* pixels, int pitch, int x, int y, int width, int height)
{
  given_ = true;
  OpenGLGraphicsManager::copyRectToScreen(pixels, pitch, x, y, width, height);
}

void Screen::setPalette(const byte* colours, uint start, uint count)
{
  given_ = true;
  OpenGLGraphicsManager::setPalette(colours, start, count);
}

void Screen::updateScreen()
{
  OpenGLGraphicsManager::updateScreen();
  // Nothing of it was new, so nothing was drawn
  if (given_) SamePicture();
  given_ = false;
}

bool Screen::lockMouse(bool lock) { return events::LockMouse(lock); }

void Screen::setSystemMousePosition(int x, int y) { events::WarpMouse(x, y, convertWindowToVirtual(x, y)); }

void Screen::displayMessageOnOSD(const Common::U32String& message)
{
  OpenGLGraphicsManager::displayMessageOnOSD(Common::U32String(Renamed(message.encode().c_str()).c_str()));
}

bool Screen::loadVideoMode(uint, uint, bool, int)
{
  handleResize(_windowWidth, _windowHeight);
  return true;
}

void Screen::refreshScreen()
{
  given_ = false;
  Present();
}

} // namespace pogue
