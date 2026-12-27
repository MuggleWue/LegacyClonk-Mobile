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

#include "C4Moderation.h"

#include "C4Application.h"
#include "C4Client.h"
#include "C4Config.h"
#include "C4Game.h"
#include "C4Log.h"
#include "C4Network2Reference.h"
#include "C4ResStrTable.h"
#include "C4TextEncoding.h"
#include "C4WordFilter.h"
#include "StdMarkup.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstddef>
#include <deque>
#include <format>
#include <random>
#include <unordered_map>

namespace
{
	constexpr std::size_t MaxMessages{100}, MaxMessagesPerReport{8}, MaxBlocked{500}, InstallIDLength{24};

	struct Message
	{
		C4Moderation::Person person;
		std::string text;
	};
	std::deque<Message> messages;

	std::unordered_map<std::int32_t, std::string> clientIDs;

	// The settings hold the list as text: "ID:name;ID:name", the names in hexadecimal digits
	std::vector<C4Moderation::Person> blocked;
	std::string blockedText; // from which the list was read

	std::string ToHex(const std::string_view text)
	{
		std::string result;
		for (const char c : text) result += std::format("{:02x}", static_cast<unsigned char>(c));
		return result;
	}

	std::string FromHex(const std::string_view hex)
	{
		std::string result;
		for (std::size_t i{0}; i + 1 < hex.size(); i += 2)
		{
			unsigned int value{0};
			std::from_chars(hex.data() + i, hex.data() + i + 2, value, 16);
			if (value) result += static_cast<char>(value);
		}
		return result;
	}

	// Others can send anything
	bool IsInstallID(const std::string_view id)
	{
		return id.size() == InstallIDLength && std::ranges::all_of(id, [](const unsigned char c) { return std::isxdigit(c); });
	}

	void SaveConfig()
	{
		// Phones close apps without asking
		if (Config.fConfigLoaded) Config.Save();
	}

	void UpdateList()
	{
		const std::string &text{Config.Moderation.Blocked};
		if (text == blockedText) return;
		blockedText = text;
		blocked.clear();
		for (std::size_t start{0}, end; start < text.size(); start = end + 1)
		{
			end = std::min(text.find(';', start), text.size());
			const std::string_view entry{std::string_view{text}.substr(start, end - start)};
			const auto separator = entry.find(':');
			if (separator == std::string_view::npos) continue;
			blocked.push_back({std::string{entry.substr(0, separator)}, FromHex(entry.substr(separator + 1))});
		}
	}

	void SaveList()
	{
		std::string text;
		for (const auto &person : blocked)
		{
			if (!text.empty()) text += ';';
			text += person.id + ':' + ToHex(person.name);
		}
		blockedText = Config.Moderation.Blocked = text;
		SaveConfig();
	}

	bool IsSame(const C4Moderation::Person &a, const C4Moderation::Person &b)
	{
		if (!a.id.empty() && !b.id.empty()) return a.id == b.id;
		// Without an ID, the name has to do. A hidden name could be anybody's.
		return !a.name.empty() && !a.name.contains('*') && SEqualNoCase(a.name.c_str(), b.name.c_str());
	}
}

C4Moderation::Person C4Moderation::GetPerson(const C4Client &client)
{
	const auto id = clientIDs.find(client.getID());
	return {id != clientIDs.end() ? id->second : "", client.getNick()};
}

C4Moderation::Person C4Moderation::GetHost(const C4Network2Reference &game)
{
	const C4Client *const host{game.Parameters.Clients.getHost()};
	const std::string id{game.getHostID()};
	return {IsInstallID(id) ? id : "", host ? host->getNick() : ""};
}

const std::string &C4Moderation::GetInstallID()
{
	std::string &id{Config.Moderation.InstallID};
	if (!IsInstallID(id))
	{
		id.clear();
		std::random_device random;
		while (id.size() < InstallIDLength) id += std::format("{:08x}", static_cast<std::uint32_t>(random()));
		SaveConfig();
	}
	return id;
}

void C4Moderation::SetClientID(const std::int32_t clientID, const std::string_view installID)
{
	if (IsInstallID(installID)) clientIDs[clientID] = installID;
}

void C4Moderation::StartGame()
{
	clientIDs.clear();
	messages.clear();
}

const std::vector<C4Moderation::Person> &C4Moderation::GetBlocked()
{
	UpdateList();
	return blocked;
}

bool C4Moderation::IsBlocked(const Person &person)
{
	UpdateList();
	return std::ranges::any_of(blocked, [&person](const Person &other) { return IsSame(person, other); });
}

void C4Moderation::Block(const Person &person)
{
	Unblock(person);
	if (blocked.size() >= MaxBlocked) blocked.erase(blocked.begin());
	blocked.push_back(person);
	SaveList();
}

void C4Moderation::Unblock(const Person &person)
{
	UpdateList();
	// (the argument may be an element of the list)
	const Person copy{person};
	if (std::erase_if(blocked, [&copy](const Person &other) { return IsSame(copy, other); })) SaveList();
}

void C4Moderation::SetClientBlocked(const C4Client &client, const bool blocked)
{
	if (client.isLocal()) return;
	const Person person{GetPerson(client)};
	if (!blocked)
	{
		Unblock(person);
		return;
	}
	Block(person);
	Log(C4ResStrTableKey::IDS_MSG_PLAYERBLOCKED, person.name);
	// In the league, the others have to agree
	if (Game.Network.isEnabled() && Game.Network.isHost() && !Game.Parameters.isLeague())
	{
		Game.Clients.CtrlRemove(&client, LoadResStr(C4ResStrTableKey::IDS_MSG_KICKFROMCLIENTLIST));
	}
}

void C4Moderation::NoteMessage(const C4Client &client, const std::string_view text)
{
	StdStrBuf plain{std::string{text}.c_str(), true};
	CMarkup::StripMarkup(&plain);
	messages.push_back({GetPerson(client), plain.getData()});
	if (messages.size() > MaxMessages) messages.pop_front();
}

std::vector<std::string> C4Moderation::GetMessages(const Person &person)
{
	std::vector<std::string> result;
	for (auto message = messages.rbegin(); message != messages.rend() && result.size() < MaxMessagesPerReport; ++message)
	{
		if (IsSame(message->person, person)) result.insert(result.begin(), message->text);
	}
	return result;
}

std::string C4Moderation::GameName(const std::string_view name)
{
	return Game.Network.isEnabled() ? C4WordFilter::Censor(name) : std::string{name};
}

std::string C4Moderation::GetMailURL(const std::string_view subject, const std::string_view body)
{
	const auto encode = [](const std::string_view text)
	{
		std::string result;
		for (const char character : TextEncodingConverter.ClonkToUtf8<char>(text))
		{
			const auto c = static_cast<unsigned char>(character);
			if (c < 0x80 && (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~')) result += character;
			else if (c == '\n') result += "%0D%0A";
			else result += std::format("%{:02X}", c);
		}
		return result;
	};
	return std::format("mailto:{}?subject={}&body={}", ContactAddress, encode(subject), encode(body));
}
