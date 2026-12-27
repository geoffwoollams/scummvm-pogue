// Languages the fonts of ScummVM's windows can't show: their lines are drawn with the menu's fonts
#pragma once

namespace Graphics {
class Font;
}

namespace pogue::letters {

// Whether the menu's language is one of those
bool Wanted();
// The text with one letter for each of its lines, which only a font from With has. Good until the next one
const char* Prepare(const char* text);
// The font with those letters too, or itself where none are wanted. It keeps the one it is given
const Graphics::Font* With(const Graphics::Font* font, int size);

} // namespace pogue::letters
