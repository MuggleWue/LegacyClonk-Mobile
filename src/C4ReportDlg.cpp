/*
 * LegacyClonk
 *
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

#include "C4ReportDlg.h"

#include "C4Application.h"
#include "C4Client.h"
#include "C4Config.h"
#include "C4Game.h"
#include "C4GuiResource.h"
#include "C4Network2Reference.h"
#include "C4OpenURL.h"
#include "C4ResStrTable.h"
#include "C4TextEncoding.h"
#include "C4Version.h"

#include <algorithm>
#include <array>
#include <ctime>
#include <format>
#include <utility>
#include "C4GuiDesign.h"

namespace
{
	constexpr std::int32_t Margin{12}, Gap{8};

	constexpr std::array<C4ResStrTableKeyFormat<>, 6> Reasons
	{
		C4ResStrTableKey::IDS_REPORT_INSULT, C4ResStrTableKey::IDS_REPORT_HATE, C4ResStrTableKey::IDS_REPORT_SEXUAL,
		C4ResStrTableKey::IDS_REPORT_NAME, C4ResStrTableKey::IDS_REPORT_SPAM, C4ResStrTableKey::IDS_REPORT_OTHER
	};

	std::int32_t GetDialogWidth()
	{
		return std::min<std::int32_t>(600, C4GUI::Screen::GetScreenS()->GetClientRect().Wdt - 16);
	}

	std::int32_t GetDialogHeight()
	{
		return std::min<std::int32_t>(420, C4GUI::Screen::GetScreenS()->GetClientRect().Hgt - 16);
	}

	// Adds a text of several lines and returns its height
	std::int32_t AddText(C4GUI::Dialog &dlg, const char *const text, const C4Rect &bounds)
	{
		CStdFont &font{C4GUI::GetRes()->TextFont};
		StdStrBuf broken;
		const std::int32_t height{font.BreakMessage(text, bounds.Wdt, &broken, true)};
		dlg.AddElement(new C4GUI::Label{broken.getData(), C4Rect{bounds.x, bounds.y, bounds.Wdt, height}, ALeft, C4GUI_MessageFontClr, &font, false, false});
		return height;
	}

	// A button with a text that may be longer than the button
	class TextButton : public C4GUI::Button
	{
	public:
		TextButton(const char *const text, const C4Rect &bounds) : Button{text, bounds} {}

	protected:
		virtual bool IsHighlighted() const { return false; }
		virtual const char *GetAction() const { return nullptr; } // what a click does, at the right

		void DrawElement(C4FacetEx &cgo) override
		{
			const std::int32_t x{cgo.TargetX + rcBounds.x}, y{cgo.TargetY + rcBounds.y};
			const bool focused{HasDrawFocus() || fMouseOver};
			const bool highlighted{IsHighlighted() || fDown};
			C4GUI::MenuDesign::DrawInset(cgo.Surface, x, y, rcBounds.Wdt, rcBounds.Hgt, highlighted ? C4GUI::MenuDesign::Selection : C4GUI::MenuDesign::ButtonSecondary, highlighted || focused ? C4GUI::MenuDesign::Accent : C4GUI::MenuDesign::Stroke);

			CStdFont &font{C4GUI::GetRes()->TextFont};
			const auto draw = [&](const char *const text, const float textX, const std::int32_t room, const std::uint32_t color, const int align)
			{
				std::int32_t width, height;
				font.GetTextExtent(text, width, height, false);
				const float zoom{width > room ? std::max(0.6f, static_cast<float>(room) / static_cast<float>(width)) : 1.0f};
				lpDDraw->TextOut(text, font, zoom, cgo.Surface, static_cast<std::int32_t>(textX),
					y + static_cast<std::int32_t>((static_cast<float>(rcBounds.Hgt) - static_cast<float>(font.GetLineHeight()) * zoom) / 2), color, align, false);
			};
			if (const char *const action{GetAction()})
			{
				std::int32_t width, height;
				font.GetTextExtent(action, width, height, false);
				draw(sText.getData(), static_cast<float>(x + 10), rcBounds.Wdt - width - 36, 0xffffffff, ALeft);
				draw(action, static_cast<float>(x + rcBounds.Wdt - 10), width, C4GUI_CaptionFontClr, ARight);
			}
			else
			{
				draw(sText.getData(), static_cast<float>(x) + static_cast<float>(rcBounds.Wdt) / 2, rcBounds.Wdt - 12, 0xffffffff, ACenter);
			}
		}
	};

	std::string Shorten(const std::string &text, const std::size_t length)
	{
		return text.size() <= length ? text : text.substr(0, length) + "...";
	}
}

// Report

class C4ReportDlg::ReasonButton : public TextButton
{
public:
	ReasonButton(C4ReportDlg &dlg, const std::size_t reason, const C4Rect &bounds)
		: TextButton{LoadResStr(Reasons[reason]), bounds}, dlg{dlg}, reason{reason} {}

protected:
	void OnPress() override { dlg.reason = reason; }
	bool IsHighlighted() const override { return dlg.reason == reason; }

private:
	C4ReportDlg &dlg;
	const std::size_t reason;
};

C4ReportDlg::C4ReportDlg(Subject newSubject)
	: Dialog{GetDialogWidth(), 300 /* set below */, (newSubject.isGame
		? LoadResStr(C4ResStrTableKey::IDS_REPORT_TITLEGAME, newSubject.game)
		: LoadResStr(C4ResStrTableKey::IDS_REPORT_TITLE, newSubject.person.name)).c_str(), false},
	subject{std::move(newSubject)}
{
	CStdFont &font{C4GUI::GetRes()->TextFont};
	const std::int32_t width{GetClientRect().Wdt - 2 * Margin};
	const std::int32_t halfWidth{(width - Gap) / 2};
	std::int32_t y{Gap};

	const std::int32_t reasonHeight{std::max<std::int32_t>(C4GUI_ButtonHgt, font.GetLineHeight() + 8)};
	for (std::size_t i{0}; i < Reasons.size(); ++i)
	{
		const auto column = static_cast<std::int32_t>(i % 2), row = static_cast<std::int32_t>(i / 2);
		AddElement(new ReasonButton{*this, i, C4Rect{Margin + column * (halfWidth + Gap), y + row * (reasonHeight + Gap), halfWidth, reasonHeight}});
	}
	y += static_cast<std::int32_t>((Reasons.size() + 1) / 2) * (reasonHeight + Gap);

	const std::int32_t checkHeight{font.GetLineHeight()};
	blockCheck = new C4GUI::CheckBox{C4Rect{Margin, y, width, checkHeight}, LoadResStrChoice(subject.isGame, C4ResStrTableKey::IDS_REPORT_BLOCKHOST, C4ResStrTableKey::IDS_REPORT_BLOCK), true};
	AddElement(blockCheck);
	y += checkHeight + Gap;

	y += AddText(*this, LoadResStr(C4ResStrTableKey::IDS_REPORT_HINT), C4Rect{Margin, y, width, 0}) + Gap;

	AddElement(C4GUI::newCancelButton(C4Rect{Margin, y, halfWidth, C4GUI_ButtonHgt}));
	AddElement(new C4GUI::CloseButton{LoadResStr(C4ResStrTableKey::IDS_REPORT_SEND), C4Rect{Margin + halfWidth + Gap, y, halfWidth, C4GUI_ButtonHgt}, true});
	SetClientSize(GetClientRect().Wdt, y + C4GUI_ButtonHgt + Margin);
}

std::string C4ReportDlg::GetReport() const
{
	const auto line = [](const C4ResStrTableKeyFormat<> name, const std::string &value)
	{
		return value.empty() ? std::string{} : std::format("{}: {}\n", LoadResStr(name), value);
	};

	std::string person{subject.person.name};
	if (!subject.person.id.empty()) person += std::format(" ({})", subject.person.id);
	std::array<char, 32> date{};
	const std::time_t now{std::time(nullptr)};
	if (const std::tm *const local{std::localtime(&now)}) std::strftime(date.data(), date.size(), "%Y-%m-%d %H:%M", local);

	std::string text{line(C4ResStrTableKey::IDS_REPORT_REASON, LoadResStr(Reasons[reason]))};
	if (subject.isGame) text += line(C4ResStrTableKey::IDS_REPORT_HOST, person);
	else text += line(C4ResStrTableKey::IDS_REPORT_PLAYER, person);
	text += line(C4ResStrTableKey::IDS_REPORT_GAME, subject.game);
	text += line(C4ResStrTableKey::IDS_CTL_COMMENT, subject.comment);
	text += line(C4ResStrTableKey::IDS_REPORT_TIME, date.data());
	text += line(C4ResStrTableKey::IDS_REPORT_VERSION, std::format("{} {} ({})", C4RELEASE, C4VERSION, C4_OS));
	const auto messages = C4Moderation::GetMessages(subject.person);
	if (!messages.empty())
	{
		text += std::format("\n{}:\n", LoadResStr(C4ResStrTableKey::IDS_REPORT_MESSAGES));
		// Mail apps do not take addresses of any length
		for (const auto &message : messages) text += std::format("- {}\n", Shorten(message, 120));
	}
	text += std::format("\n{}\n", LoadResStr(C4ResStrTableKey::IDS_REPORT_MORE));
	return text;
}

void C4ReportDlg::OnClosed(const bool ok)
{
	if (ok)
	{
		const std::string report{GetReport()};
		// The report is also in the clipboard, as there may be no mail app
		Application.Copy(std::format("{}\n\n{}", C4Moderation::ContactAddress, report));
		OpenURL(C4Moderation::GetMailURL(LoadResStr(C4ResStrTableKey::IDS_REPORT_SUBJECT), report).c_str());
		C4GUI::Screen::GetScreenS()->ShowMessage(LoadResStr(C4ResStrTableKey::IDS_REPORT_DONE, C4Moderation::ContactAddress).c_str(), LoadResStr(C4ResStrTableKey::IDS_BTN_REPORT), C4GUI::Ico_Notify);
		if (blockCheck->GetChecked())
		{
			// Somebody who is in the current game is removed by the host
			const C4Client *client{nullptr};
			if (!subject.isGame && Game.Network.isEnabled())
			{
				while ((client = Game.Clients.getClient(client)))
				{
					if (client->isLocal()) continue;
					const C4Moderation::Person person{C4Moderation::GetPerson(*client)};
					if (person.id == subject.person.id && person.name == subject.person.name) break;
				}
			}
			if (client) C4Moderation::SetClientBlocked(*client, true);
			else C4Moderation::Block(subject.person);
		}
	}
	Dialog::OnClosed(ok);
}

void C4ReportDlg::ShowForClient(const std::int32_t clientID)
{
	const C4Client *const client{Game.Clients.getClientByID(clientID)};
	if (!client || client->isLocal()) return;
	Subject subject;
	subject.person = C4Moderation::GetPerson(*client);
	subject.game = Game.Parameters.ScenarioTitle.getData();
	C4GUI::Screen::GetScreenS()->ShowRemoveDlg(new C4ReportDlg{std::move(subject)});
}

void C4ReportDlg::ShowForGame(const C4Network2Reference &game)
{
	Subject subject;
	subject.person = C4Moderation::GetHost(game);
	subject.game = game.getTitle();
	subject.comment = game.getComment();
	subject.isGame = true;
	C4GUI::Screen::GetScreenS()->ShowRemoveDlg(new C4ReportDlg{std::move(subject)});
}

// Blocked players

// One blocked player. A click unblocks them, another one blocks them again.
class C4BlockedPlayersDlg::PersonButton : public TextButton
{
public:
	PersonButton(C4Moderation::Person person, const C4Rect &bounds)
		: TextButton{person.name.c_str(), bounds}, person{std::move(person)} {}

protected:
	void OnPress() override
	{
		isBlocked = !isBlocked;
		if (isBlocked) C4Moderation::Block(person);
		else C4Moderation::Unblock(person);
	}

	const char *GetAction() const override
	{
		return LoadResStrChoice(isBlocked, C4ResStrTableKey::IDS_BTN_UNBLOCK, C4ResStrTableKey::IDS_BTN_BLOCKAGAIN);
	}

private:
	const C4Moderation::Person person;
	bool isBlocked{true};
};

C4BlockedPlayersDlg::C4BlockedPlayersDlg()
	: Dialog{GetDialogWidth(), GetDialogHeight(), LoadResStr(C4ResStrTableKey::IDS_DLG_BLOCKEDPLAYERS), false}
{
	const C4Rect area{GetContainedClientRect()};
	const std::int32_t width{area.Wdt - 2 * Margin};
	const auto &blocked = C4Moderation::GetBlocked();
	const std::int32_t hintHeight{AddText(*this, LoadResStrChoice(blocked.empty(), C4ResStrTableKey::IDS_MSG_NOBLOCKEDPLAYERS, C4ResStrTableKey::IDS_MSG_BLOCKEDPLAYERS), C4Rect{Margin, Gap, width, 0})};

	const std::int32_t listY{Gap + hintHeight + Gap}, buttonY{area.Hgt - Margin - C4GUI_ButtonHgt};
	auto *const panel = new C4GUI::Window;
	panel->SetBounds(C4Rect{Margin, listY, width, buttonY - listY - Gap});
	AddElement(panel);
	auto *const list = new C4GUI::ScrollWindow{panel};
	std::int32_t y{0};
	// the latest first
	for (auto person = blocked.rbegin(); person != blocked.rend(); ++person, y += C4GUI_ButtonHgt + Gap)
	{
		list->AddElement(new PersonButton{*person, C4Rect{0, y, list->GetContainedClientRect().Wdt - 4, C4GUI_ButtonHgt}});
	}
	list->SetClientHeight(std::max(list->GetBounds().Hgt, y));

	const std::int32_t buttonWidth{std::min<std::int32_t>(width, 200)};
	AddElement(new C4GUI::CloseButton{LoadResStr(C4ResStrTableKey::IDS_DLG_CLOSE), C4Rect{(area.Wdt - buttonWidth) / 2, buttonY, buttonWidth, C4GUI_ButtonHgt}, true});
}

// Rules

namespace
{
	class RulesDlg : public C4GUI::Dialog
	{
	public:
		explicit RulesDlg(const bool forSearch)
			: Dialog{GetDialogWidth(), GetDialogHeight(), LoadResStr(C4ResStrTableKey::IDS_DLG_GAMERULES), false}, forSearch{forSearch}
		{
			const C4Rect area{GetContainedClientRect()};
			const std::int32_t width{area.Wdt - 2 * Margin};
			const std::int32_t buttonY{area.Hgt - Margin - C4GUI_ButtonHgt}, buttonWidth{(width - Gap) / 2};
			auto *const window = new C4GUI::TextWindow{C4Rect{Margin, Gap, width, buttonY - 2 * Gap}, 0, 0, 0, 100, 4096, "  ", true};
			AddElement(window);
			const std::string text{LoadResStr(C4ResStrTableKey::IDS_MSG_GAMERULES, C4Moderation::ContactAddress)};
			for (std::size_t start{0}, end; start <= text.size(); start = end + 1)
			{
				end = std::min(text.find('|', start), text.size());
				const std::string line{text.substr(start, end - start)};
				window->AddTextLine(line.empty() ? " " : line.c_str(), &C4GUI::GetRes()->TextFont, C4GUI_MessageFontClr, false, true);
			}
			window->UpdateHeight();
			AddElement(C4GUI::newCancelButton(C4Rect{Margin, buttonY, buttonWidth, C4GUI_ButtonHgt}));
			AddElement(new C4GUI::CloseButton{LoadResStr(C4ResStrTableKey::IDS_BTN_AGREE), C4Rect{Margin + buttonWidth + Gap, buttonY, buttonWidth, C4GUI_ButtonHgt}, true});
		}

	protected:
		const char *GetID() override { return "RulesDlg"; }

		void OnClosed(const bool ok) override
		{
			if (ok) Config.Moderation.RulesAccepted = true;
			else if (forSearch) Config.Network.MasterServerSignUp = false;
			// Phones close apps without asking
			Config.Save();
			Dialog::OnClosed(ok);
		}

	private:
		const bool forSearch;
	};
}

bool C4GameRules::IsAccepted()
{
	return Config.Moderation.RulesAccepted;
}

void C4GameRules::Show()
{
	if (!IsAccepted()) C4GUI::Screen::GetScreenS()->ShowRemoveDlg(new RulesDlg{true});
}

bool C4GameRules::Ask()
{
	return IsAccepted() || C4GUI::Screen::GetScreenS()->ShowModalDlg(new RulesDlg{false});
}
