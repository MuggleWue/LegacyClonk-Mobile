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

/* Draws the landscape with the detailed textures of C4SharpGraphics.h

C4Landscape::Surface32 has one color for each pixel of the landscape, which is several pixels wide on the display.
Here, the graphics card gets the material and the light of each pixel instead. It rounds the edges between the
materials and applies the textures itself. The game never sees any of this. */

#pragma once

#ifndef USE_CONSOLE

#include "C4Surface.h"
#include "StdGLES.h"

#include <array>
#include <cstdint>
#include <vector>

class CPattern;
struct CStdPalette;

class C4SharpLandscape
{
public:
	explicit C4SharpLandscape(const C4Surface &surface); // Surface32
	~C4SharpLandscape();
	C4SharpLandscape(const C4SharpLandscape &) = delete;
	C4SharpLandscape &operator=(const C4SharpLandscape &) = delete;

	// Light is added to the color
	void SetPixel(int x, int y, std::uint8_t pixel, int light);
	// The pixel is drawn as it is in Surface32
	void SetPlain(int x, int y);

	// Has to be called before drawing. Returns false if the landscape has to be drawn without this.
	bool Prepare(CStdPalette &palette);

	GLuint GetCells(int tile) const { return cells[tile]; }
	GLuint GetTable() const { return table; }
	GLuint GetTextures() const { return textures; }

private:
	static constexpr int BlockSize{64};
	static constexpr std::uint8_t Plain{0}, Unlit{128};


	void Set(int x, int y, std::uint8_t pixel, std::uint8_t light);
	void Upload();
	bool UpdateTable(CStdPalette &palette);
	int GetLayer(C4Surface &surface); // -1 if there is no place left
	void LoadLayer(int layer);
	bool CreateTextures(int count);

	int width, height, tileSize, tilesX, tilesY;
	std::vector<std::uint8_t> pixels; // material and light of each pixel
	int blocksX, blocksY;
	std::vector<bool> changedBlocks;
	bool anyChanged{true};
	std::array<bool, 256> used{};

	std::vector<GLuint> cells; // for each texture of the surface
	std::vector<int> cellSizes;
	GLuint table{0};
	std::vector<std::uint8_t> tableData;
	GLuint textures{0};
	int layerSize{0}, layerCount{0};
	std::vector<C4Surface *> layers;
};

#endif
