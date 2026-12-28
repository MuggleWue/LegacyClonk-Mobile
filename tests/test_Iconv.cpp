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

#include "StdIconv.h"

#include <catch2/catch_test_macros.hpp>
#include <iconv.h>

#include <random>
#include <string>

// The conversion for Android and Sailfish OS has to do the same as the iconv of glibc.
// Apple's iconv treats damaged and foreign characters differently, so the results for them are also written down here.

namespace
{
struct Result
{
	std::string Text;
	std::size_t Rest;
	bool Failed;

	bool operator==(const Result &) const = default;
};

template<typename Function>
Result Run(const std::string &text, const std::size_t space, const Function &function)
{
	std::string out(space, '\0');
	const char *in{text.data()};
	char *outPos{out.data()};
	std::size_t inSize{text.size()}, outSize{out.size()};
	const bool failed{function(&in, &inSize, &outPos, &outSize) == static_cast<std::size_t>(-1)};
	out.resize(out.size() - outSize);
	return {out, inSize, failed};
}

void Compare(const char *const to, const char *const from, const std::string &text, const std::size_t space)
{
	const iconv_t system{iconv_open(to, from)};
	const StdIconv::Handle handle{StdIconv::Open(to, from)};
	REQUIRE(system != reinterpret_cast<iconv_t>(-1));
	REQUIRE(handle != reinterpret_cast<StdIconv::Handle>(-1));
	const Result expected{Run(text, space, [system](const char **in, std::size_t *inSize, char **out, std::size_t *outSize)
	{
		return iconv(system, const_cast<char **>(in), inSize, out, outSize);
	})};
	const Result result{Run(text, space, [handle](const char **in, std::size_t *inSize, char **out, std::size_t *outSize)
	{
		return StdIconv::Convert(handle, in, inSize, out, outSize);
	})};
	iconv_close(system);
	CHECK(result == expected);
}
}

TEST_CASE("All characters of the game become Unicode and back", "[iconv]")
{
	for (int i{1}; i < 256; ++i)
	{
		const std::string text(1, static_cast<char>(i));
		Compare("UTF-8", "CP1252", text, 8);
		Compare("UCS-4LE", "CP1252", text, 4);
		const Result utf8{Run(text, 8, [](auto... args) { return StdIconv::Convert(StdIconv::Open("UTF-8", "CP1252"), args...); })};
		Compare("CP1252", "UTF-8", utf8.Text, 8);
	}
}

TEST_CASE("Damaged and foreign texts are refused at the same place", "[iconv]")
{
	struct Case
	{
		const char *Text;
		Result Expected;
	};
	for (const auto &[text, expected] : {
		Case{"Gr\xc3\xbc\xc3\x9f" "e", {"Gr\xfc\xdf" "e", 0, false}},
		Case{"abc\xc3", {"abc", 1, true}},
		Case{"abc\xe2\x82", {"abc", 2, true}},
		Case{"\xe2\x82\xac", {"\x80", 0, false}},
		Case{"a\xf0\x9f\x98\x80" "b", {"a", 5, true}},
		Case{"\xc0\x80", {"", 2, true}},
		Case{"\xed\xa0\x80", {"", 3, true}},
		Case{"\xf4\x90\x80\x80", {"", 4, true}},
		Case{"\xff", {"", 1, true}},
		Case{"\x80", {"", 1, true}},
		Case{"\xe2\x28\xa1", {"", 3, true}}
	})
	{
		const Result result{Run(text, 20, [](auto... args) { return StdIconv::Convert(StdIconv::Open("CP1252", "UTF-8"), args...); })};
		CHECK(result.Text == expected.Text);
		CHECK(result.Rest == expected.Rest);
		CHECK(result.Failed == expected.Failed);
	}

#ifdef __GLIBC__
	for (const char *const text : {"Gr\xc3\xbc\xc3\x9f" "e", "abc\xc3", "abc\xe2\x82", "\xe2\x82\xac", "a\xf0\x9f\x98\x80" "b", "\xc0\x80", "\xed\xa0\x80", "\xf4\x90\x80\x80", "\xff", "\x80", "\xe2\x28\xa1"})
	{
		for (const std::size_t space : {0, 1, 2, 3, 20}) Compare("CP1252", "UTF-8", text, space);
	}

	std::mt19937 random{1};
	for (int i{0}; i < 20000; ++i)
	{
		std::string text(random() % 12, '\0');
		for (char &c : text) c = static_cast<char>(random() % 4 ? 0x80 + random() % 128 : 1 + random() % 127);
		Compare("CP1252", "UTF-8", text, 40);
	}
#endif
}

TEST_CASE("Unknown character sets are refused", "[iconv]")
{
	CHECK(StdIconv::Open("CP932", "UTF-8") == reinterpret_cast<StdIconv::Handle>(-1));
}
