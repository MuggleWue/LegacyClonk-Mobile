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

// Game files and network packets come from strangers, so damaged ones must be rejected without harm.
// Run this with the address sanitizer to find reads and writes outside of the buffers, too.

#include "C4Group.h"
#include "StdAdaptors.h"
#include "StdBitmap.h"
#include "StdCompiler.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <limits>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

#include <zlib.h>

namespace
{
	struct TempDir
	{
		std::filesystem::path path{std::filesystem::temp_directory_path() / std::format("lc_test_{}", std::random_device{}())};

		TempDir() { std::filesystem::create_directories(path); }
		~TempDir() { std::filesystem::remove_all(path); }

		std::string operator/(const char *const name) const { return (path / name).string(); }
	};

	struct CountedNumbers
	{
		std::vector<std::int32_t> numbers;

		void CompileFunc(StdCompiler *const comp)
		{
			std::int32_t count{static_cast<std::int32_t>(numbers.size())};
			comp->Value(count);
			comp->CheckCount(count);
			numbers.resize(count);
			for (auto &number : numbers) comp->Value(number);
		}
	};

	template<typename T>
	void ReadBinary(T &target, const std::vector<std::uint8_t> &data)
	{
		CompileFromBuf<StdCompilerBinRead>(target, StdBuf::MakeRef(data.data(), data.size()));
	}

	// groups are compressed with gzip, but have their own magic bytes
	void SetMagicBytes(const std::string &filename, const char *const bytes)
	{
		std::fstream stream{filename, std::ios::in | std::ios::out | std::ios::binary};
		stream.write(bytes, 2);
	}

	std::vector<std::uint8_t> Unpack(const std::string &filename)
	{
		SetMagicBytes(filename, "\x1f\x8b");
		std::vector<std::uint8_t> result(1 << 20);
		const gzFile file{gzopen(filename.c_str(), "rb")};
		REQUIRE(file);
		result.resize(gzread(file, result.data(), static_cast<unsigned int>(result.size())));
		gzclose(file);
		return result;
	}

	void Pack(const std::string &filename, const std::vector<std::uint8_t> &data)
	{
		const gzFile file{gzopen(filename.c_str(), "wb1")};
		REQUIRE(file);
		gzwrite(file, data.data(), static_cast<unsigned int>(data.size()));
		gzclose(file);
		SetMagicBytes(filename, "\x1e\x8c");
	}

	// reads everything that is in the group
	void ReadGroup(C4Group &group)
	{
		std::vector<std::string> names;
		char name[_MAX_PATH + 1]{};
		group.ResetSearch();
		while (names.size() < 100 && group.FindNextEntry("*", name, nullptr, nullptr, !names.empty())) names.emplace_back(name);

		for (const auto &entry : names)
		{
			CHECK(entry.find('/') == std::string::npos);

			StdBuf data;
			group.LoadEntry(entry.c_str(), data);

			C4Group child;
			if (child.OpenAsChild(&group, entry.c_str())) ReadGroup(child);
		}
	}
}

TEST_CASE("Counts in packets are limited", "[damaged]")
{
	CountedNumbers numbers;
	ReadBinary(numbers, {2, 0, 0, 0, 5, 0, 0, 0, 6, 0, 0, 0});
	CHECK(numbers.numbers == std::vector<std::int32_t>{5, 6});

	CHECK_THROWS_AS(ReadBinary(numbers, {0xff, 0xff, 0xff, 0xff}), StdCompiler::Exception);
	CHECK_THROWS_AS(ReadBinary(numbers, {0xff, 0xff, 0xff, 0x7f}), StdCompiler::Exception);
	// more numbers announced than sent
	CHECK_THROWS_AS(ReadBinary(numbers, {3, 0, 0, 0, 5, 0, 0, 0}), StdCompiler::Exception);
}

TEST_CASE("Strings in packets have to end", "[damaged]")
{
	StdStrBuf text;
	ReadBinary(text, {'C', 'l', 'o', 'n', 'k', 0});
	CHECK(text == "Clonk");

	CHECK_THROWS_AS(ReadBinary(text, {'C', 'l', 'o', 'n', 'k'}), StdCompiler::Exception);
}

TEST_CASE("Bitmaps have a limited size", "[damaged]")
{
	CHECK_NOTHROW(StdBitmap{16, 16, true});
	CHECK_THROWS_AS((StdBitmap{std::numeric_limits<std::uint32_t>::max(), std::numeric_limits<std::uint32_t>::max(), true}), std::runtime_error);
	CHECK_THROWS_AS((StdBitmap{0x10000, 0x10000, true}), std::runtime_error);
}

TEST_CASE("Damaged groups are harmless", "[damaged]")
{
	const TempDir dir;
	const std::string childName{dir / "Child.c4d"}, groupName{dir / "Group.c4d"}, damagedName{dir / "Damaged.c4d"};
	{
		C4Group child;
		REQUIRE(child.Open(childName.c_str(), true));
		StdStrBuf text{"Name=Rock"};
		REQUIRE(child.Add("DefCore.txt", text));
		REQUIRE(child.Close());
	}
	{
		C4Group group;
		REQUIRE(group.Open(groupName.c_str(), true));
		StdStrBuf text{"func Initialize() { return 1; }"};
		REQUIRE(group.Add("Script.c", text));
		REQUIRE(group.Add(childName.c_str(), "Child.c4d"));
		REQUIRE(group.Close());
	}

	const auto original = Unpack(groupName);
	REQUIRE(original.size() > sizeof(C4GroupHeader) + 2 * sizeof(C4GroupEntryCore));

	const auto check = [&](const std::vector<std::uint8_t> &data)
	{
		Pack(damagedName, data);
		C4Group group;
		if (group.Open(damagedName.c_str())) ReadGroup(group);
	};

	SECTION("undamaged")
	{
		Pack(damagedName, original);
		C4Group group;
		REQUIRE(group.Open(damagedName.c_str()));
		StdStrBuf text;
		REQUIRE(group.LoadEntryString("Script.c", text));
		CHECK(text == "func Initialize() { return 1; }");
		C4Group child;
		CHECK(child.OpenAsChild(&group, "Child.c4d"));
	}

	SECTION("name without end, wrong size and offset")
	{
		const std::size_t entry{sizeof(C4GroupHeader)};
		auto data = original;
		std::memset(&data[entry], 'x', sizeof(C4GroupEntryCore::FileName));
		check(data);

		for (const std::int32_t value : {-1, std::numeric_limits<std::int32_t>::min(), std::numeric_limits<std::int32_t>::max()})
		{
			data = original;
			std::memcpy(&data[entry + offsetof(C4GroupEntryCore, Size)], &value, sizeof(value));
			check(data);

			data = original;
			std::memcpy(&data[entry + offsetof(C4GroupEntryCore, Offset)], &value, sizeof(value));
			check(data);
		}
	}

	SECTION("name that leads out of the group")
	{
		auto data = original;
		std::strcpy(reinterpret_cast<char *>(&data[sizeof(C4GroupHeader)]), "../../Script.c");
		check(data);
	}

	SECTION("cut off")
	{
		for (std::size_t size{0}; size < original.size(); size += 37)
		{
			check({original.begin(), original.begin() + size});
		}
	}

	SECTION("random damage")
	{
		std::mt19937 random{4711};
		for (int round{0}; round < 500; ++round)
		{
			auto data = original;
			for (int i{0}; i < 4; ++i) data[random() % data.size()] = static_cast<std::uint8_t>(random());
			check(data);
		}
	}
}
