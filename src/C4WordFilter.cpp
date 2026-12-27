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

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <iterator>
#include <vector>

namespace
{
	// Lower case, without accents, sharp s as ss. An asterisk at the start or end stands for any letters.
	// Keep out what is also a harmless word in German or English (such as "dick" or "Schwanz") and
	// parts that occur in harmless words. The unit test checks all texts of the game against the list.
	constexpr std::string_view Words[] =
	{
		// English
		"*fuck*", "fck", "fcking", "fuk", "fuker", "fuking", "shit", "shits", "shitty", "shithead*", "shitface*", "*bullshit*",
		"cunt*", "bitch*", "whore*", "slut", "sluts", "slutty", "dickhead*", "dickpic*", "cocksuck*", "pussy", "pussies",
		"asshole*", "arsehole*", "dumbass*", "jackass*", "bastard*", "wank", "wanker", "wankers", "wanking", "twat", "twats",
		"nigger*", "nigga", "niggas", "niggaz", "faggot*", "fag", "fags", "retard", "retards", "retarded", "tranny", "trannies",
		"kike", "kikes", "gook", "gooks", "spic", "spics", "wetback*", "paki", "pakis",
		"porn", "porno*", "pornhub*", "hentai", "blowjob*", "handjob*", "dildo*", "jizz*", "penis", "vagina",
		"rape", "raped", "rapist*", "raping", "pedo", "pedos", "paedo*", "pedophil*", "kys",
		// German
		"*arschloch*", "arsch", "arschgeig*", "arschkriech*", "arschgesicht*", "*fotze*", "*hurensohn*", "hure", "huren", "huso",
		"nutte", "nutten", "nuttig*", "schlampe", "schlampen", "wichs*", "*wichser*", "ficken", "fick", "fickt", "ficker*", "fickdich*", "ficks*", "gefickt*", "*verfickt*", "*mutterfick*", "*kinderfick*",
		"schwuchtel*", "spast", "spasti", "spastis", "spasten", "missgeburt*", "mongo", "mongos", "kanake*", "kanacke*", "neger*", "zigeuner*",
		"titten*", "pimmel*", "*scheisse*", "scheiss*", "beschissen*", "verpiss*", "drecksau*", "dreckssau*", "vergasen", "vergast",
		"judensau*", "judenschwein*", "drecksjud*", "nazi", "nazis", "hitler*", "siegheil", "heilhitler",
	};

	// Several words that are offensive only together
	constexpr std::string_view Phrases[] =
	{
		"kill yourself", "kill urself", "sieg heil", "heil hitler",
		"tote dich", "bring dich um", "hang dich auf", "geh sterben",
	};

	// One character of the text, ignoring markup
	struct Char
	{
		size_t pos;              // in the text
		std::string_view letter; // as in the list of words; empty for everything but letters
		bool substitute;         // a digit or sign that is often used instead of a letter
	};

	struct Word
	{
		size_t first, last; // characters, including the last one
	};

	std::string_view GetLetter(const unsigned char c, bool &substitute)
	{
		static constexpr std::string_view Alphabet = "abcdefghijklmnopqrstuvwxyz";
		substitute = false;
		if (c >= 'A' && c <= 'Z') return Alphabet.substr(c - 'A', 1);
		if (c >= 'a' && c <= 'z') return Alphabet.substr(c - 'a', 1);
		if (c >= 0xc0)
		{
			static constexpr std::string_view Latin = "aaaaaaaceeeeiiiidnooooo ouuuuypsaaaaaaaceeeeiiiidnooooo ouuuuypy";
			if (c == 0xdf) return "ss";
			const std::string_view letter = Latin.substr(c - 0xc0, 1);
			return letter == " " ? std::string_view{} : letter;
		}
		// Windows-1252
		if (c == 0x8a || c == 0x9a) return "s";
		if (c == 0x8e || c == 0x9e) return "z";
		if (c == 0x9f) return "y";
		substitute = true;
		switch (c)
		{
		case '0': return "o";
		case '1': case '!': return "i";
		case '3': return "e";
		case '4': case '@': return "a";
		case '5': case '$': return "s";
		case '7': return "t";
		}
		substitute = false;
		return {};
	}

	// Length of a markup tag at the start of the text: <i>, </i>, <c rrggbb>, </c>
	size_t GetTagLength(const std::string_view text)
	{
		for (const std::string_view tag : { "<i>", "</i>", "</c>" })
			if (text.starts_with(tag)) return tag.size();
		if (!text.starts_with("<c ")) return 0;
		size_t end = 3;
		while (end < text.size() && std::isxdigit(static_cast<unsigned char>(text[end]))) ++end;
		return end > 3 && end < text.size() && text[end] == '>' ? end + 1 : 0;
	}

	std::vector<Char> GetChars(const std::string_view text)
	{
		std::vector<Char> chars;
		for (size_t pos = 0; pos < text.size(); )
		{
			if (const size_t tag = GetTagLength(text.substr(pos)))
			{
				pos += tag;
				continue;
			}
			const unsigned char c = text[pos];
			// A soft hyphen is invisible
			if (c != 0xad)
			{
				Char result{pos, {}, false};
				result.letter = GetLetter(c, result.substitute);
				chars.push_back(result);
			}
			++pos;
		}
		return chars;
	}

	// Whether the letters are this word. Letters may be repeated: "shiiit" is "shit", but "as" is not "ass".
	// Two consonants instead of one often make a different word ("Rappe"), three never do.
	bool StartsWithWord(std::string_view letters, std::string_view word, bool to_end)
	{
		size_t pos = 0;
		for (size_t i = 0; i < word.size(); )
		{
			const char c = word[i];
			size_t needed = 0, found = 0;
			for (; i < word.size() && word[i] == c; ++i) ++needed;
			for (; pos < letters.size() && letters[pos] == c; ++pos) ++found;
			const bool vowel = std::string_view("aeiou").find(c) != std::string_view::npos;
			if (found < needed || (found == needed + 1 && !vowel)) return false;
		}
		return !to_end || pos == letters.size();
	}

	bool IsWord(std::string_view letters, std::string_view word)
	{
		const bool any_start = word.front() == '*', any_end = word.back() == '*';
		if (any_start) word.remove_prefix(1);
		if (any_end) word.remove_suffix(1);
		for (size_t start = 0; start < letters.size(); ++start)
		{
			if (StartsWithWord(letters.substr(start), word, !any_end)) return true;
			if (!any_start) break;
		}
		return false;
	}

	bool IsListed(std::string_view letters)
	{
		return std::any_of(std::begin(Words), std::end(Words), [&](std::string_view word) { return IsWord(letters, word); });
	}

	std::string GetLetters(const std::vector<Char> &chars, Word word)
	{
		std::string letters;
		for (size_t i = word.first; i <= word.last; ++i) letters += chars[i].letter;
		return letters;
	}
}

std::string C4WordFilter::Censor(std::string_view source)
{
	std::string text(source);
	const std::vector<Char> chars = GetChars(text);

	// Runs of letters
	std::vector<Word> words;
	for (size_t i = 0; i < chars.size(); ++i)
	{
		if (chars[i].letter.empty()) continue;
		if (i && !chars[i - 1].letter.empty()) words.back().last = i;
		else words.push_back({i, i});
	}
	// Numbers and signs alone are no words
	std::erase_if(words, [&](Word word)
	{
		return std::all_of(chars.begin() + word.first, chars.begin() + word.last + 1, [](const Char &c) { return c.substitute; });
	});

	std::vector<bool> hidden(chars.size());
	const auto hide = [&](size_t first, size_t last)
	{
		for (size_t i = first; i <= last; ++i)
			if (!chars[i].letter.empty()) hidden[i] = true;
	};

	std::vector<std::string> letters;
	for (const Word &word : words)
	{
		letters.push_back(GetLetters(chars, word));
		// Digits and exclamation marks around a word are only hidden if they are a part of it
		Word core = word;
		while (chars[core.first].substitute) ++core.first;
		while (chars[core.last].substitute) --core.last;
		for (const Word &part : { core, Word{word.first, core.last}, Word{core.first, word.last}, word })
			if (IsListed(GetLetters(chars, part)))
			{
				hide(part.first, part.last);
				break;
			}
	}

	// Single letters with a gap: "f u c k"
	for (size_t i = 0; i < words.size(); )
	{
		size_t end = i;
		std::string joined;
		while (end < words.size() && words[end].first == words[end].last && (end == i || words[end].first == words[end - 1].last + 2))
			joined += letters[end++];
		if (joined.size() >= 4 && IsListed(joined)) hide(words[i].first, words[end - 1].last);
		i = std::max(end, i + 1);
	}

	for (std::string_view phrase : Phrases)
	{
		std::vector<std::string_view> parts;
		for (size_t start = 0, end; start < phrase.size(); start = end + 1)
		{
			end = std::min(phrase.find(' ', start), phrase.size());
			parts.push_back(phrase.substr(start, end - start));
		}
		for (size_t i = 0; i + parts.size() <= words.size(); ++i)
		{
			bool found = true;
			size_t last = words[i + parts.size() - 1].last;
			// "kill yourself!"
			while (chars[last].substitute) --last;
			for (size_t j = 0; found && j < parts.size(); ++j)
			{
				const Word word = { words[i + j].first, j + 1 == parts.size() ? last : words[i + j].last };
				found = StartsWithWord(GetLetters(chars, word), parts[j], true);
			}
			if (found) hide(words[i].first, last);
		}
	}

	for (size_t i = 0; i < chars.size(); ++i)
		if (hidden[i]) text[chars[i].pos] = '*';
	return text;
}

bool C4WordFilter::IsOffensive(std::string_view text)
{
	return Censor(text) != text;
}
