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

/* The look of all menus: colors and basic shapes of the glass surfaces */

#pragma once

#include <cstdint>
#include <string>
#include <string_view>

class C4Surface;
class CStdFont;

namespace C4GUI::MenuDesign
{
// Colors have a conventional alpha channel (0xff is opaque), like the text colors.
// Use ToDrawColor for the drawing functions of CStdDDraw.
inline constexpr std::uint32_t Panel{0x5c141c28};
inline constexpr std::uint32_t PanelStrong{0x7a121924};
inline constexpr std::uint32_t Button{0x2effffff};
inline constexpr std::uint32_t ButtonSecondary{0x1affffff};
inline constexpr std::uint32_t Stroke{0x99ffffff};
inline constexpr std::uint32_t Selection{0x66589dff};
inline constexpr std::uint32_t SelectionInactive{0x33263747};
inline constexpr std::uint32_t Pressed{0x99589dff};
inline constexpr std::uint32_t Accent{0xff8ab4ff};
inline constexpr std::uint32_t TextPrimary{0xfff4f7fb};
inline constexpr std::uint32_t TextSecondary{0xffb8c4d4};
inline constexpr std::uint32_t FolderBack{0xff3f6fc4};
inline constexpr std::uint32_t FolderFront{0xff5b93ee};
inline constexpr std::uint32_t Error{0xffff8a80};
inline constexpr std::uint32_t Success{0xff8fe3a0};
inline constexpr std::uint32_t Gold{0xffffd166};
inline constexpr std::uint32_t Energy{0xffffb74d};
inline constexpr std::uint32_t Shade{0x33070b12};

inline constexpr std::int32_t FieldPadding{8};

constexpr std::uint32_t ToDrawColor(const std::uint32_t color) { return color ^ 0xff000000; }

// Little room, as on phones
bool IsCompact();
std::int32_t DialogTitleHeight();
std::int32_t TouchTargetHeight(std::int32_t baseHeight = 32);
std::int32_t FormFieldHeight();

// The colors of the old menus were made for paper and wood. Returns the matching color on glass.
std::uint32_t TextColor(std::uint32_t color);

// A panel of its own: shows the blurred background through it.
void DrawGlass(C4Surface *sfc, float x, float y, float wdt, float hgt, std::uint32_t tint = Panel, std::uint32_t rim = Stroke, float radius = 16.0f);
// A control that lies on glass.
void DrawInset(C4Surface *sfc, float x, float y, float wdt, float hgt, std::uint32_t tint = Button, std::uint32_t rim = Stroke, float radius = 10.0f);
// What follows shows what has been drawn up to now through its glass.
void BeginLayer();

void DrawBox(C4Surface *sfc, float x, float y, float wdt, float hgt, std::uint32_t color);
void DrawStroke(C4Surface *sfc, float x1, float y1, float x2, float y2, float thickness, std::uint32_t color);
void DrawDot(C4Surface *sfc, float cx, float cy, float radius, std::uint32_t color);
void DrawArrowDown(C4Surface *sfc, float cx, float cy, float halfWidth, float hgt, std::uint32_t color);
void DrawCheckMark(C4Surface *sfc, float x, float y, float size, std::uint32_t color);
void DrawCross(C4Surface *sfc, float x, float y, float size, std::uint32_t color);

// Texts over the landscape. Scripts and player colors may be dark or glaring,
// so the texts lie on a dark plate and their colors are brightened until they can be read on it.
inline constexpr std::uint32_t MessagePlate{0xcc0c121b};
inline constexpr std::int32_t MessagePaddingX{8};
inline constexpr std::int32_t MessagePaddingY{4};
std::uint32_t ReadableColor(std::uint32_t color);
std::string ReadableMarkup(std::string_view text);
void DrawMessage(C4Surface *sfc, const char *text, CStdFont &font, std::int32_t x, std::int32_t y, std::uint32_t color, std::uint8_t align);
}
