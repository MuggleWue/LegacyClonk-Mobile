/*
 * LegacyClonk
 *
 * Copyright (c) 2026, The OpenClonk Team and contributors
 * Copyright (c) 2026, The LegacyClonk Team and contributors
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

#include "C4LogSheet.h"

#include "C4Application.h"
#include "C4Game.h"
#include "C4GuiDesign.h"
#include "C4GuiResource.h"
#include "C4Log.h"
#include "C4Mobile.h"
#include "C4NetworkLog.h"
#include "C4PerformanceMonitor.h"
#include "C4ResStrTable.h"
#include "C4TextEncoding.h"
#include "StdFile.h"

#include <algorithm>
#include <array>
#include <deque>
#include <initializer_list>
#include <sstream>
#include <tuple>
#include <utility>

using C4GUI::MenuDesign::DrawInset;
namespace MenuDesign = C4GUI::MenuDesign;

namespace
{
bool Contains(const std::string_view line, const std::initializer_list<const char *> texts)
{
	return std::ranges::any_of(texts, [line](const char *const text) { return line.find(text) != std::string_view::npos; });
}
}

void C4LogSheet::FilterButton::OnPress()
{
	page.filter = filter;
	page.Reload();
}

void C4LogSheet::FilterButton::DrawElement(C4FacetEx &cgo)
{
	const float x{static_cast<float>(cgo.TargetX + rcBounds.x)}, y{static_cast<float>(cgo.TargetY + rcBounds.y)};
	const bool active{page.filter == filter};
	DrawInset(cgo.Surface, x, y, rcBounds.Wdt, rcBounds.Hgt, active || fDown ? MenuDesign::Selection : MenuDesign::ButtonSecondary,
		HasDrawFocus() || fMouseOver ? MenuDesign::Accent : 0x00000000, rcBounds.Hgt / 2.0f);
	CStdFont &font{C4GUI::GetRes()->TextFont};
	Application.DDraw->TextOut(sText.getData(), font, 1.0f, cgo.Surface, cgo.TargetX + rcBounds.GetMiddleX(), cgo.TargetY + rcBounds.y + (rcBounds.Hgt - font.GetLineHeight()) / 2,
		active ? 0xffffffff : MenuDesign::TextPrimary, ACenter, true);
}

C4LogSheet::C4LogSheet(const C4Rect &bounds)
{
	SetBounds(bounds);
	const int32_t gap{8}, hgt{MenuDesign::TouchTargetHeight(36)};
	CStdFont &font{C4GUI::GetRes()->TextFont};
	const C4Rect area{gap, gap, bounds.Wdt - 2 * gap, bounds.Hgt - 2 * gap};
	const auto buttonWidth = [&font](const char *const text)
	{
		StdStrBuf shown{text};
		char hotkey;
		C4GUI::ExpandHotkeyMarkup(shown, hotkey);
		return font.GetTextWidth(shown.getData(), true) + 28;
	};

	int32_t x{area.x};
	const std::pair<const char *, Filter> filters[]{
		{LoadResStr(C4ResStrTableKey::IDS_LOG_ALL), Filter::All},
		{LoadResStr(C4ResStrTableKey::IDS_LOG_ERRORS), Filter::Errors},
		{LoadResStr(C4ResStrTableKey::IDS_LOG_PERFORMANCE), Filter::Performance},
		{LoadResStr(C4ResStrTableKey::IDS_LOG_NETWORK), Filter::Network}
	};
	for (const auto &[text, value] : filters)
	{
		const int32_t wdt{buttonWidth(text)};
		AddElement(new FilterButton{text, C4Rect{x, area.y, wdt, hgt}, *this, value});
		x += wdt + 4;
	}

	// Actions at the right, or in a row at the bottom if they do not fit
	const std::tuple<const char *, const char *, void (C4LogSheet::*)(C4GUI::Control *)> actions[]{
		{LoadResStr(C4ResStrTableKey::IDS_BTN_LOGDELETE), LoadResStr(C4ResStrTableKey::IDS_DLGTIP_LOGDELETE), &C4LogSheet::OnDeleteBtn},
		{LoadResStr(C4ResStrTableKey::IDS_BTN_LOGEXPORT), LoadResStr(C4ResStrTableKey::IDS_DLGTIP_LOGEXPORT), &C4LogSheet::OnExportBtn},
		{LoadResStr(C4ResStrTableKey::IDS_BTN_RELOAD), LoadResStr(C4ResStrTableKey::IDS_DLGTIP_LOGRELOAD), &C4LogSheet::OnReloadBtn}
	};
	int32_t actionsWdt{0};
	for (const auto &action : actions) actionsWdt += buttonWidth(std::get<0>(action)) + gap;
	const bool oneRow{x + actionsWdt <= area.x + area.Wdt};
	const int32_t actionsY{oneRow ? area.y : area.y + area.Hgt - hgt};
	int32_t right{area.x + area.Wdt};
	for (const auto &[text, tip, callback] : actions)
	{
		const int32_t wdt{buttonWidth(text)};
		auto *const button = new C4GUI::CallbackButton<C4LogSheet>{text, C4Rect{right - wdt, actionsY, wdt, hgt}, callback, this};
		button->SetToolTip(tip);
		AddElement(button);
		right -= wdt + gap;
	}

	int32_t y{area.y + hgt + gap};
	AddElement(summary = new C4GUI::Label{"", area.x + 6, y, ALeft, MenuDesign::TextSecondary, &font, false});
	y += font.GetLineHeight() + 4;
	C4Rect textArea{area.x, y, area.Wdt, area.y + area.Hgt - y - (oneRow ? 0 : hgt + gap)};
	AddElement(logText = new C4GUI::TextWindow{textArea, 0, 0, 0, 100000, 1024 * 1024, "", false});
	logText->SetDecoration(false, false, nullptr, true);
	Reload();
}

C4LogSheet::Kind C4LogSheet::GetKind(const std::string_view line, const bool network)
{
	// (names of players and files could look like something else)
	if (network) return Contains(line, {C4NetworkLog::TagProblem}) ? Kind::Error : Contains(line, {C4NetworkLog::GameStart}) ? Kind::NetworkGame : Kind::Normal;
	if (Contains(line, {"[CRASH]", "Caught signal", "[Android runtime crash]"})) return Kind::Crash;
	if (Contains(line, {C4PerformanceMonitor::TagDrop})) return Kind::Drop;
	if (Contains(line, {C4PerformanceMonitor::TagSummary})) return Kind::Performance;
	if (Contains(line, {"[error]", "[warning]", "[critical]", "ERROR", "Error", "error:", "WARNING", "Warning", "FATAL", "Exception", "Fehler", "failed"})) return Kind::Error;
	return Kind::Normal;
}

void C4LogSheet::Reload()
{
	CStdFont &font{C4GUI::GetRes()->TextFont};
	const auto addLine = [&font, this](const std::string &text, const std::uint32_t clr) { logText->AddTextLine(text.empty() ? " " : text.c_str(), &font, clr, false, false); };
	logText->ClearText(false);
	const bool network{filter == Filter::Network};
	const std::string log{(network ? Game.Network.NetLog.GetContents() : ReadLogFile(GetLogFilePath())).value_or("")};

	// The numbers are of the whole file, but only the end of it is shown.
	constexpr std::size_t maxDisplaySize{96 * 1024};
	struct Line { std::string text; Kind kind; };
	std::deque<Line> lines;
	std::size_t shownSize{0};
	bool truncated{false}, inDetails{false};
	int32_t crashes{0}, errors{0}, drops{0}, networkGames{0};
	std::istringstream stream{log};
	for (std::string text; std::getline(stream, text); )
	{
		if (!text.empty() && text.back() == '\r') text.pop_back();
		Kind kind{GetKind(text, network)};
		// what follows a crash without a time belongs to it: stack trace
		const bool hasTime{text.size() > 5 && text[0] == '[' && text[1] == '2' && text[5] == '-'};
		if (hasTime) inDetails = false;
		if (kind == Kind::Crash)
		{
			// The note at the next start is about the same crash.
			if (!Contains(text, {"Details are above"})) ++crashes;
			inDetails = !hasTime;
		}
		else if (inDetails) kind = Kind::Crash;
		else if (kind == Kind::Error) ++errors;
		else if (kind == Kind::NetworkGame) ++networkGames;
		else if (kind == Kind::Drop && !Contains(text, {"drop ended"})) ++drops;
		if (filter == Filter::Errors && kind != Kind::Crash && kind != Kind::Error) continue;
		if (filter == Filter::Performance && kind != Kind::Drop && kind != Kind::Performance) continue;
		shownSize += text.size();
		lines.push_back({std::move(text), kind});
		while (shownSize > maxDisplaySize)
		{
			shownSize -= lines.front().text.size();
			lines.pop_front();
			truncated = true;
		}
	}
	if (truncated) addLine(LoadResStr(C4ResStrTableKey::IDS_MSG_LOGTRUNCATED), MenuDesign::TextSecondary);
	if (lines.empty())
	{
		addLine(network ? LoadResStr(C4ResStrTableKey::IDS_MSG_NETLOGEMPTY) : log.empty() ? LoadResStr(C4ResStrTableKey::IDS_MSG_LOGEMPTY) : LoadResStr(C4ResStrTableKey::IDS_MSG_LOGNOENTRIES), MenuDesign::TextSecondary);
	}
	for (const auto &[text, kind] : lines)
	{
		addLine(TextEncodingConverter.Utf8ToClonk(std::string_view{text}), kind == Kind::Crash ? 0xffff8a80 : kind == Kind::Error ? 0xffffb4a8 : kind == Kind::Drop ? 0xffffd479 :
			kind == Kind::Performance || kind == Kind::NetworkGame ? 0xff9fd0ff : 0xffe0e6ee);
	}
	// at the end, as this is what is seen first
	if (network) addLine(LoadResStr(C4ResStrTableKey::IDS_MSG_NETLOGINFO), MenuDesign::TextSecondary);
	logText->UpdateHeight();
	logText->ScrollToBottom();

	const std::size_t size{(log.size() + 1023) / 1024};
	summary->SetText(network
		? LoadResStr(C4ResStrTableKey::IDS_MSG_NETLOGSUMMARY, networkGames, errors, size)
		: LoadResStr(C4ResStrTableKey::IDS_MSG_LOGSUMMARY, crashes, errors, drops, size));
}

void C4LogSheet::OnDeleteBtn(C4GUI::Control *)
{
	const bool network{filter == Filter::Network};
	const char *const caption{LoadResStr(C4ResStrTableKey::IDS_DLG_LOG)};
	if (!GetScreen()->ShowMessageModal(network ? LoadResStr(C4ResStrTableKey::IDS_MSG_NETLOGDELETE) : LoadResStr(C4ResStrTableKey::IDS_MSG_LOGDELETE), caption, C4GUI::MessageDialog::btnYesNo, C4GUI::Ico_Confirm)) return;
	if (!(network ? Game.Network.NetLog.Clear() : Application.LogSystem.ClearLog()))
	{
		GetScreen()->ShowMessageModal(LoadResStr(C4ResStrTableKey::IDS_MSG_LOGDELETEERROR), caption, C4GUI::MessageDialog::btnOK, C4GUI::Ico_Error);
	}
	Reload();
}

void C4LogSheet::OnExportBtn(C4GUI::Control *)
{
	const std::string path{filter == Filter::Network ? C4NetworkLog::GetPath() : GetLogFilePath()};
	const char *const caption{LoadResStr(C4ResStrTableKey::IDS_DLG_LOG)};
	if (filter == Filter::Network && !FileExists(path.c_str()))
	{
		GetScreen()->ShowMessageModal(LoadResStr(C4ResStrTableKey::IDS_MSG_NETLOGEMPTY), caption, C4GUI::MessageDialog::btnOK, C4GUI::Ico_Notify);
		return;
	}
	std::string target;
	if (!C4Mobile::ExportFile(path, target))
	{
		GetScreen()->ShowMessageModal(LoadResStr(C4ResStrTableKey::IDS_MSG_LOGEXPORTERROR), caption, C4GUI::MessageDialog::btnOK, C4GUI::Ico_Error);
	}
	else if (!target.empty())
	{
		GetScreen()->ShowMessageModal(LoadResStr(C4ResStrTableKey::IDS_MSG_LOGEXPORTSUCCESS, target).c_str(), caption, C4GUI::MessageDialog::btnOK, C4GUI::Ico_Notify);
	}
}
