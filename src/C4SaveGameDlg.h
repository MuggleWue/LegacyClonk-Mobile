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

/* Saved games: their names and the dialog that saves the running round */

#pragma once

#include "C4FacetEx.h"
#include "C4Gui.h"
#include "C4GuiDialogs.h"
#include "StdBitmap.h"

#include <ctime>
#include <optional>
#include <string>

// Every saved game is a file of its own: <folder of saved games>/<round>.c4f/<round><date and time>.c4s
namespace C4SaveGame
{
	// Longer side of the pictures that are stored with a game
	inline constexpr std::uint32_t PictureSize{1024}, IconSize{320};

	std::string MakeFilename(std::time_t time); // of the running round, relative to the folder of saved games
	std::time_t GetTime(const char *filename); // when it was saved; older versions only leave the time of the file
	std::string FormatTime(std::time_t time);
	bool Exist(); // whether there is any saved game
}

class C4SaveGameDlg : public C4GUI::Dialog
{
public:
	C4SaveGameDlg();
	~C4SaveGameDlg() override;

	static bool IsShown() { return isShown; }

protected:
	const char *GetID() override { return "SaveGameDlg"; }
	bool IsFreePlaceDialog() override { return true; }
	bool IsExclusiveDialog() override { return true; }
	void OnShown() override;
	void OnClosed(bool ok) override;

private:
	static inline bool isShown{false};

	std::optional<StdBitmap> screenshot; // without this dialog
	C4FacetExSurface picture;
	std::time_t time;
	bool halted{false};
};
