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

#include "C4WordFilter.h"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <string>

using C4WordFilter::Censor;

// Game texts are encoded as Windows-1252: \xfc is an umlaut u, \xf6 an umlaut o, \xdf a sharp s

TEST_CASE("Offensive words are hidden", "[wordfilter]")
{
	CHECK(Censor("You fucking noob") == "You ******* noob");
	CHECK(Censor("Du Arschloch!") == "Du *********!");
	CHECK(Censor("Arschl\xf6" "cher") == "***********");
	CHECK(Censor("Schei\xdf" "e") == "*******");
	CHECK(Censor("FUCK") == "****");
	CHECK(Censor("Fuck you 1") == "**** you 1");
	CHECK(Censor("Hurensohn12") == "*********12");
	CHECK(Censor("kill yourself") == "**** ********");
	CHECK(Censor("shit Kill yourself!") == "**** **** ********!");
	CHECK(Censor("T\xf6te dich") == "**** ****");
}

TEST_CASE("Disguised words are hidden", "[wordfilter]")
{
	CHECK(Censor("fuuuuck") == "*******");
	CHECK(Censor("sh1t") == "****");
	CHECK(Censor("sh!t!") == "****!");
	CHECK(Censor("n4z1s") == "*****");
	CHECK(Censor("f u c k") == "* * * *");
	CHECK(Censor("f.u.c.k") == "*.*.*.*");
	CHECK(Censor("fuck_you") == "****_you");
	CHECK(Censor("fu\xad" "ck") == "**\xad" "**");
	// Colors stay, but do not hide a word
	CHECK(Censor("fu<c ff0000>ck</c> x") == "**<c ff0000>**</c> x");
}

TEST_CASE("Harmless texts stay as they are", "[wordfilter]")
{
	for (const char *const text : { "", "Hallo zusammen!", "Scunthorpe", "Das ist aber dick", "Der Schwanz vom Wipf", "Nigeria", "Kikeriki",
		"Das Pferd ist ein Rappe", "Vergaser", "Trafficking", "Nutella", "1337 455 5417", "100 $ !!!", "*** 5 ***",
		"a s d f", "Klasse", "assassin", "Moses", "Wir wanken", "<c ff00ff>Sven</c>", "<c", "<", "\xff\xfe", "\xdc" "bung" })
	{
		CHECK(Censor(text) == text);
	}
}

TEST_CASE("Censoring twice changes nothing", "[wordfilter]")
{
	for (const char *const text : { "fuck", "f u c k y o u", "shit5", "xfuckxshit", "sh!t!!", "a$$hole", "fuck2", "Kill yourself you nazi1" })
	{
		const std::string once{Censor(text)};
		CHECK(once != text);
		CHECK(Censor(once) == once);
	}
	CHECK(C4WordFilter::IsOffensive("fuck"));
	CHECK_FALSE(C4WordFilter::IsOffensive("luck"));
}

TEST_CASE("Texts of the game stay as they are", "[wordfilter]")
{
	int files{0};
	for (const auto &entry : std::filesystem::recursive_directory_iterator{LC_TEST_TEXT_PATH})
	{
		if (!entry.is_regular_file() || entry.path().extension() != ".txt") continue;
		++files;
		std::ifstream file{entry.path(), std::ios::binary};
		for (std::string line; std::getline(file, line); )
		{
			INFO(entry.path().string());
			if (Censor(line) != line) CHECK(Censor(line) == line);
		}
	}
	CHECK(files > 0);
}
