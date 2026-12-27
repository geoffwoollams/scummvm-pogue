// The game's picture: ScummVM's own way of drawing with OpenGL, into video's target.
#pragma once

#include "scummvm.h"

#include "video.h"

#include "backends/graphics/opengl/opengl-graphics.h"

namespace pogue {

class Screen final : public OpenGL::OpenGLGraphicsManager
{
public:
  Screen();
  static Screen* Get();

  // Its place in the window changed
  void Resize(int width, int height);
  // The pointer is there in the target. Returns whether that is of the game, and where in it
  bool MoveMouse(float x, float y, Common::Point* place);
  // From a click, which is where the pointer was, also with a relative mouse
  Common::Point Mouse() const;
  // The part of the target that is the game's picture
  video::Rect Picture() const;
  int GameWidth() const { return getWidth(); }
  int GameHeight() const { return getHeight(); }

  void copyRectToScreen(const void* pixels, int pitch, int x, int y, int width, int height) override;
  void setPalette(const byte* colours, uint start, uint count) override;
  void updateScreen() override;
  bool lockMouse(bool lock) override;
  void setSystemMousePosition(int x, int y) override;
  void displayMessageOnOSD(const Common::U32String& message) override;

protected:
  bool loadVideoMode(uint width, uint height, bool resizable, int antialiasing) override;
  void refreshScreen() override;

private:
  bool given_ = false; // something was, since the last picture
};

} // namespace pogue
