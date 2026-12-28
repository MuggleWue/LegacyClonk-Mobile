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

#include <cstdint>
#include <sstream>
#include <string>
#include <utility>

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
	if (!LoadBackground(*pChosenGrp, ChosenFilename)) return false;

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

bool C4LoaderScreen::LoadBackground(C4Group &group, const char *const filename)
{
	focusY = 0.5f;
	fctBackground.GetFace().SetBackground();
	// The pictures of the game content are small, and changing them there would change the checksums for network games.
	// Mobile.c4g has sharp versions of them. Pictures of other authors are recognized by the checksum and stay as they are.
	if (C4Group mobile; mobile.Open(C4CFN_Mobile))
	{
		StdStrBuf table;
		if (mobile.LoadEntryString(C4CFN_MobileLoaders, table) && table.getLength())
		{
			const std::uint32_t checksum{group.EntryCRC32(filename)};
			std::istringstream lines{table.getData()};
			for (std::string line; std::getline(lines, line); )
			{
				std::istringstream values{line};
				std::string name, sharpName;
				std::uint32_t lineChecksum;
				float lineFocus;
				if (!(values >> name >> std::hex >> lineChecksum >> std::dec >> lineFocus)) continue;
				if (lineChecksum != checksum || !SEqualNoCase(name.c_str(), filename)) continue;
				focusY = lineFocus;
				if (values >> sharpName && fctBackground.Load(mobile, sharpName.c_str(), C4FCT_Full, C4FCT_Full, true, true))
				{
					FitToScreen();
					return true;
				}
				break;
			}
		}
	}
	if (!fctBackground.Load(group, filename, C4FCT_Full, C4FCT_Full, true)) return false;
	FitToScreen();
	return true;
}

void C4LoaderScreen::FitToScreen()
{
	// Reducing a picture to less than half its size while drawing would skip pixels and make it look noisy
	const float scale{Application.GetScale()};
	const float screenWdt{Config.Graphics.ResX * scale}, screenHgt{Config.Graphics.ResY * scale};
	while (fctBackground.Wdt >= 2 * screenWdt && fctBackground.Hgt >= 2 * screenHgt)
	{
		C4Surface &source{fctBackground.GetFace()};
		const std::int32_t wdt{source.Wdt / 2}, hgt{source.Hgt / 2};
		C4Surface half;
		half.SetBackground();
		if (!half.Create(wdt, hgt)) return;
		if (!source.Lock()) return;
		if (!half.Lock()) { source.Unlock(true); return; }
		for (std::int32_t y{0}; y < hgt; ++y)
			for (std::int32_t x{0}; x < wdt; ++x)
			{
				const std::uint32_t pixels[]{
					source.GetPixDw(2 * x, 2 * y, false), source.GetPixDw(2 * x + 1, 2 * y, false),
					source.GetPixDw(2 * x, 2 * y + 1, false), source.GetPixDw(2 * x + 1, 2 * y + 1, false)};
				std::uint32_t evenBytes{0x00020002}, oddBytes{0x00020002};
				for (const std::uint32_t pixel : pixels)
				{
					evenBytes += pixel & 0x00ff00ff;
					oddBytes += (pixel >> 8) & 0x00ff00ff;
				}
				half.SetPixDw(x, y, ((evenBytes >> 2) & 0x00ff00ff) | (((oddBytes >> 2) & 0x00ff00ff) << 8));
			}
		half.Unlock();
		source.Unlock(true);
		source = std::move(half);
		fctBackground.Set(&source, 0, 0, wdt, hgt);
	}
}

void C4LoaderScreen::DrawBackground(C4Facet &cgo)
{
	fctBackground.DrawCovering(cgo, focusY);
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
	DrawBackground(cgo);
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
