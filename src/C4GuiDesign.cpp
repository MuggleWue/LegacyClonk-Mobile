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

#include "C4GuiDesign.h"

#include "C4Glass.h"
#include "C4Gui.h"
#include "C4GuiResource.h"

#ifndef USE_CONSOLE
#include "StdGL.h"
#endif

#include <algorithm>
#include <cmath>
#include <numbers>

namespace C4GUI::MenuDesign
{

bool IsCompact()
{
	const Screen *const screen{Screen::GetScreenS()};
	if (!screen) return false;
	const C4Rect &bounds{const_cast<Screen *>(screen)->GetBounds()};
	return bounds.Wdt < 800 || bounds.Hgt < 600 || bounds.Hgt * 4 > bounds.Wdt * 5;
}

std::int32_t DialogTitleHeight()
{
	return std::max<std::int32_t>(GetRes()->TextFont.GetLineHeight() + 8, 44);
}

std::int32_t TouchTargetHeight(const std::int32_t baseHeight)
{
	return std::max<std::int32_t>(baseHeight, 48);
}

std::int32_t FormFieldHeight()
{
	return 44;
}

std::uint32_t TextColor(const std::uint32_t color)
{
	const std::uint32_t alpha{color & 0xff000000};
	const auto with = [alpha](const std::uint32_t rgb) { return alpha | (rgb & 0xffffff); };
	switch (color & 0xffffff)
	{
	case 0x000000:
		return with(alpha == 0xff000000 ? TextPrimary : TextSecondary);

	case 0x202020:
	case 0x1a0f05:
	case 0xffffff:
		return with(TextPrimary);

	case 0x7f7f7f:
	case 0xafafaf:
		return with(TextSecondary);

	case 0xffff00:
	case 0x8080ff:
		return with(Accent);

	case 0xff0000:
	case 0xff1f1f:
		return with(Error);

	default:
		return color;
	}
}


static void DrawSurface(C4Surface *const sfc, const float x, const float y, const float wdt, const float hgt, const std::uint32_t tint, const std::uint32_t rim, const float radius, const bool backdrop)
{
	if (!sfc || wdt <= 0.0f || hgt <= 0.0f) return;

	// Glass fades with its dialog
	float opacity{1.0f};
	if (std::uint32_t modulation; lpDDraw->GetBlitModulation(modulation))
	{
		opacity = 1.0f - static_cast<float>(modulation >> 24) / 255.0f;
	}

#ifndef USE_CONSOLE
	if (pGL && pGL->PrepareRendering(sfc))
	{
		C4GlassStyle style;
		style.tint = tint;
		style.rim = rim;
		style.radius = radius;
		style.backdrop = backdrop;
		style.shadow = backdrop;
		style.opacity = opacity;
		if (pGL->GetGlass().Draw(x, y, wdt, hgt, style)) return;
	}
#endif

	DrawBox(sfc, x, y, wdt, hgt, backdrop ? tint | 0xdc000000 : tint);
}

void DrawGlass(C4Surface *const sfc, const float x, const float y, const float wdt, const float hgt, const std::uint32_t tint, const std::uint32_t rim, const float radius)
{
	DrawSurface(sfc, x, y, wdt, hgt, tint, rim, radius, true);
}

void DrawInset(C4Surface *const sfc, const float x, const float y, const float wdt, const float hgt, const std::uint32_t tint, const std::uint32_t rim, const float radius)
{
	DrawSurface(sfc, x, y, wdt, hgt, tint, rim, radius, false);
}

void BeginLayer()
{
#ifndef USE_CONSOLE
	if (pGL) pGL->GetGlass().BeginLayer();
#endif
}

void DrawBox(C4Surface *const sfc, const float x, const float y, const float wdt, const float hgt, const std::uint32_t color)
{
	const std::uint32_t clr{ToDrawColor(color)};
	const float vtx[8]{x, y, x, y + hgt, x + wdt, y + hgt, x + wdt, y};
	lpDDraw->DrawQuadDw(sfc, vtx, clr, clr, clr, clr);
}

static float GetPixelSize()
{
#ifndef USE_CONSOLE
	if (pGL) return 1.0f / std::max(pGL->GetPixelScale(), 0.1f);
#endif
	return 1.0f;
}

void DrawStroke(C4Surface *const sfc, const float x1, const float y1, const float x2, const float y2, const float thickness, const std::uint32_t color)
{
	const float dx{x2 - x1}, dy{y2 - y1}, length{std::hypot(dx, dy)};
	if (length <= 0.0f) return;

	// The sides fade out over one pixel, so slanted lines are smooth.
	// The ends are extended a bit, so joined strokes meet without gaps.
	const float pixel{GetPixelSize()}, ux{dx / length}, uy{dy / length};
	const float inner{std::max(0.0f, (thickness - pixel) / 2)}, outer{(thickness + pixel) / 2}, extend{thickness / 4};
	const float ax{x1 - ux * extend}, ay{y1 - uy * extend}, bx{x2 + ux * extend}, by{y2 + uy * extend};
	const std::uint32_t solid{ToDrawColor(color)}, clear{ToDrawColor(color & 0xffffff)};

	const auto strip = [&](const float from, const float to, const std::uint32_t clrFrom, const std::uint32_t clrTo)
	{
		const float vtx[8]{
			ax - uy * from, ay + ux * from, bx - uy * from, by + ux * from,
			bx - uy * to, by + ux * to, ax - uy * to, ay + ux * to
		};
		lpDDraw->DrawQuadDw(sfc, vtx, clrFrom, clrFrom, clrTo, clrTo);
	};
	strip(-outer, -inner, clear, solid);
	if (inner > 0.0f) strip(-inner, inner, solid, solid);
	strip(inner, outer, solid, clear);
}

void DrawDot(C4Surface *const sfc, const float cx, const float cy, const float radius, const std::uint32_t color)
{
	const float pixel{GetPixelSize()}, inner{std::max(0.0f, radius - pixel / 2)}, outer{radius + pixel / 2};
	const std::uint32_t solid{ToDrawColor(color)}, clear{ToDrawColor(color & 0xffffff)};
	constexpr int Segments{24};
	for (int i{0}; i < Segments; ++i)
	{
		const float a{2 * std::numbers::pi_v<float> * i / Segments}, b{2 * std::numbers::pi_v<float> * (i + 1) / Segments};
		const float ax{std::cos(a)}, ay{std::sin(a)}, bx{std::cos(b)}, by{std::sin(b)};
		const float core[8]{cx, cy, cx + ax * inner, cy + ay * inner, cx + bx * inner, cy + by * inner, cx, cy};
		lpDDraw->DrawQuadDw(sfc, core, solid, solid, solid, solid);
		const float rim[8]{
			cx + ax * inner, cy + ay * inner, cx + ax * outer, cy + ay * outer,
			cx + bx * outer, cy + by * outer, cx + bx * inner, cy + by * inner
		};
		lpDDraw->DrawQuadDw(sfc, rim, solid, clear, clear, solid);
	}
}

void DrawArrowDown(C4Surface *const sfc, const float cx, const float cy, const float halfWidth, const float hgt, const std::uint32_t color)
{
	const float thickness{std::max(1.5f, halfWidth * 0.36f)};
	DrawStroke(sfc, cx - halfWidth, cy - hgt / 2, cx, cy + hgt / 2, thickness, color);
	DrawStroke(sfc, cx, cy + hgt / 2, cx + halfWidth, cy - hgt / 2, thickness, color);
}

void DrawCheckMark(C4Surface *const sfc, const float x, const float y, const float size, const std::uint32_t color)
{
	const float thickness{std::max(1.5f, size * 0.1f)};
	DrawStroke(sfc, x + size * 0.26f, y + size * 0.52f, x + size * 0.43f, y + size * 0.69f, thickness, color);
	DrawStroke(sfc, x + size * 0.43f, y + size * 0.69f, x + size * 0.75f, y + size * 0.33f, thickness, color);
}

void DrawCross(C4Surface *const sfc, const float x, const float y, const float size, const std::uint32_t color)
{
	const float thickness{std::max(1.5f, size * 0.08f)}, a{size * 0.32f}, b{size * 0.68f};
	DrawStroke(sfc, x + a, y + a, x + b, y + b, thickness, color);
	DrawStroke(sfc, x + b, y + a, x + a, y + b, thickness, color);
}

}
