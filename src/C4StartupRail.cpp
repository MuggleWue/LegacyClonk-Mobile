/*
 * LegacyClonk
 *
 * Copyright (c) 2026, The OpenClonk Team and contributors
 * Copyright (c) 2026, The LegacyClonk Team and contributors
 *
 * Distributed under the terms of the ISC license; see accompanying file
 * "COPYING" for details.
 *
 * "Clonk" is a registered trademark of Matthes Bender, used with permission.
 * See accompanying file "TRADEMARK" for details.
 *
 * To redistribute this file separately, substitute the full license texts
 * for the above references.
 */

#include "C4StartupRail.h"

#include "C4Application.h"
#include "C4GuiDesign.h"
#include "C4GuiResource.h"
#include "C4FacetEx.h"
#include "C4ResStrTable.h"
#include "StdDDraw2.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <compare>
#include <initializer_list>
#include <map>
#include <memory>
#include <utility>
#include <vector>

namespace
{
struct RailEntry
{
	C4Startup::DialogID dialog;
	StartupSymbol::Type symbol;
	C4ResStrTableKey label;
};

const RailEntry rail_entries[] =
{
	{ C4Startup::SDID_Main,    StartupSymbol::Home,     C4ResStrTableKey::IDS_NAV_HOME },
	{ C4Startup::SDID_ScenSel, StartupSymbol::Play,     C4ResStrTableKey::IDS_NAV_PLAY },
	{ C4Startup::SDID_NetJoin, StartupSymbol::Network,  C4ResStrTableKey::IDS_NAV_NETWORK },
	{ C4Startup::SDID_PlrSel,  StartupSymbol::Players,  C4ResStrTableKey::IDS_NAV_PLAYERS },
	{ C4Startup::SDID_Options, StartupSymbol::Settings, C4ResStrTableKey::IDS_NAV_SETTINGS },
	{ C4Startup::SDID_About,   StartupSymbol::About,    C4ResStrTableKey::IDS_NAV_ABOUT },
};

class RailButton : public C4GUI::Button
{
public:
	RailButton(const RailEntry &entry, const C4Rect &bounds)
		: Button("", bounds), entry(entry), label(LoadResStrV(entry.label))
	{
		SetToolTip(label.c_str());
	}

protected:
	bool IsFocusOnClick() override { return false; }

	bool IsCurrent() const { return C4Startup::GetSection() == entry.dialog; }

	void OnPress() override
	{
		if (!IsCurrent() || C4Startup::GetCurrentID() != entry.dialog)
			C4Startup::Get()->Navigate(entry.dialog);
	}

	void DrawElement(C4FacetEx &cgo) override
	{
		using namespace C4GUI;
		const float x = cgo.TargetX + rcBounds.x, y = cgo.TargetY + rcBounds.y, wdt = rcBounds.Wdt, hgt = rcBounds.Hgt;
		const bool current = IsCurrent();
		const bool highlight = HasDrawFocus() || (fMouseOver && IsInActiveDlg(false));
		if (current || fDown || highlight)
			MenuDesign::DrawInset(cgo.Surface, x + 4, y + 2, wdt - 8, hgt - 4, current ? MenuDesign::Selection : fDown ? MenuDesign::Button : MenuDesign::ButtonSecondary,
			                      HasDrawFocus() ? MenuDesign::Accent : 0x00000000, 14.0f);
		auto &font = C4GUI::GetRes()->TextFont;
		const float scale = 0.72f, text_hgt = font.GetLineHeight() * scale;
		const float symbol_size = std::max(16.0f, std::min(26.0f, hgt - text_hgt - 12));
		const float top = y + (hgt - symbol_size - text_hgt - 2) / 2;
		const uint32_t clr = current ? 0xffffffff : MenuDesign::TextPrimary;
		StartupSymbol::Draw(cgo.Surface, entry.symbol, x + (wdt - symbol_size) / 2, top, symbol_size, clr);
		lpDDraw->TextOut(label.c_str(), font, scale, cgo.Surface, x + wdt / 2, top + symbol_size + 2, clr, ACenter, false);
	}

private:
	const RailEntry &entry;
	std::string label;
};
}

/* Symbols */

namespace
{
// The symbols are made of strokes and a few areas in a square from 0 to 1.
class SymbolCanvas
{
public:
	using Points = std::initializer_list<std::pair<float, float>>; // of a convex shape

	virtual ~SymbolCanvas() = default;
	virtual void Line(float x1, float y1, float x2, float y2) = 0;
	virtual void Dot(float x, float y, float radius) = 0;
	virtual void Polygon(Points points) = 0;
	virtual void Fill(Points) {} // area in the color of a player, behind the strokes that follow
};

// Draws on the screen, sharp at any size
class ScreenCanvas : public SymbolCanvas
{
public:
	ScreenCanvas(C4Surface *const sfc, const float x, const float y, const float size, const uint32_t clr, const uint32_t fillClr = 0)
		: fillClr{fillClr}, sfc{sfc}, x{x}, y{y}, size{size}, thickness{std::max(1.5f, size * StrokeWidth)}, clr{clr} {}

	static constexpr float StrokeWidth{0.085f};

	void Line(const float x1, const float y1, const float x2, const float y2) override
	{
		C4GUI::MenuDesign::DrawStroke(sfc, x + x1 * size, y + y1 * size, x + x2 * size, y + y2 * size, thickness, clr);
	}

	void Dot(const float cx, const float cy, const float radius) override
	{
		C4GUI::MenuDesign::DrawDot(sfc, x + cx * size, y + cy * size, radius * size, clr);
	}

	void Polygon(const Points points) override
	{
		DrawArea(points, clr);
	}

	void Fill(const Points points) override
	{
		if (fillClr) DrawArea(points, fillClr);
	}

private:
	void DrawArea(const Points points, const uint32_t areaClr)
	{
		const uint32_t color{C4GUI::MenuDesign::ToDrawColor(areaClr)};
		// a fan of quads around the first corner
		for (std::size_t first{1}; first + 1 < points.size(); first += 2)
		{
			float vtx[8];
			for (std::size_t i{0}; i < 4; ++i)
			{
				const auto &[px, py] = points.begin()[i ? std::min(first + i - 1, points.size() - 1) : 0];
				vtx[2 * i] = x + px * size;
				vtx[2 * i + 1] = y + py * size;
			}
			lpDDraw->DrawQuadDw(sfc, vtx, color, color, color, color);
		}
	}

	uint32_t fillClr;
	C4Surface *sfc;
	float x, y, size, thickness;
	uint32_t clr;
};

// Draws into memory, for places that need a picture
class PictureCanvas : public SymbolCanvas
{
public:
	explicit PictureCanvas(const int32_t size, const float strokeWidth) : size{size}, pixels(static_cast<std::size_t>(size) * size), strokeWidth{strokeWidth} {}

	// What follows has this color and lies in this part of the picture.
	void Begin(const uint32_t color, const uint32_t fill = 0, const float left = 0, const float top = 0, const float part = 1)
	{
		Finish();
		clr = color;
		fillClr = fill;
		offsetX = left * size;
		offsetY = top * size;
		scale = part * size;
		thickness = std::max(1.5f, scale * strokeWidth);
	}

	void Line(const float x1, const float y1, const float x2, const float y2) override
	{
		const float ax{offsetX + x1 * scale}, ay{offsetY + y1 * scale}, dx{(x2 - x1) * scale}, dy{(y2 - y1) * scale};
		const float length{std::max(dx * dx + dy * dy, 1e-6f)}, radius{thickness / 2};
		Cover(std::min(ax, ax + dx) - radius, std::min(ay, ay + dy) - radius, std::max(ax, ax + dx) + radius, std::max(ay, ay + dy) + radius, [=](const float px, const float py)
		{
			const float t{std::clamp(((px - ax) * dx + (py - ay) * dy) / length, 0.0f, 1.0f)};
			return radius - std::hypot(px - ax - t * dx, py - ay - t * dy);
		});
	}

	void Dot(const float cx, const float cy, const float dotRadius) override
	{
		const float x{offsetX + cx * scale}, y{offsetY + cy * scale}, radius{dotRadius * scale};
		Cover(x - radius, y - radius, x + radius, y + radius, [=](const float px, const float py) { return radius - std::hypot(px - x, py - y); });
	}

	void Polygon(const Points points) override
	{
		Cover(offsetX, offsetY, offsetX + scale, offsetY + scale, [&](const float px, const float py)
		{
			// clockwise corners: the inside is on the right of every edge
			float inside{scale};
			for (std::size_t i{0}; i < points.size(); ++i)
			{
				const auto &[x1, y1] = points.begin()[i];
				const auto &[x2, y2] = points.begin()[(i + 1) % points.size()];
				const float dx{x2 - x1}, dy{y2 - y1};
				inside = std::min(inside, (dx * (py - offsetY - y1 * scale) - dy * (px - offsetX - x1 * scale)) / std::hypot(dx, dy));
			}
			return inside;
		});
	}

	void Fill(const Points points) override
	{
		if (!fillClr) return;
		const uint32_t strokes{clr};
		Finish();
		clr = fillClr;
		Polygon(points);
		Finish();
		clr = strokes;
	}

	bool Store(C4FacetExSurface &facet)
	{
		Finish();
		if (!facet.Create(size, size) || !facet.Surface->Lock()) return false;
		for (int32_t y{0}; y < size; ++y)
			for (int32_t x{0}; x < size; ++x)
			{
				const Pixel &pixel{pixels[y * size + x]};
				const auto channel = [&](const float value) { return static_cast<uint32_t>(std::lround(pixel.alpha > 0 ? value / pixel.alpha : 0)); };
				facet.Surface->SetPixDw(x, y, (255 - static_cast<uint32_t>(std::lround(pixel.alpha * 255))) << 24 | channel(pixel.r) << 16 | channel(pixel.g) << 8 | channel(pixel.b));
			}
		facet.Surface->Unlock();
		return true;
	}

private:
	struct Pixel { float r{0}, g{0}, b{0}, alpha{0}, coverage{0}; }; // colors multiplied by alpha

	template<typename Distance> void Cover(const float left, const float top, const float right, const float bottom, const Distance &distance)
	{
		const auto limit = [this](const float value) { return std::clamp(static_cast<int32_t>(value), 0, size - 1); };
		for (int32_t y{limit(top - 1)}; y <= limit(bottom + 1); ++y)
			for (int32_t x{limit(left - 1)}; x <= limit(right + 1); ++x)
			{
				Pixel &pixel{pixels[y * size + x]};
				pixel.coverage = std::max(pixel.coverage, std::clamp(distance(x + 0.5f, y + 0.5f) + 0.5f, 0.0f, 1.0f));
			}
	}

	// Strokes that touch become one shape, which is then laid over the picture.
	void Finish()
	{
		for (Pixel &pixel : pixels)
		{
			const float alpha{pixel.coverage * (clr >> 24) / 255.0f};
			pixel.coverage = 0;
			if (alpha <= 0) continue;
			pixel.r = (clr >> 16 & 0xff) * alpha + pixel.r * (1 - alpha);
			pixel.g = (clr >> 8 & 0xff) * alpha + pixel.g * (1 - alpha);
			pixel.b = (clr & 0xff) * alpha + pixel.b * (1 - alpha);
			pixel.alpha = alpha + pixel.alpha * (1 - alpha);
		}
	}

	int32_t size;
	std::vector<Pixel> pixels;
	float strokeWidth;
	uint32_t clr{0}, fillClr{0};
	float offsetX{0}, offsetY{0}, scale{1}, thickness{1};
};

void PaintSymbol(SymbolCanvas &canvas, const StartupSymbol::Type type)
{
	using namespace StartupSymbol;
	const auto line = [&](float x1, float y1, float x2, float y2) { canvas.Line(x1, y1, x2, y2); };
	const auto arc = [&](float cx, float cy, float r, float from, float to)
	{
		const int segments = std::max(4, int((to - from) * 4));
		for (int i = 0; i < segments; ++i)
		{
			const float a = from + (to - from) * i / segments, b = from + (to - from) * (i + 1) / segments;
			line(cx + std::cos(a) * r, cy + std::sin(a) * r, cx + std::cos(b) * r, cy + std::sin(b) * r);
		}
	};
	const auto dot = [&](float cx, float cy, float r) { canvas.Dot(cx, cy, r); };
	const float pi = float(M_PI);
	switch (type)
	{
	case Home:
		line(0.08f, 0.5f, 0.5f, 0.12f); line(0.5f, 0.12f, 0.92f, 0.5f);
		line(0.2f, 0.42f, 0.2f, 0.88f); line(0.8f, 0.42f, 0.8f, 0.88f); line(0.2f, 0.88f, 0.8f, 0.88f);
		line(0.42f, 0.88f, 0.42f, 0.62f); line(0.42f, 0.62f, 0.58f, 0.62f); line(0.58f, 0.62f, 0.58f, 0.88f);
		break;
	case Play:
		canvas.Polygon({{0.24f, 0.12f}, {0.88f, 0.5f}, {0.24f, 0.88f}});
		break;
	case Learn:
		line(0.04f, 0.36f, 0.5f, 0.16f); line(0.5f, 0.16f, 0.96f, 0.36f); line(0.96f, 0.36f, 0.5f, 0.56f); line(0.5f, 0.56f, 0.04f, 0.36f);
		line(0.24f, 0.48f, 0.24f, 0.74f); line(0.76f, 0.48f, 0.76f, 0.74f); arc(0.5f, 0.6f, 0.29f, pi * 0.15f, pi * 0.85f);
		line(0.92f, 0.38f, 0.92f, 0.72f);
		break;
	case Network:
		arc(0.5f, 0.5f, 0.42f, 0, 2 * pi);
		line(0.08f, 0.5f, 0.92f, 0.5f);
		for (int side = -1; side <= 1; side += 2)
			for (int i = 0; i < 8; ++i)
			{
				const float a = -pi / 2 + pi * i / 8, b = -pi / 2 + pi * (i + 1) / 8;
				line(0.5f + side * 0.19f * std::cos(a), 0.5f + 0.42f * std::sin(a), 0.5f + side * 0.19f * std::cos(b), 0.5f + 0.42f * std::sin(b));
			}
		break;
	case Players:
		canvas.Fill({{0.16f, 0.92f}, {0.2f, 0.76f}, {0.3f, 0.65f}, {0.4f, 0.6f}, {0.5f, 0.58f}, {0.6f, 0.6f}, {0.7f, 0.65f}, {0.8f, 0.76f}, {0.84f, 0.92f}});
		arc(0.5f, 0.3f, 0.19f, 0, 2 * pi);
		arc(0.5f, 0.92f, 0.34f, pi, 2 * pi);
		line(0.16f, 0.92f, 0.84f, 0.92f);
		break;
	case Mods:
		for (int i = 0; i < 4; ++i)
		{
			const float bx = i % 2 ? 0.56f : 0.12f, by = i / 2 ? 0.56f : 0.12f;
			if (i == 1)
			{
				line(bx + 0.16f, by - 0.04f, bx + 0.16f, by + 0.36f);
				line(bx - 0.04f, by + 0.16f, bx + 0.36f, by + 0.16f);
				continue;
			}
			line(bx, by, bx + 0.32f, by); line(bx + 0.32f, by, bx + 0.32f, by + 0.32f);
			line(bx + 0.32f, by + 0.32f, bx, by + 0.32f); line(bx, by + 0.32f, bx, by);
		}
		break;
	case Settings:
	{
		const float knobs[] = { 0.68f, 0.32f, 0.58f };
		for (int i = 0; i < 3; ++i)
		{
			const float ly = 0.22f + 0.28f * i;
			line(0.08f, ly, 0.92f, ly);
			dot(knobs[i], ly, 0.11f);
		}
		break;
	}
	case About:
		arc(0.5f, 0.5f, 0.42f, 0, 2 * pi);
		dot(0.5f, 0.3f, 0.06f);
		line(0.5f, 0.46f, 0.5f, 0.72f);
		break;
	case Exit:
		arc(0.5f, 0.54f, 0.36f, -pi * 0.3f, pi * 1.3f);
		line(0.5f, 0.08f, 0.5f, 0.5f);
		break;
	case Notes:
		line(0.2f, 0.1f, 0.8f, 0.1f); line(0.8f, 0.1f, 0.8f, 0.9f); line(0.8f, 0.9f, 0.2f, 0.9f); line(0.2f, 0.9f, 0.2f, 0.1f);
		line(0.34f, 0.32f, 0.66f, 0.32f); line(0.34f, 0.5f, 0.66f, 0.5f); line(0.34f, 0.68f, 0.54f, 0.68f);
		break;
	case Editor:
		line(0.14f, 0.86f, 0.24f, 0.62f); line(0.24f, 0.62f, 0.74f, 0.12f); line(0.74f, 0.12f, 0.88f, 0.26f);
		line(0.88f, 0.26f, 0.38f, 0.76f); line(0.38f, 0.76f, 0.14f, 0.86f);
		break;
	case Record:
		arc(0.5f, 0.5f, 0.42f, 0, 2 * pi);
		dot(0.5f, 0.5f, 0.22f);
		break;
	case Games:
		// gamepad
		line(0.28f, 0.24f, 0.72f, 0.24f);
		arc(0.28f, 0.48f, 0.24f, pi * 0.75f, pi * 1.5f); arc(0.72f, 0.48f, 0.24f, -pi * 0.5f, pi * 0.25f);
		line(0.11f, 0.65f, 0.08f, 0.72f); line(0.89f, 0.65f, 0.92f, 0.72f);
		arc(0.17f, 0.74f, 0.09f, pi * 0.25f, pi * 1.1f); arc(0.83f, 0.74f, 0.09f, -pi * 0.1f, pi * 0.75f);
		line(0.235f, 0.8f, 0.37f, 0.66f); line(0.765f, 0.8f, 0.63f, 0.66f); line(0.37f, 0.66f, 0.63f, 0.66f);
		line(0.2f, 0.45f, 0.4f, 0.45f); line(0.3f, 0.35f, 0.3f, 0.55f);
		dot(0.64f, 0.51f, 0.05f); dot(0.76f, 0.39f, 0.05f);
		break;
	case Chat:
	case Comment:
		// speech bubble
		line(0.24f, 0.14f, 0.76f, 0.14f); line(0.92f, 0.3f, 0.92f, 0.54f); line(0.76f, 0.7f, 0.46f, 0.7f); line(0.08f, 0.54f, 0.08f, 0.3f);
		arc(0.24f, 0.3f, 0.16f, pi, pi * 1.5f); arc(0.76f, 0.3f, 0.16f, -pi * 0.5f, 0);
		arc(0.76f, 0.54f, 0.16f, 0, pi * 0.5f); arc(0.24f, 0.54f, 0.16f, pi * 0.5f, pi);
		line(0.46f, 0.7f, 0.26f, 0.88f); line(0.26f, 0.88f, 0.26f, 0.7f);
		if (type == Chat)
			for (int i = -1; i <= 1; ++i) dot(0.5f + 0.19f * i, 0.42f, 0.055f);
		else
		{
			line(0.28f, 0.34f, 0.72f, 0.34f); line(0.28f, 0.5f, 0.56f, 0.5f);
		}
		break;
	case League:
		// cup
		line(0.28f, 0.1f, 0.72f, 0.1f); line(0.28f, 0.1f, 0.28f, 0.36f); line(0.72f, 0.1f, 0.72f, 0.36f);
		arc(0.5f, 0.36f, 0.22f, 0, pi);
		line(0.28f, 0.2f, 0.1f, 0.2f); arc(0.28f, 0.2f, 0.18f, pi * 0.5f, pi);
		line(0.72f, 0.2f, 0.9f, 0.2f); arc(0.72f, 0.2f, 0.18f, 0, pi * 0.5f);
		line(0.5f, 0.58f, 0.5f, 0.88f); line(0.3f, 0.88f, 0.7f, 0.88f);
		break;
	case Lock:
	case Unlock:
		line(0.18f, 0.46f, 0.82f, 0.46f); line(0.82f, 0.46f, 0.82f, 0.9f); line(0.82f, 0.9f, 0.18f, 0.9f); line(0.18f, 0.9f, 0.18f, 0.46f);
		line(0.3f, 0.46f, 0.3f, 0.3f); arc(0.5f, 0.3f, 0.2f, pi, 2 * pi);
		if (type == Lock) line(0.7f, 0.3f, 0.7f, 0.46f);
		dot(0.5f, 0.68f, 0.07f);
		break;
	case Update:
		line(0.5f, 0.08f, 0.5f, 0.62f); line(0.28f, 0.42f, 0.5f, 0.64f); line(0.72f, 0.42f, 0.5f, 0.64f);
		line(0.12f, 0.66f, 0.12f, 0.88f); line(0.12f, 0.88f, 0.88f, 0.88f); line(0.88f, 0.88f, 0.88f, 0.66f);
		break;
	case Clock:
		arc(0.5f, 0.5f, 0.42f, 0, 2 * pi);
		line(0.5f, 0.24f, 0.5f, 0.52f); line(0.5f, 0.52f, 0.68f, 0.62f);
		break;
	case Join:
		// arrow into a door
		line(0.5f, 0.1f, 0.88f, 0.1f); line(0.88f, 0.1f, 0.88f, 0.9f); line(0.88f, 0.9f, 0.5f, 0.9f);
		line(0.08f, 0.5f, 0.62f, 0.5f); line(0.42f, 0.3f, 0.62f, 0.5f); line(0.42f, 0.7f, 0.62f, 0.5f);
		break;
	case Star:
		for (int i = 0; i < 10; ++i)
		{
			const float a = -pi / 2 + pi * i / 5, b = a + pi / 5;
			const float ra = i % 2 ? 0.2f : 0.45f, rb = i % 2 ? 0.45f : 0.2f;
			line(0.5f + ra * std::cos(a), 0.53f + ra * std::sin(a), 0.5f + rb * std::cos(b), 0.53f + rb * std::sin(b));
		}
		break;
	case Folder:
		line(0.08f, 0.24f, 0.08f, 0.76f); line(0.92f, 0.38f, 0.92f, 0.76f);
		arc(0.16f, 0.76f, 0.08f, pi * 0.5f, pi); arc(0.84f, 0.76f, 0.08f, 0, pi * 0.5f); line(0.16f, 0.84f, 0.84f, 0.84f);
		arc(0.16f, 0.24f, 0.08f, pi, pi * 1.5f); line(0.16f, 0.16f, 0.38f, 0.16f); line(0.38f, 0.16f, 0.48f, 0.3f);
		line(0.48f, 0.3f, 0.84f, 0.3f); arc(0.84f, 0.38f, 0.08f, -pi * 0.5f, 0);
		line(0.08f, 0.46f, 0.92f, 0.46f);
		break;
	case Book:
		line(0.5f, 0.24f, 0.5f, 0.86f);
		for (int side = -1; side <= 1; side += 2)
		{
			line(0.5f, 0.24f, 0.5f + side * 0.14f, 0.16f); line(0.5f + side * 0.14f, 0.16f, 0.5f + side * 0.42f, 0.16f);
			line(0.5f + side * 0.42f, 0.16f, 0.5f + side * 0.42f, 0.78f);
			line(0.5f + side * 0.42f, 0.78f, 0.5f + side * 0.14f, 0.78f); line(0.5f + side * 0.14f, 0.78f, 0.5f, 0.86f);
		}
		break;
	case Save:
		line(0.12f, 0.12f, 0.7f, 0.12f); line(0.7f, 0.12f, 0.88f, 0.3f); line(0.88f, 0.3f, 0.88f, 0.88f); line(0.88f, 0.88f, 0.12f, 0.88f); line(0.12f, 0.88f, 0.12f, 0.12f);
		line(0.32f, 0.12f, 0.32f, 0.34f); line(0.32f, 0.34f, 0.62f, 0.34f); line(0.62f, 0.34f, 0.62f, 0.12f);
		line(0.28f, 0.88f, 0.28f, 0.58f); line(0.28f, 0.58f, 0.72f, 0.58f); line(0.72f, 0.58f, 0.72f, 0.88f);
		break;
	case Warning:
		line(0.5f, 0.1f, 0.94f, 0.86f); line(0.94f, 0.86f, 0.06f, 0.86f); line(0.06f, 0.86f, 0.5f, 0.1f);
		line(0.5f, 0.38f, 0.5f, 0.6f);
		dot(0.5f, 0.73f, 0.05f);
		break;
	case Picture:
		// landscape with sun
		line(0.08f, 0.16f, 0.92f, 0.16f); line(0.92f, 0.16f, 0.92f, 0.84f); line(0.92f, 0.84f, 0.08f, 0.84f); line(0.08f, 0.84f, 0.08f, 0.16f);
		line(0.08f, 0.74f, 0.36f, 0.46f); line(0.36f, 0.46f, 0.6f, 0.7f); line(0.6f, 0.7f, 0.72f, 0.58f); line(0.72f, 0.58f, 0.92f, 0.76f);
		dot(0.7f, 0.35f, 0.075f);
		break;
	case Sound:
		// loudspeaker
		line(0.08f, 0.36f, 0.26f, 0.36f); line(0.08f, 0.36f, 0.08f, 0.64f); line(0.08f, 0.64f, 0.26f, 0.64f);
		line(0.26f, 0.36f, 0.5f, 0.14f); line(0.5f, 0.14f, 0.5f, 0.86f); line(0.5f, 0.86f, 0.26f, 0.64f);
		arc(0.5f, 0.5f, 0.2f, -pi * 0.25f, pi * 0.25f); arc(0.5f, 0.5f, 0.38f, -pi * 0.27f, pi * 0.27f);
		break;
	case Keyboard:
		line(0.06f, 0.2f, 0.94f, 0.2f); line(0.94f, 0.2f, 0.94f, 0.8f); line(0.94f, 0.8f, 0.06f, 0.8f); line(0.06f, 0.8f, 0.06f, 0.2f);
		for (int i = 0; i < 4; ++i)
		{
			dot(0.23f + 0.18f * i, 0.36f, 0.045f); dot(0.23f + 0.18f * i, 0.5f, 0.045f);
		}
		line(0.32f, 0.65f, 0.68f, 0.65f);
		break;
	case Cube:
		line(0.5f, 0.06f, 0.88f, 0.28f); line(0.88f, 0.28f, 0.88f, 0.72f); line(0.88f, 0.72f, 0.5f, 0.94f);
		line(0.5f, 0.94f, 0.12f, 0.72f); line(0.12f, 0.72f, 0.12f, 0.28f); line(0.12f, 0.28f, 0.5f, 0.06f);
		line(0.12f, 0.28f, 0.5f, 0.5f); line(0.88f, 0.28f, 0.5f, 0.5f); line(0.5f, 0.5f, 0.5f, 0.94f);
		break;
	case Package:
		line(0.08f, 0.14f, 0.92f, 0.14f); line(0.92f, 0.14f, 0.92f, 0.36f); line(0.92f, 0.36f, 0.08f, 0.36f); line(0.08f, 0.36f, 0.08f, 0.14f);
		line(0.15f, 0.36f, 0.15f, 0.88f); line(0.15f, 0.88f, 0.85f, 0.88f); line(0.85f, 0.88f, 0.85f, 0.36f);
		line(0.38f, 0.54f, 0.62f, 0.54f);
		break;
	case Group:
		canvas.Fill({{0.07f, 0.88f}, {0.1f, 0.75f}, {0.19f, 0.65f}, {0.28f, 0.6f}, {0.36f, 0.59f}, {0.44f, 0.6f}, {0.53f, 0.65f}, {0.62f, 0.75f}, {0.65f, 0.88f}});
		arc(0.36f, 0.32f, 0.17f, 0, 2 * pi);
		arc(0.36f, 0.88f, 0.29f, pi, 2 * pi); line(0.07f, 0.88f, 0.65f, 0.88f);
		arc(0.66f, 0.32f, 0.17f, -pi * 0.5f, pi * 0.5f);
		arc(0.68f, 0.88f, 0.27f, -pi * 0.45f, 0); line(0.8f, 0.88f, 0.95f, 0.88f);
		break;
	case Check:
		arc(0.5f, 0.5f, 0.42f, 0, 2 * pi);
		line(0.3f, 0.52f, 0.44f, 0.66f); line(0.44f, 0.66f, 0.7f, 0.36f);
		break;
	case Question:
		arc(0.5f, 0.5f, 0.42f, 0, 2 * pi);
		arc(0.5f, 0.38f, 0.13f, -pi, pi * 0.4f); line(0.54f, 0.5f, 0.5f, 0.6f);
		dot(0.5f, 0.74f, 0.055f);
		break;
	case Search:
		arc(0.42f, 0.42f, 0.3f, 0, 2 * pi);
		line(0.64f, 0.64f, 0.9f, 0.9f);
		break;
	case Next:
		arc(0.5f, 0.5f, 0.42f, 0, 2 * pi);
		line(0.42f, 0.3f, 0.62f, 0.5f); line(0.62f, 0.5f, 0.42f, 0.7f);
		break;
	case Paw:
		dot(0.17f, 0.46f, 0.09f); dot(0.38f, 0.24f, 0.1f); dot(0.62f, 0.24f, 0.1f); dot(0.83f, 0.46f, 0.09f);
		dot(0.5f, 0.6f, 0.17f); dot(0.38f, 0.74f, 0.12f); dot(0.62f, 0.74f, 0.12f);
		break;
	case Leaf:
		arc(0.88f, 0.88f, 0.76f, pi, pi * 1.5f); arc(0.12f, 0.12f, 0.76f, 0, pi * 0.5f);
		line(0.08f, 0.92f, 0.66f, 0.34f);
		break;
	case Cart:
		line(0.06f, 0.24f, 0.94f, 0.24f); line(0.06f, 0.24f, 0.18f, 0.64f); line(0.94f, 0.24f, 0.82f, 0.64f); line(0.18f, 0.64f, 0.82f, 0.64f);
		arc(0.32f, 0.79f, 0.11f, 0, 2 * pi); arc(0.68f, 0.79f, 0.11f, 0, 2 * pi);
		break;
	case Tool:
		// pickaxe
		line(0.12f, 0.88f, 0.7f, 0.3f);
		arc(0.3f, 0.7f, 0.57f, -pi * 0.56f, pi * 0.06f);
		break;
	case Sword:
		line(0.9f, 0.1f, 0.32f, 0.68f); line(0.2f, 0.52f, 0.48f, 0.8f); line(0.34f, 0.66f, 0.12f, 0.88f);
		break;
	case Flag:
		canvas.Fill({{0.2f, 0.12f}, {0.86f, 0.12f}, {0.7f, 0.34f}, {0.2f, 0.34f}});
		canvas.Fill({{0.2f, 0.34f}, {0.7f, 0.34f}, {0.86f, 0.56f}, {0.2f, 0.56f}});
		line(0.2f, 0.08f, 0.2f, 0.92f); line(0.2f, 0.12f, 0.86f, 0.12f); line(0.86f, 0.12f, 0.7f, 0.34f); line(0.7f, 0.34f, 0.86f, 0.56f); line(0.86f, 0.56f, 0.2f, 0.56f);
		break;
	case Tap:
		dot(0.5f, 0.5f, 0.15f); arc(0.5f, 0.5f, 0.32f, 0, 2 * pi);
		break;
	case Hold:
		dot(0.5f, 0.5f, 0.15f); arc(0.5f, 0.5f, 0.28f, 0, 2 * pi); arc(0.5f, 0.5f, 0.43f, 0, 2 * pi);
		break;
	case DragSide:
		dot(0.5f, 0.5f, 0.13f);
		line(0.72f, 0.5f, 0.95f, 0.5f); line(0.84f, 0.38f, 0.95f, 0.5f); line(0.84f, 0.62f, 0.95f, 0.5f);
		line(0.28f, 0.5f, 0.05f, 0.5f); line(0.16f, 0.38f, 0.05f, 0.5f); line(0.16f, 0.62f, 0.05f, 0.5f);
		break;
	case DragUp:
		dot(0.5f, 0.78f, 0.15f);
		line(0.5f, 0.54f, 0.5f, 0.08f); line(0.32f, 0.26f, 0.5f, 0.08f); line(0.68f, 0.26f, 0.5f, 0.08f);
		break;
	case DragDown:
		dot(0.5f, 0.22f, 0.15f);
		line(0.5f, 0.46f, 0.5f, 0.92f); line(0.32f, 0.74f, 0.5f, 0.92f); line(0.68f, 0.74f, 0.5f, 0.92f);
		break;
	case HoldDrag:
		dot(0.28f, 0.72f, 0.12f); arc(0.28f, 0.72f, 0.23f, 0, 2 * pi);
		line(0.52f, 0.48f, 0.9f, 0.1f); line(0.64f, 0.1f, 0.9f, 0.1f); line(0.9f, 0.36f, 0.9f, 0.1f);
		break;
	case Stick:
		arc(0.5f, 0.5f, 0.43f, 0, 2 * pi); dot(0.63f, 0.4f, 0.17f);
		break;
	case Swipe:
		dot(0.24f, 0.76f, 0.13f);
		line(0.4f, 0.6f, 0.9f, 0.1f); line(0.64f, 0.1f, 0.9f, 0.1f); line(0.9f, 0.36f, 0.9f, 0.1f);
		line(0.22f, 0.5f, 0.42f, 0.3f); line(0.5f, 0.78f, 0.7f, 0.58f);
		break;
	case TwoFingers:
		dot(0.36f, 0.64f, 0.12f); dot(0.64f, 0.36f, 0.12f);
		line(0.24f, 0.76f, 0.08f, 0.92f); line(0.08f, 0.7f, 0.08f, 0.92f); line(0.3f, 0.92f, 0.08f, 0.92f);
		line(0.76f, 0.24f, 0.92f, 0.08f); line(0.7f, 0.08f, 0.92f, 0.08f); line(0.92f, 0.3f, 0.92f, 0.08f);
		break;
	case ThreeFingers:
		dot(0.2f, 0.6f, 0.13f); dot(0.5f, 0.4f, 0.13f); dot(0.8f, 0.54f, 0.13f);
		break;
	case SandCastle:
		line(0.08f, 0.92f, 0.08f, 0.5f); line(0.08f, 0.5f, 0.22f, 0.5f); line(0.22f, 0.5f, 0.22f, 0.6f); line(0.22f, 0.6f, 0.36f, 0.6f);
		line(0.36f, 0.6f, 0.36f, 0.34f); line(0.36f, 0.34f, 0.64f, 0.34f); line(0.64f, 0.34f, 0.64f, 0.6f);
		line(0.64f, 0.6f, 0.78f, 0.6f); line(0.78f, 0.6f, 0.78f, 0.5f); line(0.78f, 0.5f, 0.92f, 0.5f); line(0.92f, 0.5f, 0.92f, 0.92f);
		line(0.92f, 0.92f, 0.08f, 0.92f);
		line(0.42f, 0.92f, 0.42f, 0.8f); arc(0.5f, 0.8f, 0.08f, pi, 2 * pi); line(0.58f, 0.8f, 0.58f, 0.92f);
		line(0.5f, 0.34f, 0.5f, 0.06f); line(0.5f, 0.06f, 0.72f, 0.13f); line(0.72f, 0.13f, 0.5f, 0.21f);
		break;
	case Plus:
		line(0.5f, 0.14f, 0.5f, 0.86f);
		[[fallthrough]];
	case Minus:
		line(0.14f, 0.5f, 0.86f, 0.5f);
		break;
	case Block:
		arc(0.5f, 0.5f, 0.4f, 0, 2 * pi);
		line(0.22f, 0.22f, 0.78f, 0.78f);
		break;
	case Mountain:
		line(0.04f, 0.84f, 0.38f, 0.24f); line(0.38f, 0.24f, 0.72f, 0.84f); line(0.04f, 0.84f, 0.96f, 0.84f);
		line(0.58f, 0.58f, 0.7f, 0.42f); line(0.7f, 0.42f, 0.96f, 0.84f);
		line(0.26f, 0.46f, 0.38f, 0.54f); line(0.38f, 0.54f, 0.5f, 0.46f);
		break;
	case Planet:
	{
		arc(0.5f, 0.5f, 0.27f, 0, 2 * pi);
		// The ring passes behind the planet at the top
		const auto ring = [&](const float a)
		{
			const float rx = 0.48f * std::cos(a), ry = 0.15f * std::sin(a), tilt = -0.42f;
			return std::pair{0.5f + rx * std::cos(tilt) - ry * std::sin(tilt), 0.5f + rx * std::sin(tilt) + ry * std::cos(tilt)};
		};
		constexpr int segments{24};
		for (int i = 0; i < segments; ++i)
		{
			const auto [x1, y1] = ring(pi * (-0.24f + 1.48f * i / segments));
			const auto [x2, y2] = ring(pi * (-0.24f + 1.48f * (i + 1) / segments));
			line(x1, y1, x2, y2);
		}
		break;
	}
	case Castle:
		line(0.1f, 0.88f, 0.9f, 0.88f); line(0.1f, 0.88f, 0.1f, 0.16f); line(0.9f, 0.88f, 0.9f, 0.16f);
		line(0.1f, 0.16f, 0.26f, 0.16f); line(0.26f, 0.16f, 0.26f, 0.34f); line(0.26f, 0.34f, 0.42f, 0.34f); line(0.42f, 0.34f, 0.42f, 0.16f);
		line(0.42f, 0.16f, 0.58f, 0.16f); line(0.58f, 0.16f, 0.58f, 0.34f); line(0.58f, 0.34f, 0.74f, 0.34f); line(0.74f, 0.34f, 0.74f, 0.16f); line(0.74f, 0.16f, 0.9f, 0.16f);
		line(0.38f, 0.88f, 0.38f, 0.68f); arc(0.5f, 0.68f, 0.12f, pi, 2 * pi); line(0.62f, 0.68f, 0.62f, 0.88f);
		break;
	case Cactus:
		line(0.4f, 0.9f, 0.4f, 0.2f); arc(0.5f, 0.2f, 0.1f, pi, 2 * pi); line(0.6f, 0.2f, 0.6f, 0.9f);
		line(0.4f, 0.64f, 0.24f, 0.64f); arc(0.24f, 0.54f, 0.1f, pi * 0.5f, pi); line(0.14f, 0.54f, 0.14f, 0.36f);
		line(0.6f, 0.52f, 0.76f, 0.52f); arc(0.76f, 0.42f, 0.1f, 0, pi * 0.5f); line(0.86f, 0.42f, 0.86f, 0.24f);
		line(0.2f, 0.9f, 0.8f, 0.9f);
		break;
	case Radiation:
		dot(0.5f, 0.5f, 0.09f);
		for (int i = 0; i < 3; ++i)
		{
			const float middle = -pi / 2 + i * pi * 2 / 3, from = middle - pi / 6, to = middle + pi / 6;
			arc(0.5f, 0.5f, 0.44f, from, to); arc(0.5f, 0.5f, 0.2f, from, to);
			line(0.5f + 0.2f * std::cos(from), 0.5f + 0.2f * std::sin(from), 0.5f + 0.44f * std::cos(from), 0.5f + 0.44f * std::sin(from));
			line(0.5f + 0.2f * std::cos(to), 0.5f + 0.2f * std::sin(to), 0.5f + 0.44f * std::cos(to), 0.5f + 0.44f * std::sin(to));
		}
		break;
	case RaceFlag:
		line(0.16f, 0.08f, 0.16f, 0.92f); line(0.16f, 0.12f, 0.9f, 0.12f); line(0.9f, 0.12f, 0.9f, 0.6f); line(0.9f, 0.6f, 0.16f, 0.6f);
		for (int row = 0; row < 2; ++row)
			for (int column = row; column < 3; column += 2)
			{
				const float left = 0.16f + 0.74f / 3 * column, right = left + 0.74f / 3, top = 0.12f + 0.24f * row, bottom = top + 0.24f;
				canvas.Polygon({{left, top}, {right, top}, {right, bottom}, {left, bottom}});
			}
		break;
	case Eye:
		arc(0.5f, 0.78f, 0.52f, pi + 0.57f, 2 * pi - 0.57f); arc(0.5f, 0.22f, 0.52f, 0.57f, pi - 0.57f);
		arc(0.5f, 0.5f, 0.13f, 0, 2 * pi);
		break;
	case Music:
		line(0.36f, 0.2f, 0.36f, 0.78f); line(0.84f, 0.1f, 0.84f, 0.68f); line(0.36f, 0.2f, 0.84f, 0.1f); line(0.36f, 0.36f, 0.84f, 0.26f);
		dot(0.25f, 0.79f, 0.13f); dot(0.73f, 0.69f, 0.13f);
		break;
	case Monitor:
		line(0.08f, 0.14f, 0.92f, 0.14f); line(0.92f, 0.14f, 0.92f, 0.68f); line(0.92f, 0.68f, 0.08f, 0.68f); line(0.08f, 0.68f, 0.08f, 0.14f);
		line(0.5f, 0.68f, 0.5f, 0.88f); line(0.3f, 0.88f, 0.7f, 0.88f);
		break;
	case Mouse:
		arc(0.5f, 0.34f, 0.25f, pi, 2 * pi); arc(0.5f, 0.66f, 0.25f, 0, pi);
		line(0.25f, 0.34f, 0.25f, 0.66f); line(0.75f, 0.34f, 0.75f, 0.66f); line(0.5f, 0.26f, 0.5f, 0.42f);
		break;
	case Target:
		arc(0.5f, 0.5f, 0.42f, 0, 2 * pi); arc(0.5f, 0.5f, 0.23f, 0, 2 * pi); dot(0.5f, 0.5f, 0.07f);
		break;
	case Server:
		for (int i = 0; i < 2; ++i)
		{
			const float top = 0.12f + 0.42f * i, bottom = top + 0.34f;
			line(0.1f, top, 0.9f, top); line(0.9f, top, 0.9f, bottom); line(0.9f, bottom, 0.1f, bottom); line(0.1f, bottom, 0.1f, top);
			dot(0.26f, top + 0.17f, 0.055f); line(0.5f, top + 0.17f, 0.74f, top + 0.17f);
		}
		break;
	case Device:
		line(0.26f, 0.08f, 0.74f, 0.08f); line(0.74f, 0.08f, 0.74f, 0.92f); line(0.74f, 0.92f, 0.26f, 0.92f); line(0.26f, 0.92f, 0.26f, 0.08f);
		line(0.43f, 0.79f, 0.57f, 0.79f);
		break;
	case Hand:
	{
		const float tips[] = { 0.24f, 0.14f, 0.16f, 0.26f };
		for (int i = 0; i < 4; ++i)
		{
			const float left = 0.3f + 0.14f * i;
			arc(left + 0.07f, tips[i], 0.07f, pi, 2 * pi);
			line(left, tips[i], left, i ? 0.48f : 0.62f);
			line(left + 0.14f, tips[i], left + 0.14f, i < 3 ? 0.48f : 0.66f);
		}
		arc(0.6f, 0.66f, 0.26f, 0, pi * 0.72f);
		line(0.3f, 0.62f, 0.19f, 0.5f); line(0.19f, 0.5f, 0.09f, 0.58f); line(0.09f, 0.58f, 0.435f, 0.86f);
		break;
	}
	case Take:
		line(0.5f, 0.1f, 0.5f, 0.64f); line(0.28f, 0.32f, 0.5f, 0.1f); line(0.72f, 0.32f, 0.5f, 0.1f);
		line(0.12f, 0.66f, 0.12f, 0.88f); line(0.12f, 0.88f, 0.88f, 0.88f); line(0.88f, 0.88f, 0.88f, 0.66f);
		break;
	case ArrowUp:
		line(0.5f, 0.12f, 0.5f, 0.88f); line(0.2f, 0.42f, 0.5f, 0.12f); line(0.8f, 0.42f, 0.5f, 0.12f);
		break;
	case ArrowDown:
		line(0.5f, 0.12f, 0.5f, 0.88f); line(0.2f, 0.58f, 0.5f, 0.88f); line(0.8f, 0.58f, 0.5f, 0.88f);
		break;
	case ArrowLeft:
		line(0.12f, 0.5f, 0.88f, 0.5f); line(0.42f, 0.2f, 0.12f, 0.5f); line(0.42f, 0.8f, 0.12f, 0.5f);
		break;
	case ArrowRight:
		line(0.12f, 0.5f, 0.88f, 0.5f); line(0.58f, 0.2f, 0.88f, 0.5f); line(0.58f, 0.8f, 0.88f, 0.5f);
		break;
	case ArrowThrow:
		line(0.18f, 0.82f, 0.82f, 0.18f); line(0.4f, 0.18f, 0.82f, 0.18f); line(0.82f, 0.6f, 0.82f, 0.18f);
		break;
	case ArrowDig:
		line(0.82f, 0.18f, 0.18f, 0.82f); line(0.18f, 0.4f, 0.18f, 0.82f); line(0.6f, 0.82f, 0.18f, 0.82f);
		break;
	case Stop:
		line(0.22f, 0.22f, 0.78f, 0.22f); line(0.78f, 0.22f, 0.78f, 0.78f); line(0.78f, 0.78f, 0.22f, 0.78f); line(0.22f, 0.78f, 0.22f, 0.22f);
		break;
	case Leave:
		// arrow out of a door
		line(0.5f, 0.1f, 0.12f, 0.1f); line(0.12f, 0.1f, 0.12f, 0.9f); line(0.12f, 0.9f, 0.5f, 0.9f);
		line(0.38f, 0.5f, 0.92f, 0.5f); line(0.72f, 0.3f, 0.92f, 0.5f); line(0.72f, 0.7f, 0.92f, 0.5f);
		break;
	case Coins:
		arc(0.35f, 0.37f, 0.27f, 1.42f, 6.22f); arc(0.64f, 0.63f, 0.27f, 0, 2 * pi);
		line(0.64f, 0.52f, 0.64f, 0.74f);
		break;
	case Bolt:
		line(0.6f, 0.06f, 0.22f, 0.56f); line(0.22f, 0.56f, 0.48f, 0.56f); line(0.48f, 0.56f, 0.4f, 0.94f);
		line(0.4f, 0.94f, 0.78f, 0.42f); line(0.78f, 0.42f, 0.52f, 0.42f); line(0.52f, 0.42f, 0.6f, 0.06f);
		break;
	case Chart:
		line(0.08f, 0.9f, 0.92f, 0.9f);
		line(0.24f, 0.72f, 0.24f, 0.58f); line(0.5f, 0.72f, 0.5f, 0.38f); line(0.76f, 0.72f, 0.76f, 0.14f);
		break;
	case Hammer:
		line(0.51f, 0.45f, 0.1f, 0.88f);
		line(0.26f, 0.2f, 0.42f, 0.05f); line(0.42f, 0.05f, 0.93f, 0.53f); line(0.93f, 0.53f, 0.77f, 0.69f); line(0.77f, 0.69f, 0.26f, 0.2f);
		break;
	case Axe:
		line(0.16f, 0.92f, 0.66f, 0.1f);
		line(0.6f, 0.2f, 0.9f, 0.32f); line(0.46f, 0.43f, 0.72f, 0.7f); line(0.9f, 0.32f, 0.87f, 0.54f); line(0.87f, 0.54f, 0.72f, 0.7f);
		break;
	case Menu:
		for (int i = 0; i < 3; ++i)
		{
			const float middle = 0.2f + 0.3f * i;
			dot(0.13f, middle, 0.07f); line(0.34f, middle, 0.92f, middle);
		}
		break;
	case Cross:
		line(0.18f, 0.18f, 0.82f, 0.82f); line(0.82f, 0.18f, 0.18f, 0.82f);
		break;
	case Tick:
		line(0.12f, 0.54f, 0.38f, 0.8f); line(0.38f, 0.8f, 0.88f, 0.24f);
		break;
	case Gear:
		arc(0.5f, 0.5f, 0.13f, 0, 2 * pi); arc(0.5f, 0.5f, 0.31f, 0, 2 * pi);
		for (int i = 0; i < 8; ++i)
		{
			const float a = pi * i / 4;
			line(0.5f + 0.32f * std::cos(a), 0.5f + 0.32f * std::sin(a), 0.5f + 0.43f * std::cos(a), 0.5f + 0.43f * std::sin(a));
		}
		break;
	case Shield:
		line(0.14f, 0.2f, 0.5f, 0.08f); line(0.5f, 0.08f, 0.86f, 0.2f);
		for (int side = -1; side <= 1; side += 2)
		{
			line(0.5f + side * 0.36f, 0.2f, 0.5f + side * 0.36f, 0.5f); line(0.5f + side * 0.36f, 0.5f, 0.5f + side * 0.25f, 0.75f);
			line(0.5f + side * 0.25f, 0.75f, 0.5f, 0.94f);
		}
		break;
	case Tag:
		line(0.08f, 0.26f, 0.62f, 0.26f); line(0.62f, 0.26f, 0.92f, 0.5f); line(0.92f, 0.5f, 0.62f, 0.74f); line(0.62f, 0.74f, 0.08f, 0.74f); line(0.08f, 0.74f, 0.08f, 0.26f);
		line(0.24f, 0.5f, 0.52f, 0.5f); dot(0.7f, 0.5f, 0.05f);
		break;
	case Rotate:
		// clockwise, open at the upper right
		arc(0.5f, 0.54f, 0.36f, 0, pi * 1.65f);
		line(0.66f, 0.22f, 0.68f, 0.02f); line(0.66f, 0.22f, 0.46f, 0.26f);
		break;
	}
}

// Digit in a box that is half as wide as high
void PaintDigit(SymbolCanvas &canvas, const int32_t digit, const float left, const float top, const float hgt)
{
	static constexpr std::array<std::array<signed char, 24>, 10> Strokes // corners in a grid of 4 x 8, -1: end
	{{
		{1, 0, 3, 0, 4, 1, 4, 7, 3, 8, 1, 8, 0, 7, 0, 1, 1, 0, -1},
		{0, 2, 2, 0, 2, 8, -1},
		{0, 1, 1, 0, 3, 0, 4, 1, 4, 3, 0, 8, 4, 8, -1},
		{0, 1, 1, 0, 3, 0, 4, 1, 4, 3, 3, 4, 1, 4, 3, 4, 4, 5, 4, 7, 3, 8, -1},
		{3, 8, 3, 0, 0, 5, 4, 5, -1},
		{4, 0, 0, 0, 0, 4, 1, 3, 3, 3, 4, 4, 4, 7, 3, 8, 1, 8, 0, 7, -1},
		{3, 0, 1, 1, 0, 4, 0, 7, 1, 8, 3, 8, 4, 7, 4, 5, 3, 4, 1, 4, 0, 5, -1},
		{0, 0, 4, 0, 1, 8, -1},
		{1, 4, 0, 3, 0, 1, 1, 0, 3, 0, 4, 1, 4, 3, 3, 4, 1, 4, -1},
		{4, 4, 3, 5, 1, 5, 0, 4, 0, 1, 1, 0, 3, 0, 4, 1, 4, 4, 3, 8, -1}
	}};
	const auto paint = [&](const auto &points)
	{
		const float unit{hgt / 8};
		for (std::size_t i{2}; i + 1 < points.size() && points[i] >= 0; i += 2)
			canvas.Line(left + points[i - 2] * unit, top + points[i - 1] * unit, left + points[i] * unit, top + points[i + 1] * unit);
	};
	paint(Strokes[digit]);
	if (digit == 3) paint(std::array<signed char, 7>{3, 8, 1, 8, 0, 7, -1});
	if (digit == 8) paint(std::array<signed char, 13>{1, 4, 0, 5, 0, 7, 1, 8, 3, 8, 4, 7, -1});
	if (digit == 8) paint(std::array<signed char, 7>{4, 7, 4, 5, 3, 4, -1});
}

// Pictures of the symbols that have been needed up to now
struct PictureKey
{
	int32_t symbol, size;
	uint32_t clr, fill;
	bool badge, crossed;
	auto operator<=>(const PictureKey &) const = default;
};
std::map<PictureKey, std::unique_ptr<C4FacetExSurface>> pictures;

template<typename Paint> C4FacetEx MakePicture(const float size, PictureKey key, const Paint &paint)
{
	// As many pixels as the screen has there
	key.size = std::clamp(static_cast<int32_t>(std::lround(size * Application.GetScale())), 32, 512);
	auto &picture = pictures[key];
	if (!picture)
	{
		picture = std::make_unique<C4FacetExSurface>();
		// Large pictures have finer strokes
		PictureCanvas canvas{key.size, ScreenCanvas::StrokeWidth * std::sqrt(std::min(1.0f, StartupSymbol::PictureSize / size))};
		paint(canvas);
		if (!canvas.Store(*picture)) picture->Clear();
	}
	return static_cast<const C4FacetEx &>(*picture);
}
}

void StartupSymbol::Draw(C4Surface *sfc, Type type, float x, float y, float size, uint32_t clr)
{
	ScreenCanvas canvas{sfc, x, y, size, clr};
	PaintSymbol(canvas, type);
}

void StartupSymbol::DrawColored(C4Surface *sfc, Type type, float x, float y, float size, uint32_t clr, uint32_t fill)
{
	ScreenCanvas canvas{sfc, x, y, size, clr, fill | 0xff000000};
	PaintSymbol(canvas, type);
}

C4FacetEx StartupSymbol::GetPicture(const Type type, const uint32_t clr, const uint32_t fill, const bool crossed, const float size)
{
	return MakePicture(size, {type, 0, clr, fill, false, crossed}, [&](PictureCanvas &canvas)
	{
		canvas.Begin(clr, fill ? fill | 0xff000000 : 0, 0.06f, 0.06f, 0.88f);
		PaintSymbol(canvas, type);
		if (crossed) canvas.Line(0.06f, 0.94f, 0.94f, 0.06f);
	});
}

C4FacetEx StartupSymbol::GetSwitch(const Type type, const bool on)
{
	return GetPicture(type, on ? C4GUI::MenuDesign::TextPrimary : C4GUI::MenuDesign::TextSecondary, 0, !on);
}

C4FacetEx StartupSymbol::GetBadge(const Type type, const uint32_t clr)
{
	return MakePicture(PictureSize, {type, 0, clr, 0, true, false}, [&](PictureCanvas &canvas)
	{
		canvas.Begin(0xe0121924);
		canvas.Dot(0.5f, 0.5f, 0.48f);
		canvas.Begin(clr, 0, 0.23f, 0.23f, 0.54f);
		PaintSymbol(canvas, type);
	});
}

C4FacetEx StartupSymbol::GetNumber(const int32_t number, const uint32_t clr)
{
	return MakePicture(PictureSize, {-1 - number, 0, clr, 0, false, false}, [&](PictureCanvas &canvas)
	{
		canvas.Begin(clr);
		const float pi = float(M_PI);
		for (int corner = 0; corner < 4; ++corner)
		{
			const float x = corner == 0 || corner == 3 ? 0.74f : 0.26f, y = corner < 2 ? 0.74f : 0.26f;
			for (int i = 0; i < 6; ++i)
			{
				const float a = pi / 2 * (corner + i / 6.0f), b = pi / 2 * (corner + (i + 1) / 6.0f);
				canvas.Line(x + 0.18f * std::cos(a), y + 0.18f * std::sin(a), x + 0.18f * std::cos(b), y + 0.18f * std::sin(b));
			}
		}
		canvas.Line(0.26f, 0.08f, 0.74f, 0.08f); canvas.Line(0.26f, 0.92f, 0.74f, 0.92f);
		canvas.Line(0.08f, 0.26f, 0.08f, 0.74f); canvas.Line(0.92f, 0.26f, 0.92f, 0.74f);
		const std::string digits{std::to_string(number)};
		constexpr float Hgt{0.42f}, Wdt{Hgt / 2}, Gap{0.12f};
		float x = 0.5f - (digits.size() * (Wdt + Gap) - Gap) / 2;
		for (const char digit : digits)
		{
			if (Inside(digit, '0', '9')) PaintDigit(canvas, digit - '0', x, 0.5f - Hgt / 2, Hgt);
			x += Wdt + Gap;
		}
	});
}

void StartupSymbol::ClearPictures()
{
	pictures.clear();
}

namespace
{
struct DefSymbol
{
	const char *id;
	StartupSymbol::Type symbol;
	uint32_t clr{C4GUI::MenuDesign::TextPrimary};
};

// Definitions of the game contents that are nothing but a symbol in a menu
constexpr DefSymbol def_symbols[]
{
	{"CXTX", StartupSymbol::Menu}, {"CXCN", StartupSymbol::Hammer}, {"CXIV", StartupSymbol::Hand}, {"CXIN", StartupSymbol::Question},
	{"CXHM", StartupSymbol::Home}, {"CXCP", StartupSymbol::Axe}, {"CXCM", StartupSymbol::Hammer}, {"CXRL", StartupSymbol::Leave},
	{"CXEC", StartupSymbol::Bolt, C4GUI::MenuDesign::Energy}, {"DSCN", StartupSymbol::ArrowDown},
	{"RSR1", StartupSymbol::Gear}, {"RSR2", StartupSymbol::Cross, C4GUI::MenuDesign::Error}, {"RSR6", StartupSymbol::Gear, C4GUI::MenuDesign::Accent},
	{"WKS2", StartupSymbol::Cross, C4GUI::MenuDesign::Error},
	{"MCMS", StartupSymbol::Bolt, C4GUI::MenuDesign::Accent}, {"MCMQ", StartupSymbol::Bolt, C4GUI::MenuDesign::Accent}, {"MCMC", StartupSymbol::Rotate},
	{"MCMX", StartupSymbol::Cross, C4GUI::MenuDesign::Error},
	{"MI_A", StartupSymbol::Sword}, {"MI_D", StartupSymbol::Shield}, {"MI_G", StartupSymbol::Eye}, {"MI_R", StartupSymbol::Home},
	{"SV69", StartupSymbol::ArrowRight},
};
}

C4FacetEx StartupSymbol::GetDefPicture(const std::string_view id)
{
	if (id.size() == 4 && id.starts_with("MCM") && Inside(id[3], '1', '5')) return GetNumber(id[3] - '0', C4GUI::MenuDesign::TextPrimary);
	for (const auto &entry : def_symbols)
		if (id == entry.id) return GetPicture(entry.symbol, entry.clr);
	return {};
}

void StartupSymbol::DrawFolder(C4Surface *sfc, float x, float y, float size)
{
	using namespace C4GUI::MenuDesign;
	const float radius = size * 0.13f;
	// back with the tab, then the front, which is brighter and leans against it
	DrawInset(sfc, x + size * 0.04f, y + size * 0.1f, size * 0.46f, size * 0.4f, FolderBack, 0x00000000, size * 0.1f);
	DrawInset(sfc, x + size * 0.04f, y + size * 0.2f, size * 0.92f, size * 0.66f, FolderBack, 0x00000000, radius);
	DrawInset(sfc, x, y + size * 0.29f, size, size * 0.62f, FolderFront, Stroke, radius);
}

void StartupSymbol::DrawFolder(C4Surface *sfc, const Type type, float x, float y, float size)
{
	DrawFolder(sfc, x, y, size);
	const float symbol = size * 0.44f;
	Draw(sfc, type, x + (size - symbol) / 2, y + size * 0.6f - symbol / 2, symbol, 0xffffffff);
}

namespace
{
const uint32_t ErrorColor = C4GUI::MenuDesign::Error;

// Globe seen from the side; turn moves the meridians, 0 to 1 is the way from one to the next
void DrawGlobe(C4Surface *sfc, float cx, float cy, float r, float turn, float w, uint32_t clr)
{
	const float pi = float(M_PI);
	const int segments = 28, meridians = 3;
	for (int i = 0; i < segments; ++i)
	{
		const float a = 2 * pi * i / segments, b = 2 * pi * (i + 1) / segments;
		C4GUI::MenuDesign::DrawStroke(sfc, cx + r * std::cos(a), cy + r * std::sin(a), cx + r * std::cos(b), cy + r * std::sin(b), w, clr);
	}
	C4GUI::MenuDesign::DrawStroke(sfc, cx - r, cy, cx + r, cy, w, clr);
	for (int m = 0; m < meridians; ++m)
	{
		const float side = std::sin(((m + turn) / meridians - 0.5f) * pi);
		for (int i = 0; i < segments / 2; ++i)
		{
			const float a = -pi / 2 + 2 * pi * i / segments, b = -pi / 2 + 2 * pi * (i + 1) / segments;
			C4GUI::MenuDesign::DrawStroke(sfc, cx + side * r * std::cos(a), cy + r * std::sin(a), cx + side * r * std::cos(b), cy + r * std::sin(b), w, clr);
		}
	}
}
}

void StartupSymbol::DrawSearching(C4Surface *sfc, float x, float y, float size)
{
	const float pi = float(M_PI), cx = x + size / 2, cy = y + size / 2, w = std::max(1.5f, size * 0.06f);
	// by time, so the speed does not depend on the frame rate
	const uint32_t now = timeGetTime();
	DrawGlobe(sfc, cx, cy, size * 0.3f, (now % 1200) / 1200.0f, std::max(1.0f, w * 0.7f), C4GUI::MenuDesign::TextSecondary);
	const float head = 2 * pi * (now % 1400) / 1400.0f, r = size * 0.45f, r1 = r - w / 2, r2 = r + w / 2;
	const int segments = 28;
	for (int i = 0; i < segments; ++i)
	{
		// the tail fades out
		const float a = head - pi * 1.4f * (segments - i) / segments, b = head - pi * 1.4f * (segments - i - 1) / segments;
		const uint32_t rgb = C4GUI::MenuDesign::TextPrimary & 0xffffff;
		const uint32_t clr_a = (uint32_t(255 * i / segments) << 24) | rgb, clr_b = (uint32_t(255 * (i + 1) / segments) << 24) | rgb;
		float vtx[8] = { cx + r1 * std::cos(a), cy + r1 * std::sin(a), cx + r2 * std::cos(a), cy + r2 * std::sin(a),
		                 cx + r2 * std::cos(b), cy + r2 * std::sin(b), cx + r1 * std::cos(b), cy + r1 * std::sin(b) };
		lpDDraw->DrawQuadDw(sfc, vtx, C4GUI::MenuDesign::ToDrawColor(clr_a), C4GUI::MenuDesign::ToDrawColor(clr_a), C4GUI::MenuDesign::ToDrawColor(clr_b), C4GUI::MenuDesign::ToDrawColor(clr_b));
	}
	C4GUI::MenuDesign::DrawDot(sfc, cx + r * std::cos(head), cy + r * std::sin(head), w, 0xffffffff);
}

void StartupSymbol::DrawNoConnection(C4Surface *sfc, float x, float y, float size)
{
	DrawGlobe(sfc, x + size * 0.46f, y + size * 0.46f, size * 0.38f, 0.5f, std::max(1.0f, size * 0.05f), C4GUI::MenuDesign::TextSecondary);
	const float r = size * 0.22f, cx = x + size - r, cy = y + size - r, a = r * 0.4f, w = std::max(1.5f, size * 0.07f);
	C4GUI::MenuDesign::DrawDot(sfc, cx, cy, r, ErrorColor);
	C4GUI::MenuDesign::DrawStroke(sfc, cx - a, cy - a, cx + a, cy + a, w, 0xff2a1518);
	C4GUI::MenuDesign::DrawStroke(sfc, cx + a, cy - a, cx - a, cy + a, w, 0xff2a1518);
}

namespace
{
struct IconSymbol
{
	int32_t icon;
	StartupSymbol::Type symbol;
	enum State { Plain, On, Off } state;
};

const IconSymbol icon_symbols[] =
{
	{ C4GUI::Ico_Ex_RecordOn, StartupSymbol::Record, IconSymbol::On },
	{ C4GUI::Ico_Ex_RecordOff, StartupSymbol::Record, IconSymbol::Off },
	{ C4GUI::Ico_Ex_FairCrew, StartupSymbol::Group, IconSymbol::On },
	{ C4GUI::Ico_Ex_NormalCrew, StartupSymbol::Group, IconSymbol::Off },
	{ C4GUI::Ico_Ex_FairCrewGray, StartupSymbol::Group, IconSymbol::On },
	{ C4GUI::Ico_Ex_NormalCrewGray, StartupSymbol::Group, IconSymbol::Off },
	{ C4GUI::Ico_Ex_InternetOn, StartupSymbol::Network, IconSymbol::On },
	{ C4GUI::Ico_Ex_InternetOff, StartupSymbol::Network, IconSymbol::Off },
	{ C4GUI::Ico_Ex_LeagueOn, StartupSymbol::League, IconSymbol::On },
	{ C4GUI::Ico_Ex_LeagueOff, StartupSymbol::League, IconSymbol::Off },
	{ C4GUI::Ico_Ex_Locked, StartupSymbol::Lock, IconSymbol::On },
	{ C4GUI::Ico_Ex_Unlocked, StartupSymbol::Unlock, IconSymbol::Plain },
	{ C4GUI::Ico_Ex_League, StartupSymbol::League, IconSymbol::Plain },
	{ C4GUI::Ico_Ex_LockedFrontal, StartupSymbol::Lock, IconSymbol::Plain },
	{ C4GUI::Ico_Ex_Update, StartupSymbol::Update, IconSymbol::Plain },
	{ C4GUI::Ico_Ex_Chat, StartupSymbol::Chat, IconSymbol::Plain },
	{ C4GUI::Ico_Ex_Comment, StartupSymbol::Comment, IconSymbol::Plain },
	{ C4GUI::Ico_Ex_GameList, StartupSymbol::Games, IconSymbol::Plain },
	{ C4GUI::Ico_Notify, StartupSymbol::About, IconSymbol::Plain },
	{ C4GUI::Ico_Wait, StartupSymbol::Clock, IconSymbol::Plain },
	{ C4GUI::Ico_Loading, StartupSymbol::Clock, IconSymbol::Plain },
	{ C4GUI::Ico_Resource, StartupSymbol::Package, IconSymbol::Plain },
	{ C4GUI::Ico_Save, StartupSymbol::Save, IconSymbol::Plain },
	{ C4GUI::Ico_SavegamePlayer, StartupSymbol::Save, IconSymbol::Plain },
	{ C4GUI::Ico_Options, StartupSymbol::Settings, IconSymbol::Plain },
	{ C4GUI::Ico_Kick, StartupSymbol::Block, IconSymbol::Plain },
	{ C4GUI::Ico_Confirm, StartupSymbol::Question, IconSymbol::Plain },
	{ C4GUI::Ico_Team, StartupSymbol::Group, IconSymbol::Plain },
	{ C4GUI::Ico_AddPlr, StartupSymbol::Plus, IconSymbol::Plain },
	{ C4GUI::Ico_Record, StartupSymbol::Record, IconSymbol::Plain },
	{ C4GUI::Ico_Gfx, StartupSymbol::Picture, IconSymbol::Plain },
	{ C4GUI::Ico_Help, StartupSymbol::Question, IconSymbol::Plain },
	{ C4GUI::Ico_Definition, StartupSymbol::Book, IconSymbol::Plain },
	{ C4GUI::Ico_Exit, StartupSymbol::Exit, IconSymbol::Plain },
	{ C4GUI::Ico_Surrender, StartupSymbol::Flag, IconSymbol::Plain },
	{ C4GUI::Ico_Lobby, StartupSymbol::Clock, IconSymbol::Plain },
	{ C4GUI::Ico_GameRunning, StartupSymbol::Play, IconSymbol::Plain },
	{ C4GUI::Ico_RuntimeJoin, StartupSymbol::Join, IconSymbol::Plain },
	{ C4GUI::Ico_OfficialServer, StartupSymbol::Star, IconSymbol::Plain },
	{ C4GUI::Ico_Star, StartupSymbol::Star, IconSymbol::Plain },
	{ C4GUI::Ico_RegJoinOnly, StartupSymbol::Lock, IconSymbol::Plain },
	{ C4GUI::Ico_Clonk, StartupSymbol::Players, IconSymbol::Plain },
	{ C4GUI::Ico_Player, StartupSymbol::Players, IconSymbol::Plain },
	{ C4GUI::Ico_UnknownPlayer, StartupSymbol::Question, IconSymbol::Plain },
	{ C4GUI::Ico_Host, StartupSymbol::Server, IconSymbol::Plain },
	{ C4GUI::Ico_Client, StartupSymbol::Device, IconSymbol::Plain },
	{ C4GUI::Ico_UnknownClient, StartupSymbol::Question, IconSymbol::Plain },
	{ C4GUI::Ico_ObserverClient, StartupSymbol::Eye, IconSymbol::Plain },
	{ C4GUI::Ico_View, StartupSymbol::Eye, IconSymbol::Plain },
	{ C4GUI::Ico_Inactive, StartupSymbol::Settings, IconSymbol::Off },
	{ C4GUI::Ico_Sound, StartupSymbol::Sound, IconSymbol::Plain },
	{ C4GUI::Ico_NoSound, StartupSymbol::Sound, IconSymbol::Off },
	{ C4GUI::Ico_Keyboard, StartupSymbol::Keyboard, IconSymbol::Plain },
	{ C4GUI::Ico_Gamepad, StartupSymbol::Games, IconSymbol::Plain },
	{ C4GUI::Ico_MouseOn, StartupSymbol::Mouse, IconSymbol::On },
	{ C4GUI::Ico_MouseOff, StartupSymbol::Mouse, IconSymbol::Off },
	{ C4GUI::Ico_Close, StartupSymbol::Cross, IconSymbol::Plain },
	{ C4GUI::Ico_MeleeLeague, StartupSymbol::Sword, IconSymbol::Plain },
	{ C4GUI::Ico_Ready, StartupSymbol::Check, IconSymbol::Plain },
};

const IconSymbol *FindIconSymbol(int32_t icon)
{
	for (const auto &entry : icon_symbols)
		if (entry.icon == icon) return &entry;
	return nullptr;
}
}

bool StartupSymbol::HasSymbol(int32_t icon)
{
	return (icon & ~0xff) == C4GUI::Ico_Symbol || icon == C4GUI::Ico_NetWait || icon == C4GUI::Ico_Disconnect || icon == C4GUI::Ico_Error || FindIconSymbol(icon);
}

bool StartupSymbol::IsSwitchedOn(int32_t icon)
{
	const auto *entry = FindIconSymbol(icon);
	return entry && entry->state == IconSymbol::On;
}

bool StartupSymbol::DrawIcon(C4Surface *sfc, int32_t icon, float x, float y, float size, bool enabled)
{
	switch (icon)
	{
	case C4GUI::Ico_NetWait: DrawSearching(sfc, x, y, size); return true;
	case C4GUI::Ico_Disconnect: DrawNoConnection(sfc, x, y, size); return true;
	case C4GUI::Ico_Error: Draw(sfc, Warning, x, y, size, ErrorColor); return true;
	}
	if ((icon & ~0xff) == C4GUI::Ico_Symbol)
	{
		Draw(sfc, Type(icon & 0xff), x, y, size, enabled ? C4GUI::MenuDesign::TextPrimary : C4GUI::MenuDesign::TextSecondary);
		return true;
	}
	const auto *entry = FindIconSymbol(icon);
	if (!entry) return false;
	const bool off = entry->state == IconSymbol::Off;
	const uint32_t clr = off || !enabled ? C4GUI::MenuDesign::TextSecondary : C4GUI::MenuDesign::TextPrimary;
	Draw(sfc, entry->symbol, x, y, size, clr);
	// switched off: crossed out, so the state does not depend on the color alone
	if (off) C4GUI::MenuDesign::DrawStroke(sfc, x + size * 0.06f, y + size * 0.94f, x + size * 0.94f, y + size * 0.06f, std::max(1.5f, size * 0.085f), clr);
	return true;
}

C4FacetEx StartupSymbol::GetIconPicture(const int32_t icon)
{
	switch (icon)
	{
	case C4GUI::Ico_NetWait: return GetPicture(Network);
	case C4GUI::Ico_Disconnect: return GetSwitch(Network, false);
	case C4GUI::Ico_Error: return GetPicture(Warning, ErrorColor);
	}
	if ((icon & ~0xff) == C4GUI::Ico_Symbol) return GetPicture(Type(icon & 0xff));
	const auto *const entry = FindIconSymbol(icon);
	return entry ? GetSwitch(entry->symbol, entry->state != IconSymbol::Off) : C4FacetEx{};
}

/* Rail */

int32_t C4StartupRail::GetWidth()
{
	return C4GUI::MenuDesign::IsCompact() ? 76 : 88;
}

C4StartupRail::C4StartupRail(const C4Rect &bounds)
{
	SetBounds(bounds);
	const int32_t count = std::size(rail_entries), padding = 6;
	const int32_t hgt = std::min<int32_t>(72, (bounds.Hgt - 2 * padding) / count);
	int32_t y = padding;
	for (const auto &entry : rail_entries)
	{
		// the last entry is set apart at the bottom
		if (&entry == &rail_entries[count - 1]) y = bounds.Hgt - padding - hgt;
		AddElement(new RailButton(entry, C4Rect(0, y, bounds.Wdt, hgt)));
		y += hgt;
	}
}

void C4StartupRail::Draw(C4FacetEx &cgo)
{
	uint32_t modulation;
	const bool isFading{lpDDraw->GetBlitModulation(modulation)};
	if (isFading && C4Startup::IsOpen())
	{
		// Both screens have the rail at the same place. Only the one of the new screen is drawn, and it does not fade.
		if (!C4Startup::Get()->IsCurrentDialog(GetDlg())) return;
		lpDDraw->DeactivateBlitModulation();
	}
	Window::Draw(cgo);
	if (isFading) lpDDraw->ActivateBlitModulation(modulation);
}

void C4StartupRail::DrawElement(C4FacetEx &cgo)
{
	C4GUI::MenuDesign::DrawGlass(cgo.Surface, cgo.TargetX + rcBounds.x, cgo.TargetY + rcBounds.y, rcBounds.Wdt, rcBounds.Hgt,
	                             C4GUI::MenuDesign::PanelStrong, C4GUI::MenuDesign::Stroke, 20.0f);
}

/* Cards */

C4StartupCard::C4StartupCard(StartupSymbol::Type symbol, const char *title, const char *description, const C4Rect &bounds, std::function<void()> action, bool primary)
	: Button(title, bounds), symbol(symbol), description(description), action(std::move(action)), primary(primary)
{
	SetToolTip(description);
}

void C4StartupCard::OnPress() { action(); }

void C4StartupCard::DrawElement(C4FacetEx &cgo)
{
	using namespace C4GUI;
	const float x = cgo.TargetX + rcBounds.x, y = cgo.TargetY + rcBounds.y, wdt = rcBounds.Wdt, hgt = rcBounds.Hgt;
	const bool highlight = HasDrawFocus() || (fMouseOver && IsInActiveDlg(false));
	MenuDesign::DrawGlass(cgo.Surface, x, y, wdt, hgt, fDown ? 0x99589dff : primary ? 0x7a3d7de0 : MenuDesign::PanelStrong,
	                      highlight ? MenuDesign::Accent : MenuDesign::Stroke, 22.0f);
	C4GUI::Resource &resources{*C4GUI::GetRes()};
	const float pad = 18;
	const char *widest = widest_title.empty() ? sText.getData() : widest_title.c_str();
	const bool large = hgt > 150 && resources.TitleFont.GetTextWidth(widest, true) <= wdt - 2 * pad;
	auto &title_font = large ? resources.TitleFont : resources.CaptionFont;
	const float title_zoom = std::min(1.0f, (wdt - 2 * pad) / std::max(1, title_font.GetTextWidth(widest, true)));
	const float title_hgt = title_font.GetLineHeight() * title_zoom;
	auto &text_font = resources.TextFont;
	const float symbol_size = std::max(24.0f, std::min(56.0f, hgt * 0.26f));
	StartupSymbol::Draw(cgo.Surface, symbol, x + pad, y + pad, symbol_size, 0xffffffff);
	// Texts stand at the bottom, the description below the title.
	StdStrBuf text;
	const int32_t text_hgt{text_font.BreakMessage(description.c_str(), int32_t(wdt - 2 * pad), &text, true)};
	float text_y = y + hgt - pad - text_hgt;
	const float title_y = text_y - title_hgt - 4;
	if (title_y > y + pad + symbol_size)
		lpDDraw->TextOut(text.getData(), text_font, 1.0f, cgo.Surface, x + pad, text_y, primary ? 0xffe4edfb : MenuDesign::TextSecondary, ALeft);
	else
		text_y = y + hgt - pad + 4; // too low: title only
	lpDDraw->TextOut(sText.getData(), title_font, title_zoom, cgo.Surface, x + pad, text_y - title_hgt - 4, 0xffffffff, ALeft, true);
}

/* Chips */

C4StartupChip::C4StartupChip(StartupSymbol::Type symbol, const char *text, const C4Rect &bounds, std::function<void()> action)
	: Button(text, bounds), symbol(symbol), action(std::move(action)) {}

int32_t C4StartupChip::GetNeededWidth(const char *text, int32_t height)
{
	StdStrBuf shown{text};
	char hotkey;
	C4GUI::ExpandHotkeyMarkup(shown, hotkey);
	return C4GUI::GetRes()->TextFont.GetTextWidth(shown.getData(), true) + height + 14;
}

void C4StartupChip::OnPress() { action(); }

void C4StartupChip::DrawElement(C4FacetEx &cgo)
{
	using namespace C4GUI;
	const float x = cgo.TargetX + rcBounds.x, y = cgo.TargetY + rcBounds.y, wdt = rcBounds.Wdt, hgt = rcBounds.Hgt;
	const bool highlight = HasDrawFocus() || (fMouseOver && IsInActiveDlg(false));
	MenuDesign::DrawGlass(cgo.Surface, x, y, wdt, hgt, fDown ? 0x99589dff : MenuDesign::PanelStrong, highlight ? MenuDesign::Accent : MenuDesign::Stroke, hgt / 2);
	const float symbol_size = hgt * 0.42f;
	StartupSymbol::Draw(cgo.Surface, symbol, x + hgt * 0.34f, y + (hgt - symbol_size) / 2, symbol_size, MenuDesign::TextPrimary);
	auto &font = C4GUI::GetRes()->TextFont;
	lpDDraw->TextOut(sText.getData(), font, 1.0f, cgo.Surface, x + hgt * 0.34f + symbol_size + 8, y + (hgt - font.GetLineHeight()) / 2, MenuDesign::TextPrimary, ALeft, true);
}
