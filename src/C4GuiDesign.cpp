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
#include <charconv>
#include <cmath>
#include <format>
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

std::uint32_t ReadableColor(const std::uint32_t color)
{
	// Relative luminance as in the contrast formula of the WCAG
	constexpr float MinLuminance{0.5f};
	const auto linear = [](const float value)
	{
		return value <= 0.04045f ? value / 12.92f : std::pow((value + 0.055f) / 1.055f, 2.4f);
	};
	const float r{static_cast<float>(color >> 16 & 0xff) / 255.0f}, g{static_cast<float>(color >> 8 & 0xff) / 255.0f}, b{static_cast<float>(color & 0xff) / 255.0f};

	// Mix with white, so the hue stays recognizable.
	constexpr int Steps{20};
	for (int step{0}; step <= Steps; ++step)
	{
		const float white{static_cast<float>(step) / Steps};
		const auto mix = [white](const float value) { return value + (1.0f - value) * white; };
		if (0.2126f * linear(mix(r)) + 0.7152f * linear(mix(g)) + 0.0722f * linear(mix(b)) >= MinLuminance)
		{
			const auto byte = [&mix](const float value) { return static_cast<std::uint32_t>(std::lround(mix(value) * 255.0f)); };
			return (color & 0xff000000) | byte(r) << 16 | byte(g) << 8 | byte(b);
		}
	}
	return color | 0xffffff;
}

std::string ReadableMarkup(const std::string_view text)
{
	std::string result;
	result.reserve(text.size());
	std::size_t pos{0};
	while (true)
	{
		// <c rrggbb> or <c aarrggbb>; CMarkup reads shorter numbers as well
		const std::size_t start{text.find("<c ", pos)};
		if (start == std::string_view::npos) break;
		const std::size_t digits{start + 3};
		const std::size_t end{std::min(text.find_first_not_of("0123456789abcdef", digits), text.size())};
		result.append(text.substr(pos, digits - pos));
		pos = digits;

		const std::size_t length{end - digits};
		if (end == text.size() || text[end] != '>' || length < 1 || length > 8) continue;

		std::uint32_t color{0};
		std::from_chars(text.data() + digits, text.data() + end, color, 16);
		if (length <= 6) color |= 0xff000000;
		result += std::format("{:08x}", ReadableColor(color));
		pos = end;
	}
	result.append(text.substr(pos));
	return result;
}

void DrawMessage(C4Surface *const sfc, const char *const text, CStdFont &font, const std::int32_t x, const std::int32_t y, const std::uint32_t color, const std::uint8_t align)
{
	const std::uint32_t alpha{color >> 24};
	if (!text || !*text || !alpha) return;

	std::int32_t wdt, hgt;
	font.GetTextExtent(text, wdt, hgt, true);
	if (wdt <= 0) return;

	const std::int32_t left{align == ACenter ? x - wdt / 2 : align == ARight ? x - wdt : x};
	const std::uint32_t plate{(MessagePlate >> 24) * alpha / 0xff << 24 | (MessagePlate & 0xffffff)};
	DrawInset(sfc, static_cast<float>(left - MessagePaddingX), static_cast<float>(y - MessagePaddingY),
		static_cast<float>(wdt + 2 * MessagePaddingX), static_cast<float>(hgt + 2 * MessagePaddingY), plate, (0x33 * alpha / 0xff) << 24 | 0xffffff);
	lpDDraw->TextOut(ReadableMarkup(text).c_str(), font, 1.0f, sfc, x, y, ReadableColor(color), align);
}
}
