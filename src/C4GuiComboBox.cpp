/*
 * LegacyClonk
 *
 * Copyright (c) RedWolf Design
 * Copyright (c) 2001, Sven2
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

// generic user interface
// dropdown box
// implemented via context menu

#include "C4GuiComboBox.h"
#include "C4GuiResource.h"
#include <C4Gui.h>
#include <C4FacetEx.h>
#include <C4Wrappers.h>
#include <C4MouseControl.h>

#include <StdWindow.h>

namespace C4GUI
{

// ComboBox_FillCB

void ComboBox_FillCB::AddEntry(const char *szText, int32_t id, const char *desc)
{
	if (!szText) szText = "";
	typedef C4GUI::CBMenuHandlerEx<ComboBox, ComboBox::ComboMenuCBStruct> Handler;
	Handler *pHandler = new Handler(pCombo, &ComboBox::OnCtxComboSelect);
	pHandler->SetExtra(ComboBox::ComboMenuCBStruct(szText, id));
	pDrop->AddItem(szText, desc ? desc : LoadResStr(C4ResStrTableKey::IDS_MSG_SELECT, szText).c_str(), Ico_Empty, pHandler);
}

bool ComboBox_FillCB::FindEntry(const char *szText)
{
	// check for entry with same name
	ContextMenu::Entry *pEntry; int32_t idx = 0;
	while ((pEntry = pDrop->GetIndexedEntry(idx++))) if (SEqual(pEntry->GetText(), szText)) return true;
	return false;
}

void ComboBox_FillCB::ClearEntries()
{
	pDrop->Clear();
}

// ComboBox

ComboBox::ComboBox(const C4Rect &rtBounds) :
	Control(rtBounds), iOpenMenu(0), pFillCallback(nullptr), fReadOnly(false), fSimple(false), fMouseOver(false),
	pUseFont(nullptr), dwFontClr(C4GUI_ComboFontClr), dwBGClr(C4GUI_StandardBGColor), dwBorderClr(0), pFctSideArrow(nullptr)
{
	*Text = 0;
	// key callbacks - lots of possibilities to get the dropdown
	C4CustomKey::CodeList cbKeys;
	cbKeys.push_back(C4KeyCodeEx(K_DOWN));
	cbKeys.push_back(C4KeyCodeEx(K_SPACE));
	cbKeys.push_back(C4KeyCodeEx(K_DOWN, KEYS_Alt));
	cbKeys.push_back(C4KeyCodeEx(K_SPACE, KEYS_Alt));
	if (Config.Controls.GamepadGuiControl)
	{
		cbKeys.push_back(C4KeyCodeEx(KEY_Gamepad(0, KEY_JOY_AnyLowButton)));
		cbKeys.push_back(C4KeyCodeEx(KEY_Gamepad(0, KEY_JOY_Down)));
	}
	pKeyOpenCombo = new C4KeyBinding(cbKeys, "GUIComboOpen", KEYSCOPE_Gui,
		new ControlKeyCB<ComboBox>(*this, &ComboBox::KeyDropDown), C4CustomKey::PRIO_Ctrl);
	cbKeys.clear();
	cbKeys.push_back(C4KeyCodeEx(K_ESCAPE));
	if (Config.Controls.GamepadGuiControl)
	{
		cbKeys.push_back(C4KeyCodeEx(KEY_Gamepad(0, KEY_JOY_AnyHighButton)));
	}
	pKeyCloseCombo = new C4KeyBinding(cbKeys, "GUIComboClose", KEYSCOPE_Gui,
		new ControlKeyCB<ComboBox>(*this, &ComboBox::KeyAbortDropDown), C4CustomKey::PRIO_Ctrl);
}

ComboBox::~ComboBox()
{
	delete pKeyCloseCombo;
	delete pKeyOpenCombo;
	delete pFillCallback;
}

void ComboBox::SetComboCB(ComboBox_FillCB *pNewFillCallback)
{
	delete pFillCallback;
	pFillCallback = pNewFillCallback;
}

bool ComboBox::DoDropdown()
{
	// not if readonly
	if (fReadOnly) return false;
	// get dropdown pos
	int32_t iX = 0;
	int32_t iY = rcBounds.Hgt;
	// do dropdown
	Screen *pScreen = GetScreen();
	if (!pScreen) return false;
	// item list as context menu
	if (!pFillCallback) return false;
	ContextMenu *pNewMenu = new C4GUI::ContextMenu();
	// init with minimum size
	pNewMenu->GetBounds().Wdt = (std::max)(rcBounds.Wdt, pNewMenu->GetBounds().Wdt);
	// fill with items
	pFillCallback->FillDropDown(this, pNewMenu);
	// open it on screen
	pScreen->DoContext(pNewMenu, this, iX, iY);
	// store menu
	iOpenMenu = pNewMenu->GetMenuIndex();
	// done, success
	return true;
}

bool ComboBox::AbortDropdown(bool fByUser)
{
	// recheck open menu
	Screen *pScr = GetScreen();
	if (!pScr || (iOpenMenu != pScr->GetLastContextMenuIndex())) iOpenMenu = 0;
	if (!iOpenMenu) return false;
	// abort it
	pScr->AbortContext(fByUser);
	return true;
}

void ComboBox::DrawElement(C4FacetEx &cgo)
{
	CStdFont &font = pUseFont ? *pUseFont : GetRes()->TextFont;
	// recheck open menu
	Screen *pScr = GetScreen();
	if (!pScr || (iOpenMenu != pScr->GetContextMenuIndex())) iOpenMenu = 0;
	const int32_t x0 = cgo.TargetX + rcBounds.x, y0 = cgo.TargetY + rcBounds.y;
	int32_t room = rcBounds.Wdt - 2 * MenuDesign::FieldPadding;
	if (!fReadOnly)
	{
		MenuDesign::DrawInset(cgo.Surface, x0, y0, rcBounds.Wdt, rcBounds.Hgt, iOpenMenu ? MenuDesign::Selection : MenuDesign::ButtonSecondary,
			HasDrawFocus() || iOpenMenu || fMouseOver ? MenuDesign::Accent : MenuDesign::Stroke, std::min(10.0f, rcBounds.Hgt / 3.0f));
		MenuDesign::DrawArrowDown(cgo.Surface, x0 + rcBounds.Wdt - MenuDesign::FieldPadding - 6.0f, y0 + rcBounds.Hgt / 2.0f, 5.0f, 6.0f, MenuDesign::Accent);
		room -= 18;
	}
	if (*Text && room > 0)
	{
		const float zoom = std::clamp(static_cast<float>(room) / std::max(font.GetTextWidth(Text, true), 1), 0.7f, 1.0f);
		int clx1, cly1, clx2, cly2;
		lpDDraw->GetPrimaryClipper(clx1, cly1, clx2, cly2);
		lpDDraw->SubPrimaryClipper(x0, y0, x0 + MenuDesign::FieldPadding + room, y0 + rcBounds.Hgt - 1);
		lpDDraw->TextOut(Text, font, zoom, cgo.Surface, x0 + MenuDesign::FieldPadding, y0 + static_cast<int>((rcBounds.Hgt - font.GetLineHeight() * zoom) / 2), MenuDesign::TextColor(dwFontClr), ALeft);
		lpDDraw->SetPrimaryClipper(clx1, cly1, clx2, cly2);
	}
}

void ComboBox::MouseInput(CMouse &rMouse, int32_t iButton, int32_t iX, int32_t iY, uint32_t dwKeyParam)
{
	// left-click activates menu
	if (!fReadOnly) if (iButton == C4MC_Button_LeftDown)
	{
		// recheck open menu
		Screen *pScr = GetScreen();
		if (!pScr || (iOpenMenu != pScr->GetLastContextMenuIndex())) iOpenMenu = 0;
		if (iOpenMenu)
			// left-click with combo down: abort has been done by screen; ignore
			return;
		else
			// otherwise, open it
			if (DoDropdown()) return;
	}
	// inherited
	Control::MouseInput(rMouse, iButton, iX, iY, dwKeyParam);
}

void ComboBox::MouseEnter(CMouse &rMouse)
{
	fMouseOver = true;
	Control::MouseEnter(rMouse);
}

void ComboBox::MouseLeave(CMouse &rMouse)
{
	fMouseOver = false;
	Control::MouseLeave(rMouse);
}

int32_t ComboBox::GetDefaultHeight()
{
	return std::max<int32_t>(GetRes()->TextFont.GetLineHeight() + 4, C4GUI_FieldHgt);
}

void ComboBox::SetText(const char *szToText)
{
	if (szToText) SCopy(szToText, Text, C4MaxTitle); else *Text = 0;
}

void ComboBox::OnCtxComboSelect(C4GUI::Element *pListItem, const ComboMenuCBStruct &rNewSel)
{
	// ignore in readonly
	if (fReadOnly) return;
	// do callback
	if (!pFillCallback || !pFillCallback->OnComboSelChange(this, rNewSel.id))
		// callback didn't process: default behaviour
		SetText(rNewSel.sText.getData());
	// don't do anything else, because this might be deleted
}

} // namespace C4GUI
