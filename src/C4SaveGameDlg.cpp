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

#include "C4SaveGameDlg.h"

#include "C4Components.h"
#include "C4Config.h"
#include "C4Game.h"
#include "C4GameMessage.h"
#include "C4GuiDesign.h"
#include "C4GuiResource.h"
#include "C4ResStrTable.h"
#include "StdFile.h"
#include "StdMarkup.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <format>
#include <string_view>

namespace
{
	constexpr std::size_t TimeDigits{14}; // year to second
	constexpr std::int32_t Margin{12}, Gap{8};

	struct Layout
	{
		std::int32_t width, height, pictureWidth, pictureHeight;
	};

	Layout GetLayout()
	{
		const C4Rect &screen{C4GUI::Screen::GetScreenS()->GetClientRect()};
		Layout layout;
		layout.width = std::min<std::int32_t>(720, screen.Wdt - 24);
		// The picture has the shape of the screen
		layout.pictureWidth = (layout.width - 2 * Margin - Gap) * 56 / 100;
		layout.pictureHeight = layout.pictureWidth * screen.Hgt / std::max(screen.Wdt, 1);
		const std::int32_t maxHeight{screen.Hgt - 16 - C4GUI::MenuDesign::DialogTitleHeight() - 2 * Margin - Gap - C4GUI_ButtonHgt};
		if (layout.pictureHeight > maxHeight)
		{
			layout.pictureHeight = maxHeight;
			layout.pictureWidth = maxHeight * screen.Wdt / std::max(screen.Hgt, 1);
		}
		layout.height = C4GUI::MenuDesign::DialogTitleHeight() + 2 * Margin + std::max<std::int32_t>(layout.pictureHeight, 150) + Gap + C4GUI_ButtonHgt;
		return layout;
	}

	std::optional<StdBitmap> TakeScreenshot()
	{
		auto screen = Game.GraphicsSystem.CaptureGame();
		if (!screen) return std::nullopt;
		const std::uint32_t width{screen->GetWidth()}, height{screen->GetHeight()}, size{std::max(width, height)};
		if (size <= C4SaveGame::PictureSize) return screen;
		return screen->Scaled(std::max(1u, width * C4SaveGame::PictureSize / size), std::max(1u, height * C4SaveGame::PictureSize / size));
	}

	bool ShowBitmap(const StdBitmap &bitmap, C4FacetExSurface &target)
	{
		const auto width = static_cast<int>(bitmap.GetWidth()), height = static_cast<int>(bitmap.GetHeight());
		if (!target.Create(width, height)) return false;
		C4Surface &surface{target.GetFace()};
		if (!surface.Lock()) return false;
		for (int y{0}; y < height; ++y)
			for (int x{0}; x < width; ++x)
				surface.SetPixDw(x, y, bitmap.GetPixel(x, y) & 0xffffff);
		surface.Unlock();
		return true;
	}

	std::string_view GetTimeDigits(const std::string_view name)
	{
		const std::size_t last{name.find_last_not_of("0123456789")};
		const std::string_view digits{name.substr(last == std::string_view::npos ? 0 : last + 1)};
		return digits.size() >= TimeDigits ? digits.substr(digits.size() - TimeDigits) : std::string_view{};
	}

	bool HasSavedGame(const std::string &folder, const bool searchFolders)
	{
		for (DirectoryIterator i{folder.c_str()}; *i; ++i)
		{
			if (WildcardMatch(C4CFN_ScenarioFiles, *i)) return true;
			if (searchFolders && WildcardMatch(C4CFN_FolderFiles, *i) && HasSavedGame(*i, false)) return true;
		}
		return false;
	}
}

/* C4SaveGame */

std::string C4SaveGame::MakeFilename(const std::time_t time)
{
	// A continued game goes next to the other ones of its round
	const char *const origin{Game.C4S.Head.SaveGame && Game.C4S.Head.Origin.getLength() ? Game.C4S.Head.Origin.getData() : Game.ScenarioFilename};
	std::string name{GetFilenameOnly(origin)};
	name.erase(name.find_last_not_of("0123456789") + 1);
	if (name.empty()) name = "Round";

	std::array<char, TimeDigits + 1> digits{};
	if (const std::tm *const local{std::localtime(&time)}) std::strftime(digits.data(), digits.size(), "%Y%m%d%H%M%S", local);
	return std::format("{0}.c4f" DirSep "{0}{1}.c4s", name, digits.data());
}

std::time_t C4SaveGame::GetTime(const char *const filename)
{
	const std::string name{GetFilenameOnly(filename)};
	const std::string digits{GetTimeDigits(name)};
	std::tm local{};
	if (!digits.empty() && std::sscanf(digits.c_str(), "%4d%2d%2d%2d%2d%2d", &local.tm_year, &local.tm_mon, &local.tm_mday, &local.tm_hour, &local.tm_min, &local.tm_sec) == 6
		&& local.tm_year >= 2000 && Inside(local.tm_mon, 1, 12) && Inside(local.tm_mday, 1, 31))
	{
		local.tm_year -= 1900;
		--local.tm_mon;
		local.tm_isdst = -1;
		if (const std::time_t time{std::mktime(&local)}; time > 0) return time;
	}
	return FileTime(filename);
}

std::string C4SaveGame::FormatTime(const std::time_t time)
{
	std::array<char, 64> text{};
	if (const std::tm *const local{std::localtime(&time)}) std::strftime(text.data(), text.size(), LoadResStr(C4ResStrTableKey::IDS_FORMAT_SAVETIME), local);
	return text.data();
}

bool C4SaveGame::Exist()
{
	const std::string folder{std::string{Config.General.ExePath} + Config.General.SaveGameFolder.getData()};
	return DirectoryExists(folder.c_str()) && HasSavedGame(folder, true);
}

/* C4SaveGameDlg */

C4SaveGameDlg::C4SaveGameDlg()
	: Dialog{GetLayout().width, GetLayout().height, LoadResStr(C4ResStrTableKey::IDS_MENU_CPSAVEGAME), false},
	screenshot{TakeScreenshot()}, time{std::time(nullptr)}
{
	isShown = true;
	UpdateSize();
	const Layout layout{GetLayout()};
	const C4Rect client{GetClientRect()};

	auto *const preview = new C4GUI::Picture{C4Rect{Margin, Margin, layout.pictureWidth, layout.pictureHeight}, true};
	if (screenshot && ShowBitmap(*screenshot, picture)) preview->SetFacet(picture);
	AddElement(preview);

	// What is saved
	const std::int32_t x{Margin + layout.pictureWidth + Margin}, width{client.Wdt - x - Margin};
	const std::int32_t buttonY{client.Hgt - Margin - C4GUI_ButtonHgt};
	std::int32_t y{Margin};
	const auto addText = [&](const char *const text, CStdFont &font, const std::uint32_t color)
	{
		StdStrBuf broken;
		const std::int32_t height{font.BreakMessage(text, width, &broken, true)};
		if (y + height > buttonY) return;
		AddElement(new C4GUI::Label{broken.getData(), C4Rect{x, y, width, height}, ALeft, color, &font, false, false});
		y += height + Gap / 2;
	};
	StdStrBuf title{Game.Parameters.ScenarioTitle};
	CMarkup::StripMarkup(&title);
	addText(title.getData(), C4GUI::GetRes()->CaptionFont, C4GUI::MenuDesign::TextPrimary);
	addText(C4SaveGame::FormatTime(time).c_str(), C4GUI::GetRes()->TextFont, C4GUI::MenuDesign::Accent);
	addText(LoadResStr(C4ResStrTableKey::IDS_DESC_DURATION, Game.Time / 3600, Game.Time / 60 % 60, Game.Time % 60).c_str(), C4GUI::GetRes()->TextFont, C4GUI::MenuDesign::TextPrimary);
	y += Gap / 2;
	addText(LoadResStr(C4ResStrTableKey::IDS_MSG_SAVEGAMEHINT), C4GUI::GetRes()->TextFont, C4GUI::MenuDesign::TextSecondary);

	const std::int32_t buttonWidth{(client.Wdt - 2 * Margin - Gap) / 2};
	AddElement(C4GUI::newCancelButton(C4Rect{Margin, buttonY, buttonWidth, C4GUI_ButtonHgt}));
	auto *const saveButton = new C4GUI::CloseButton{LoadResStr(C4ResStrTableKey::IDS_BTN_SAVE), C4Rect{Margin + buttonWidth + Gap, buttonY, buttonWidth, C4GUI_ButtonHgt}, true};
	AddElement(saveButton);
	SetFocus(saveButton, false);
}

C4SaveGameDlg::~C4SaveGameDlg()
{
	isShown = false;
}

void C4SaveGameDlg::OnShown()
{
	Dialog::OnShown();
	// The round waits, so that exactly this moment is saved. Others would have to wait, too, in a network game.
	if (!Game.Network.isEnabled())
	{
		halted = true;
		++Game.HaltCount;
	}
}

void C4SaveGameDlg::OnClosed(const bool ok)
{
	if (ok)
	{
		if (!halted)
		{
			// The round went on meanwhile
			time = std::time(nullptr);
			screenshot = TakeScreenshot();
		}
		const bool saved{Game.QuickSave(C4SaveGame::MakeFilename(time).c_str(), Game.Parameters.ScenarioTitle.getData(), screenshot ? &*screenshot : nullptr)};
		// The longer the text, the longer it is shown
		if (saved) GameMsgGlobal(std::format("{}|{}|{}", LoadResStr(C4ResStrTableKey::IDS_CNS_GAMESAVED), Game.Parameters.ScenarioTitle.getData(), C4SaveGame::FormatTime(time)).c_str());
		else GetScreen()->ShowErrorMessage(LoadResStr(C4ResStrTableKey::IDS_GAME_FAILSAVEGAME));
	}
	if (halted) --Game.HaltCount;
	Game.Players.ClearLocalPlayerPressedComs();
	Dialog::OnClosed(ok); // may delete this
}
