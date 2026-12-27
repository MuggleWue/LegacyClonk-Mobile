/*
 * LegacyClonk
 *
 * Copyright (c) RedWolf Design
 * Copyright (c) 2017-2024, The LegacyClonk Team and contributors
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

#include <C4UpperBoard.h>

#include <C4Game.h>
#include <C4Config.h>
#include <C4Application.h>
#include "C4GuiDesign.h"
#include "C4Mobile.h"
#include "StdMarkup.h"

C4UpperBoard::C4UpperBoard()
{
	Default();
}

C4UpperBoard::~C4UpperBoard()
{
	Clear();
}

void C4UpperBoard::Default() {}

void C4UpperBoard::Clear() {}

void C4UpperBoard::Execute()
{
	if (Config.Graphics.UpperBoard == Hide) return;
	// Make the time strings
	FormatWithNull(cTimeString, "{:02}:{:02}:{:02}", Game.Time / 3600, (Game.Time % 3600) / 60, Game.Time % 60);
	time_t t = time(nullptr); strftime(cTimeString2, sizeof(cTimeString2), "[%H:%M:%S]", localtime(&t));
	Draw(Output);
}

void C4UpperBoard::Draw(C4Facet &cgo)
{
	if (!cgo.Surface) return;
	CStdFont &font{Game.GraphicsResource.FontRegular};
	std::string text;
	// The name only where the displays of the player leave room for it
	if (Config.Graphics.UpperBoard != Mini && Config.Graphics.ResX >= 760)
	{
		StdStrBuf title;
		title.Copy(Game.Parameters.ScenarioTitle);
		CMarkup::StripMarkup(&title);
		text = title.getData();
		text += "   ";
	}
	text += cTimeString;
	if (Config.Graphics.ShowClock) text.append("   ").append(cTimeString2);
	if (Config.General.FPS) text += std::format("   {} FPS", Game.FPS);

	const int32_t wdt{font.GetTextWidth(text.c_str(), false) + 28}, hgt{Height()};
	const int32_t x{Config.Graphics.ResX / 2}, y{Top()};
	C4GUI::MenuDesign::DrawGlass(cgo.Surface, x - wdt / 2, y, wdt, hgt, C4GUI::MenuDesign::Panel, C4GUI::MenuDesign::Stroke, hgt / 2.0f);
	Application.DDraw->TextOut(text.c_str(), font, 1.0, cgo.Surface, x, y + (hgt - font.GetLineHeight()) / 2, C4GUI::MenuDesign::TextPrimary, ACenter, false);
}

int C4UpperBoard::Top()
{
	return C4Mobile::GetSafeInsets().Top + 12;
}

int C4UpperBoard::Height()
{
	return Config.Graphics.UpperBoard == Hide ? 0 : 28;
}

void C4UpperBoard::Init(C4Facet &cgo)
{
	Output = cgo;
}
