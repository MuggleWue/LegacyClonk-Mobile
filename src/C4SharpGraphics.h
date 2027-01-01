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

/* Pictures of the game content with four times the resolution, or twice for very large ones

The game content has to stay the same as on other devices, and the size of a picture is part of the game. So the
detailed versions are in a file of their own (highres/, packed by tools/pack_game_data.py) and only used for drawing.
A picture is found by the checksum of the original file. Changed or unknown pictures are drawn as they are. */

#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

class C4Surface;
class C4TexRef;
class C4SharpPicture;

// Which part of the file a surface shows
enum class C4SharpPart : std::uint32_t
{
	Whole = 0,
	WithoutOwnerColor = 1, // see C4Surface::CreateColorByOwner
	OwnerColor = 2
};

struct C4SharpKey
{
	std::uint32_t Checksum{0};
	std::uint32_t FileSize{0};
	C4SharpPart Part{C4SharpPart::Whole};

	auto operator<=>(const C4SharpKey &) const = default;
};

#ifndef USE_CONSOLE

// Decoded pixels: red, green, blue and the inverted alpha
struct C4SharpImage
{
	int Width{0}, Height{0};
	int Factor{1}; // compared to the original
	std::vector<std::uint8_t> Pixels;

	// Mean color around a position in pixels of this image, as 0xAARRGGBB
	std::uint32_t Sample(float x, float y, float size) const;
};

// The detailed version of the picture in one surface
class C4SharpPicture
{
public:
	static constexpr int MaxFactor{4};

	// Returns nothing if there is no detailed version
	static std::unique_ptr<C4SharpPicture> Find(const C4SharpKey &key, int width, int height);
	~C4SharpPicture();
	C4SharpPicture(const C4SharpPicture &) = delete;
	C4SharpPicture &operator=(const C4SharpPicture &) = delete;

	const C4SharpKey &GetKey() const { return key; }
	// To be called whenever the surface is drawn. The picture is loaded in the background; until then, and whenever
	// the memory is needed for others, the original is shown. Returns whether the textures of the surface have it.
	bool Use(C4Surface &surface);
	// Waits until it is loaded. May return nullptr. The pictures of materials already have a grain.
	std::shared_ptr<const C4SharpImage> GetImage(bool addGrain = true);
	// Of the textures, if Use has returned true
	int GetFactor() const { return factor; }

	// Once per frame: frees what has not been visible for a while
	static void BeginFrame();
	// All pictures are loaded again when they are drawn. If the system is short of memory, fewer are kept from now on.
	static void FreeMemory(bool lowMemory);
	// Ends the background work. Everything still works afterwards.
	static void Shutdown();

private:
	struct Request;

	explicit C4SharpPicture(const C4SharpKey &key) : key{key} {}
	void Unload();

	C4SharpKey key;
	std::shared_ptr<Request> request;
	std::vector<C4TexRef *> textures; // of the surface, as long as they have detailed versions
	std::size_t memory{0};
	int factor{1};
	std::uint32_t lastUse{0};
	bool failed{false};
};

#endif
