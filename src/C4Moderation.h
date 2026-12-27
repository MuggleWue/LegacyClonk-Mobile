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

// Protection from what strangers write in network games: names without offensive words,
// players who stay blocked, and the data for a report

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

class C4Client;
class C4Network2Reference;

namespace C4Moderation
{
	// Reports are sent to this address
	constexpr const char *ContactAddress = "mugglewue@pm.me";

	// Somebody at another device. The ID is a random number that the app has given itself, so
	// players are recognized in the next game, also if they have changed their name.
	struct Person
	{
		std::string id, name;
	};

	Person GetPerson(const C4Client &client);
	Person GetHost(const C4Network2Reference &game);
	const std::string &GetInstallID(); // of this device; created when needed first

	// IDs that the participants of the current game have sent when connecting. Unknown for those
	// who are only connected to the host, and for other versions of the engine.
	void SetClientID(std::int32_t clientID, std::string_view installID);
	void StartGame(); // forgets the IDs and messages of the last game

	// The list is a part of the settings
	const std::vector<Person> &GetBlocked();
	bool IsBlocked(const Person &person);
	void Block(const Person &person);
	void Unblock(const Person &person);

	// Block or unblock somebody in the current game. The host also removes them.
	void SetClientBlocked(const C4Client &client, bool blocked);

	// Keeps the last chat messages of other players for a report. They are never saved.
	void NoteMessage(const C4Client &client, std::string_view text);
	std::vector<std::string> GetMessages(const Person &person);

	// A name as it is used in the current game: without offensive words in network games,
	// unchanged otherwise. All devices get the same result.
	std::string GameName(std::string_view name);

	// The address that opens the mail app with this text
	std::string GetMailURL(std::string_view subject, std::string_view body);
}
