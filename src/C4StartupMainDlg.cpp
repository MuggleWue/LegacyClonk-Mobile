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

// Startup screen for non-parameterized engine start (stub)

#include "C4GuiResource.h"
#include <C4StartupMainDlg.h>
#include <C4UpdateDlg.h>
#include <C4Version.h>

#include <C4StartupNetDlg.h>
#include <C4StartupScenSelDlg.h>
#include <C4StartupOptionsDlg.h>
#include <C4StartupAboutDlg.h>
#include <C4StartupPlrSelDlg.h>
#include <C4Startup.h>
#include "C4StartupRail.h"
#include <C4Game.h>
#include <C4Log.h>
#include "C4TextEncoding.h"

#include <algorithm>
#include <array>
#include <format>

C4StartupMainDlg::C4StartupMainDlg() : C4StartupDlg(nullptr) // create w/o title; it is drawn in custom draw proc
{
	fFirstShown = true;
	const C4Rect rcClient{GetClientRect()};
	const int32_t gap{C4GUI::MenuDesign::IsCompact() ? 10 : 16};
	const int32_t chipHgt{C4GUI::MenuDesign::TouchTargetHeight(38)};

	// Logo at the top left, selected players at the top right. The screen has no title, so the
	// room for it is used, too.
	const int32_t top{8 + SafeInsets.Top - GetMarginTop()};
	const C4Facet &logo{Game.GraphicsResource.fctLogo};
	const float logoScale{std::min({1.0f, (rcClient.Wdt / 2.0f - gap) / std::max(logo.Wdt, 1), std::max(chipHgt, rcBounds.Hgt / 6) / static_cast<float>(std::max(logo.Hgt, 1))})};
	rcLogo = {GetMarginLeft(), 8 + SafeInsets.Top, static_cast<int32_t>(logo.Wdt * logoScale), static_cast<int32_t>(logo.Hgt * logoScale)};
	rcPlayers = {rcClient.Wdt / 2, top + std::max((rcLogo.Hgt - chipHgt) / 2, 0), rcClient.Wdt / 2, chipHgt};
	AddElement(pPlayersChip = new C4StartupChip{StartupSymbol::Players, "", rcPlayers, [] { C4Startup::Get()->Navigate(C4Startup::SDID_PlrSel); }});
	pPlayersChip->SetToolTip(LoadResStr(C4ResStrTableKey::IDS_DLGTIP_SELECTEDPLAYERS));

	// What most players come for, as large cards
	const int32_t cardsTop{top + std::max(rcLogo.Hgt, chipHgt) + gap}, cardsRoom{rcClient.Hgt - chipHgt - gap - cardsTop};
	const int32_t cardHgt{std::min<int32_t>(cardsRoom, 360)}, cardWdt{(rcClient.Wdt - 3 * gap) / 4};
	int32_t cardX{0};
	const auto addCard = [&](const StartupSymbol::Type symbol, const char *const title, const char *const description, std::function<void()> action, const bool primary = false)
	{
		auto *const card = new C4StartupCard{symbol, title, description, {cardX, cardsTop + (cardsRoom - cardHgt) / 2, cardWdt, cardHgt}, std::move(action), primary};
		AddElement(card);
		cardX += cardWdt + gap;
		return card;
	};
	const std::array cards{
		addCard(StartupSymbol::Play, LoadResStr(C4ResStrTableKey::IDS_BTN_LOCALGAME), LoadResStr(C4ResStrTableKey::IDS_NAV_PLAY_DESC), [] { C4Startup::Get()->Navigate(C4Startup::SDID_ScenSel); }, true),
		addCard(StartupSymbol::Learn, LoadResStr(C4ResStrTableKey::IDS_NAV_LEARN), LoadResStr(C4ResStrTableKey::IDS_NAV_LEARN_DESC), [this] { OnLearnBtn(); }),
		addCard(StartupSymbol::Network, LoadResStr(C4ResStrTableKey::IDS_BTN_NETWORKGAME), LoadResStrChoice(C4ConfigNetwork::InternetGames, C4ResStrTableKey::IDS_NAV_NETWORK_DESC, C4ResStrTableKey::IDS_NAV_NETWORK_LOCAL_DESC), [] { C4Startup::Get()->Navigate(C4Startup::SDID_NetJoin); }),
		addCard(StartupSymbol::Book, LoadResStr(C4ResStrTableKey::IDS_DLG_HELP), LoadResStr(C4ResStrTableKey::IDS_NAV_HELP_DESC), [] { })
	};
	pStartButton = cards.front();
	// titles of the same size, so that the widest one fits
	const auto widest = std::ranges::max(cards, {}, [](const C4StartupCard *const card) { return C4GUI::GetRes()->CaptionFont.GetTextWidth(card->GetText(), true); });
	for (C4StartupCard *const card : cards) card->SetWidestTitle(widest->GetText());

	// Less important actions at the bottom
	int32_t chipX{rcClient.Wdt};
	const auto addChip = [&](const StartupSymbol::Type symbol, const char *const text, std::function<void()> action)
	{
		const int32_t wdt{C4StartupChip::GetNeededWidth(text, chipHgt)};
		chipX -= wdt;
		AddElement(new C4StartupChip{symbol, text, {chipX, rcClient.Hgt - chipHgt, wdt, chipHgt}, std::move(action)});
		chipX -= gap;
	};
#if !defined(LC_PLATFORM_IOS) && !defined(LC_PREVIEW_IOS) // players leave apps with the home gesture; Apple does not accept a button for it
	addChip(StartupSymbol::Exit, LoadResStr(C4ResStrTableKey::IDS_DLG_EXIT), [] { C4Startup::Get()->Exit(); });
#endif
	addChip(StartupSymbol::Notes, LoadResStr(C4ResStrTableKey::IDS_DLG_RELEASENOTES), [] { });

	UpdateParticipants();
	pPlayersChip->SetContextHandler(new C4GUI::CBContextHandler<C4StartupMainDlg>(this, &C4StartupMainDlg::OnPlayerSelContext));
	// key bindings
	C4CustomKey::CodeList keys;
	keys.push_back(C4KeyCodeEx(K_DOWN)); keys.push_back(C4KeyCodeEx(K_RIGHT));
	if (Config.Controls.GamepadGuiControl)
	{
		keys.push_back(C4KeyCodeEx(KEY_Gamepad(0, KEY_JOY_Down))); // right will be done by Dialog already
	}
	pKeyDown = new C4KeyBinding(keys, "StartupMainCtrlNext", KEYSCOPE_Gui,
		new C4GUI::DlgKeyCBEx<C4StartupMainDlg, bool>(*this, false, &C4StartupMainDlg::KeyAdvanceFocus), C4CustomKey::PRIO_CtrlOverride);
	keys.clear(); keys.push_back(C4KeyCodeEx(K_UP)); keys.push_back(C4KeyCodeEx(K_LEFT));
	if (Config.Controls.GamepadGuiControl)
	{
		keys.push_back(C4KeyCodeEx(KEY_Gamepad(0, KEY_JOY_Up))); // left will be done by Dialog already
	}
	pKeyUp = new C4KeyBinding(keys, "StartupMainCtrlPrev", KEYSCOPE_Gui,
		new C4GUI::DlgKeyCBEx<C4StartupMainDlg, bool>(*this, true, &C4StartupMainDlg::KeyAdvanceFocus), C4CustomKey::PRIO_CtrlOverride);
	keys.clear(); keys.push_back(C4KeyCodeEx(K_RETURN));
	pKeyEnter = new C4KeyBinding(keys, "StartupMainOK", KEYSCOPE_Gui,
		new C4GUI::DlgKeyCB<C4StartupMainDlg>(*this, &C4StartupMainDlg::KeyEnterDown, &C4StartupMainDlg::KeyEnterUp), C4CustomKey::PRIO_CtrlOverride);
	keys.clear(); keys.push_back(C4KeyCodeEx(K_F6));
	pKeyEditor = new C4KeyBinding(keys, "StartupMainEditor", KEYSCOPE_Gui,
		new C4GUI::DlgKeyCB<C4StartupMainDlg>(*this, &C4StartupMainDlg::SwitchToEditor), C4CustomKey::PRIO_CtrlOverride);
}

C4StartupMainDlg::~C4StartupMainDlg()
{
	delete pKeyEnter;
	delete pKeyUp;
	delete pKeyDown;
	delete pKeyEditor;
}

void C4StartupMainDlg::DrawElement(C4FacetEx &cgo)
{
	// inherited
	typedef C4GUI::FullscreenDialog Base;
	Base::DrawElement(cgo);
	Game.GraphicsResource.fctLogo.DrawX(cgo.Surface, cgo.TargetX + rcLogo.x, cgo.TargetY + rcLogo.y, rcLogo.Wdt, rcLogo.Hgt);
	CStdFont &font{C4GUI::GetRes()->TextFont};
	lpDDraw->TextOut(LoadResStr(C4ResStrTableKey::IDS_DLG_VERSION, C4VERSION).c_str(), font, 0.85f, cgo.Surface, cgo.TargetX + GetMarginLeft() + 4,
		cgo.TargetY + rcBounds.Hgt - GetMarginBottom() - font.GetLineHeight() - 14, 0xd0ffffff, ALeft, true);
	CStdFont &trademarkFont{C4GUI::GetRes()->MiniFont};
	lpDDraw->TextOut(FANPROJECTTEXT "   " TRADEMARKTEXT, trademarkFont, 0.8f, cgo.Surface, cgo.TargetX + GetMarginLeft() + 4,
		cgo.TargetY + rcBounds.Hgt - GetMarginBottom() - 12, 0xa0ffffff, ALeft, true);
}

C4GUI::ContextMenu *C4StartupMainDlg::OnPlayerSelContext(C4GUI::Element *pBtn, int32_t iX, int32_t iY)
{
	// preliminary player selection via simple context menu
	C4GUI::ContextMenu *pCtx = new C4GUI::ContextMenu();
	pCtx->AddItem("Add", "Add participant", C4GUI::Ico_None, nullptr, new C4GUI::CBContextHandler<C4StartupMainDlg>(this, &C4StartupMainDlg::OnPlayerSelContextAdd));
	pCtx->AddItem("Remove", "Remove participant", C4GUI::Ico_None, nullptr, new C4GUI::CBContextHandler<C4StartupMainDlg>(this, &C4StartupMainDlg::OnPlayerSelContextRemove));
	return pCtx;
}

C4GUI::ContextMenu *C4StartupMainDlg::OnPlayerSelContextAdd(C4GUI::Element *pBtn, int32_t iX, int32_t iY)
{
	C4GUI::ContextMenu *pCtx = new C4GUI::ContextMenu();
	const char *szFn;
	const std::string searchPath{std::format("{}{}", +Config.General.ExePath, +Config.General.PlayerPath)};
	for (DirectoryIterator i(searchPath.c_str()); (szFn = *i); i++)
	{
		szFn = Config.AtExeRelativePath(szFn);
		if (*GetFilename(szFn) == '.') continue;
		if (!WildcardMatch(C4CFN_PlayerFiles, GetFilename(szFn))) continue;
		if (!SIsModule(Config.General.Participants, szFn, nullptr, false))
			pCtx->AddItem(TextEncodingConverter.SystemToClonk(GetFilenameOnly(szFn)).c_str(), "Let this player join in next game", C4GUI::Ico_Player,
				new C4GUI::CBMenuHandlerEx<C4StartupMainDlg, StdStrBuf>(this, &C4StartupMainDlg::OnPlayerSelContextAddPlr, StdStrBuf(szFn)), nullptr);
	}
	return pCtx;
}

C4GUI::ContextMenu *C4StartupMainDlg::OnPlayerSelContextRemove(C4GUI::Element *pBtn, int32_t iX, int32_t iY)
{
	C4GUI::ContextMenu *pCtx = new C4GUI::ContextMenu();
	char szPlayer[1024 + 1];
	for (int i = 0; SCopySegment(Config.General.Participants, i, szPlayer, ';', 1024, true); i++)
		if (*szPlayer)
			pCtx->AddItem(GetFilenameOnly(szPlayer), "Remove this player from participation list", C4GUI::Ico_Player, new C4GUI::CBMenuHandlerEx<C4StartupMainDlg, int>(this, &C4StartupMainDlg::OnPlayerSelContextRemovePlr, i), nullptr);
	return pCtx;
}

void C4StartupMainDlg::OnPlayerSelContextAddPlr(C4GUI::Element *pTarget, const StdStrBuf &rsFilename)
{
	SAddModule(Config.General.Participants, rsFilename.getData());
	UpdateParticipants();
}

void C4StartupMainDlg::OnPlayerSelContextRemovePlr(C4GUI::Element *pTarget, const int &iIndex)
{
	char szPlayer[1024 + 1];
	if (SCopySegment(Config.General.Participants, iIndex, szPlayer, ';', 1024, true))
		SRemoveModule(Config.General.Participants, szPlayer, false);
	UpdateParticipants();
}

void C4StartupMainDlg::UpdateParticipants()
{
	// First validate all participants (files must exist)
	StdStrBuf strPlayers, strPlayer; strPlayer.SetLength(1024 + 1);
	strPlayers.Copy(Config.General.Participants); *Config.General.Participants = 0;
	for (int i = 0; SCopySegment(strPlayers.getData(), i, strPlayer.getMData(), ';', 1024, true); i++)
	{
		const char *szPlayer = strPlayer.getData();
		if (!szPlayer || !*szPlayer) continue;
		if (!FileExists(szPlayer)) continue;
		if (!SEqualNoCase(GetExtension(szPlayer), "c4p")) continue; // additional sanity check to clear strange exe-path-only entries in player list?
		SAddModule(Config.General.Participants, szPlayer);
	}
	// Draw selected players - we are currently displaying the players stored in Config.General.Participants.
	// Existence of the player files is not validated and player filenames are displayed directly
	// (names are not loaded from the player core).
	strPlayers = LoadResStr(C4ResStrTableKey::IDS_DESC_PLRS);
	if (!Config.General.Participants[0])
		strPlayers.Append(LoadResStr(C4ResStrTableKey::IDS_DLG_NOPLAYERSSELECTED));
	else
		for (int i = 0; SCopySegment(Config.General.Participants, i, strPlayer.getMData(), ';', 1024, true); i++)
		{
			if (i > 0) strPlayers.Append(", ");
			strPlayers.Append(TextEncodingConverter.SystemToClonk(GetFilenameOnly(strPlayer.getData())).c_str());
		}
	// The button is as wide as the names, but starts right of the logo at the latest.
	const int32_t wdt{std::min<int32_t>(C4StartupChip::GetNeededWidth(strPlayers.getData(), rcPlayers.Hgt), rcPlayers.Wdt)};
	pPlayersChip->SetText(strPlayers.getData());
	pPlayersChip->SetBounds({rcPlayers.x + rcPlayers.Wdt - wdt, rcPlayers.y, wdt, rcPlayers.Hgt});
}

void C4StartupMainDlg::OnClosed(bool fOK)
{
	// if dlg got aborted (by user), quit startup
	// if it got closed with OK, the user pressed one of the buttons and dialog switching has been done already
	if (!fOK) C4Startup::Get()->Exit();
}



void C4StartupMainDlg::OnLearnBtn()
{
	// Show the tutorials
	C4Startup::Get()->Navigate(C4Startup::SDID_ScenSel);
}

bool C4StartupMainDlg::KeyEnterDown()
{
	// just execute selected button: Re-Send as space
	return Game.DoKeyboardInput(K_SPACE, KEYEV_Down, false, false, false, false, this);
}

bool C4StartupMainDlg::KeyEnterUp()
{
	// just execute selected button: Re-Send as space
	return Game.DoKeyboardInput(K_SPACE, KEYEV_Up, false, false, false, false, this);
}

void C4StartupMainDlg::OnShown()
{
	// Incoming update
	if (Application.IncomingUpdate)
	{
		C4UpdateDlg::ApplyUpdate(Application.IncomingUpdate.getData(), false, GetScreen());
		Application.IncomingUpdate.Clear();
	}
	// Manual update by command line or url
	if (Application.CheckForUpdates)
	{
		C4UpdateDlg::CheckForUpdates(GetScreen(), false);
		Application.CheckForUpdates = false;
	}
	// Automatic update
	else
	{
		if (Config.Network.AutomaticUpdate)
			C4UpdateDlg::CheckForUpdates(GetScreen(), true);
	}

	// first start evaluation
	if (Config.General.FirstStart)
	{
		Config.General.FirstStart = false;
	}
	// first thing that's needed is a new player, if there's none - independent of first start
	bool fHasPlayer = false;
	const char *szFn;
	const std::string searchPath{std::format("{}{}", +Config.General.ExePath, +Config.General.PlayerPath)};
	for (DirectoryIterator i(searchPath.c_str()); (szFn = *i); i++)
	{
		szFn = Config.AtExeRelativePath(szFn);
		if (*GetFilename(szFn) == '.') continue; // ignore ".", ".." and private files (".*")
		if (!WildcardMatch(C4CFN_PlayerFiles, GetFilename(szFn))) continue;
		fHasPlayer = true;
		break;
	}
	if (!fHasPlayer)
	{
		// no player created yet: Create one
		C4GUI::Dialog *pDlg;
		GetScreen()->ShowModalDlg(pDlg = new C4StartupPlrPropertiesDlg(nullptr, nullptr), true);
	}
	// make sure participants are updated after switching back from player selection
	UpdateParticipants();

	// First show
	if (fFirstShown)
	{
		// Set the focus to the start button (we might still not have the focus after the update-check sometimes... :/)
		SetFocus(pStartButton, false);
	}
	fFirstShown = false;
}

bool C4StartupMainDlg::SwitchToEditor()
{
#ifdef _WIN32
	// No editor executable available
	if (!FileExists(Config.AtExePath(C4CFN_Editor))) return false;
	// Flag editor launch
	Application.launchEditor = true;
	// Quit
	C4Startup::Get()->Exit();
#endif

	return true;
}
