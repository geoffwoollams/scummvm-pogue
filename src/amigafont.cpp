/* ScummVM - Graphic Adventure Engine
 *
 * ScummVM is the legal property of its developers, whose names
 * are too numerous to list here. Please refer to the COPYRIGHT
 * file distributed with this source distribution.
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 */

// Changed for scummvm-pogue in 2026: the fonts are made from the built-in one

#include "common/stream.h"
#include "common/memstream.h"
#include "common/textconsole.h"
#include "graphics/surface.h"
#include "graphics/fontman.h"
#include "graphics/fonts/amigafont.h"

namespace Graphics {

// The engines' small built-in font, eight dots wide, in the form of an Amiga font file.
static byte *makeBuiltinFont(int height, uint32 &size) {
	enum { kFirst = 32, kLast = 255, kCount = kLast - kFirst + 1, kHeader = 32, kData = kHeader + 128 };
	const Font *font = FontMan.getFontByUsage(FontManager::kConsoleFont);
	const uint32 locations = kData, pictures = locations + (kCount + 1) * 4;
	size = pictures + kCount * height;
	byte *data = (byte *)calloc(size, 1);
	byte *header = data + kHeader + 78;
	WRITE_BE_UINT16(header, height);
	WRITE_BE_UINT16(header + 4, 8);
	WRITE_BE_UINT16(header + 6, height - 2);
	header[12] = kFirst;
	header[13] = kLast;
	// Places in the file count from after its first 32 bytes
	WRITE_BE_UINT32(header + 14, pictures - kHeader);
	WRITE_BE_UINT16(header + 18, kCount);
	WRITE_BE_UINT32(header + 20, locations - kHeader);
	Surface glyph;
	glyph.create(8, height, PixelFormat::createFormatCLUT8());
	for (int i = 0; i < kCount; ++i) {
		WRITE_BE_UINT16(data + locations + i * 4, i * 8);
		WRITE_BE_UINT16(data + locations + i * 4 + 2, 8);
		glyph.fillRect(Common::Rect(8, height), 0);
		font->drawChar(&glyph, kFirst + i, 1, 0, 1);
		for (int y = 0; y < height; ++y)
			for (int x = 0; x < 8; ++x)
				if (*(const byte *)glyph.getBasePtr(x, y))
					data[pictures + y * kCount + i] |= 0x80 >> x;
	}
	glyph.free();
	return data;
}

AmigaFont::AmigaFont(Common::SeekableReadStream *stream) {
	Common::SeekableReadStream *tmp;
	if (!stream) {
		uint32 size;
		byte *builtin = makeBuiltinFont(8, size);
		tmp = new Common::MemoryReadStream(builtin, size, DisposeAfterUse::YES);
	} else {
		tmp = stream;
	}

	tmp->seek(32);	// skips dummy header

	uint dataSize = tmp->size() - tmp->pos();
	_data = (byte *)malloc(dataSize);
	tmp->read(_data, dataSize);

	if (tmp != stream) {
		delete tmp;
		tmp = nullptr;
	}

	_font = (AmigaDiskFont *)(_data + 78);
	_font->_ySize = FROM_BE_16(_font->_ySize);
	_font->_xSize = FROM_BE_16(_font->_xSize);
	_font->_baseline = FROM_BE_16(_font->_baseline);
	_font->_modulo = FROM_BE_16(_font->_modulo);

	_charLoc = (CharLoc *)(_data + FROM_BE_32(_font->_charLoc));
	_charData = _data + FROM_BE_32(_font->_charData);

	_charSpace = 0;
	_charKern = 0;

	_cp = 0;
	_pitch = 0;

	if (_font->_charSpace != 0)
		_charSpace = (uint16 *)(_data + FROM_BE_32(_font->_charSpace));
	if (_font->_charKern != 0)
		_charKern = (uint16 *)(_data + FROM_BE_32(_font->_charKern));

	if (_charSpace) {
		_maxCharWidth = _charSpace[0];
		for (int i = _font->_hiChar - _font->_loChar; i > 0 ; i--)
			if (_maxCharWidth < _charSpace[i])
				_maxCharWidth = _charSpace[i];
	} else {
		_maxCharWidth = _font->_xSize;
	}
}

AmigaFont::AmigaFont(Topaz9Builtin)
	: _font(nullptr), _data(nullptr), _charData(nullptr), _charLoc(nullptr), _charSpace(nullptr), _charKern(nullptr),
	  _cp(nullptr), _pitch(0), _maxCharWidth(0) {
	uint32 size;
	byte *builtin = makeBuiltinFont(9, size);
	initFromData(builtin + 32, size - 32, 78);
	free(builtin);
}

AmigaFont::~AmigaFont() {
	free(_data);
}

void AmigaFont::initFromData(const byte *data, uint32 dataSize, uint32 fontOffset) {
	_data = (byte *)malloc(dataSize);
	memcpy(_data, data, dataSize);

	_font = (AmigaDiskFont *)(_data + fontOffset);
	_font->_ySize = FROM_BE_16(_font->_ySize);
	_font->_xSize = FROM_BE_16(_font->_xSize);
	_font->_baseline = FROM_BE_16(_font->_baseline);
	_font->_modulo = FROM_BE_16(_font->_modulo);

	_charLoc = (CharLoc *)(_data + FROM_BE_32(_font->_charLoc));
	_charData = _data + FROM_BE_32(_font->_charData);

	_charSpace = nullptr;
	_charKern = nullptr;
	_cp = nullptr;
	_pitch = 0;

	if (_font->_charSpace != 0)
		_charSpace = (uint16 *)(_data + FROM_BE_32(_font->_charSpace));
	if (_font->_charKern != 0)
		_charKern = (uint16 *)(_data + FROM_BE_32(_font->_charKern));

	_maxCharWidth = _font->_xSize;
	if (_charSpace) {
		_maxCharWidth = FROM_BE_16(_charSpace[0]);
		for (int i = _font->_hiChar - _font->_loChar; i > 0; --i) {
			const int width = FROM_BE_16(_charSpace[i]);
			if (_maxCharWidth < width)
				_maxCharWidth = width;
		}
	}
}

bool AmigaFont::isProportional() const {
	static constexpr byte kAmigaFpfProportional = 0x20;
	return (_font->_flags & kAmigaFpfProportional) != 0;
}

int16 AmigaFont::getCharSpace(byte c) const {
	return (_charSpace == nullptr) ? _font->_xSize : FROM_BE_16(_charSpace[c]);
}

int16 AmigaFont::getCharKern(byte c) const {
	return (_charKern == nullptr) ? 0 : FROM_BE_16(_charKern[c]);
}

int AmigaFont::getFontHeight() const {
	return _font->_ySize;
}

int AmigaFont::getCharWidth(uint32 chr) const {
	return (_charSpace == 0) ? _font->_xSize : FROM_BE_16(_charSpace[mapChar(chr)]);
}

int AmigaFont::getMaxCharWidth() const {
	return _maxCharWidth;
}

int AmigaFont::getKerningOffset(uint32 left, uint32 right) const {
	return (_charKern == 0) ? 0 : FROM_BE_16(_charKern[mapChar(right)]);
}

uint16 AmigaFont::getPixels(byte c) const {
	return FROM_BE_16(_charLoc[c]._length);
}

uint16 AmigaFont::getOffset(byte c) const {
	return FROM_BE_16(_charLoc[c]._offset);
}

int AmigaFont::getCharAdvanceWidth(uint32 chr) const {
	const byte mapped = mapChar(chr);
	return isProportional() ? getCharSpace(mapped) : _font->_xSize;
}

int AmigaFont::getCharDrawOffset(uint32 chr) const {
	return getCharKern(mapChar(chr));
}

int AmigaFont::getCharInkWidth(uint32 chr) const {
	return getPixels(mapChar(chr));
}

int AmigaFont::getCharRenderWidth(uint32 chr) const {
	const int drawOffset = getCharDrawOffset(chr);
	const int inkWidth = getCharInkWidth(chr);
	const int advance = getCharAdvanceWidth(chr);
	int renderWidth = inkWidth;

	if (drawOffset > 0)
		renderWidth += drawOffset;
	else if (drawOffset < 0)
		renderWidth -= drawOffset;

	if (renderWidth < advance)
		renderWidth = advance;

	return renderWidth;
}

uint32 AmigaFont::mapChar(uint32 c) const {
	if (c < _font->_loChar || c > _font->_hiChar)
		error("character '%c (%x)' not supported by font", c, c);

	return c - _font->_loChar;
}

template<typename PixelType>
void drawCharIntern(byte *ptr, uint32 pitch, int num, int bitOffset, byte *charData, int ySize, int modulo, uint32 color, Surface *dst, int x, int y) {

	PixelType *d = (PixelType *)ptr;
	byte *s = charData;

	for (int i = 0; i < ySize; i++) {
		// Boundary check for Y...
		if (y + i < 0 || y + i >= dst->h) {
			s += modulo;
			d = (PixelType *)((byte *)d + pitch) - num;
			continue;
		}

		for (int j = bitOffset; j < bitOffset + num; j++) {
			// Boundary check for X...
			if (x + (j - bitOffset) < 0 || x + (j - bitOffset) >= dst->w) {
				d++;
				continue;
			}

			byte *b = s + (j >> 3);
			byte bit = *b & (0x80 >> (j & 7));

			if (bit)
				*d = color;

			d++;
		}

		s += modulo;
		d = (PixelType *)((byte *)d + pitch) - num;
	}
}

void AmigaFont::drawCharDoubleHeight(Surface *dst, uint32 chr, int x, int y, uint32 color) const {
	enum {
		kAmigaFontScratchWidth = 16,
		kAmigaFontScratchHeight = 16
	};

	const int glyphWidth = getCharRenderWidth(chr);
	const int rawHeight = getFontHeight();
	const int drawOffset = getCharDrawOffset(chr);
	const int glyphLeft = MIN<int>(0, drawOffset);
	const int glyphOriginX = drawOffset - glyphLeft;
	if (glyphWidth <= 0 || rawHeight <= 0)
		return;
	assert(glyphWidth <= kAmigaFontScratchWidth);
	assert(rawHeight <= kAmigaFontScratchHeight);

	byte glyphPixels[kAmigaFontScratchWidth * kAmigaFontScratchHeight];
	memset(glyphPixels, 0, sizeof(glyphPixels));

	Surface glyphSurface;
	glyphSurface.init(glyphWidth, rawHeight, glyphWidth, glyphPixels, PixelFormat::createFormatCLUT8());
	drawChar(&glyphSurface, chr, glyphOriginX, 0, 1);

	for (int srcY = 0; srcY < rawHeight; ++srcY) {
		for (int srcX = 0; srcX < glyphWidth; ++srcX) {
			if (glyphPixels[srcY * glyphWidth + srcX] == 0)
				continue;

			const int dstX = x + glyphLeft + srcX;
			if (dstX < 0 || dstX >= dst->w)
				continue;

			for (int repeat = 0; repeat < 2; ++repeat) {
				const int dstY = y + srcY * 2 + repeat;
				if (dstY >= 0 && dstY < dst->h)
					*(byte *)dst->getBasePtr(dstX, dstY) = color;
			}
		}
	}
}

void AmigaFont::drawChar(Surface *dst, uint32 chr, int x, int y, uint32 color) const {
	chr = mapChar(chr);

	byte *ptr = (byte *)dst->getBasePtr(x, y);

	if (dst->format.bytesPerPixel == 1)
		drawCharIntern<byte>(ptr, dst->pitch, getPixels(chr), getOffset(chr), _charData, _font->_ySize, _font->_modulo, color, dst, x, y);
	else if (dst->format.bytesPerPixel == 2)
		drawCharIntern<uint16>(ptr, dst->pitch, getPixels(chr), getOffset(chr), _charData, _font->_ySize, _font->_modulo, color, dst, x, y);
	else if (dst->format.bytesPerPixel == 4)
		drawCharIntern<uint32>(ptr, dst->pitch, getPixels(chr), getOffset(chr), _charData, _font->_ySize, _font->_modulo, color, dst, x, y);
}


} // End of namespace Graphics
