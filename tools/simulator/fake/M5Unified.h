// Just enough of M5Unified / M5GFX to run the sketch on a PC.
// The display is an RGB565 framebuffer the size of an M5StickC Plus screen (135x240).
#pragma once

#include "Arduino.h"
#include "glcdfont.h"
#include <algorithm>
#include <cstring>
#include <vector>

enum class textdatum_t : uint8_t
{
	top_left = 0, top_center = 1, top_right = 2,
	middle_left = 4, middle_center = 5, middle_right = 6,
	bottom_left = 8, bottom_center = 9, bottom_right = 10,
};

class SimGfx
{
public:
	std::vector<uint16_t> px;

	int32_t width() const { return _w; }
	int32_t height() const { return _h; }

	void drawPixel(int32_t x, int32_t y, uint16_t c)
	{
		if (x >= 0 && y >= 0 && x < _w && y < _h) px[y * _w + x] = Store(c);
	}
	uint16_t readPixel(int32_t x, int32_t y) const { return (x >= 0 && y >= 0 && x < _w && y < _h) ? Store(px[y * _w + x]) : 0; }

	void fillScreen(uint16_t c) { std::fill(px.begin(), px.end(), Store(c)); }
	void fillRect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
	{
		for (int32_t j = y; j < y + h; j++)
			for (int32_t i = x; i < x + w; i++) drawPixel(i, j, c);
	}
	void drawFastHLine(int32_t x, int32_t y, int32_t w, uint16_t c) { fillRect(x, y, w, 1, c); }
	void drawFastVLine(int32_t x, int32_t y, int32_t h, uint16_t c) { fillRect(x, y, 1, h, c); }
	void drawRect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
	{
		drawFastHLine(x, y, w, c); drawFastHLine(x, y + h - 1, w, c);
		drawFastVLine(x, y, h, c); drawFastVLine(x + w - 1, y, h, c);
	}

	void drawLine(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c)
	{
		int32_t dx = std::abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
		int32_t dy = -std::abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
		int32_t err = dx + dy;
		for (;;)
		{
			drawPixel(x0, y0, c);
			if (x0 == x1 && y0 == y1) break;
			int32_t e2 = 2 * err;
			if (e2 >= dy) { err += dy; x0 += sx; }
			if (e2 <= dx) { err += dx; y0 += sy; }
		}
	}

	// Circles: same midpoint algorithm as Adafruit GFX / TFT_eSPI
	void drawCircle(int32_t x0, int32_t y0, int32_t r, uint16_t c)
	{
		int32_t f = 1 - r, ddx = 1, ddy = -2 * r, x = 0, y = r;
		drawPixel(x0, y0 + r, c); drawPixel(x0, y0 - r, c);
		drawPixel(x0 + r, y0, c); drawPixel(x0 - r, y0, c);
		while (x < y)
		{
			if (f >= 0) { y--; ddy += 2; f += ddy; }
			x++; ddx += 2; f += ddx;
			drawPixel(x0 + x, y0 + y, c); drawPixel(x0 - x, y0 + y, c);
			drawPixel(x0 + x, y0 - y, c); drawPixel(x0 - x, y0 - y, c);
			drawPixel(x0 + y, y0 + x, c); drawPixel(x0 - y, y0 + x, c);
			drawPixel(x0 + y, y0 - x, c); drawPixel(x0 - y, y0 - x, c);
		}
	}
	void fillCircle(int32_t x0, int32_t y0, int32_t r, uint16_t c)
	{
		drawFastVLine(x0, y0 - r, 2 * r + 1, c);
		int32_t f = 1 - r, ddx = 1, ddy = -2 * r, x = 0, y = r;
		while (x < y)
		{
			if (f >= 0) { y--; ddy += 2; f += ddy; }
			x++; ddx += 2; f += ddx;
			drawFastVLine(x0 + x, y0 - y, 2 * y + 1, c); drawFastVLine(x0 - x, y0 - y, 2 * y + 1, c);
			drawFastVLine(x0 + y, y0 - x, 2 * x + 1, c); drawFastVLine(x0 - y, y0 - x, 2 * x + 1, c);
		}
	}

	// Text with the classic 5x7 font (6x8 cell), transparent background
	void setTextSize(float s) { _textSize = (int)s; }
	void setTextColor(uint16_t c) { _textColor = c; }
	void setTextDatum(textdatum_t d) { _datum = d; }
	void drawString(const char* s, int32_t x, int32_t y)
	{
		const int32_t w = (int32_t)strlen(s) * 6 * _textSize, h = 8 * _textSize;
		const int d = (int)_datum;
		if ((d & 3) == 1) x -= w / 2; else if ((d & 3) == 2) x -= w;
		if ((d & 12) == 4) y -= h / 2; else if ((d & 12) == 8) y -= h;
		for (; *s; s++, x += 6 * _textSize)
		{
			const unsigned char* glyph = &glcdfont[(unsigned char)*s * 5];
			for (int i = 0; i < 5; i++)
				for (int j = 0; j < 8; j++)
					if (glyph[i] & (1 << j)) fillRect(x + i * _textSize, y + j * _textSize, _textSize, _textSize, _textColor);
		}
	}

protected:
	int32_t _w = 0, _h = 0;
	bool _swapped = false;   // 16-bit M5GFX sprites store big-endian RGB565
	uint16_t Store(uint16_t c) const { return _swapped ? uint16_t((c >> 8) | (c << 8)) : c; }
	int _textSize = 1;
	uint16_t _textColor = 0xFFFF;
	textdatum_t _datum = textdatum_t::top_left;

	void Resize(int32_t w, int32_t h) { _w = w; _h = h; px.assign(size_t(w) * h, 0); }
};

class SimDisplay : public SimGfx
{
public:
	static constexpr int PANEL_W = 135, PANEL_H = 240;   // M5StickC Plus
	void setRotation(uint8_t r) { Resize((r & 1) ? PANEL_H : PANEL_W, (r & 1) ? PANEL_W : PANEL_H); }
	void setBrightness(uint8_t) {}
};

class M5Canvas : public SimGfx
{
public:
	explicit M5Canvas(SimDisplay* parent) : _parent(parent) { _swapped = true; }
	void* getBuffer() { return px.empty() ? nullptr : px.data(); }
	void setColorDepth(int) {}
	void setPsram(bool) {}
	void* createSprite(int32_t w, int32_t h) { Resize(w, h); return px.data(); }
	void pushSprite(int32_t x, int32_t y)
	{
		for (int32_t j = 0; j < _h; j++)
			for (int32_t i = 0; i < _w; i++) _parent->drawPixel(x + i, y + j, readPixel(i, j));
	}

private:
	SimDisplay* _parent;
};

// Buttons: main.cpp sets `pending`; update() latches it so wasPressed() is true for one frame
struct SimButton
{
	bool pending = false, down = false, prev = false;
	bool wasPressed() const { return down && !prev; }
	bool isPressed() const { return down; }
};

struct SimImu
{
	float ax = 0, ay = 0, az = 1;
	bool getAccel(float* x, float* y, float* z) { *x = ax; *y = ay; *z = az; return true; }
};

struct SimSpeaker
{
	void setVolume(uint8_t) {}
	void tone(float, uint32_t) {}
};

struct SimConfig {};

struct SimM5
{
	SimDisplay Display;
	SimImu Imu;
	SimButton BtnA, BtnB;
	SimSpeaker Speaker;

	SimConfig config() { return {}; }
	void begin(SimConfig) { Display.setRotation(0); }
	void update()
	{
		for (SimButton* b : { &BtnA, &BtnB }) { b->prev = b->down; b->down = b->pending; }
	}
};

inline SimM5 M5;
