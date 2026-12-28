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

// Startup screen for non-parameterized engine start: Options dialog

#include <sstream>
#include "C4GuiDesign.h"
#include "C4GuiComboBox.h"
#include "C4LogSheet.h"
#include "C4ReportDlg.h"
#include "C4GuiEdit.h"
#include "C4GuiResource.h"
#include "C4GuiTabular.h"

#include <C4StartupOptionsDlg.h>
#include "C4StartupRail.h"
#include <C4StartupOptionsAdvancedConfigDialog.h>

#include <C4StartupMainDlg.h>
#include <C4Language.h>
#include <C4GamePadCon.h>
#include <C4Game.h>
#include <C4Log.h>
#include <C4Wrappers.h>

#include <StdGL.h>

class C4StartupOptionsDlg::EditConfig : public C4GUI::LabeledEdit
{
public:
	EditConfig(const C4Rect &rcBounds, const char *szName, ValidatedStdStrBufBase *psConfigVal, int32_t *piConfigVal, bool fMultiline);

private:
	ValidatedStdStrBufBase *psConfigVal;
	int32_t *piConfigVal;

public:
	void Save2Config(); // control to config
	static bool GetControlSize(int *piWdt, int *piHgt, const char *szForText, bool fMultiline);
	int32_t GetIntVal();
	void SetIntVal(int32_t iToVal);
};

// C4StartupOptionsDlg::ResChangeConfirmDlg

C4StartupOptionsDlg::ResChangeConfirmDlg::ResChangeConfirmDlg()
	: C4GUI::TimedDialog{12, "", LoadResStr(C4ResStrTableKey::IDS_MNU_SWITCHRESOLUTION), C4GUI::MessageDialog::btnYesNo, C4GUI::Ico_None}
{
	UpdateText();
}

void C4StartupOptionsDlg::ResChangeConfirmDlg::UpdateText()
{
	StdStrBuf text;
	C4GUI::GetRes()->TextFont.BreakMessage(
		LoadResStr(C4ResStrTableKey::IDS_MNU_SWITCHRESOLUTION_TEXT, GetRemainingTime()).c_str(),
		GetClientRect().Wdt,
		&text,
		false
	);
	SetText(text.getData());
}

namespace
{
	// in percent of the size recommended for the display
	constexpr int minScale = 70;
	constexpr int maxScale = 150;
}

// C4StartupOptionsDlg::KeySelDialog

const char *LoadKeyDescResStr(const int32_t iKeyID)
{
	static constexpr C4ResStrTableKeyFormat<> KeyIDStringIDs[C4MaxKey]
	{
		C4ResStrTableKey::IDS_CTL_SELECTLEFT, C4ResStrTableKey::IDS_CTL_SELECTTOGGLE, C4ResStrTableKey::IDS_CTL_SELECTRIGHT,
		C4ResStrTableKey::IDS_CTL_THROW,      C4ResStrTableKey::IDS_CTL_UPJUMP,       C4ResStrTableKey::IDS_CTL_DIG,
		C4ResStrTableKey::IDS_CTL_LEFT,       C4ResStrTableKey::IDS_CTL_DOWNSTOP,     C4ResStrTableKey::IDS_CTL_RIGHT,
		C4ResStrTableKey::IDS_CTL_PLAYERMENU, C4ResStrTableKey::IDS_CTL_SPECIAL1,     C4ResStrTableKey::IDS_CTL_SPECIAL2
	};
	if (!Inside<int32_t>(iKeyID, 0, C4MaxKey)) return nullptr;
	return LoadResStr(KeyIDStringIDs[iKeyID]);
}

C4StartupOptionsDlg::KeySelDialog::KeySelDialog(int32_t iKeyID, int32_t iCtrlSet, bool fGamepad)
	: C4GUI::MessageDialog(LoadResStrChoice(!fGamepad, C4ResStrTableKey::IDS_MSG_PRESSKEY, C4ResStrTableKey::IDS_MSG_PRESSBTN,
		LoadKeyDescResStr(iKeyID), iCtrlSet + 1).c_str(), LoadResStr(C4ResStrTableKey::IDS_MSG_DEFINEKEY),
		C4GUI::MessageDialog::btnAbort, fGamepad ? C4GUI::Ico_Gamepad : C4GUI::Ico_Keyboard, C4GUI::MessageDialog::dsRegular),
	key(KEY_Undefined), fGamepad(fGamepad), iCtrlSet(iCtrlSet)
{
	pKeyListener = new C4KeyBinding(C4KeyCodeEx(KEY_Any, KEYS_None), "DefineKey", KEYSCOPE_Gui, new C4GUI::DlgKeyCBPassKey<C4StartupOptionsDlg::KeySelDialog>(*this, &C4StartupOptionsDlg::KeySelDialog::KeyDown), C4CustomKey::PRIO_PlrControl);
}

C4StartupOptionsDlg::KeySelDialog::~KeySelDialog()
{
	delete pKeyListener;
}

bool C4StartupOptionsDlg::KeySelDialog::KeyDown(C4KeyCodeEx key)
{
	// check if key is valid for this set
	// do not mix gamepad and keyboard keys
	if (Key_IsGamepad(key.Key) != fGamepad) return false;
	// allow selected gamepad only
	if (fGamepad && Key_GetGamepad(key.Key) != iCtrlSet) return false;
	// okay, use it
	this->key = key.Key;
	Close(true);
	return true;
}

// C4StartupOptionsDlg::KeySelButton

// key display arrangement - -1 denotes no key
// every key from 0 to C4MaxKey-1 MUST BE present here, or the engine will crash
const int32_t iKeyPosMaxX = 3, iKeyPosMaxY = 4; // arrange keys in a 4-by-5-array
const int32_t iKeyPosis[iKeyPosMaxY][iKeyPosMaxX] =
{
	{ 0,  1,  2 },
	{ 3,  4,  5 },
	{ 6,  7,  8 },
	{ 9, 10, 11 }
};

void C4StartupOptionsDlg::KeySelButton::DrawElement(C4FacetEx &cgo)
{
	// draw key
	C4Facet cgoDraw(cgo.Surface, rcBounds.x + cgo.TargetX, rcBounds.y + cgo.TargetY, rcBounds.Wdt, rcBounds.Hgt);
	Game.GraphicsResource.fctKey.Draw(cgoDraw, true, fDown);
	int32_t iKeyIndent = cgoDraw.Wdt / 5;
	cgoDraw.X += iKeyIndent; cgoDraw.Wdt -= 2 * iKeyIndent;
	cgoDraw.Y += iKeyIndent * 3 / 4; cgoDraw.Hgt -= 2 * iKeyIndent;
	if (fDown) cgoDraw.Y += iKeyIndent / 2;
	bool fDoHightlight = fHighlight || HasDrawFocus() || (fMouseOver && IsInActiveDlg(false));
	bool fHadBlitMod = false; uint32_t dwOldBlitModClr = 0xffffff;
	if (!fDoHightlight)
	{
		uint32_t dwModClr = 0x7f7f7f;
		if ((fHadBlitMod = lpDDraw->GetBlitModulation(dwOldBlitModClr)))
			ModulateClr(dwModClr, dwOldBlitModClr);
		lpDDraw->ActivateBlitModulation(dwModClr);
	}
	Game.GraphicsResource.fctCommand.Draw(cgoDraw, true, iKeyID, 0);
	if (!fDoHightlight)
	{
		if (fHadBlitMod)
		{
			lpDDraw->ActivateBlitModulation(dwOldBlitModClr);
		}
		else
		{
			lpDDraw->DeactivateBlitModulation();
		}
	}
	// draw the labels - beside the key
	float fZoom;
	CStdFont &rUseFont = C4Startup::Get()->Graphics.BookFont;
	fZoom = std::clamp((cgoDraw.Hgt / 2 + 5) / static_cast<float>(rUseFont.GetLineHeight()), 0.7f, 1.0f);
	lpDDraw->TextOut(LoadKeyDescResStr(iKeyID), rUseFont, fZoom, cgo.Surface, cgo.TargetX + rcBounds.x + rcBounds.Wdt + 5, cgoDraw.Y - 3, fDoHightlight ? C4GUI::MenuDesign::Accent : C4GUI::MenuDesign::TextPrimary, ALeft, false);
	lpDDraw->TextOut(C4KeyCodeEx::KeyCode2String(key, true, false).c_str(), rUseFont, fZoom, cgo.Surface, cgo.TargetX + rcBounds.x + rcBounds.Wdt + 5, cgoDraw.Y + cgoDraw.Hgt / 2, fDoHightlight ? C4GUI::MenuDesign::Accent : C4GUI::MenuDesign::TextPrimary, ALeft, false);
}

C4StartupOptionsDlg::KeySelButton::KeySelButton(int32_t iKeyID, const C4Rect &rcBounds, char cHotkey)
	: C4GUI::IconButton(C4GUI::Ico_None, rcBounds, cHotkey), iKeyID(iKeyID), key(KEY_Undefined) {}

// C4StartupOptionsDlg::ControlConfigArea

C4StartupOptionsDlg::ControlConfigArea::ControlConfigArea(const C4Rect &rcArea, int32_t iHMargin, int32_t iVMargin, bool fGamepad, C4StartupOptionsDlg *pOptionsDlg)
	: C4GUI::Window(), fGamepad(fGamepad), pGamepadOpener(nullptr), pOptionsDlg(pOptionsDlg), pGUICtrl(nullptr)
{
	CStdFont *pUseFont = &(C4Startup::Get()->Graphics.BookFont);
	SetBounds(rcArea);
	C4GUI::ComponentAligner caArea(rcArea, iHMargin, iVMargin, true);
	// get number of control sets to be configured
	iMaxControlSets = 1; // do not devide by zero
	if (fGamepad && Application.pGamePadControl)
		iMaxControlSets = (std::max)(1, Application.pGamePadControl->GetGamePadCount());
	if (!fGamepad)
		iMaxControlSets = C4MaxKeyboardSet;
	ppKeyControlSetBtns = new C4GUI::IconButton *[iMaxControlSets];
	// top line buttons to select keyboard set or gamepad
	C4Facet fctCtrlPic = fGamepad ? Game.GraphicsResource.fctGamepad : Game.GraphicsResource.fctKeyboard;
	int32_t iCtrlSetWdt = caArea.GetWidth() - caArea.GetHMargin() * 2;
	int32_t iCtrlSetHMargin = 5, iCtrlSetVMargin = 5;
	int32_t iCtrlSetBtnWdt = BoundBy<int32_t>((iCtrlSetWdt - iMaxControlSets * iCtrlSetHMargin * 2) / iMaxControlSets, 5, fctCtrlPic.Wdt);
	int32_t iCtrlSetBtnHgt = fctCtrlPic.GetHeightByWidth(iCtrlSetBtnWdt);
	iCtrlSetHMargin = (iCtrlSetWdt - iCtrlSetBtnWdt * iMaxControlSets) / (iMaxControlSets * 2);
	C4GUI::ComponentAligner caKeyboardSetSel(caArea.GetFromTop(2 * iCtrlSetVMargin + iCtrlSetBtnHgt), iCtrlSetHMargin, iCtrlSetVMargin);
	const char *szCtrlSetHotkeys = "1234567890"; /* 2do */
	uint32_t i;
	for (i = 0; i < static_cast<uint32_t>(iMaxControlSets); ++i)
	{
		char cCtrlSetHotkey = 0;
		if (i <= strlen(szCtrlSetHotkeys)) cCtrlSetHotkey = szCtrlSetHotkeys[i];
		C4GUI::CallbackButton<C4StartupOptionsDlg::ControlConfigArea, C4GUI::IconButton> *pBtn = new C4GUI::CallbackButton<C4StartupOptionsDlg::ControlConfigArea, C4GUI::IconButton>(C4GUI::Ico_None, caKeyboardSetSel.GetFromLeft(iCtrlSetBtnWdt), cCtrlSetHotkey, &C4StartupOptionsDlg::ControlConfigArea::OnCtrlSetBtn, this);
		pBtn->SetFacet(fctCtrlPic);
		fctCtrlPic.X += fctCtrlPic.Wdt;
		AddElement(ppKeyControlSetBtns[i] = pBtn);
		pBtn->SetToolTip(LoadResStr(C4ResStrTableKey::IDS_MSG_SELECTKEYSET));
	}
	iSelectedCtrlSet = fGamepad ? 0 : C4P_Control_Keyboard1;
	caArea.ExpandTop(caArea.GetVMargin());
	AddElement(new C4GUI::HorizontalLine(caArea.GetFromTop(2)));
	caArea.ExpandTop(caArea.GetVMargin());
	C4Facet &rfctKey = Game.GraphicsResource.fctKey;
	int32_t iKeyAreaMaxWdt = caArea.GetWidth() - 2 * caArea.GetHMargin(), iKeyAreaMaxHgt = caArea.GetHeight() - 2 * caArea.GetVMargin();
	int32_t iKeyWdt = rfctKey.Wdt * 3 / 2, iKeyHgt = rfctKey.Hgt * 3 / 2;
	int32_t iKeyUseWdt = iKeyWdt + iKeyHgt * 3; // add space for label
	int32_t iKeyMargin = 20;
	int32_t iKeyAreaWdt = (iKeyUseWdt + 2 * iKeyMargin) * iKeyPosMaxX, iKeyAreaHgt = (iKeyHgt + 2 * iKeyMargin) * iKeyPosMaxY;
	if (iKeyAreaWdt > iKeyAreaMaxWdt || iKeyAreaHgt > iKeyAreaMaxHgt)
	{
		// scale down
		float fScaleX = float(iKeyAreaMaxWdt) / float(std::max<int32_t>(iKeyAreaWdt, 1)),
			fScaleY = float(iKeyAreaMaxHgt) / float(std::max<int32_t>(iKeyAreaHgt, 1)), fScale;
		if (fScaleX > fScaleY) fScale = fScaleY; else fScale = fScaleX;
		iKeyMargin = int32_t(fScale * iKeyMargin);
		iKeyWdt = int32_t(fScale * iKeyWdt);
		iKeyUseWdt = int32_t(fScale * iKeyUseWdt);
		iKeyHgt = int32_t(fScale * iKeyHgt);
		iKeyAreaWdt = int32_t(fScale * iKeyAreaWdt);
		iKeyAreaHgt = int32_t(fScale * iKeyAreaHgt);
	}
	C4GUI::ComponentAligner caCtrlKeys(caArea.GetFromTop(iKeyAreaHgt, iKeyAreaWdt), 0, iKeyMargin);
	int32_t iKeyNum;
	for (int iY = 0; iY < iKeyPosMaxY; ++iY)
	{
		C4GUI::ComponentAligner caCtrlKeysLine(caCtrlKeys.GetFromTop(iKeyHgt), iKeyMargin, 0);
		for (int iX = 0; iX < iKeyPosMaxX; ++iX)
		{
			C4Rect rcKey = caCtrlKeysLine.GetFromLeft(iKeyWdt);
			caCtrlKeysLine.ExpandLeft(iKeyWdt - iKeyUseWdt);
			if ((iKeyNum = iKeyPosis[iY][iX]) < 0) continue;
			KeySelButton *pKeyBtn = new C4GUI::CallbackButton<C4StartupOptionsDlg::ControlConfigArea, KeySelButton>(iKeyNum, rcKey, 0 /* no hotkey :( */, &C4StartupOptionsDlg::ControlConfigArea::OnCtrlKeyBtn, this);
			AddElement(KeyControlBtns[iKeyNum] = pKeyBtn);
			pKeyBtn->SetToolTip(LoadKeyDescResStr(iKeyNum));
		}
	}
	// bottom area controls
	caArea.ExpandBottom(-iKeyHgt / 2);
	C4GUI::ComponentAligner caKeyBottomBtns(caArea.GetFromBottom(C4GUI_ButtonHgt), 2, 0);
	// gamepad: Use for GUI
	if (fGamepad)
	{
		int iWdt = 100, iHgt = 20;
		const char *szResetText = LoadResStr(C4ResStrTableKey::IDS_CTL_GAMEPADFORMENU);
		C4GUI::CheckBox::GetStandardCheckBoxSize(&iWdt, &iHgt, szResetText, pUseFont);
		pGUICtrl = new C4GUI::CheckBox(caKeyBottomBtns.GetFromLeft(iWdt, iHgt), szResetText, !!Config.Controls.GamepadGuiControl);
		pGUICtrl->SetOnChecked(new C4GUI::CallbackHandler<C4StartupOptionsDlg::ControlConfigArea>(this, &C4StartupOptionsDlg::ControlConfigArea::OnGUIGamepadCheckChange));
		pGUICtrl->SetToolTip(LoadResStr(C4ResStrTableKey::IDS_DESC_GAMEPADFORMENU));
		pGUICtrl->SetFont(pUseFont, C4StartupFontClr, C4StartupFontClrDisabled);
		AddElement(pGUICtrl);
	}
	// reset button
	const char *szBtnText = LoadResStr(C4ResStrTableKey::IDS_BTN_RESETKEYBOARD);
	int32_t iButtonWidth = 100, iButtonHeight = 20; C4GUI::Button *btn;
	C4GUI::GetRes()->CaptionFont.GetTextExtent(szBtnText, iButtonWidth, iButtonHeight, true);
	C4Rect rcResetBtn = caKeyBottomBtns.GetFromRight(std::min<int32_t>(iButtonWidth + iButtonHeight * 4, caKeyBottomBtns.GetInnerWidth()));
	AddElement(btn = new C4GUI::CallbackButton<C4StartupOptionsDlg::ControlConfigArea>(szBtnText, rcResetBtn, &C4StartupOptionsDlg::ControlConfigArea::OnResetKeysBtn, this));
	btn->SetToolTip(LoadResStr(C4ResStrTableKey::IDS_MSG_RESETKEYSETS));

	UpdateCtrlSet();
}

C4StartupOptionsDlg::ControlConfigArea::~ControlConfigArea()
{
	delete[] ppKeyControlSetBtns;
	delete pGamepadOpener;
}

void C4StartupOptionsDlg::ControlConfigArea::OnCtrlSetBtn(C4GUI::Control *btn)
{
	// select Ctrl set of pressed btn
	int i;
	for (i = 0; i < iMaxControlSets; ++i)
		if (btn == ppKeyControlSetBtns[i])
		{
			iSelectedCtrlSet = i;
			break;
		}
	// update shown keys
	UpdateCtrlSet();
}

void C4StartupOptionsDlg::ControlConfigArea::UpdateCtrlSet()
{
	// selected keyboard set btn gets a highlight
	int i;
	for (i = 0; i < iMaxControlSets; ++i)
		ppKeyControlSetBtns[i]->SetHighlight(i == iSelectedCtrlSet);
	// update keys by config
	if (fGamepad)
	{
		for (i = 0; i < C4MaxKey; ++i)
			KeyControlBtns[i]->SetKey(Config.Gamepads[iSelectedCtrlSet].Button[i]);
	}
	else
		for (i = 0; i < C4MaxKey; ++i)
			KeyControlBtns[i]->SetKey(Config.Controls.Keyboard[iSelectedCtrlSet][i]);
	// open gamepad
	if (fGamepad && Config.General.GamepadEnabled)
	{
		if (!pGamepadOpener) pGamepadOpener = new C4GamePadOpener(iSelectedCtrlSet);
		else pGamepadOpener->SetGamePad(iSelectedCtrlSet);
	}
	// show/hide gamepad-gui-control checkbox
	if (fGamepad && pGUICtrl)
		pGUICtrl->SetVisibility(iSelectedCtrlSet == 0);
}

void C4StartupOptionsDlg::ControlConfigArea::OnCtrlKeyBtn(C4GUI::Control *btn)
{
	// determine which key has been pressed
	int32_t idKey;
	for (idKey = 0; idKey < C4MaxKey; ++idKey) if (KeyControlBtns[idKey] == btn) break;
	if (idKey == C4MaxKey) return; // can't happen
	// show key selection dialog for it
	KeySelDialog *pDlg = new KeySelDialog(idKey, iSelectedCtrlSet, fGamepad);
	pDlg->SetDelOnClose(false);
	bool fSuccess = GetScreen()->ShowModalDlg(pDlg, false);
	C4KeyCode key = pDlg->GetKeyCode();
	delete pDlg;
	if (!fSuccess) return;
	// key defined: Set it
	KeyControlBtns[idKey]->SetKey(key);
	// and update config
	if (fGamepad)
		Config.Gamepads[iSelectedCtrlSet].Button[idKey] = key;
	else
		Config.Controls.Keyboard[iSelectedCtrlSet][idKey] = key;
}

void C4StartupOptionsDlg::ControlConfigArea::OnResetKeysBtn(C4GUI::Control *btn)
{
	// default keys and axis reset
	if (fGamepad)
	{
		for (int i = 0; i < C4ConfigMaxGamepads; ++i)
			Config.Gamepads[i].Reset();
	}
	else
		Config.Controls.ResetKeys();
	UpdateCtrlSet();
}

void C4StartupOptionsDlg::ControlConfigArea::OnGUIGamepadCheckChange(C4GUI::Element *pCheckBox)
{
	// same as before?
	bool fChecked = static_cast<C4GUI::CheckBox *>(pCheckBox)->GetChecked();
	if (fChecked == !!Config.Controls.GamepadGuiControl) return;
	// reflect change
	Config.Controls.GamepadGuiControl = fChecked;
	Game.pGUI->UpdateGamepadGUIControlEnabled();
	pOptionsDlg->RecreateDialog(false);
}

// C4StartupOptionsDlg::NetworkPortConfig

C4StartupOptionsDlg::NetworkPortConfig::NetworkPortConfig(const C4Rect &rcBounds, const char *szName, int32_t *pConfigValue, int32_t iDefault)
	: C4GUI::Window(), pConfigValue(pConfigValue)
{
	CStdFont *pUseFont = &(C4Startup::Get()->Graphics.BookFont);
	SetBounds(rcBounds);
	C4GUI::ComponentAligner caMain(GetClientRect(), 0, 2, true);
	bool fEnabled = (*pConfigValue != 0);
	C4GUI::Label *pLbl = new C4GUI::Label(szName, caMain.GetFromTop(pUseFont->GetLineHeight()), ALeft, C4StartupFontClr, pUseFont, false);
	AddElement(pLbl);
	C4GUI::ComponentAligner caBottomLine(caMain.GetAll(), 2, 0, false);
	const char *szText = LoadResStr(C4ResStrTableKey::IDS_CTL_ACTIVE);
	int iWdt = 100, iHgt = 12;
	C4GUI::CheckBox::GetStandardCheckBoxSize(&iWdt, &iHgt, szText, pUseFont);
	pEnableCheck = new C4GUI::CheckBox(caBottomLine.GetFromLeft(iWdt, iHgt), szText, fEnabled);
	pEnableCheck->SetFont(pUseFont, C4StartupFontClr, C4StartupFontClrDisabled);
	pEnableCheck->SetOnChecked(new C4GUI::CallbackHandler<C4StartupOptionsDlg::NetworkPortConfig>(this, &C4StartupOptionsDlg::NetworkPortConfig::OnEnabledCheckChange));
	AddElement(pEnableCheck);
	pPortEdit = new C4GUI::SpinBox<std::int32_t>(caBottomLine.GetAll(), true);
	pPortEdit->SetMinimum(1);
	pPortEdit->SetMaximum(65535);
	pPortEdit->SetColors(C4StartupEditBGColor, C4StartupFontClr, C4StartupEditBorderColor);
	pPortEdit->SetFont(pUseFont);
	pPortEdit->SetValue(fEnabled ? *pConfigValue : iDefault, false);
	pPortEdit->SetMaxText(10); // 65535 is five characters long - but allow some more for easier editing
	pPortEdit->SetVisibility(fEnabled);
	AddElement(pPortEdit);
}

void C4StartupOptionsDlg::NetworkPortConfig::OnEnabledCheckChange(C4GUI::Element *pCheckBox)
{
	pPortEdit->SetVisibility(pEnableCheck->GetChecked());
}

void C4StartupOptionsDlg::NetworkPortConfig::SavePort()
{
	*pConfigValue = GetPort();
}

int32_t C4StartupOptionsDlg::NetworkPortConfig::GetPort()
{
	// controls to config
	if (!pEnableCheck->GetChecked())
		return 0;
	else
		return pPortEdit->GetValue();
}

bool C4StartupOptionsDlg::NetworkPortConfig::GetControlSize(int *piWdt, int *piHgt)
{
	CStdFont *pUseFont = &(C4Startup::Get()->Graphics.BookFont);
	// get size needed for control
	if (piWdt)
	{
		const char *szText = LoadResStr(C4ResStrTableKey::IDS_CTL_ACTIVE);
		if (!C4GUI::CheckBox::GetStandardCheckBoxSize(piWdt, piHgt, szText, pUseFont)) return false;
		*piWdt *= 2;
	}
	if (piHgt) *piHgt = C4GUI::Edit::GetCustomEditHeight(pUseFont) + pUseFont->GetLineHeight() + 2 * 4;
	return true;
}

// C4StartupOptionsDlg::NetworkServerAddressConfig

C4StartupOptionsDlg::NetworkServerAddressConfig::NetworkServerAddressConfig(const C4Rect &rcBounds, const char *szName, bool *pbConfigEnableValue, char *szConfigAddressValue, int iTabWidth)
	: C4GUI::Window(), pbConfigEnableValue(pbConfigEnableValue), szConfigAddressValue(szConfigAddressValue)
{
	CStdFont *pUseFont = &(C4Startup::Get()->Graphics.BookFont);
	SetBounds(rcBounds);
	C4GUI::ComponentAligner caMain(GetClientRect(), 0, 2, true);
	pEnableCheck = new C4GUI::CheckBox(caMain.GetFromLeft(iTabWidth, pUseFont->GetLineHeight()), szName, *pbConfigEnableValue);
	pEnableCheck->SetFont(pUseFont, C4StartupFontClr, C4StartupFontClrDisabled);
	pEnableCheck->SetOnChecked(new C4GUI::CallbackHandler<C4StartupOptionsDlg::NetworkServerAddressConfig>(this, &C4StartupOptionsDlg::NetworkServerAddressConfig::OnEnabledCheckChange));
	AddElement(pEnableCheck);
	caMain.ExpandLeft(-2);
	pAddressEdit = new C4GUI::Edit(caMain.GetAll(), true);
	pAddressEdit->SetColors(C4StartupEditBGColor, C4StartupFontClr, C4StartupEditBorderColor);
	pAddressEdit->SetFont(pUseFont);
	pAddressEdit->InsertText(szConfigAddressValue, false);
	pAddressEdit->SetMaxText(CFG_MaxString);
	pAddressEdit->SetVisibility(*pbConfigEnableValue);
	AddElement(pAddressEdit);
}

void C4StartupOptionsDlg::NetworkServerAddressConfig::OnEnabledCheckChange(C4GUI::Element *pCheckBox)
{
	// warn about using alternate servers
	if (pEnableCheck->GetChecked())
	{
		GetScreen()->ShowMessage(LoadResStr(C4ResStrTableKey::IDS_NET_NOOFFICIALLEAGUE), LoadResStr(C4ResStrTableKey::IDS_NET_QUERY_MASTERSRV), C4GUI::Ico_Notify, &Config.Startup.HideMsgNoOfficialLeague);
	}
	// callback when checkbox is ticked
	pAddressEdit->SetVisibility(pEnableCheck->GetChecked());
}

void C4StartupOptionsDlg::NetworkServerAddressConfig::Save2Config()
{
	// controls to config
	*pbConfigEnableValue = pEnableCheck->GetChecked();
	SCopy(pAddressEdit->GetText(), szConfigAddressValue, CFG_MaxString);
}

bool C4StartupOptionsDlg::NetworkServerAddressConfig::GetControlSize(int *piWdt, int *piHgt, int *piTabPos, const char *szForText)
{
	CStdFont *pUseFont = &(C4Startup::Get()->Graphics.BookFont);
	int iWdt = 120;
	C4GUI::CheckBox::GetStandardCheckBoxSize(&iWdt, piHgt, szForText, pUseFont);
	int32_t iEdtWdt = 120, iEdtHgt = 24;
	pUseFont->GetTextExtent("sorgentelefon@treffpunktclonk.net", iEdtWdt, iEdtHgt, false);
	if (piWdt) *piWdt = iWdt + iEdtWdt + 2;
	if (piTabPos) *piTabPos = iWdt + 2;
	if (piHgt) *piHgt = C4GUI::Edit::GetCustomEditHeight(pUseFont) + 2 * 2;
	return true;
}

// C4StartupOptionsDlg::BoolConfig

C4StartupOptionsDlg::BoolConfig::BoolConfig(const C4Rect &rcBounds, const char *szName, bool *pbVal, bool fInvert, bool *pbRestartChangeCfgVal)
	: C4GUI::CheckBox(rcBounds, szName, fInvert != *pbVal), pbVal(pbVal), fInvert(fInvert), pbRestartChangeCfgVal(pbRestartChangeCfgVal)
{
	SetOnChecked(new C4GUI::CallbackHandler<BoolConfig>(this, &BoolConfig::OnCheckChange));
}

void C4StartupOptionsDlg::BoolConfig::OnCheckChange(C4GUI::Element *pCheckBox)
{
	if (pbVal) *pbVal = (GetChecked() != fInvert);
	if (pbRestartChangeCfgVal) GetScreen()->ShowMessage(LoadResStr(C4ResStrTableKey::IDS_MSG_RESTARTCHANGECFG), GetText(),
		C4GUI::Ico_Notify, pbRestartChangeCfgVal);
}

// C4StartupOptionsDlg::EditConfig

C4StartupOptionsDlg::EditConfig::EditConfig(const C4Rect &rcBounds, const char *szName, ValidatedStdStrBufBase *psConfigVal, int32_t *piConfigVal, bool fMultiline)
	: C4GUI::LabeledEdit(rcBounds, szName, fMultiline, psConfigVal ? psConfigVal->getData() : nullptr, &(C4Startup::Get()->Graphics.BookFont), C4StartupFontClr), psConfigVal(psConfigVal), piConfigVal(piConfigVal)
{
	GetEdit()->SetColors(C4StartupEditBGColor, C4StartupFontClr, C4StartupEditBorderColor);
	if (piConfigVal) SetIntVal(*piConfigVal);
	GetEdit()->SetMaxText(CFG_MaxString);
}

void C4StartupOptionsDlg::EditConfig::Save2Config()
{
	// controls to config
	if (psConfigVal)
		psConfigVal->CopyValidated(GetEdit()->GetText());
	if (piConfigVal)
		*piConfigVal = GetIntVal();
}

bool C4StartupOptionsDlg::EditConfig::GetControlSize(int *piWdt, int *piHgt, const char *szForText, bool fMultiline)
{
	CStdFont *pUseFont = &(C4Startup::Get()->Graphics.BookFont);
	typedef C4GUI::LabeledEdit BaseEdit;
	return BaseEdit::GetControlSize(piWdt, piHgt, szForText, pUseFont, fMultiline);
}

// C4StartupOptionsDlg::Form

C4StartupOptionsDlg::Form::Form(C4GUI::Window *const parent) : window{new C4GUI::ScrollWindow{parent}}, font{C4Startup::Get()->Graphics.BookFont}
{
	C4Rect bounds{parent->GetContainedClientRect()};
	bounds.x += 14; bounds.Wdt -= 20;
	bounds.y += 6; bounds.Hgt -= 12;
	window->SetBounds(bounds);
}

C4StartupOptionsDlg::Form::~Form()
{
	window->SetClientHeight(y);
}

C4Rect C4StartupOptionsDlg::Form::GetRow(const int32_t hgt)
{
	const C4Rect row{0, y, window->GetClientRect().Wdt - 14, hgt};
	y += hgt;
	return row;
}

void C4StartupOptionsDlg::Form::AddTitle(const std::string &text)
{
	if (y) y += 8;
	const C4Rect row{GetRow(font.GetLineHeight() + 8)};
	window->AddElement(new C4GUI::Label{text.c_str(), row.x, row.y + 4, ALeft, C4GUI::MenuDesign::Accent, &font, false});
}

C4Rect C4StartupOptionsDlg::Form::AddLabel(const std::string &text, const char *const toolTip)
{
	const C4Rect row{GetRow(C4GUI_FieldHgt + 8)};
	const int32_t labelWdt{row.Wdt * 2 / 5};
	auto *const label = new C4GUI::Label{text.c_str(), C4Rect{row.x, row.y + (row.Hgt - font.GetLineHeight()) / 2, labelWdt - 8, font.GetLineHeight()}, ALeft, static_cast<uint32_t>(C4StartupFontClr), &font, false};
	label->SetToolTip(toolTip);
	window->AddElement(label);
	return {row.x + labelWdt, row.y + 4, row.Wdt - labelWdt, C4GUI_FieldHgt};
}

C4GUI::CheckBox *C4StartupOptionsDlg::Form::AddCheck(C4GUI::CheckBox *const check, const char *const toolTip)
{
	check->SetToolTip(toolTip);
	check->SetFont(&font, C4StartupFontClr, C4StartupFontClrDisabled);
	window->AddElement(check);
	return check;
}

C4GUI::CheckBox *C4StartupOptionsDlg::Form::AddCheck(const char *const text, const char *const toolTip, bool *const value, const bool invert)
{
	return AddCheck(new BoolConfig{GetRow(C4GUI_FieldHgt), text, value, invert}, toolTip);
}

C4GUI::ScrollBar *C4StartupOptionsDlg::Form::AddSlider(const std::string &text, const char *const toolTip, void (C4StartupOptionsDlg::*const callback)(int32_t), C4StartupOptionsDlg *const dlg, const int32_t range, const int32_t value, const int32_t rightIndent)
{
	C4Rect area{AddLabel(text, toolTip)};
	area.y += (area.Hgt - C4GUI_ScrollBarHgt) / 2;
	area.Hgt = C4GUI_ScrollBarHgt;
	area.Wdt -= rightIndent;
	auto *const slider = new C4GUI::ScrollBar{area, true, new C4GUI::ParCallbackHandler<C4StartupOptionsDlg, int32_t>{dlg, callback}, range};
	slider->SetToolTip(toolTip);
	slider->SetScrollPos(value);
	window->AddElement(slider);
	return slider;
}

C4GUI::ComboBox *C4StartupOptionsDlg::Form::AddCombo(const C4Rect &area, const char *const toolTip, C4GUI::ComboBox_FillCB *const callback)
{
	auto *const combo = new C4GUI::ComboBox{area};
	combo->SetToolTip(toolTip);
	combo->SetComboCB(callback);
	combo->SetFont(&C4GUI::GetRes()->TextFont);
	window->AddElement(combo);
	return combo;
}

// C4StartupOptionsDlg

C4StartupOptionsDlg::C4StartupOptionsDlg() : C4StartupDlg(LoadResStrNoAmp(C4ResStrTableKey::IDS_DLG_OPTIONS).c_str()), fConfigSaved(false), fCanGoBack(true)
{
	UpdateSize();
	CStdFont *pUseFont = &(C4Startup::Get()->Graphics.BookFont);

	// key bindings
	C4CustomKey::CodeList keys;
	keys.push_back(C4KeyCodeEx(K_BACK)); keys.push_back(C4KeyCodeEx(K_LEFT));
	pKeyBack = new C4KeyBinding(keys, "StartupOptionsBack", KEYSCOPE_Gui,
		new C4GUI::DlgKeyCB<C4StartupOptionsDlg>(*this, &C4StartupOptionsDlg::KeyBack), C4CustomKey::PRIO_Dlg);
	keys.clear();
	keys.push_back(C4KeyCodeEx(K_F3)); // overloading global toggle with higher priority here, so a new name is required
	pKeyToggleMusic = new C4KeyBinding(keys, "OptionsMusicToggle", KEYSCOPE_Gui,
		new C4GUI::DlgKeyCB<C4StartupOptionsDlg>(*this, &C4StartupOptionsDlg::KeyMusicToggle), C4CustomKey::PRIO_Dlg);

	// main config area; the navigation rail leads to the other screens, so there is no back button
	pOptionsTabular = new C4GUI::Tabular({0, 0, GetClientRect().Wdt, GetClientRect().Hgt}, C4GUI::Tabular::tbLeft);
	AddElement(pOptionsTabular);
	C4GUI::Tabular::Sheet *pSheetGeneral = pOptionsTabular->AddSheet(LoadResStr(C4ResStrTableKey::IDS_DLG_PROGRAM), StartupSymbol::AsIcon(StartupSymbol::Settings));
	C4GUI::Tabular::Sheet *pSheetGraphics = pOptionsTabular->AddSheet(LoadResStr(C4ResStrTableKey::IDS_DLG_GRAPHICS), StartupSymbol::AsIcon(StartupSymbol::Picture));
	C4GUI::Tabular::Sheet *pSheetSound = pOptionsTabular->AddSheet(LoadResStr(C4ResStrTableKey::IDS_DLG_SOUND), StartupSymbol::AsIcon(StartupSymbol::Sound));
	C4GUI::Tabular::Sheet *pSheetTouch = pOptionsTabular->AddSheet(LoadResStr(C4ResStrTableKey::IDS_DLG_TOUCH), StartupSymbol::AsIcon(StartupSymbol::Tap));
	C4GUI::Tabular::Sheet *pSheetKeyboard = pOptionsTabular->AddSheet(LoadResStr(C4ResStrTableKey::IDS_DLG_KEYBOARD), StartupSymbol::AsIcon(StartupSymbol::Keyboard));
	C4GUI::Tabular::Sheet *pSheetGamepad = pOptionsTabular->AddSheet(LoadResStr(C4ResStrTableKey::IDS_DLG_GAMEPAD), StartupSymbol::AsIcon(StartupSymbol::Games));
	C4GUI::Tabular::Sheet *pSheetNetwork = pOptionsTabular->AddSheet(LoadResStr(C4ResStrTableKey::IDS_DLG_NETWORK), StartupSymbol::AsIcon(StartupSymbol::Network));
	C4GUI::Tabular::Sheet *pSheetLog = pOptionsTabular->AddSheet(LoadResStr(C4ResStrTableKey::IDS_BTN_LOG), StartupSymbol::AsIcon(StartupSymbol::Notes));
	C4GUI::Tabular::Sheet *pSheetNotes = pOptionsTabular->AddSheet(LoadResStr(C4ResStrTableKey::IDS_DLG_RELEASENOTES), StartupSymbol::AsIcon(StartupSymbol::Notes));

	const auto withColon = [](const char *const text) { return std::string{text} + ':'; };
	const auto addButton = [this](Form &form, const char *const text, const char *const toolTip, void (C4StartupOptionsDlg::*const callback)(C4GUI::Control *))
	{
		C4Rect row{form.GetRow(C4GUI_ButtonHgt + 8)};
		row.y += 4; row.Hgt -= 8;
		row.Wdt = std::min<int32_t>(row.Wdt, C4GUI::GetRes()->CaptionFont.GetTextWidth(text, true) + 48);
		auto *const button = new C4GUI::CallbackButton<C4StartupOptionsDlg>(text, row, callback, this);
		button->SetToolTip(toolTip);
		form.GetWindow()->AddElement(button);
	};

	// page program
	{
		Form form{pSheetGeneral};
		// language
		pLangCombo = form.AddCombo(form.AddLabel(withColon(LoadResStr(C4ResStrTableKey::IDS_CTL_LANGUAGE)), LoadResStr(C4ResStrTableKey::IDS_MSG_SELECTLANG)), LoadResStr(C4ResStrTableKey::IDS_MSG_SELECTLANG),
			new C4GUI::ComboBox_FillCallback<C4StartupOptionsDlg>(this, &C4StartupOptionsDlg::OnLangComboFill, &C4StartupOptionsDlg::OnLangComboSelChange));
		UpdateLanguage();
		// font
		C4Rect fontArea{form.AddLabel(withColon(LoadResStr(C4ResStrTableKey::IDS_CTL_FONT)), LoadResStr(C4ResStrTableKey::IDS_DESC_SELECTFONT))};
		C4Rect sizeArea{fontArea};
		sizeArea.Wdt = 72;
		sizeArea.x = fontArea.x + fontArea.Wdt - sizeArea.Wdt;
		fontArea.Wdt -= sizeArea.Wdt + 8;
		pFontFaceCombo = form.AddCombo(fontArea, LoadResStr(C4ResStrTableKey::IDS_DESC_SELECTFONT),
			new C4GUI::ComboBox_FillCallback<C4StartupOptionsDlg>(this, &C4StartupOptionsDlg::OnFontFaceComboFill, &C4StartupOptionsDlg::OnFontComboSelChange));
		pFontSizeCombo = form.AddCombo(sizeArea, LoadResStr(C4ResStrTableKey::IDS_DESC_FONTSIZE),
			new C4GUI::ComboBox_FillCallback<C4StartupOptionsDlg>(this, &C4StartupOptionsDlg::OnFontSizeComboFill, &C4StartupOptionsDlg::OnFontComboSelChange));
		UpdateFontControls();
		// fair crew strength
		form.AddSlider(LoadResStr(C4ResStrTableKey::IDS_CTL_FAIRCREWSTRENGTH), LoadResStr(C4ResStrTableKey::IDS_DESC_FAIRCREWSTRENGTH), &C4StartupOptionsDlg::OnFairCrewStrengthSliderChange, this, 101, FairCrewStrength2Slider(Config.General.FairCrewStrength));
		// loading and chat
		form.AddCheck(LoadResStr(C4ResStrTableKey::IDS_CTL_PRELOADING), LoadResStr(C4ResStrTableKey::IDS_MSG_PRELOADING_DESC), &Config.General.Preloading);
		form.AddCheck(LoadResStr(C4ResStrTableKey::IDS_CTL_TIMESTAMPS), LoadResStr(C4ResStrTableKey::IDS_DESC_TIMESTAMPS), &Config.General.ShowLogTimestamps);
		form.AddCheck(LoadResStr(C4ResStrTableKey::IDS_CTL_SHOWLOG), LoadResStr(C4ResStrTableKey::IDS_DESC_SHOWLOG), &Config.Graphics.ShowLog);
		form.AddTitle(LoadResStrNoAmp(C4ResStrTableKey::IDS_MNU_WHITECHAT));
		form.AddCheck(LoadResStr(C4ResStrTableKey::IDS_CTL_WHITECHAT_INGAME), LoadResStr(C4ResStrTableKey::IDS_DESC_WHITECHAT_INGAME), &Config.General.UseWhiteIngameChat);
		form.AddCheck(LoadResStr(C4ResStrTableKey::IDS_CTL_WHITECHAT_LOBBY), LoadResStr(C4ResStrTableKey::IDS_DESC_WHITECHAT_LOBBY), &Config.General.UseWhiteLobbyChat);
		addButton(form, LoadResStr(C4ResStrTableKey::IDS_DLG_ADVANCED_SETTINGS), LoadResStr(C4ResStrTableKey::IDS_DESC_ADVANCED_SETTINGS), &C4StartupOptionsDlg::OnAdvancedConfigBtn);
		addButton(form, LoadResStr(C4ResStrTableKey::IDS_BTN_RESETCONFIG), LoadResStr(C4ResStrTableKey::IDS_DESC_RESETCONFIG), &C4StartupOptionsDlg::OnResetConfigBtn);
	}

	// page graphics
	{
		Form form{pSheetGraphics};
		// size of the display contents: applied with a button, because the whole menu changes
		const char *const applyText{LoadResStr(C4ResStrTableKey::IDS_BTN_TESTGRAPHICSSCALE)};
		const int32_t applyWdt{C4GUI::GetRes()->TextFont.GetTextWidth(applyText, true) + 32}, percentWdt{56};
		pScaleSlider = form.AddSlider(LoadResStr(C4ResStrTableKey::IDS_CTL_DISPLAYSIZE), LoadResStr(C4ResStrTableKey::IDS_DESC_DISPLAYSIZE), &C4StartupOptionsDlg::OnScaleSliderChanged, this, maxScale - minScale + 1, Config.Graphics.Scale - minScale, applyWdt + percentWdt);
		C4Rect rcSlider{pScaleSlider->GetBounds()};
		CStdFont &rUseFont{C4Startup::Get()->Graphics.BookFont};
		pScaleLabel = new C4GUI::Label("", rcSlider.x + rcSlider.Wdt + percentWdt - 10, rcSlider.GetMiddleY() - rUseFont.GetLineHeight() / 2, ARight, C4StartupFontClr, &rUseFont, false);
		form.GetWindow()->AddElement(pScaleLabel);
		form.GetWindow()->AddElement(new C4GUI::CallbackButton<C4StartupOptionsDlg>(applyText, {rcSlider.x + rcSlider.Wdt + percentWdt, rcSlider.GetMiddleY() - C4GUI_FieldHgt / 2, applyWdt, C4GUI_FieldHgt}, &C4StartupOptionsDlg::OnTestScaleBtn, this));
		OnScaleSliderChanged(Config.Graphics.Scale - minScale);
		pEffectLevelSlider = form.AddSlider(LoadResStrNoAmp(C4ResStrTableKey::IDS_CTL_SMOKE), LoadResStr(C4ResStrTableKey::IDS_MSG_PARTICLES_DESC), &C4StartupOptionsDlg::OnEffectsSliderChange, this, 301, Config.Graphics.SmokeLevel);
		form.AddCheck(LoadResStr(C4ResStrTableKey::IDS_CTL_GLASSEFFECTS), LoadResStr(C4ResStrTableKey::IDS_DESC_GLASSEFFECTS), &Config.Graphics.GlassEffects);
		form.AddCheck(LoadResStr(C4ResStrTableKey::IDS_CTL_DETAILEDGRAPHICS), LoadResStr(C4ResStrTableKey::IDS_DESC_DETAILEDGRAPHICS), &Config.Graphics.DetailedGraphics);
		form.AddCheck(LoadResStr(C4ResStrTableKey::IDS_MSG_FIREPARTICLES), LoadResStr(C4ResStrTableKey::IDS_MSG_FIREPARTICLES_DESC), &Config.Graphics.FireParticles);
		form.AddCheck(LoadResStr(C4ResStrTableKey::IDS_MSG_AUTOFRAMESKIP), LoadResStr(C4ResStrTableKey::IDS_DESC_AUTOFRAMESKIP), &Config.Graphics.AutoFrameSkip);
		form.AddCheck(LoadResStr(C4ResStrTableKey::IDS_CTL_DISABLEGAMMA), LoadResStr(C4ResStrTableKey::IDS_MSG_DISABLEGAMMA_DESC), &Config.Graphics.DisableGamma);
		form.AddCheck(LoadResStr(C4ResStrTableKey::IDS_MSG_SHOWFOLDERMAPS), LoadResStr(C4ResStrTableKey::IDS_DESC_SHOWFOLDERMAPS), &Config.Graphics.ShowFolderMaps);
		form.AddCheck(LoadResStr(C4ResStrTableKey::IDS_MSG_ADDPORTRAITS), LoadResStr(C4ResStrTableKey::IDS_MSG_ADDPORTRAITS_DESC), &Config.Graphics.AddNewCrewPortraits);
		form.AddCheck(LoadResStr(C4ResStrTableKey::IDS_MSG_STOREPORTRAITS), LoadResStr(C4ResStrTableKey::IDS_DESC_STOREPORTRAITS), &Config.Graphics.SaveDefaultPortraits);
	}

	// page sound
	{
		Form form{pSheetSound};
		form.AddSlider(LoadResStr(C4ResStrTableKey::IDS_CTL_MUSIC), LoadResStr(C4ResStrTableKey::IDS_DESC_VOLUMEMUSIC), &C4StartupOptionsDlg::OnMusicVolumeSliderChange, this, 101, Config.Sound.MusicVolume);
		form.AddSlider(LoadResStr(C4ResStrTableKey::IDS_CTL_SOUNDFX), LoadResStr(C4ResStrTableKey::IDS_DESC_VOLUMESOUND), &C4StartupOptionsDlg::OnSoundVolumeSliderChange, this, 101, Config.Sound.SoundVolume);
		form.AddTitle(LoadResStrNoAmp(C4ResStrTableKey::IDS_CTL_FRONTEND));
		pFEMusicCheck = form.AddCheck(new C4GUI::CheckBox(form.GetRow(C4GUI_FieldHgt), LoadResStr(C4ResStrTableKey::IDS_CTL_MUSIC), !!Config.Sound.FEMusic), LoadResStr(C4ResStrTableKey::IDS_DESC_MENUMUSIC));
		pFEMusicCheck->SetOnChecked(new C4GUI::CallbackHandler<C4StartupOptionsDlg>(this, &C4StartupOptionsDlg::OnFEMusicCheck));
		form.AddCheck(LoadResStr(C4ResStrTableKey::IDS_CTL_SOUNDFX), LoadResStr(C4ResStrTableKey::IDS_DESC_MENUSOUND), &Config.Sound.FESamples);
		form.AddTitle(LoadResStrNoAmp(C4ResStrTableKey::IDS_CTL_GAME));
		form.AddCheck(LoadResStr(C4ResStrTableKey::IDS_CTL_MUSIC), LoadResStr(C4ResStrTableKey::IDS_DESC_GAMEMUSIC), &Config.Sound.RXMusic);
		form.AddCheck(LoadResStr(C4ResStrTableKey::IDS_CTL_SOUNDFX), LoadResStr(C4ResStrTableKey::IDS_DESC_GAMESOUND), &Config.Sound.RXSound);
	}

	// page touch
	{
		Form form{pSheetTouch};
		form.AddCheck(LoadResStr(C4ResStrTableKey::IDS_CTL_TOUCHMIRRORED), LoadResStr(C4ResStrTableKey::IDS_DESC_TOUCHMIRRORED), &Config.Controls.TouchMirrored);
		form.AddCheck(LoadResStr(C4ResStrTableKey::IDS_CTL_TOUCHBUTTONS), LoadResStr(C4ResStrTableKey::IDS_DESC_TOUCHBUTTONS), &Config.Controls.TouchButtons);
	}

	// page keyboard controls
	const int32_t controlMargin{12};
	pSheetKeyboard->AddElement(new ControlConfigArea(pSheetKeyboard->GetClientRect(), controlMargin, controlMargin / 2, false, this));

	// page gamepad
	pSheetGamepad->AddElement(new ControlConfigArea(pSheetGamepad->GetClientRect(), controlMargin, controlMargin / 2, true, this));

	// page network
	{
		Form form{pSheetNetwork};
		const auto half = [](C4Rect row, const bool right)
		{
			const int32_t wdt{(row.Wdt - 16) / 2};
			return C4Rect{row.x + (right ? wdt + 16 : 0), row.y, wdt, row.Hgt - 6};
		};
		int nameWdt{200}, nameHgt{48};
		EditConfig::GetControlSize(&nameWdt, &nameHgt, "", false);
		const C4Rect nameRow{form.GetRow(nameHgt + 6)};
		pNetworkNickEdit = new EditConfig(half(nameRow, false), LoadResStr(C4ResStrTableKey::IDS_NET_USERNAME), &Config.Network.Nick, nullptr, false);
		pNetworkNickEdit->SetToolTip(LoadResStr(C4ResStrTableKey::IDS_NET_USERNAME_DESC));
		pNetworkNameEdit = new EditConfig(half(nameRow, true), LoadResStr(C4ResStrTableKey::IDS_NET_COMPUTERNAME), &Config.Network.LocalName, nullptr, false);
		pNetworkNameEdit->SetToolTip(LoadResStr(C4ResStrTableKey::IDS_NET_COMPUTERNAME_DESC));
		form.GetWindow()->AddElement(pNetworkNickEdit);
		form.GetWindow()->AddElement(pNetworkNameEdit);
		StdStrBuf NickBuf(Config.Network.Nick);
		if (!NickBuf.getLength()) NickBuf.Copy(Config.Network.LocalName);
		pNetworkNickEdit->GetEdit()->SetText(NickBuf.getData(), false);

		pLeagueServerCfg = nullptr;
		if (C4ConfigNetwork::InternetGames)
		{
			const char *const serverText{LoadResStr(C4ResStrTableKey::IDS_CTL_USEOTHERSERVER)};
			const C4Rect serverRow{form.GetRow(C4GUI_FieldHgt + 8)};
			pLeagueServerCfg = new NetworkServerAddressConfig(serverRow, serverText, &(Config.Network.UseAlternateServer), Config.Network.AlternateServerAddress,
				std::min<int32_t>(C4Startup::Get()->Graphics.BookFont.GetTextWidth(serverText, true) + C4GUI_CheckBoxSize + 24, serverRow.Wdt / 2));
			pLeagueServerCfg->SetToolTip(LoadResStr(C4ResStrTableKey::IDS_NET_MASTERSRV_DESC));
			form.GetWindow()->AddElement(pLeagueServerCfg);
			form.AddCheck(LoadResStr(C4ResStrTableKey::IDS_CTL_UPNP), LoadResStr(C4ResStrTableKey::IDS_DESC_UPNP), &Config.Network.EnableUPnP);
		}

		// players whom this player does not want to meet again
		addButton(form, LoadResStr(C4ResStrTableKey::IDS_DLG_BLOCKEDPLAYERS), LoadResStr(C4ResStrTableKey::IDS_MSG_BLOCKEDPLAYERS), &C4StartupOptionsDlg::OnBlockedPlayersBtn);

		int portHgt{48};
		NetworkPortConfig::GetControlSize(nullptr, &portHgt);
		const auto addPort = [&](const C4Rect &bounds, const char *const text, const char *const toolTip, int32_t &value, const int32_t defaultValue)
		{
			auto *const port = new NetworkPortConfig(bounds, text, &value, defaultValue);
			port->SetToolTip(toolTip);
			form.GetWindow()->AddElement(port);
			return port;
		};
		const C4Rect portRow1{form.GetRow(portHgt + 6)}, portRow2{form.GetRow(portHgt + 6)};
		pPortCfgTCP = addPort(half(portRow1, false), LoadResStr(C4ResStrTableKey::IDS_NET_PORT_TCP), LoadResStr(C4ResStrTableKey::IDS_NET_PORT_TCP_DESC), Config.Network.PortTCP, C4NetStdPortTCP);
		pPortCfgUDP = addPort(half(portRow1, true), LoadResStr(C4ResStrTableKey::IDS_NET_PORT_UDP), LoadResStr(C4ResStrTableKey::IDS_NET_PORT_UDP_DESC), Config.Network.PortUDP, C4NetStdPortUDP);
		pPortCfgRef = addPort(half(portRow2, false), LoadResStr(C4ResStrTableKey::IDS_NET_PORT_REFERENCE), LoadResStr(C4ResStrTableKey::IDS_NET_PORT_REFERENCE_DESC), Config.Network.PortRefServer, C4NetStdPortRefServer);
		pPortCfgDsc = addPort(half(portRow2, true), LoadResStr(C4ResStrTableKey::IDS_NET_PORT_DISCOVERY), LoadResStr(C4ResStrTableKey::IDS_NET_PORT_DISCOVERY_DESC), Config.Network.PortDiscovery, C4NetStdPortDiscovery);
	}

	// page log
	pSheetLog->AddElement(new C4LogSheet{pSheetLog->GetClientRect()});

	// page release notes
	{
		C4Rect notesBounds{pSheetNotes->GetClientRect()};
		notesBounds.x += 6; notesBounds.Wdt -= 12;
		auto *const notes = new C4GUI::TextWindow(notesBounds, 0, 0, 0, 200, 16000, "  ", true);
		notes->SetDecoration(false, false, nullptr, true);
		pSheetNotes->AddElement(notes);
		for (const auto &[title, text] : C4Startup::GetReleaseNotes())
		{
			notes->AddTextLine(title.c_str(), &C4GUI::GetRes()->CaptionFont, C4GUI::MenuDesign::Accent, false, false);
			std::istringstream lines{text};
			for (std::string line; std::getline(lines, line, '|'); )
				notes->AddTextLine(line.c_str(), &C4Startup::Get()->Graphics.BookFont, C4StartupFontClr, false, false);
			notes->AddTextLine(" ", &C4Startup::Get()->Graphics.BookFont, C4StartupFontClr, false, false);
		}
		notes->UpdateHeight();
	}

	// initial focus is on tab selection
	SetFocus(pOptionsTabular, false);
}

C4StartupOptionsDlg::~C4StartupOptionsDlg()
{
	delete pKeyToggleMusic;
	delete pKeyBack;
}

void C4StartupOptionsDlg::OnClosed(bool fOK)
{
	// callback when dlg got closed - save config
	SaveConfig(true, false);
	C4StartupDlg::OnClosed(fOK);
}

int32_t C4StartupOptionsDlg::FairCrewSlider2Strength(int32_t iSliderVal)
{
	// slider linear in rank to value linear in exp
	return int32_t(pow(double(iSliderVal) / 9.5, 1.5) * 1000.0);
}

int32_t C4StartupOptionsDlg::FairCrewStrength2Slider(int32_t iStrengthVal)
{
	// value linear in exp to slider linear in rank
	return int32_t(pow(double(iStrengthVal) / 1000.0, 1.0 / 1.5) * 9.5);
}

void C4StartupOptionsDlg::OnFairCrewStrengthSliderChange(int32_t iNewVal)
{
	// fair crew strength determined by exponential fn
	Config.General.FairCrewStrength = FairCrewSlider2Strength(iNewVal);
}

void C4StartupOptionsDlg::OnBlockedPlayersBtn(C4GUI::Control *btn)
{
	GetScreen()->ShowRemoveDlg(new C4BlockedPlayersDlg{});
}

void C4StartupOptionsDlg::OnResetConfigBtn(C4GUI::Control *btn)
{
	// confirmation
	StdStrBuf sWarningText; sWarningText.Copy(LoadResStr(C4ResStrTableKey::IDS_MSG_PROMPTRESETCONFIG));
	sWarningText.AppendChar('|');
	sWarningText.Append(LoadResStr(C4ResStrTableKey::IDS_MSG_RESTARTCHANGECFG));
	if (!GetScreen()->ShowMessageModal(sWarningText.getData(), LoadResStr(C4ResStrTableKey::IDS_BTN_RESETCONFIG), C4GUI::MessageDialog::btnYesNo, C4GUI::Ico_Notify))
		// user cancelled
		return;
	// reset cfg
	Config.Default();
	Config.fConfigLoaded = true;
	// engine must be restarted now, because some crucial fields such as resolution and used gfx engine do not match their initialization
	Application.Quit();
}

void C4StartupOptionsDlg::OnAdvancedConfigBtn(C4GUI::Control *)
{
	if (C4StartupOptionsAdvancedConfigDialog::ShowModal(Game.pGUI))
	{
		RecreateDialog(false);
	}
}

std::int32_t C4StartupOptionsDlg::GetPage()
{
	return pOptionsTabular->GetActiveSheetIndex();
}

void C4StartupOptionsDlg::SetPage(const std::int32_t page)
{
	pOptionsTabular->SelectSheet(page, false);
}

void C4StartupOptionsDlg::OnScaleSliderChanged(int32_t val)
{
	iNewScale = val + minScale;
	pScaleLabel->SetText(std::format("{} %", iNewScale).c_str());
}

void C4StartupOptionsDlg::OnTestScaleBtn(C4GUI::Control *)
{
	const auto oldScaleInt = Config.Graphics.Scale;
	const auto oldScale = Application.GetScale();
	if (iNewScale == oldScaleInt) return;

	const auto oldResX = Config.Graphics.ResX;
	const auto oldResY = Config.Graphics.ResY;

	Config.Graphics.Scale = iNewScale;
	const auto realResX = static_cast<int32_t>(floorf(oldResX * oldScale));
	const auto realResY = static_cast<int32_t>(floorf(oldResY * oldScale));

	Application.SetResolution(realResX, realResY);
	Application.SetGameFont(Config.General.RXFontName, Config.General.RXFontSize);

	// do it manually and temporarily here, beacuse RecreateDialog would delete this the second time which leads to a crash after this function returns
	FadeOut(true);

	int32_t iPage = pOptionsTabular->GetActiveSheetIndex();
	std::unique_ptr<C4StartupOptionsDlg> pNewDlg{new C4StartupOptionsDlg};
	pNewDlg->FadeIn(Game.pGUI);
	pNewDlg->pOptionsTabular->SelectSheet(iPage, false);
	pNewDlg->fCanGoBack = false;

	ResChangeConfirmDlg *pConfirmDlg = new ResChangeConfirmDlg;

	if (!GetScreen()->ShowModalDlg(pConfirmDlg, true))
	{
		Config.Graphics.Scale = oldScaleInt;

		if (C4GUI::IsGUIValid())
		{
			Application.SetResolution(realResX, realResY);
			Application.SetGameFont(Config.General.RXFontName, Config.General.RXFontSize);
		}
		else
		{
			// make sure config is restored even if the program is closed during the confirmation dialog
			Config.Graphics.ResX = oldResX;
			Config.Graphics.ResY = oldResY;
		}
	}

	RecreateDialog(false);
}

bool C4StartupOptionsDlg::SaveConfig(bool fForce, bool fKeepOpen)
{
	// prevent double save
	if (fConfigSaved) return true;
	// store some config values
	SaveGfxTroubleshoot();
	// save any config fields that are not stored directly; return whether all values are OK
	// check port validity
	if (!fForce)
	{
		StdStrBuf strError(LoadResStr(C4ResStrTableKey::IDS_ERR_CONFIG));
		if (pPortCfgTCP->GetPort() > 0 && pPortCfgTCP->GetPort() == pPortCfgRef->GetPort())
		{
			GetScreen()->ShowMessage(LoadResStr(C4ResStrTableKey::IDS_NET_ERR_PORT_TCPREF), strError.getData(), C4GUI::Ico_Error);
			return false;
		}
		if (pPortCfgUDP->GetPort() > 0 && pPortCfgUDP->GetPort() == pPortCfgDsc->GetPort())
		{
			GetScreen()->ShowMessage(LoadResStr(C4ResStrTableKey::IDS_NET_ERR_PORT_UDPDISC), strError.getData(), C4GUI::Ico_Error);
			return false;
		}
	}
	pPortCfgTCP->SavePort();
	pPortCfgUDP->SavePort();
	pPortCfgRef->SavePort();
	pPortCfgDsc->SavePort();
	if (pLeagueServerCfg) pLeagueServerCfg->Save2Config();
	pNetworkNameEdit->Save2Config();
	pNetworkNickEdit->Save2Config();
	// if nick is same as LocalName, don't save in config
	// so LocalName updates will change the nick as well
	if (SEqual(Config.Network.Nick.getData(), Config.Network.LocalName.getData())) Config.Network.Nick.Clear();
	// make sure config is saved, in case the game crashes later on or another instance is started
	Config.Save();
	if (!fKeepOpen) fConfigSaved = true;
	// done; config OK
	return true;
}

void C4StartupOptionsDlg::DoBack()
{
	if (!SaveConfig(false, false)) return;
	// back 2 main
	C4Startup::Get()->SwitchDialog(fCanGoBack ? (C4Startup::SDID_Back) : (C4Startup::SDID_Main));
}

void C4StartupOptionsDlg::UpdateLanguage()
{
	// find currently specified language in language list and display its info
	const C4LanguageInfo *const info{Languages.FindInfo(Config.General.Language)};
	if (info)
	{
		pLangCombo->SetText(std::format("{}{} - {}", info->Code[0], info->Code[1], info->Name.c_str()).c_str());
	}
	else
	{
		pLangCombo->SetText(std::format("unknown ({})", +Config.General.Language).c_str());
		return; // no need to mess with fallbacks
	}
	// update language fallbacks
	char *szLang = Config.General.LanguageEx;
	szLang[0] = info->Code[0];
	szLang[1] = info->Code[1];
	szLang[2] = '\0';
	if (!info->Fallback.empty())
	{
		SAppend(",", szLang);
		Config.General.GetLanguageSequence(info->Fallback.c_str(), szLang + SLen(szLang));
	}
	// internal fallbacks
	if (!SSearch(Config.General.LanguageEx, "US"))
	{
		if (*szLang) SAppendChar(',', szLang);
		SAppend("US", szLang);
	}
	if (!SSearch(Config.General.LanguageEx, "DE"))
	{
		if (*szLang) SAppendChar(',', szLang);
		SAppend("DE", szLang);
	}
}

void C4StartupOptionsDlg::OnLangComboFill(C4GUI::ComboBox_FillCB *pFiller)
{
	// fill with all possible languages
	for (const auto &info : Languages)
	{
		pFiller->AddEntry(std::format("{}{} - {}", info.Code[0], info.Code[1], info.Name.c_str()).c_str(), static_cast<unsigned char>(info.Code[0]) + (static_cast<unsigned char>(info.Code[1]) << 8));
	}
}

bool C4StartupOptionsDlg::OnLangComboSelChange(C4GUI::ComboBox *pForCombo, int32_t idNewSelection)
{
	// set new language by two-character-code
	Config.General.Language[0] = idNewSelection & 0xff;
	Config.General.Language[1] = (idNewSelection & 0xff00) >> 8;
	Config.General.Language[2] = '\0';
	UpdateLanguage();
	Languages.LoadLanguage(Config.General.LanguageEx);
	// recreate everything to reflect language changes
	RecreateDialog(true);
	return true;
}

void C4StartupOptionsDlg::UpdateFontControls()
{
	// display current language and size in comboboxes
	pFontFaceCombo->SetText(Config.General.RXFontName);
	pFontSizeCombo->SetText(std::to_string(Config.General.RXFontSize).c_str());
}

const char *DefaultFonts[] = { "Arial Unicode MS", "Comic Sans MS", "Endeavour", "Verdana", nullptr };

void C4StartupOptionsDlg::OnFontFaceComboFill(C4GUI::ComboBox_FillCB *pFiller)
{
	// 2do: enumerate Fonts.txt fonts; then enumerate system fonts
	for (int32_t i = 0; DefaultFonts[i]; ++i) pFiller->AddEntry(DefaultFonts[i], i);
}

void C4StartupOptionsDlg::OnFontSizeComboFill(C4GUI::ComboBox_FillCB *pFiller)
{
	// 2do: enumerate possible font sizes by the font here
	// 2do: Hide font sizes that would be too large for the selected resolution
	pFiller->AddEntry("8", 8);
	pFiller->AddEntry("10", 10);
	pFiller->AddEntry("12", 12);
	pFiller->AddEntry("14", 14);
	pFiller->AddEntry("16", 16);
	pFiller->AddEntry("18", 18);
	pFiller->AddEntry("20", 20);
	pFiller->AddEntry("24", 24);
	pFiller->AddEntry("28", 28);
}

bool C4StartupOptionsDlg::OnFontComboSelChange(C4GUI::ComboBox *pForCombo, int32_t idNewSelection)
{
	// set new value
	const char *szNewFontFace = Config.General.RXFontName;
	int32_t iNewFontSize = Config.General.RXFontSize;
	if (pForCombo == pFontFaceCombo)
		szNewFontFace = DefaultFonts[idNewSelection];
	else if (pForCombo == pFontSizeCombo)
		iNewFontSize = idNewSelection;
	else
		// can't happen
		return true;
	// set new fonts
	if (!Application.SetGameFont(szNewFontFace, iNewFontSize))
	{
		GetScreen()->ShowErrorMessage(LoadResStr(C4ResStrTableKey::IDS_ERR_INITFONTS));
		return true;
	}
	// recreate everything to reflect font changes
	RecreateDialog(true);
	return true;
}





void C4StartupOptionsDlg::RecreateDialog(bool fFade)
{
	// MUST fade for now, or calling function will fail because dialog is deleted immediately
	fFade = true;
	// this actually breaks the possibility to go back :(
	int32_t iPage = pOptionsTabular->GetActiveSheetIndex();
	C4StartupOptionsDlg *pNewDlg = static_cast<C4StartupOptionsDlg *>(C4Startup::Get()->SwitchDialog(C4Startup::SDID_Options, fFade));
	pNewDlg->pOptionsTabular->SelectSheet(iPage, false);
	pNewDlg->fCanGoBack = false;
}

void C4StartupOptionsDlg::SaveGfxTroubleshoot()
{
	lpDDraw->InvalidateDeviceObjects();
	lpDDraw->RestoreDeviceObjects();
}

void C4StartupOptionsDlg::OnEffectsSliderChange(int32_t iNewVal)
{
	Config.Graphics.SmokeLevel = iNewVal;
}

void C4StartupOptionsDlg::OnFEMusicCheck(C4GUI::Element *pCheckBox)
{
	// option change is reflected immediately
	bool fIsOn = static_cast<C4GUI::CheckBox *>(pCheckBox)->GetChecked();
	if ((Config.Sound.FEMusic = fIsOn))
	{
		Application.MusicSystem->PlayFrontendMusic();
	}
	else
	{
		Application.MusicSystem->Stop();
	}
}

void C4StartupOptionsDlg::OnMusicVolumeSliderChange(int32_t iNewVal)
{
	// option change is reflected immediately;
	Config.Sound.MusicVolume = iNewVal;
	Application.MusicSystem->UpdateVolume();
}

void C4StartupOptionsDlg::OnSoundVolumeSliderChange(int32_t iNewVal)
{
	// sound system reads this value directly
	Config.Sound.SoundVolume = iNewVal;
	// test sound
	StartSoundEffect("ArrowHit", false, 100, nullptr);
}

bool C4StartupOptionsDlg::KeyMusicToggle()
{
	// do toggle and reflect in checkbox
	pFEMusicCheck->SetChecked(Application.MusicSystem->ToggleOnOff());
	// key processed
	return true;
}

int32_t C4StartupOptionsDlg::EditConfig::GetIntVal()
{
	return atoi(GetEdit()->GetText());
}

void C4StartupOptionsDlg::EditConfig::SetIntVal(int32_t iToVal)
{
	GetEdit()->SetText(std::format("{}", iToVal).c_str(), false);
}
