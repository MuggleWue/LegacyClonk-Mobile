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

// generic user interface
// checkbox

#include "C4GuiResource.h"
#include <C4Gui.h>
#include <C4FacetEx.h>
#include <C4Wrappers.h>
#include <C4MouseControl.h>

#include <StdWindow.h>

namespace C4GUI
{

// CheckBox

CheckBox::CheckBox(const C4Rect &rtBounds, const std::string &caption, bool fChecked)
	: Control(rtBounds), fChecked(fChecked), fMouseOn(false), fEnabled(true), pFont(nullptr)
	, dwEnabledClr(C4GUI_CheckboxFontClr), dwDisabledClr(C4GUI_CheckboxDisabledFontClr), cHotkey(0)
{
	if (!caption.empty())
	{
		SetCaption(caption);
	}
	// key callbacks: Check/Uncheck on space and primary joy button
	C4CustomKey::CodeList Keys;
	Keys.push_back(C4KeyCodeEx(K_SPACE));
	if (Config.Controls.GamepadGuiControl)
	{
		Keys.push_back(C4KeyCodeEx(KEY_Gamepad(0, KEY_JOY_AnyLowButton)));
	}
	pKeyCheck = new C4KeyBinding(Keys, "GUICheckboxToggle", KEYSCOPE_Gui,
		new ControlKeyCB<CheckBox>(*this, &CheckBox::KeyCheck), C4CustomKey::PRIO_Ctrl);
	pCBHandler = nullptr;
}

CheckBox::~CheckBox()
{
	delete pKeyCheck;
	if (pCBHandler) pCBHandler->DeRef();
}

void CheckBox::UpdateOwnPos() {}

bool CheckBox::OnHotkey(char cHotkey)
{
	if (cHotkey != this->cHotkey) return false;
	ToggleCheck(true);
	return true;
}

void CheckBox::ToggleCheck(bool fByUser)
{
	// user can't toggle if disabled
	if (fByUser && !fEnabled) return;
	// sound
	if (fByUser) GUISound("ArrowHit");
	// toggle state
	fChecked = !fChecked;
	// callback (last call; may destroy element)
	if (pCBHandler) pCBHandler->DoCall(this);
}

void CheckBox::MouseInput(CMouse &rMouse, int32_t iButton, int32_t iX, int32_t iY, uint32_t dwKeyParam)
{
	if (fEnabled)
	{
		// set mouse-on flag depending on whether mouse is over box or label
		fMouseOn = Inside<int32_t>(iX, 0, rcBounds.Wdt) && Inside<int32_t>(iY, 0, rcBounds.Hgt);
		// left-click on box or label toggles it
		if (iButton == C4MC_Button_LeftUp && fMouseOn)
		{
			ToggleCheck(true);
			return;
		}
	}
	// not recognized; base call
	Control::MouseInput(rMouse, iButton, iX, iY, dwKeyParam);
}

void CheckBox::MouseEnter(CMouse &rMouse)
{
	Control::MouseEnter(rMouse);
}

void CheckBox::MouseLeave(CMouse &rMouse)
{
	fMouseOn = false;
	Control::MouseLeave(rMouse);
}

void CheckBox::DrawElement(C4FacetEx &cgo)
{
	const int x0 = rcBounds.x + cgo.TargetX, y0 = rcBounds.y + cgo.TargetY;
	const float size = GetBoxSize(), boxY = y0 + (rcBounds.Hgt - size) / 2;
	MenuDesign::DrawInset(cgo.Surface, x0, boxY, size, size, fChecked && fEnabled ? MenuDesign::Selection : MenuDesign::ButtonSecondary,
		fEnabled && ((fMouseOn && IsInActiveDlg(false)) || HasDrawFocus()) ? MenuDesign::Accent : MenuDesign::Stroke, 6.0f);
	if (fChecked) MenuDesign::DrawCheckMark(cgo.Surface, x0, boxY, size, fEnabled ? 0xffffffff : MenuDesign::TextSecondary);
	// right of it: checkbox text
	CStdFont &font = pFont ? *pFont : GetRes()->TextFont;
	const float textX = size + 2 * C4GUI_CheckBoxLabelSpacing, room = rcBounds.Wdt - textX;
	const int32_t textWdt = font.GetTextWidth(sCaption.getData(), true);
	const float zoom = std::min({1.0f, static_cast<float>(rcBounds.Hgt) / std::max(font.GetLineHeight(), 1), textWdt > room && room > 0 ? std::max(0.7f, room / textWdt) : 1.0f});
	lpDDraw->TextOut(sCaption.getData(), font, zoom, cgo.Surface, static_cast<int>(x0 + textX), static_cast<int>(y0 + (rcBounds.Hgt - font.GetLineHeight() * zoom) / 2),
		MenuDesign::TextColor(fEnabled ? dwEnabledClr : dwDisabledClr), ALeft, true);
}

void CheckBox::SetOnChecked(BaseCallbackHandler *pCB)
{
	if (pCBHandler) pCBHandler->DeRef();
	if ((pCBHandler = pCB)) pCB->Ref();
}

void CheckBox::SetCaption(const std::string &caption)
{
	sCaption.Copy(caption.c_str());
	ExpandHotkeyMarkup(sCaption, cHotkey);
}

bool CheckBox::GetStandardCheckBoxSize(int *piWdt, int *piHgt, const char *szForCaptionText, CStdFont *pUseFont)
{
	// get needed text size
	if (!pUseFont) pUseFont = &(GetRes()->TextFont);
	int32_t iWdt = 100, iHgt = 32;
	pUseFont->GetTextExtent(szForCaptionText, iWdt, iHgt, true);
	// add check box plus indent
	iHgt = std::max<int32_t>(iHgt, C4GUI_CheckBoxSize);
	if (piWdt) *piWdt = iWdt + C4GUI_CheckBoxSize + 2 * C4GUI_CheckBoxLabelSpacing;
	if (piHgt) *piHgt = iHgt;
	return true;
}

} // namespace C4GUI
