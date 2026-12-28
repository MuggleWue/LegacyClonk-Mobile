/*
 * LegacyClonk
 *
 * Copyright (c) RedWolf Design
 * Copyright (c) 2005, Sven2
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

// Startup screen for non-parameterized engine start

#include <algorithm>
#include <sstream>
#include <string>
#include <string_view>
#include "C4Config.h"
#include "C4ResStrTable.h"
#include "C4Version.h"
#include <C4Startup.h>

#include <C4StartupMainDlg.h>
#include <C4StartupScenSelDlg.h>
#include <C4StartupNetDlg.h>
#include <C4StartupOptionsDlg.h>
#include <C4StartupAboutDlg.h>
#include "C4StartupRail.h"
#include <C4StartupPlrSelDlg.h>
#include <C4Game.h>
#include <C4Application.h>
#include <C4Log.h>
#include <utility>

bool C4StartupGraphics::LoadFile(C4FacetExID &rToFct, const char *szFilename)
{
	return Game.GraphicsResource.LoadFile(rToFct, szFilename, Game.GraphicsResource.Files);
}

bool C4StartupGraphics::Init()
{
	// load startup specific graphics from gfxsys groupset
	fctScenSelBG.GetFace().SetBackground();
	if (!LoadFile(fctScenSelBG, "StartupScenSelBG")) return false;
	Game.SetInitProgress(45);
	if (!LoadFile(fctPlrSelBG, "StartupPlrSelBG")) return false;
	Game.SetInitProgress(50);
	if (!LoadFile(fctPlrPropBG, "StartupPlrPropBG")) return false;
	Game.SetInitProgress(55);
	if (!LoadFile(fctNetBG, "StartupNetworkBG")) return false;
	Game.SetInitProgress(57);
	if (!LoadFile(fctAboutBG, "LoaderWatercave1")) return false;
	Game.SetInitProgress(60);
	if (!LoadFile(fctMainButtons, "StartupBigButton")) return false;
	Game.SetInitProgress(62);
	barMainButtons.SetHorizontal(fctMainButtons);
	if (!LoadFile(fctMainButtonsDown, "StartupBigButtonDown")) return false;
	Game.SetInitProgress(64);
	barMainButtonsDown.SetHorizontal(fctMainButtonsDown);
	if (!LoadFile(fctBookScroll, "StartupBookScroll")) return false;
	sfctBookScroll.Set(fctBookScroll);
	sfctBookScrollR.Set(fctBookScroll, 1);
	sfctBookScrollG.Set(fctBookScroll, 2);
	sfctBookScrollB.Set(fctBookScroll, 3);
	Game.SetInitProgress(66);
	if (!LoadFile(fctContext, "StartupContext")) return false;
	fctContext.Set(fctContext.Surface, 0, 0, fctContext.Hgt, fctContext.Hgt);
	Game.SetInitProgress(67);
	if (!LoadFile(fctScenSelIcons, "StartupScenSelIcons")) return false;
	Game.SetInitProgress(68);
	fctScenSelIcons.Wdt = fctScenSelIcons.Hgt; // icon width is determined by icon height
	LoadScenePictures();

	if (!LoadFile(fctScenSelTitleOverlay, "StartupScenSelTitleOv"))
	{
		return false;
	}
	scenSelTitleOverlayFrame = {fctScenSelTitleOverlay, 31, 29};
	Game.SetInitProgress(70);

	if (!LoadFile(fctPlrCtrlType, "StartupPlrCtrlType")) return false;
	fctPlrCtrlType.Set(fctPlrCtrlType.Surface, 0, 0, 128, 52);
	Game.SetInitProgress(72);
	if (!LoadFile(fctOptionsDlgPaper, "StartupDlgPaper")) return false;
	Game.SetInitProgress(74);
	if (!LoadFile(fctOptionsIcons, "StartupOptionIcons")) return false;
	fctOptionsIcons.Set(fctOptionsIcons.Surface, 0, 0, fctOptionsIcons.Hgt, fctOptionsIcons.Hgt);
	Game.SetInitProgress(76);
	if (!LoadFile(fctOptionsTabClip, "StartupTabClip")) return false;
	Game.SetInitProgress(80);
	if (!LoadFile(fctNetGetRef, "StartupNetGetRef")) return false;
	fctNetGetRef.Wdt = 40;
#ifndef USE_CONSOLE
	Game.SetInitProgress(82);
	if (!InitFonts()) return false;
#endif
	Game.SetInitProgress(100);
	return true;
}

namespace
{
	// Written by tools/scenario_icons/record_icons.py
	constexpr const char *ScenePicturesFile{"ScenarioIcons.png"};
	constexpr const char *SceneListFile{"ScenarioIcons.txt"};
	constexpr int32_t ScenePictureSize{128};
	constexpr const char *RoundPicturesGroup{"RoundPictures.c4g"};

	// Whether the path ends with this name of a group, which can have a folder before it
	bool EndsWithGroup(const std::string_view path, const std::string_view name)
	{
		return path.ends_with(name) && (path.size() == name.size() || path[path.size() - name.size() - 1] == '/');
	}
}

void C4StartupGraphics::LoadScenePictures()
{
	scenePictures.clear();
	C4Group group;
	StdStrBuf list;
	if (!group.Open(C4CFN_Mobile) || !group.LoadEntryString(SceneListFile, list)) return;
	if (!fctScenePictures.Load(group, ScenePicturesFile, C4FCT_Full, C4FCT_Full, false, true)) return;

	// Each line is the name of a round, and the number of the standard icon that its picture replaces
	std::istringstream lines{list.getData()};
	for (std::string line; std::getline(lines, line); )
	{
		std::istringstream words{line};
		ScenePicture picture{{}, -1};
		if (!(words >> picture.scenario) || picture.scenario.starts_with('#')) continue;
		if (!(words >> picture.icon)) picture.icon = -1;
		scenePictures.push_back(std::move(picture));
	}
}

C4Facet C4StartupGraphics::GetScenePicture(const std::size_t index) const
{
	const int32_t columns{std::max(fctScenePictures.Wdt / ScenePictureSize, 1)};
	const int32_t x{static_cast<int32_t>(index) % columns * ScenePictureSize}, y{static_cast<int32_t>(index) / columns * ScenePictureSize};
	if (!fctScenePictures.Surface || x + ScenePictureSize > fctScenePictures.Wdt || y + ScenePictureSize > fctScenePictures.Hgt) return {};
	return {fctScenePictures.Surface, x, y, ScenePictureSize, ScenePictureSize};
}

C4Facet C4StartupGraphics::GetScenePicture(const char *const scenarioFilename) const
{
	if (!scenarioFilename) return {};
	std::string name{scenarioFilename};
	std::ranges::replace(name, '\\', '/');
	for (std::size_t i{0}; i < scenePictures.size(); ++i)
	{
		if (EndsWithGroup(name, scenePictures[i].scenario)) return GetScenePicture(i);
	}
	return {};
}

bool C4StartupGraphics::LoadRoundPicture(C4FacetExSurface &target, const char *const filename) const
{
	if (!filename) return false;
	std::string path{filename};
	std::ranges::replace(path, '\\', '/');
	for (const auto &[scenario, icon] : scenePictures)
	{
		const std::size_t slash{scenario.find('/')};
		if (slash == std::string::npos) continue;
		const std::string folder{scenario.substr(0, slash)};
		const bool isRound{EndsWithGroup(path, scenario)};
		if (!isRound && !EndsWithGroup(path, folder)) continue;

		// Worlds.c4f/Goldmine.c4s is in Worlds_Goldmine.jpg, and the folder itself in Worlds.jpg
		std::string picture{folder.substr(0, folder.rfind('.'))};
		if (isRound) picture += '_' + scenario.substr(slash + 1, scenario.rfind('.') - slash - 1);
		picture += ".jpg";
		C4Group group, pictures;
		return group.Open(C4CFN_Mobile) && pictures.OpenAsChild(&group, RoundPicturesGroup)
			&& target.Load(pictures, picture.c_str(), C4FCT_Full, C4FCT_Full, false, true);
	}
	return false;
}

C4Facet C4StartupGraphics::GetScenarioIcon(int32_t icon) const
{
	if (!Inside<int32_t>(icon, 0, C4StartupScenSel_IconCount - 1)) icon = C4StartupScenSel_DefaultIcon_Scenario;
	if (const auto it = std::ranges::find(scenePictures, icon, &ScenePicture::icon); it != scenePictures.end())
	{
		if (const C4Facet picture{GetScenePicture(static_cast<std::size_t>(it - scenePictures.begin()))}; picture.Surface) return picture;
	}
	return {fctScenSelIcons.Surface, fctScenSelIcons.X + icon * fctScenSelIcons.Wdt, fctScenSelIcons.Y, fctScenSelIcons.Wdt, fctScenSelIcons.Hgt};
}

#ifndef USE_CONSOLE
bool C4StartupGraphics::InitFonts()
{
	const char *szFont = Config.General.RXFontName;
	if (!Game.FontLoader.InitFont(BookFontCapt, szFont, C4FontLoader::C4FT_Caption, Config.General.RXFontSize, &Game.GraphicsResource.Files, false))
	{
		LogFatalNTr("Font Error (1)"); return false;
	}
	Game.SetInitProgress(85);
	if (!Game.FontLoader.InitFont(BookFont, szFont, C4FontLoader::C4FT_Main, Config.General.RXFontSize, &Game.GraphicsResource.Files, false))
	{
		LogFatalNTr("Font Error (2)"); return false;
	}
	Game.SetInitProgress(90);
	if (!Game.FontLoader.InitFont(BookFontTitle, szFont, C4FontLoader::C4FT_Title, Config.General.RXFontSize, &Game.GraphicsResource.Files, false))
	{
		LogFatalNTr("Font Error (3)"); return false;
	}
	Game.SetInitProgress(95);
	if (!Game.FontLoader.InitFont(BookSmallFont, szFont, C4FontLoader::C4FT_MainSmall, Config.General.RXFontSize, &Game.GraphicsResource.Files, false))
	{
		LogFatalNTr("Font Error (4)"); return false;
	}
	return true;
}
#endif

CStdFont &C4StartupGraphics::GetBlackFontByHeight(int32_t iHgt, float *pfZoom)
{
	// get optimal font for given control size
	CStdFont *pUseFont;
	if (iHgt <= BookSmallFont.GetLineHeight()) pUseFont = &BookSmallFont;
	else if (iHgt <= BookFont.GetLineHeight()) pUseFont = &BookFont;
	else if (iHgt <= BookFontCapt.GetLineHeight()) pUseFont = &BookFontCapt;
	else pUseFont = &BookFontTitle;
	// determine zoom
	if (pfZoom)
	{
		int32_t iLineHgt = pUseFont->GetLineHeight();
		if (iLineHgt)
			*pfZoom = static_cast<float>(iHgt) / static_cast<float>(iLineHgt);
		else
			*pfZoom = 1.0f; // error
	}
	return *pUseFont;
}

/* Startup dialogs */

static constexpr int32_t RailMargin{8};

C4StartupDlg::C4StartupDlg(const char *const szTitle) : C4GUI::FullscreenDialog(nullptr, nullptr)
{
	// Only now the margins of this class are used.
	UpdateOwnPos();
	SetTitle(szTitle);
	const int32_t top{std::max(RailMargin, SafeInsets.Top)};
	AddElement(new C4StartupRail(C4Rect(std::max(RailMargin, SafeInsets.Left) - GetMarginLeft(), top - GetMarginTop(), C4StartupRail::GetWidth(),
		rcBounds.Hgt - top - std::max(RailMargin, SafeInsets.Bottom))));
}

void C4StartupDlg::DrawElement(C4FacetEx &cgo)
{
	// The picture behind the menu stays the same on all screens. It is darker here than on the
	// home screen, because there is more to read.
	C4GUI::MenuDesign::DrawBox(cgo.Surface, cgo.TargetX, cgo.TargetY, rcBounds.Wdt, rcBounds.Hgt, 0x90101820);
}

int32_t C4StartupDlg::GetMarginLeft() { return std::max(RailMargin, SafeInsets.Left) + C4StartupRail::GetWidth() + std::max<int32_t>(iDlgMarginX, 12); }
int32_t C4StartupDlg::GetMarginRight() { return std::max<int32_t>({iDlgMarginX, 12, SafeInsets.Right}); }
int32_t C4StartupDlg::GetMarginBottom() { return std::max<int32_t>(C4GUI::MenuDesign::IsCompact() ? 8 : std::max<int32_t>(iDlgMarginY, 12), SafeInsets.Bottom); }

// statics
C4Startup::DialogID C4Startup::eLastDlgID = C4Startup::SDID_Main;

// startup singleton instance
C4Startup *C4Startup::pInstance = nullptr;

C4Startup::C4Startup() : fInStartup(false), fAborted(false), pLastDlg(nullptr), pCurrDlg(nullptr)
{
	// must be single!
	assert(!pInstance);
	pInstance = this;
}

C4Startup::~C4Startup()
{
	pInstance = nullptr;
	if (Game.pGUI)
	{
		delete pLastDlg;
		delete pCurrDlg;
	}
}

void C4Startup::Start()
{
	assert(fInStartup);
	// flag game start
	fAborted = false;
	fInStartup = false;
	fLastDlgWasBack = false;
}

void C4Startup::Exit()
{
	assert(fInStartup);
	// flag game start
	fAborted = true;
	fInStartup = false;
}

C4Startup::DialogID C4Startup::GetSection()
{
	return eLastDlgID == SDID_ScenSelNetwork ? SDID_NetJoin : eLastDlgID;
}

bool C4Startup::RebuildDialog()
{
	if (!pCurrDlg || !pCurrDlg->CanLeave()) return false;
	const bool backToMain{fBackToMain};
	const std::int32_t page{pCurrDlg->GetPage()};
	C4StartupDlg *const dlg{SwitchDialog(eCurrDlgID, false)};
	if (!dlg) return false;
	dlg->SetPage(page);
	fBackToMain = backToMain;
	return true;
}

void C4Startup::Navigate(const DialogID eToDlg)
{
	if (pCurrDlg && !pCurrDlg->CanLeave()) return;
	if (SwitchDialog(eToDlg)) fBackToMain = true;
}

C4StartupDlg *C4Startup::SwitchDialog(DialogID eToDlg, bool fFade)
{
	if (eToDlg == SDID_Back && fBackToMain) eToDlg = SDID_Main;
	fBackToMain = false;
	// can't go back twice, because dialog is not remembered: Always go back to main in this case
	if (eToDlg == SDID_Back && (fLastDlgWasBack || !pLastDlg)) eToDlg = SDID_Main;
	fLastDlgWasBack = false;
	// create new dialog
	C4StartupDlg *pToDlg = nullptr;
	switch (eToDlg)
	{
	case SDID_Main:
		pToDlg = new C4StartupMainDlg();
		break;
	case SDID_ScenSel:
		pToDlg = new C4StartupScenSelDlg(false);
		break;
	case SDID_ScenSelNetwork:
		pToDlg = new C4StartupScenSelDlg(true);
		break;
	case SDID_NetJoin:
		pToDlg = new C4StartupNetDlg();
		break;
	case SDID_Options:
		pToDlg = new C4StartupOptionsDlg();
		break;
	case SDID_About:
		pToDlg = new C4StartupAboutDlg();
		break;
	case SDID_PlrSel:
		pToDlg = new C4StartupPlrSelDlg();
		break;
	case SDID_Back:
		pToDlg = pLastDlg;
		fLastDlgWasBack = true;
		break;
	};
	assert(pToDlg);
	if (!pToDlg) return nullptr;
	ePrevDlgID = std::exchange(eCurrDlgID, eToDlg == SDID_Back ? ePrevDlgID : eToDlg);
	if (pToDlg != pLastDlg)
	{
		// remember current position
		eLastDlgID = eToDlg;
		// kill any old dialog
		delete pLastDlg;
	}
	// retain current dialog as last, so it can fade out and may be used later
	if ((pLastDlg = pCurrDlg))
	{
		if (fFade)
		{
			if (!pLastDlg->IsShown()) pLastDlg->Show(Game.pGUI, false);
			pLastDlg->FadeOut(true);
		}
		else
		{
			delete pLastDlg;
			pLastDlg = nullptr;
		}
	}
	// Okay; now using this dialog
	pCurrDlg = pToDlg;
	// fade in new dlg
	if (fFade)
	{
		if (!pToDlg->FadeIn(Game.pGUI))
		{
			delete pToDlg; pCurrDlg = nullptr;
			return nullptr;
		}
	}
	else
	{
		if (!pToDlg->Show(Game.pGUI, true))
		{
			delete pToDlg; pCurrDlg = nullptr;
			return nullptr;
		}
	}
	return pToDlg;
}

bool C4Startup::DoStartup()
{
	assert(!fInStartup);
	assert(Game.pGUI);
	// now in startup!
	fInStartup = true;
	fLastDlgWasBack = false;

	// Play some music!
	Application.MusicSystem->PlayFrontendMusic();

	// clear any previous
	delete pLastDlg; pLastDlg = nullptr;
	delete pCurrDlg; pCurrDlg = nullptr;

	// start with the last dlg that was shown - at first startup main dialog
	if (!SwitchDialog(eLastDlgID)) return false;

	// show error dlg if restart
	if (const std::string fatalError{Application.LogSystem.GetFatalErrorString()}; Game.fQuitWithError || !fatalError.empty())
	{
		Game.fQuitWithError = false;
		// preferred: Show fatal error
		if (!fatalError.empty())
		{
			Application.LogSystem.ClearRingbuffer();
			Game.pGUI->ShowMessage(fatalError.c_str(), LoadResStr(C4ResStrTableKey::IDS_DLG_LOG), C4GUI::Ico_Error);
		}
		else
		{
			if (const auto logEntries = Application.LogSystem.GetRingbufferLogEntries(); !logEntries.empty())
			{
				std::string logEntriesString;
				for (const auto &error : logEntries)
				{
					if (!logEntriesString.empty())
					{
						logEntriesString += '|';
					}

					logEntriesString += error;
				}

				Game.pGUI->ShowRemoveDlg(new C4GUI::InfoDialog(LoadResStr(C4ResStrTableKey::IDS_DLG_LOG), 10, StdStrBuf{logEntriesString.c_str(), logEntriesString.size(), false}));
			}
			else
			{
				Game.pGUI->ShowMessage("(no error)", LoadResStr(C4ResStrTableKey::IDS_DLG_LOG), C4GUI::Ico_Error);
			}
		}
		Application.LogSystem.ResetFatalErrors();
	}

	// while state startup: keep looping
	while (fInStartup && Game.pGUI && !pCurrDlg->IsAborted())
		if (Application.HandleMessage() == HR_Failure) return false;

	// check whether startup was aborted; first checking Game.pGUI
	// (because an external call to Game.Clear() would invalidate dialogs)
	if (!Game.pGUI) return false;
	delete pLastDlg; pLastDlg = nullptr;
	if (pCurrDlg)
	{
		// deinit last shown dlg
		if (pCurrDlg->IsAborted())
		{
			// force abort flag if dlg abort done by user
			fAborted = true;
		}
		else if (pCurrDlg->IsShown())
		{
			pCurrDlg->Close(true);
		}
		delete pCurrDlg;
		pCurrDlg = nullptr;
	}

	// now no more in startup!
	fInStartup = false;

	// after startup: cleanup
	if (Game.pGUI) Game.pGUI->CloseAllDialogs(true);

	// reinit keyboard to reflect any config changes that might have been done
	// this is a good time to do it, because no GUI dialogs are opened
	if (Game.pGUI) if (!Game.InitKeyboard()) LogFatal(C4ResStrTableKey::IDS_ERR_NOKEYBOARD);

	// all okay; return whether startup finished with a game start selection
	return !fAborted;
}

C4Startup *C4Startup::EnsureLoaded()
{
	// create and load startup data if not done yet
	assert(Game.pGUI);
	if (!pInstance)
	{
		Game.SetInitProgress(40);
		C4Startup *pStartup = new C4Startup();
		// load startup specific gfx
		if (!pStartup->Graphics.Init())
		{
			LogFatal(C4ResStrTableKey::IDS_ERR_NOGFXSYS); delete pStartup; return nullptr;
		}
	}
	return pInstance;
}

void C4Startup::Unload()
{
	// make sure startup data is destroyed
	delete pInstance; pInstance = nullptr;
}

bool C4Startup::Execute()
{
	// ensure gfx are loaded
	C4Startup *pStartup = EnsureLoaded();
	if (!pStartup) return false;
	// exec it
	bool fResult = pStartup->DoStartup();
	return fResult;
}

bool C4Startup::SetStartScreen(const char *szScreen)
{
	// set dialog ID to be shown to specified value
	if (SEqualNoCase(szScreen, "main"))
		eLastDlgID = SDID_Main;
	if (SEqualNoCase(szScreen, "scen"))
		eLastDlgID = SDID_ScenSel;
	if (SEqualNoCase(szScreen, "netscen"))
		eLastDlgID = SDID_ScenSelNetwork;
	else if (SEqualNoCase(szScreen, "net"))
		eLastDlgID = SDID_NetJoin;
	else if (SEqualNoCase(szScreen, "options"))
		eLastDlgID = SDID_Options;
	else if (SEqualNoCase(szScreen, "plrsel"))
		eLastDlgID = SDID_PlrSel;
	else if (SEqualNoCase(szScreen, "about"))
		eLastDlgID = SDID_About;
	else return false;
	return true;
}

std::vector<C4Startup::ReleaseNote> C4Startup::GetReleaseNotes()
{
	// The versions are separated by empty lines. The first line of each is its title.
	std::vector<ReleaseNote> result;
	std::string_view notes{LoadResStr(C4ResStrTableKey::IDS_MSG_RELEASENOTES)};
	while (!notes.empty())
	{
		const std::size_t end{notes.find("||")};
		const std::string_view note{notes.substr(0, end)};
		notes.remove_prefix(end == std::string_view::npos ? notes.size() : end + 2);
		const std::size_t titleEnd{note.find('|')};
		if (note.empty()) continue;
		result.push_back({std::string{note.substr(0, titleEnd)}, std::string{titleEnd == std::string_view::npos ? std::string_view{} : note.substr(titleEnd + 1)}});
	}
	return result;
}

void C4Startup::ShowReleaseNotes(C4GUI::Screen &screen)
{
	// Only this version. The others are in the settings.
	const auto notes = GetReleaseNotes();
	if (notes.empty()) return;
	const std::string text{notes.front().Title + "| |" + notes.front().Text};
	screen.ShowRemoveDlg(new C4GUI::InfoDialog{LoadResStr(C4ResStrTableKey::IDS_DLG_RELEASENOTES), 12, StdStrBuf{text.c_str()}});
}

void C4Startup::ShowReleaseNotesIfNeeded(C4GUI::Screen &screen)
{
	if (Config.General.LastReleaseNotesVersion == C4RELEASE) return;
	Config.General.LastReleaseNotesVersion = C4RELEASE;
	Config.Save();
	ShowReleaseNotes(screen);
}
