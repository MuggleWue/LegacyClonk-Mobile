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

#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <string_view>

namespace
{
enum class Charset
{
	Cp1252,
	Utf8,
	Ucs4
};

// The characters 0x80 to 0x9f of CP1252, 0 for those that do not exist. All others are those of Unicode.
constexpr std::array<char16_t, 32> Cp1252Characters
{
	0x20ac, 0x0000, 0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021, 0x02c6, 0x2030, 0x0160, 0x2039, 0x0152, 0x0000, 0x017d, 0x0000,
	0x0000, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014, 0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0x0000, 0x017e, 0x0178
};

bool GetCharset(const std::string_view name, Charset &charset)
{
	if (name == "CP1252") charset = Charset::Cp1252;
	else if (name == "UTF-8") charset = Charset::Utf8;
	else if (name == "UCS-4LE") charset = Charset::Ucs4;
	else return false;
	return true;
}

// Reads one character. Returns how many bytes it has, 0 with errno if it is not valid.
std::size_t Read(const Charset charset, const std::uint8_t *const in, const std::size_t size, char32_t &character)
{
	switch (charset)
	{
	case Charset::Cp1252:
		character = in[0] >= 0x80 && in[0] < 0xa0 ? Cp1252Characters[in[0] - 0x80] : in[0];
		if (!character && in[0]) { errno = EILSEQ; return 0; }
		return 1;

	case Charset::Utf8:
	{
		std::size_t length;
		char32_t minimum;
		if (in[0] < 0x80) { character = in[0]; return 1; }
		else if (in[0] >= 0xc2 && in[0] < 0xe0) { length = 2; minimum = 0x80; character = in[0] & 0x1f; }
		else if (in[0] >= 0xe0 && in[0] < 0xf0) { length = 3; minimum = 0x800; character = in[0] & 0x0f; }
		else if (in[0] >= 0xf0 && in[0] < 0xf5) { length = 4; minimum = 0x10000; character = in[0] & 0x07; }
		else { errno = EILSEQ; return 0; }
		for (std::size_t i{1}; i < length; ++i)
		{
			if (i == size) { errno = EINVAL; return 0; }
			if ((in[i] & 0xc0) != 0x80) { errno = EILSEQ; return 0; }
			character = character << 6 | (in[i] & 0x3f);
		}
		if (character < minimum || character > 0x10ffff || (character >= 0xd800 && character < 0xe000)) { errno = EILSEQ; return 0; }
		return length;
	}

	case Charset::Ucs4:
		if (size < 4) { errno = EINVAL; return 0; }
		character = in[0] | in[1] << 8 | in[2] << 16 | static_cast<char32_t>(in[3]) << 24;
		return 4;
	}
	return 0;
}

// Returns how many bytes the character has, 0 if the character set does not contain it
std::size_t Write(const Charset charset, const char32_t character, std::array<std::uint8_t, 4> &out)
{
	switch (charset)
	{
	case Charset::Cp1252:
		if (character < 0x80 || (character >= 0xa0 && character < 0x100))
		{
			out[0] = static_cast<std::uint8_t>(character);
			return 1;
		}
		if (const auto it = std::ranges::find(Cp1252Characters, character); it != Cp1252Characters.end())
		{
			out[0] = static_cast<std::uint8_t>(0x80 + (it - Cp1252Characters.begin()));
			return 1;
		}
		return 0;

	case Charset::Utf8:
	{
		const auto part = [character](const int shift) { return static_cast<std::uint8_t>(0x80 | (character >> shift & 0x3f)); };
		if (character < 0x80)
		{
			out[0] = static_cast<std::uint8_t>(character);
			return 1;
		}
		if (character < 0x800)
		{
			out = {static_cast<std::uint8_t>(0xc0 | character >> 6), part(0)};
			return 2;
		}
		if (character < 0x10000)
		{
			out = {static_cast<std::uint8_t>(0xe0 | character >> 12), part(6), part(0)};
			return 3;
		}
		if (character > 0x10ffff) return 0;
		out = {static_cast<std::uint8_t>(0xf0 | character >> 18), part(12), part(6), part(0)};
		return 4;
	}

	case Charset::Ucs4:
		for (std::size_t i{0}; i < 4; ++i) out[i] = static_cast<std::uint8_t>(character >> 8 * i);
		return 4;
	}
	return 0;
}
}

struct StdIconv::Converter
{
	Charset To, From;
};

StdIconv::Handle StdIconv::Open(const char *const to, const char *const from) noexcept
{
	static constexpr auto converters = []
	{
		std::array<Converter, 9> result{};
		for (int i{0}; i < 9; ++i) result[i] = {static_cast<Charset>(i / 3), static_cast<Charset>(i % 3)};
		return result;
	}();

	Charset toCharset, fromCharset;
	if (!GetCharset(to, toCharset) || !GetCharset(from, fromCharset))
	{
		errno = EINVAL;
		return reinterpret_cast<Handle>(-1);
	}
	return &converters[static_cast<int>(toCharset) * 3 + static_cast<int>(fromCharset)];
}

std::size_t StdIconv::Convert(const Handle handle, const char **const in, std::size_t *const inSize, char **const out, std::size_t *const outSize) noexcept
{
	// There is no state that could be reset
	if (!in || !*in) return 0;

	while (*inSize)
	{
		char32_t character;
		const std::size_t read{Read(handle->From, reinterpret_cast<const std::uint8_t *>(*in), *inSize, character)};
		if (!read) return static_cast<std::size_t>(-1);

		std::array<std::uint8_t, 4> bytes;
		const std::size_t written{Write(handle->To, character, bytes)};
		if (!written)
		{
			errno = EILSEQ;
			return static_cast<std::size_t>(-1);
		}
		if (written > *outSize)
		{
			errno = E2BIG;
			return static_cast<std::size_t>(-1);
		}
		std::memcpy(*out, bytes.data(), written);
		*in += read;
		*inSize -= read;
		*out += written;
		*outSize -= written;
	}
	return 0;
}
