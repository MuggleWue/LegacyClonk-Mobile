/*
 * LegacyClonk
 *
 * Copyright (c) RedWolf Design
 * Copyright (c) 2005, Sven2
 * Copyright (c) 2017-2023, The LegacyClonk Team and contributors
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

#pragma once

#include <string>
#include <vector>

#include "C4Gui.h"
#include "C4GuiDialogs.h"

#define C4CFN_StartupBackgroundMain "LoaderGoldmine1"

// special colors for startup designs
const int32_t C4StartupFontClr         = 0xff000000,
              C4StartupFontClrDisabled = 0xff7f7f7f,
              C4StartupEditBGColor     = 0xff000000,
              C4StartupEditBorderColor = 0x00a4947a,
              C4StartupBtnFontClr      = 0xff202020,
              C4StartupBtnBorderColor1 = 0x00ccc3b4,
              C4StartupBtnBorderColor2 = 0x0094846a;

// graphics needed only by startup
class C4StartupGraphics
{
private:
	bool LoadFile(C4FacetExID &rToFct, const char *szFilename);

public:
	// backgrounds
	C4FacetExID fctScenSelBG; // for scenario selection screen
	C4FacetExID fctPlrSelBG;  // for player selection screen
	C4FacetExID fctPlrPropBG; // for player property subpage
	C4FacetExID fctNetBG;     // for network screen
	C4FacetExID fctAboutBG;   // for about screen

	// big buttons used in main menu
	C4FacetExID fctMainButtons, fctMainButtonsDown;
	C4GUI::DynBarFacet barMainButtons, barMainButtonsDown;

	// scroll bars in book
	C4FacetExID fctBookScroll;
	C4GUI::ScrollBarFacets sfctBookScroll, sfctBookScrollR, sfctBookScrollG, sfctBookScrollB;

	// color preview
	C4FacetExID fctCrew, fctCrewClr; // ColorByOwner-surface of fctCrew

	// scenario selection: Scenario and folder icons
	C4FacetExID fctScenSelIcons;
	// scenario selection: Sharp versions of the standard icons and of those of the rounds of the game content
	C4FacetExSurface fctScenePictures;
	struct ScenePicture { std::string scenario; std::size_t icon; }; // "Folder.c4f/Scenario.c4s" and the number of its picture
	std::vector<ScenePicture> scenePictures;
	// scenario selection: Title overlay
	C4FacetExID fctScenSelTitleOverlay;
	C4GUI::OverlayFrameSpec scenSelTitleOverlayFrame;
	// scenario selection and player selection book fonts
	CStdFont BookFontCapt, BookFont, BookFontTitle, BookSmallFont;

	// context button for combo boxes on white
	C4FacetExID fctContext;

	// player selection: player property control type buttons
	C4FacetExID fctPlrCtrlType;

	// options dlg gfx
	C4FacetExID fctOptionsDlgPaper, fctOptionsIcons, fctOptionsTabClip;

	// net dlg gfx
	C4FacetExID fctNetGetRef;

	bool Init();
	bool InitFonts();
	void LoadScenePictures();
	C4Facet GetScenePicture(std::size_t index) const;

	// The picture of a round of the game content. Returns an empty facet for others.
	C4Facet GetScenePicture(const char *scenarioFilename) const;
	// Large picture of a round or a folder of the game; false if the app has none
	bool LoadRoundPicture(C4FacetExSurface &target, const char *filename) const;
	// For rounds without a picture of their own, by the number in their Scenario.txt
	C4Facet GetScenarioIcon(int32_t icon) const;

	CStdFont &GetBlackFontByHeight(int32_t iHgt, float *pfZoom); // get optimal font for given control size
};

// base class for all startup dialogs
class C4StartupDlg : public C4GUI::FullscreenDialog
{
public:
	C4StartupDlg(const char *szTitle);

	virtual bool CanLeave() { return true; } // whether the navigation rail may switch to another screen now
	// Which part of the screen is shown, so that it can be built again
	virtual std::int32_t GetPage() { return 0; }
	virtual void SetPage(std::int32_t page) {}

protected:
	void DrawElement(C4FacetEx &cgo) override;
	// The navigation rail is left of the client area.
	int32_t GetMarginLeft() override;
	int32_t GetMarginRight() override;
	int32_t GetMarginBottom() override;
};

class C4Startup
{
public:
	C4Startup();
	~C4Startup();

public:
	C4StartupGraphics Graphics;

	enum DialogID { SDID_Main = 0, SDID_ScenSel, SDID_ScenSelNetwork, SDID_NetJoin, SDID_Options, SDID_About, SDID_PlrSel, SDID_Back };

private:
	bool fInStartup, fAborted, fLastDlgWasBack;
	bool fBackToMain{false}; // the current screen was chosen from the navigation rail
	static C4Startup *pInstance; // singleton instance
	static DialogID eLastDlgID;

	DialogID eCurrDlgID{SDID_Main}, ePrevDlgID{SDID_Main}; // of pCurrDlg and pLastDlg
	C4StartupDlg *pLastDlg, *pCurrDlg; // startup dlg that is currently shown, and dialog that was last shown

protected:
	// break modal loop and...
	void Start(); // ...start game
	void Exit();  // ...quit to system

	bool DoStartup(); // run main dlg
	class C4StartupDlg *SwitchDialog(DialogID eToDlg, bool fFade = true); // do transition to another dialog

	friend class C4StartupMainDlg;
	friend class C4StartupNetDlg;
	friend class C4StartupScenSelDlg;
	friend class C4StartupOptionsDlg;
	friend class C4StartupAboutDlg;
	friend class C4StartupPlrSelDlg;

public:
	static C4Startup *EnsureLoaded(); // create and load startup data if not done yet
	static void Unload(); // make sure startup data is destroyed
	static bool Execute(); // run startup - return false if game is to be closed
	static bool SetStartScreen(const char *szScreen); // set screen that is shown first by case insensitive identifier

	struct ReleaseNote { std::string Title, Text; };
	static std::vector<ReleaseNote> GetReleaseNotes(); // of all versions, the newest one first
	static void ShowReleaseNotes(C4GUI::Screen &screen);
	static void ShowReleaseNotesIfNeeded(C4GUI::Screen &screen); // at the first start of a version

	static DialogID GetCurrentID() { return eLastDlgID; }
	static DialogID GetSection(); // entry of the navigation rail the current screen belongs to
	bool RebuildDialog(); // for a new size of the display. Returns false if that is not possible now.
	void Navigate(DialogID eToDlg); // switch to one of the main screens; going back leads to the home screen then

	bool IsCurrentDialog(const C4GUI::Dialog *dialog) const { return dialog && dialog == pCurrDlg; }
	static bool IsOpen() { return pInstance && pInstance->fInStartup; }
	static C4Startup *Get() { assert(pInstance); return pInstance; }
};
