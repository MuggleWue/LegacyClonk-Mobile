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

// Protection from strangers in network games: report somebody, the list of blocked players and the rules

#pragma once

#include "C4Gui.h"
#include "C4GuiDialogs.h"
#include "C4Moderation.h"

#include <cstddef>
#include <cstdint>
#include <string>

class C4Network2Reference;

// Asks for the reason and opens the mail app with a report to the publisher of the app
class C4ReportDlg : public C4GUI::Dialog
{
public:
	struct Subject
	{
		C4Moderation::Person person;
		std::string game, comment; // title of the round, what the host has written about it
		bool isGame{false}; // report a game in the list and not a player
	};

	explicit C4ReportDlg(Subject subject);

	static void ShowForClient(std::int32_t clientID); // in the current game
	static void ShowForGame(const C4Network2Reference &game); // in the list of games

protected:
	const char *GetID() override { return "ReportDlg"; }
	void OnClosed(bool ok) override;

private:
	class ReasonButton;

	std::string GetReport() const;

	Subject subject;
	std::size_t reason{0};
	C4GUI::CheckBox *blockCheck;
};

// Players who were blocked. Each of them can be unblocked again.
class C4BlockedPlayersDlg : public C4GUI::Dialog
{
public:
	C4BlockedPlayersDlg();

protected:
	const char *GetID() override { return "BlockedPlayersDlg"; }

private:
	class PersonButton;
};

namespace C4GameRules
{
	// Games with strangers need the consent to the rules
	bool IsAccepted();
	// Show the rules on the network page. Without consent, the search on the internet is turned off.
	void Show();
	// Ask and wait. Returns whether the player has agreed, now or before.
	bool Ask();
}
