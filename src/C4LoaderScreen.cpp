/*
 * LegacyClonk
 *
 * Copyright (c) RedWolf Design
 * Copyright (c) 2003, Sven2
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

// startup screen

#include "C4GuiResource.h"
#include <C4LoaderScreen.h>

#include <C4LogBuf.h>
#include <C4Log.h>
#include <C4Game.h>
#include <C4Random.h>
#include <C4GroupSet.h>
#include "C4GuiDesign.h"
#include "C4Mobile.h"

C4LoaderScreen::C4LoaderScreen() : TitleFont(Game.GraphicsResource.FontTitle), LogFont(Game.GraphicsResource.FontTiny)
{}

bool C4LoaderScreen::Init(const char *szLoaderSpec)
{
	// Determine loader specification
	if (!szLoaderSpec || !szLoaderSpec[0])
		szLoaderSpec = "Loader*";
	// the specification is given by the scenario and can have any length
	static constexpr std::size_t MaxLoaderSpec{128};
	char szLoaderSpecPng[MaxLoaderSpec + 1 + 4], szLoaderSpecBmp[MaxLoaderSpec + 1 + 4];
	char szLoaderSpecJpg[MaxLoaderSpec + 1 + 4], szLoaderSpecJpeg[MaxLoaderSpec + 1 + 5];
	SCopy(szLoaderSpec, szLoaderSpecPng, MaxLoaderSpec); DefaultExtension(szLoaderSpecPng, "png");
	SCopy(szLoaderSpec, szLoaderSpecBmp, MaxLoaderSpec); DefaultExtension(szLoaderSpecBmp, "bmp");
	SCopy(szLoaderSpec, szLoaderSpecJpg, MaxLoaderSpec); DefaultExtension(szLoaderSpecJpg, "jpg");
	SCopy(szLoaderSpec, szLoaderSpecJpeg, MaxLoaderSpec); DefaultExtension(szLoaderSpecJpeg, "jpeg");
	int iLoaders = 0;
	C4Group *pGroup = nullptr, *pChosenGrp = nullptr;
	char ChosenFilename[_MAX_PATH + 1];
	// query groups of equal priority in set
	while ((pGroup = Game.GroupSet.FindGroup(C4GSCnt_Loaders, pGroup, true)))
	{
		iLoaders += SeekLoaderScreens(*pGroup, szLoaderSpecPng, iLoaders, ChosenFilename, &pChosenGrp);
		iLoaders += SeekLoaderScreens(*pGroup, szLoaderSpecJpeg, iLoaders, ChosenFilename, &pChosenGrp);
		iLoaders += SeekLoaderScreens(*pGroup, szLoaderSpecJpg, iLoaders, ChosenFilename, &pChosenGrp);
		// lower the chance for any loader other than png
		iLoaders *= 2;
		iLoaders += SeekLoaderScreens(*pGroup, szLoaderSpecBmp, iLoaders, ChosenFilename, &pChosenGrp);
	}
	// nothing found? seek in main gfx grp
	C4Group GfxGrp;
	if (!iLoaders)
	{
		// open it
		GfxGrp.Close();
		if (!GfxGrp.Open(Config.AtExePath(C4CFN_Graphics)))
		{
			LogFatal(C4ResStrTableKey::IDS_PRC_NOGFXFILE, C4CFN_Graphics, GfxGrp.GetError());
			return false;
		}
		// seek for png-loaders
		iLoaders = SeekLoaderScreens(GfxGrp, szLoaderSpecPng, iLoaders, ChosenFilename, &pChosenGrp);
		iLoaders += SeekLoaderScreens(GfxGrp, szLoaderSpecJpg, iLoaders, ChosenFilename, &pChosenGrp);
		iLoaders += SeekLoaderScreens(GfxGrp, szLoaderSpecJpeg, iLoaders, ChosenFilename, &pChosenGrp);
		iLoaders *= 2;
		// seek for bmp-loaders
		iLoaders += SeekLoaderScreens(GfxGrp, szLoaderSpecBmp, iLoaders, ChosenFilename, &pChosenGrp);
		// Still nothing found: fall back to general loader spec in main graphics group
		if (!iLoaders)
		{
			iLoaders = SeekLoaderScreens(GfxGrp, "Loader*.png", 0, ChosenFilename, &pChosenGrp);
			iLoaders += SeekLoaderScreens(GfxGrp, "Loader*.jpg", iLoaders, ChosenFilename, &pChosenGrp);
			iLoaders += SeekLoaderScreens(GfxGrp, "Loader*.jpeg", iLoaders, ChosenFilename, &pChosenGrp);
		}
		// Not even default loaders available? Fail.
		if (!iLoaders)
		{
			LogFatalNTr("No loaders found for loader specification: {}/{}/{}/{}", +szLoaderSpecPng, +szLoaderSpecBmp, +szLoaderSpecJpg, +szLoaderSpecJpeg);
			return false;
		}
	}

	// load loader
	fctBackground.GetFace().SetBackground();
	if (!fctBackground.Load(*pChosenGrp, ChosenFilename, C4FCT_Full, C4FCT_Full, true)) return false;

	// init fonts
	if (!Game.GraphicsResource.InitFonts())
		return false;

	// initial draw
	C4Facet cgo;
	cgo.Set(Application.DDraw->lpPrimary, 0, 0, Config.Graphics.ResX, Config.Graphics.ResY);
	Draw(cgo);

	// done, success!
	return true;
}

int C4LoaderScreen::SeekLoaderScreens(C4Group &rFromGrp, const char *szWildcard, int iLoaderCount, char *szDstName, C4Group **ppDestGrp)
{
	bool fFound;
	int iLocalLoaders = 0;
	char Filename[_MAX_PATH + 1];
	for (fFound = rFromGrp.FindEntry(szWildcard, Filename); fFound; fFound = rFromGrp.FindNextEntry(szWildcard, Filename))
	{
		// loader found; choose it, if Daniel wants it that way
		++iLocalLoaders;
		if (!SafeRandom(++iLoaderCount))
		{
			// copy group and path
			*ppDestGrp = &rFromGrp;
			SCopy(Filename, szDstName, _MAX_PATH);
		}
	}
	return iLocalLoaders;
}

void C4LoaderScreen::Draw(C4Facet &cgo, int iProgress, C4LogBuffer *, int)
{
	using namespace C4GUI;
	// cgo.X/Y is assumed 0 here...
	fctBackground.DrawFullScreen(cgo);
	const C4SafeInsets &safe{C4Mobile::GetSafeInsets()};
	CStdFont &font{Game.GraphicsResource.FontRegular};
	const int32_t margin{20}, padding{18}, barHgt{8};
	const int32_t wdt{cgo.Wdt - 2 * margin - safe.Left - safe.Right};
	const int32_t hgt{2 * padding + TitleFont.GetLineHeight() + 10 + barHgt};
	const int32_t x{margin + safe.Left}, y{cgo.Hgt - margin - safe.Bottom - hgt};
	MenuDesign::DrawGlass(cgo.Surface, x, y, wdt, hgt, MenuDesign::PanelStrong, MenuDesign::Stroke, 18.0f);
	const std::string percent{std::to_string(iProgress) + " %"};
	Application.DDraw->StringOut(percent.c_str(), font, 1.0f, cgo.Surface, x + wdt - padding, y + padding + TitleFont.GetLineHeight() - font.GetLineHeight() - 2, MenuDesign::TextSecondary, ARight, false);
	Application.DDraw->StringOut(Game.Parameters.ScenarioTitle.getData(), TitleFont, 1.0f, cgo.Surface, x + padding, y + padding, MenuDesign::TextPrimary, ALeft, true);
	const float barY{static_cast<float>(y + hgt - padding - barHgt)};
	MenuDesign::DrawInset(cgo.Surface, x + padding, barY, wdt - 2 * padding, barHgt, MenuDesign::ButtonSecondary, 0, barHgt / 2.0f);
	if (iProgress > 0)
		MenuDesign::DrawInset(cgo.Surface, x + padding, barY, std::max((wdt - 2 * padding) * std::min(iProgress, 100) / 100.0f, static_cast<float>(barHgt)), barHgt, MenuDesign::Accent, 0, barHgt / 2.0f);
}
