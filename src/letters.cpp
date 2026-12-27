#include <pogue_overlay.h>

#include <algorithm>
#include <cstring>
#include <ctime>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "scummvm.h"

#include "letters.h"
#include "words.h"

#include "common/ptr.h"
#include "graphics/font.h"
#include "graphics/surface.h"

namespace pogue::letters {

namespace {

// As wide as a line may be, of the letters' size: what the smallest window has room for
constexpr float ACROSS = 18;

struct Free
{
  void operator()(PogueOverlay* overlay) const { pogue_overlay_free(overlay); }
};

// ScummVM's windows and what they say are all of one thread
PogueOverlay* Overlay()
{
  static const std::unique_ptr<PogueOverlay, Free> overlay([] {
    PogueOverlaySettings settings;
    pogue_overlay_settings_init(&settings);
    const std::string language = Language();
    settings.language = language.c_str();
    settings.menu = settings.bar = false;
    return pogue_overlay_new(&settings);
  }());
  return overlay.get();
}

bool Ours(uint32 letter) { return letter >= 0xE000 && letter < 0xF900; }

class Font : public Graphics::Font
{
public:
  Font(const Graphics::Font* font, int size) : m_font(font), m_size(size) {}

  int getFontHeight() const override { return m_font->getFontHeight(); }
  Common::String getFontName() const override { return m_font->getFontName(); }
  int getFontAscent() const override { return m_font->getFontAscent(); }
  int getFontDescent() const override { return m_font->getFontDescent(); }
  int getFontLeading() const override { return m_font->getFontLeading(); }
  int getMaxCharWidth() const override { return m_font->getMaxCharWidth(); }

  int getCharWidth(uint32 letter) const override
  {
    const Line* line = Find(letter);
    return line ? int(line->info.advance + 0.5f) : m_font->getCharWidth(letter);
  }

  int getKerningOffset(uint32 left, uint32 right) const override { return Ours(left) || Ours(right) ? 0 : m_font->getKerningOffset(left, right); }

  Common::Rect getBoundingBox(uint32 letter) const override
  {
    const Line* line = Find(letter);
    if (!line) return m_font->getBoundingBox(letter);
    const int top = getFontAscent() + line->info.top;
    // No wider than the line is said to be, or it would be left out as one there is no room for: its picture has empty edges
    return Common::Rect(0, top, getCharWidth(letter), top + line->info.height);
  }

  void drawChar(Graphics::Surface* to, uint32 letter, int x, int y, uint32 colour) const override
  {
    if (const Line* line = Find(letter)) Draw(to, *line, x, y, colour);
    else m_font->drawChar(to, letter, x, y, colour);
  }

private:
  struct Line
  {
    PogueOverlayLetter info;
    std::vector<uint8_t> coverage;
  };

  const Line* Find(uint32 letter) const
  {
    if (!Ours(letter)) return nullptr;
    auto found = m_lines.find(letter);
    if (found == m_lines.end())
    {
      Line line;
      if (!pogue_overlay_letter(Overlay(), letter, float(m_size), &line.info, nullptr, 0)) return nullptr;
      line.coverage.resize(size_t(line.info.width) * size_t(line.info.height));
      if (!pogue_overlay_letter(Overlay(), letter, float(m_size), &line.info, line.coverage.data(), line.coverage.size())) return nullptr;
      found = m_lines.emplace(letter, std::move(line)).first;
    }
    return &found->second;
  }

  void Draw(Graphics::Surface* to, const Line& line, int x, int y, uint32 colour) const
  {
    if (to->format.bytesPerPixel != 2 && to->format.bytesPerPixel != 4) return;
    uint8 red, green, blue;
    to->format.colorToRGB(colour, red, green, blue);
    x += line.info.left, y += getFontAscent() + line.info.top;
    for (int down = std::max(0, -y); down < std::min(line.info.height, to->h - y); ++down)
      for (int across = std::max(0, -x); across < std::min(line.info.width, to->w - x); ++across)
      {
        const int cover = line.coverage[size_t(down) * size_t(line.info.width) + size_t(across)];
        if (!cover) continue;
        uint8 a, r, g, b;
        to->format.colorToARGB(to->getPixel(x + across, y + down), a, r, g, b);
        const auto mix = [cover](int under, int over) { return uint8((under * (255 - cover) + over * cover + 127) / 255); };
        to->setPixel(x + across, y + down, to->format.ARGBToColor(mix(a, 255), mix(r, red), mix(g, green), mix(b, blue)));
      }
  }

  const Common::ScopedPtr<const Graphics::Font> m_font;
  const int m_size;
  mutable std::map<uint32, Line> m_lines;
};

} // namespace

bool Wanted()
{
  static const bool wanted = Language() == "hi" || Language() == "th";
  return wanted;
}

const char* Prepare(const char* text)
{
  static std::string out;
  out.assign(std::strlen(text) * 3 + 1, '\0');
  out.resize(std::min(pogue_overlay_prepare(Overlay(), text, ACROSS, out.data(), out.size()), out.size() - 1));
  return out.c_str();
}

const Graphics::Font* With(const Graphics::Font* font, int size)
{
  return !Wanted() || dynamic_cast<const Font*>(font) ? font : new Font(font, size);
}

} // namespace pogue::letters
