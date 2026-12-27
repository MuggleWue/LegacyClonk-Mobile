/*
 * LegacyClonk
 *
 * Copyright (c) RedWolf Design
 * Copyright (c) 2001, Sven2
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
// that which can be pressed

#include "C4GuiResource.h"
#include <C4Gui.h>
#include <C4FullScreen.h>
#include <C4LoaderScreen.h>
#include <C4Application.h>
#include "C4StartupRail.h"

namespace C4GUI
{

// Button

Button::Button(const char *szBtnText, const C4Rect &rtBounds)
	: Control(rtBounds), pCustomGfx(nullptr), pCustomGfxDown(nullptr), fDown(false), fMouseOver(false), fEnabled(true)
{
	// key callbacks
	C4CustomKey::CodeList keys;
	keys.push_back(C4KeyCodeEx(K_SPACE));
	keys.push_back(C4KeyCodeEx(K_RETURN));
	if (Config.Controls.GamepadGuiControl)
		keys.push_back(C4KeyCodeEx(KEY_Gamepad(0, KEY_JOY_AnyLowButton)));
	pKeyButton = new C4KeyBinding(keys, "GUIButtonPress", KEYSCOPE_Gui,
		new ControlKeyCB<Button>(*this, &Button::KeyButtonDown, &Button::KeyButtonUp), C4CustomKey::PRIO_Ctrl);
	sText = "";
	// set new button text
	SetText(szBtnText);
}

Button::~Button()
{
	delete pKeyButton;
}

void Button::SetText(const char *szToText)
{
	// set new button text
	if (szToText)
	{
		sText.Copy(szToText);
		// expand hotkey markup
		ExpandHotkeyMarkup(sText, cHotkey);
	}
	else
	{
		sText = "";
		cHotkey = 0;
	}
}

bool Button::OnHotkey(char cHotkey)
{
	// if hotkey matches, press the button
	if (this->cHotkey == cHotkey && fEnabled)
	{
		OnPress();
		return true;
	}
	else return false;
}

void Button::DrawElement(C4FacetEx &cgo)
{
	const float x = cgo.TargetX + rcBounds.x, y = cgo.TargetY + rcBounds.y, wdt = rcBounds.Wdt, hgt = rcBounds.Hgt;
	const uint32_t rim = fEnabled && (HasDrawFocus() || (fMouseOver && IsInActiveDlg(false))) ? MenuDesign::Accent : MenuDesign::Stroke;
	if (!fDown && pParent && pParent == GetDlg() && GetDlg()->IsFullscreenDialog())
		// right on the picture: a piece of glass of its own
		MenuDesign::DrawGlass(cgo.Surface, x, y, wdt, hgt, MenuDesign::Panel, rim, std::min(16.0f, hgt / 3));
	else
		MenuDesign::DrawInset(cgo.Surface, x, y, wdt, hgt, fDown ? MenuDesign::Selection : fEnabled ? MenuDesign::Button : MenuDesign::ButtonSecondary, rim, std::min(12.0f, hgt / 3));
	// long texts shrink a bit rather than touch the rim
	CStdFont &font = GetRes()->TextFont;
	const int32_t textWdt = font.GetTextWidth(sText.getData(), true), room = rcBounds.Wdt - 16;
	const float zoom = textWdt > room && room > 0 ? std::max(0.7f, static_cast<float>(room) / textWdt) : 1.0f;
	lpDDraw->TextOut(sText.getData(), font, zoom, cgo.Surface, static_cast<int>(x + wdt / 2), static_cast<int>(y + (hgt - font.GetLineHeight() * zoom) / 2),
		fEnabled ? MenuDesign::TextPrimary : (0x80000000 | (MenuDesign::TextSecondary & 0xffffff)), ACenter, true);
}

bool Button::KeyButtonDown()
{
	// not on disabled
	if (!fEnabled) return false;
	// space downs button
	SetDown();
	return true;
}

bool Button::KeyButtonUp()
{
	// space press activates button
	if (!fDown) return false;
	SetUp(true);
	if (fEnabled) OnPress();
	return true;
}

void Button::MouseInput(CMouse &rMouse, int32_t iButton, int32_t iX, int32_t iY, uint32_t dwKeyParam)
{
	// inherited
	Control::MouseInput(rMouse, iButton, iX, iY, dwKeyParam);
	// process left down and up
	if (fEnabled) switch (iButton)
	{
	case C4MC_Button_LeftDown:
		// mark button as being down
		SetDown();
		// remember drag target
		// no dragging movement will be done w/o drag component assigned
		// but it should be remembered if the user leaves the button with the mouse down
		// and then re-enters w/o having released the button
		if (!rMouse.pDragElement) rMouse.pDragElement = this;
		break;

	case C4MC_Button_LeftUp:
		// only if button was down... (might have dragged here)
		if (fDown)
		{
			// it's now up :)
			SetUp(true);
			// process event
			OnPress();
		}
		break;
	};
}

void Button::MouseEnter(CMouse &rMouse)
{
	Control::MouseEnter(rMouse);
	// remember mouse state for button highlight
	fMouseOver = true;
	// mouse re-enters with left button down?
	if (rMouse.pDragElement == this) if (fEnabled) SetDown();
}

void Button::MouseLeave(CMouse &rMouse)
{
	Control::MouseLeave(rMouse);
	// mouse left
	fMouseOver = false;
	// reset down-state if mouse leves with button down
	if (rMouse.pDragElement == this) if (fEnabled) SetUp(false);
}

void Button::OnPress()
{
	// nothing in base
}

void Button::SetDown()
{
	// already down?
	if (fDown) return;
	// play sound
	GUISound("ArrowHit");
	// set down
	fDown = true;
}

void Button::SetUp(bool fPress)
{
	// already up?
	if (!fDown) return;
	// play sound
	GUISound(fPress ? "Click" : "ArrowHit");
	// set up
	fDown = false;
}

// IconButton

void IconButton::DrawElement(C4FacetEx &cgo)
{
	const int32_t x0 = cgo.TargetX + rcBounds.x, y0 = cgo.TargetY + rcBounds.y;
	const float wdt = rcBounds.Wdt, hgt = rcBounds.Hgt;
	const uint32_t rim = fEnabled && (fHighlight || HasDrawFocus() || (fMouseOver && IsInActiveDlg(false))) ? MenuDesign::Accent : MenuDesign::Stroke;
	const uint32_t textClr = fEnabled ? MenuDesign::TextPrimary : MenuDesign::TextSecondary;
	if (iIcon == Ico_Close)
	{
		// a round button with a cross
		MenuDesign::DrawInset(cgo.Surface, x0, y0, wdt, hgt, fDown ? MenuDesign::Selection : MenuDesign::Button, rim, hgt / 2);
		MenuDesign::DrawCross(cgo.Surface, x0, y0, hgt, MenuDesign::TextPrimary);
		return;
	}
	const bool symbol = StartupSymbol::HasSymbol(iIcon);
	MenuDesign::DrawInset(cgo.Surface, x0, y0, wdt, hgt, fDown || fHighlight || StartupSymbol::IsSwitchedOn(iIcon) ? MenuDesign::Selection : MenuDesign::ButtonSecondary, rim, std::min(12.0f, hgt / 3));
	if (fHasClr && fctIcon.Surface) fctIcon.Surface->SetClr(dwClr);

	CStdFont &font = GetRes()->TextFont;
	const int32_t textWdt = sText.getLength() ? font.GetTextWidth(sText.getData(), true) : 0;
	if (textWdt && (rcBounds.Wdt >= 2 * rcBounds.Hgt || (!symbol && !fctIcon.Surface)))
	{
		// wide button: icon and caption side by side
		const bool hasIcon = symbol || fctIcon.Surface;
		const float iconHgt = symbol ? hgt * 0.55f : hgt - 8;
		const float iconWdt = !hasIcon ? 0.0f : symbol || fctIcon.Wdt <= fctIcon.Hgt || !fctIcon.Hgt ? iconHgt : std::min(iconHgt * fctIcon.Wdt / fctIcon.Hgt, wdt / 2);
		const float gap = hasIcon ? 6.0f : 0.0f, room = wdt - iconWdt - gap - 12;
		const float zoom = textWdt > room ? std::max(0.65f, room / textWdt) : 1.0f;
		const float x = x0 + (wdt - iconWdt - gap - textWdt * zoom) / 2;
		if (symbol)
			StartupSymbol::DrawIcon(cgo.Surface, iIcon, x, y0 + (hgt - iconHgt) / 2, iconHgt, fEnabled);
		else if (hasIcon)
			fctIcon.DrawX(cgo.Surface, static_cast<int32_t>(x), y0 + 4, static_cast<int32_t>(iconWdt), static_cast<int32_t>(iconHgt));
		lpDDraw->TextOut(sText.getData(), font, zoom, cgo.Surface, static_cast<int>(x + iconWdt + gap), static_cast<int>(y0 + (hgt - font.GetLineHeight() * zoom) / 2), textClr, ALeft, true);
		return;
	}
	if (symbol)
	{
		const float size = std::min(wdt, hgt) * 0.5f;
		StartupSymbol::DrawIcon(cgo.Surface, iIcon, x0 + (wdt - size) / 2, y0 + (hgt - size) / 2, size, fEnabled);
	}
	else
		fctIcon.DrawX(cgo.Surface, x0, y0, rcBounds.Wdt, rcBounds.Hgt);
	// some icon buttons have captions. draw caption below button
	if (textWdt)
		lpDDraw->TextOut(sText.getData(), font, 1.0f, cgo.Surface, x0 + rcBounds.Wdt / 2, y0 + rcBounds.Hgt - font.GetLineHeight() * 4 / 5, textClr, ACenter);
}

IconButton::IconButton(Icons eUseIcon, const C4Rect &rtBounds, char caHotkey)
	: Button("", rtBounds), dwClr(0u), fHasClr(false), fHighlight(false)
{
	cHotkey = caHotkey;
	SetIcon(eUseIcon);
}

void IconButton::SetIcon(Icons eUseIcon)
{
	iIcon = eUseIcon;
	if (eUseIcon >= 0) fctIcon = Icon::GetIconFacet(eUseIcon); else fctIcon.Surface = nullptr;
}

// ArrowButton

ArrowButton::ArrowButton(ArrowFct eDir, const C4Rect &rtBounds, char cHotkey)
	: Button("", rtBounds), eDir(eDir)
{
	this->cHotkey = cHotkey;
}

void ArrowButton::DrawElement(C4FacetEx &cgo)
{
	const int32_t x0 = cgo.TargetX + rcBounds.x, y0 = cgo.TargetY + rcBounds.y;
	MenuDesign::DrawInset(cgo.Surface, x0, y0, rcBounds.Wdt, rcBounds.Hgt, fDown ? MenuDesign::Selection : MenuDesign::ButtonSecondary,
		fEnabled && (HasDrawFocus() || (fMouseOver && IsInActiveDlg(false))) ? MenuDesign::Accent : MenuDesign::Stroke, std::min(12.0f, rcBounds.Hgt / 3.0f));
	// a chevron that points in the direction
	const float size = std::min(rcBounds.Wdt, rcBounds.Hgt) * 0.18f, thickness = std::max(1.5f, size * 0.3f);
	const float cx = x0 + rcBounds.Wdt / 2.0f, cy = y0 + rcBounds.Hgt / 2.0f;
	const uint32_t clr = fEnabled ? MenuDesign::TextPrimary : MenuDesign::TextSecondary;
	const auto stroke = [&](const float along, const float across, const float along2, const float across2)
	{
		const float dir = eDir == Left ? -1.0f : 1.0f;
		if (eDir == Down)
			MenuDesign::DrawStroke(cgo.Surface, cx + across * size, cy + along * size, cx + across2 * size, cy + along2 * size, thickness, clr);
		else
			MenuDesign::DrawStroke(cgo.Surface, cx + dir * along * size, cy + across * size, cx + dir * along2 * size, cy + across2 * size, thickness, clr);
	};
	stroke(-0.5f, -1.0f, 0.5f, 0.0f);
	stroke(0.5f, 0.0f, -0.5f, 1.0f);
}

int32_t ArrowButton::GetDefaultWidth()
{
	// default by gfx size
	return GetRes()->fctBigArrows.Wdt;
}

int32_t ArrowButton::GetDefaultHeight()
{
	// default by gfx size
	return GetRes()->fctBigArrows.Hgt;
}

// FacetButton

FacetButton::FacetButton(const C4Facet &rBaseFct, const C4Facet &rHighlightFct, const FLOAT_RECT &rtfBounds, char cHotkey)
	: Button("", C4Rect(rtfBounds)), fctBase(rBaseFct), fctHighlight(rHighlightFct), dwTextClrInact(0x7f000000), dwTextClrAct(0xff000000), rcfDrawBounds(rtfBounds), pFont(nullptr), fFontZoom(1.0f)
{
	this->cHotkey = cHotkey;
	iTxtOffX = iTxtOffY = 0;
	byTxtAlign = ALeft;
}

void FacetButton::DrawElement(C4FacetEx &cgo)
{
	// get drawing bounds
	float x0 = rcfDrawBounds.left + cgo.TargetX, y0 = rcfDrawBounds.top + cgo.TargetY;
	// draw button or highlight facet
	uint32_t dwTextClr;
	if ((HasDrawFocus() || (fMouseOver && IsInActiveDlg(false))) && fEnabled)
	{
		fctHighlight.DrawXFloat(cgo.Surface, x0, y0, rcfDrawBounds.right - rcfDrawBounds.left, rcfDrawBounds.bottom - rcfDrawBounds.top);
		dwTextClr = dwTextClrAct;
	}
	else
	{
		fctBase.DrawXFloat(cgo.Surface, x0, y0, rcfDrawBounds.right - rcfDrawBounds.left, rcfDrawBounds.bottom - rcfDrawBounds.top);
		dwTextClr = dwTextClrInact;
	}
	// draw caption text
	if (sText.getLength() > 0)
	{
		CStdFont *pUseFont = pFont ? pFont : &(GetRes()->GetFontByHeight(rcBounds.Hgt, &fFontZoom));
		lpDDraw->TextOut(sText.getData(), *pUseFont, fFontZoom, cgo.Surface, static_cast<int>(x0 + iTxtOffX), static_cast<int>(y0 + iTxtOffY), dwTextClr, byTxtAlign, true);
	}
}
} // end of namespace
