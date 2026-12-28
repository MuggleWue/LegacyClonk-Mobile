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

#include "C4SharpLandscape.h"

#ifndef USE_CONSOLE

#include "C4Game.h"
#include "C4Landscape.h"
#include "C4Material.h"
#include "C4SharpGraphics.h"
#include "C4Texture.h"
#include "C4Wrappers.h"
#include "StdGL.h"

#include <SDL_cpuinfo.h>

#include <algorithm>
#include <cmath>

namespace
{
constexpr int MaxLayers{64};

GLuint CreateTexture(const GLenum target, const GLint filter, const GLint wrap)
{
	GLuint texture;
	glGenTextures(1, &texture);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(target, texture);
	glTexParameteri(target, GL_TEXTURE_MIN_FILTER, filter);
	glTexParameteri(target, GL_TEXTURE_MAG_FILTER, filter == GL_NEAREST ? GL_NEAREST : GL_LINEAR);
	glTexParameteri(target, GL_TEXTURE_WRAP_S, wrap);
	glTexParameteri(target, GL_TEXTURE_WRAP_T, wrap);
	return texture;
}
}

C4SharpLandscape::C4SharpLandscape(const C4Surface &surface)
	: width{surface.Wdt}, height{surface.Hgt}, tileSize{surface.iTexSize}, tilesX{surface.iTexX}, tilesY{surface.iTexY},
	pixels(static_cast<std::size_t>(width) * height * 2, Plain),
	blocksX{(width - 1) / BlockSize + 1}, blocksY{(height - 1) / BlockSize + 1}, changedBlocks(static_cast<std::size_t>(blocksX) * blocksY, true)
{
	for (int i{0}; i < tilesX * tilesY; ++i) cellSizes.push_back(surface.ppTex[i]->iSize);
}

C4SharpLandscape::~C4SharpLandscape()
{
	if (!pGL || !pGL->DeviceReady()) return;
	pGL->Flush();
	if (!cells.empty()) glDeleteTextures(static_cast<GLsizei>(cells.size()), cells.data());
	if (table) glDeleteTextures(1, &table);
	if (textures) glDeleteTextures(1, &textures);
}

void C4SharpLandscape::Set(const int x, const int y, const std::uint8_t pixel, const std::uint8_t light)
{
	if (x < 0 || y < 0 || x >= width || y >= height) return;
	std::uint8_t *const target{&pixels[(static_cast<std::size_t>(y) * width + x) * 2]};
	if (target[0] == pixel && target[1] == light) return;
	target[0] = pixel;
	target[1] = light;
	used[pixel] = true;
	changedBlocks[static_cast<std::size_t>(y / BlockSize) * blocksX + x / BlockSize] = true;
	anyChanged = true;
}

void C4SharpLandscape::SetPixel(const int x, const int y, const std::uint8_t pixel, const int light)
{
	Set(x, y, pixel, static_cast<std::uint8_t>(std::clamp(Unlit + light, Plain + 1, 0xff)));
}

void C4SharpLandscape::SetPlain(const int x, const int y)
{
	Set(x, y, 0, Plain);
}

void C4SharpLandscape::Upload()
{
	if (cells.empty())
	{
		for (const int size : cellSizes)
		{
			cells.push_back(CreateTexture(GL_TEXTURE_2D, GL_NEAREST, GL_CLAMP_TO_EDGE));
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RG8, size, size, 0, GL_RG, GL_UNSIGNED_BYTE, nullptr);
		}
	}
	if (!anyChanged) return;
	anyChanged = false;

	glActiveTexture(GL_TEXTURE0);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glPixelStorei(GL_UNPACK_ROW_LENGTH, width);
	for (int row{0}; row < blocksY; ++row)
	{
		for (int column{0}; column < blocksX; ++column)
		{
			const auto isChanged = [&](const int x) { return changedBlocks[static_cast<std::size_t>(row) * blocksX + x]; };
			if (!isChanged(column)) continue;
			// All changed blocks of a row that are in the same texture
			const int first{column};
			const int tileX{first * BlockSize / tileSize}, tileY{row * BlockSize / tileSize};
			while (column < blocksX && isChanged(column) && column * BlockSize / tileSize == tileX)
			{
				changedBlocks[static_cast<std::size_t>(row) * blocksX + column++] = false;
			}
			// Tiny landscapes have textures that are smaller than a block
			for (int y{tileY}; y < tilesY && y * tileSize < std::min((row + 1) * BlockSize, height); ++y)
			{
				for (int x{tileX}; x < tilesX && x * tileSize < std::min(column * BlockSize, width); ++x)
				{
					const int left{std::max(first * BlockSize, x * tileSize)}, top{std::max(row * BlockSize, y * tileSize)};
					const int right{std::min({column * BlockSize, width, (x + 1) * tileSize})};
					const int bottom{std::min({(row + 1) * BlockSize, height, (y + 1) * tileSize})};
					glBindTexture(GL_TEXTURE_2D, cells[static_cast<std::size_t>(y) * tilesX + x]);
					glTexSubImage2D(GL_TEXTURE_2D, 0, left - x * tileSize, top - y * tileSize, right - left, bottom - top,
						GL_RG, GL_UNSIGNED_BYTE, &pixels[(static_cast<std::size_t>(top) * width + left) * 2]);
				}
			}
			--column;
		}
	}
	glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
}

bool C4SharpLandscape::CreateTextures(const int count)
{
	if (textures) glDeleteTextures(1, &textures);
	// SDL returns megabytes
	layerSize = SDL_GetSystemRAM() < 3500 ? 512 : 1024;
	layerCount = count;
	const int levels{static_cast<int>(std::log2(layerSize)) + 1};
	while (glGetError() != GL_NO_ERROR);
	textures = CreateTexture(GL_TEXTURE_2D_ARRAY, GL_LINEAR_MIPMAP_LINEAR, GL_REPEAT);
	glTexStorage3D(GL_TEXTURE_2D_ARRAY, levels, GL_RGBA8, layerSize, layerSize, layerCount);
	return glGetError() == GL_NO_ERROR;
}

void C4SharpLandscape::LoadLayer(const int layer)
{
	C4Surface &surface{*layers[layer]};
	std::vector<std::uint8_t> target(static_cast<std::size_t>(layerSize) * layerSize * 4);

	// The original, if there is no detailed version
	std::shared_ptr<const C4SharpImage> image{surface.GetSharp() ? surface.GetSharp()->GetImage(false) : nullptr};
	if (!image)
	{
		auto original = std::make_shared<C4SharpImage>();
		original->Width = surface.Wdt;
		original->Height = surface.Hgt;
		original->Pixels.reserve(static_cast<std::size_t>(surface.Wdt) * surface.Hgt * 4);
		surface.Lock();
		for (int y{0}; y < surface.Hgt; ++y)
		{
			for (int x{0}; x < surface.Wdt; ++x)
			{
				const std::uint32_t color{surface.GetPixDw(x, y, false)};
				for (const int shift : {16, 8, 0, 24}) original->Pixels.push_back(static_cast<std::uint8_t>(color >> shift));
			}
		}
		surface.Unlock(true);
		image = original;
	}

	// All layers have the same size
	const float scaleX{static_cast<float>(image->Width) / layerSize}, scaleY{static_cast<float>(image->Height) / layerSize};
	std::uint8_t *pixel{target.data()};
	for (int y{0}; y < layerSize; ++y)
	{
		const float sourceY{std::max((y + 0.5f) * scaleY - 0.5f, 0.0f)};
		const int top{static_cast<int>(sourceY)}, bottom{(top + 1) % image->Height};
		const int weightY{static_cast<int>((sourceY - top) * 256)};
		for (int x{0}; x < layerSize; ++x)
		{
			const float sourceX{std::max((x + 0.5f) * scaleX - 0.5f, 0.0f)};
			const int left{static_cast<int>(sourceX)}, right{(left + 1) % image->Width};
			const int weightX{static_cast<int>((sourceX - left) * 256)};
			const auto get = [&](const int px, const int py, const int channel) { return image->Pixels[(static_cast<std::size_t>(py) * image->Width + px) * 4 + channel]; };
			for (int channel{0}; channel < 4; ++channel)
			{
				const int upper{get(left, top, channel) * (256 - weightX) + get(right, top, channel) * weightX};
				const int lower{get(left, bottom, channel) * (256 - weightX) + get(right, bottom, channel) * weightX};
				*pixel++ = static_cast<std::uint8_t>((upper * (256 - weightY) + lower * weightY + 32768) >> 16);
			}
		}
	}
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D_ARRAY, textures);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, layer, layerSize, layerSize, 1, GL_RGBA, GL_UNSIGNED_BYTE, target.data());
}

int C4SharpLandscape::GetLayer(C4Surface &surface)
{
	const auto it = std::find(layers.begin(), layers.end(), &surface);
	if (it != layers.end()) return static_cast<int>(it - layers.begin());
	if (layers.size() >= MaxLayers) return -1;
	layers.push_back(&surface);
	return static_cast<int>(layers.size()) - 1;
}

bool C4SharpLandscape::UpdateTable(CStdPalette &palette)
{
	// For each material: its color, its textures, and their sizes in pixels of the landscape
	std::vector<std::uint8_t> data(256 * 4 * 4);
	const std::size_t oldCount{layers.size()};
	for (int pixel{0}; pixel < 256; ++pixel)
	{
		const std::uint32_t color{palette.GetClr(static_cast<std::uint8_t>(pixel))};
		std::uint8_t *const entry{&data[pixel * 4]};
		for (int i{0}; i < 4; ++i) entry[i] = static_cast<std::uint8_t>(color >> std::array{16, 8, 0, 24}[i]);
		if (!pixel || !used[pixel]) continue;

		const C4TexMapEntry *const texture{Game.TextureMap.GetEntry(PixCol2Tex(static_cast<std::uint8_t>(pixel)))};
		if (!texture) continue;
		std::uint8_t &flags{data[(256 + pixel) * 4 + 3]};
		const auto add = [&](const CPattern &pattern, const int index)
		{
			if (pattern.IsEmpty()) return;
			C4Surface *const surface{pattern.GetSurface()};
			const int layer{surface ? GetLayer(*surface) : -1};
			if (layer < 0)
			{
				flags |= 8; // see LandscapeFragmentSource
				return;
			}
			data[(256 + pixel) * 4 + index] = static_cast<std::uint8_t>(layer + 1);
			if (pattern.IsMonochrome()) flags |= 1 << index;
			const int zoom{std::max(pattern.GetZoom(), 1)};
			for (const auto &[row, size] : {std::pair{512, surface->Wdt * zoom}, std::pair{768, surface->Hgt * zoom}})
			{
				data[(row + pixel) * 4 + index * 2] = static_cast<std::uint8_t>(size);
				data[(row + pixel) * 4 + index * 2 + 1] = static_cast<std::uint8_t>(size >> 8);
			}
		};
		add(texture->getPattern(), 0);
		if (const C4Material *const material{texture->GetMaterial()})
		{
			add(material->MatPattern, 1);
			if (DensityLiquid(material->Density)) flags |= 4;
		}
	}

	if (layers.size() > static_cast<std::size_t>(layerCount) || !textures)
	{
		if (!CreateTextures((static_cast<int>(layers.size()) / 8 + 1) * 8)) return false;
		for (std::size_t i{0}; i < layers.size(); ++i) LoadLayer(static_cast<int>(i));
		glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
	}
	else if (layers.size() > oldCount)
	{
		for (std::size_t i{oldCount}; i < layers.size(); ++i) LoadLayer(static_cast<int>(i));
		glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
	}

	if (data != tableData)
	{
		tableData = std::move(data);
		glActiveTexture(GL_TEXTURE0);
		if (!table)
		{
			table = CreateTexture(GL_TEXTURE_2D, GL_NEAREST, GL_CLAMP_TO_EDGE);
			glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8UI, 256, 4, 0, GL_RGBA_INTEGER, GL_UNSIGNED_BYTE, nullptr);
		}
		glBindTexture(GL_TEXTURE_2D, table);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 4, GL_RGBA_INTEGER, GL_UNSIGNED_BYTE, tableData.data());
	}
	return true;
}

bool C4SharpLandscape::Prepare(CStdPalette &palette)
{
	pGL->Flush();
	Upload();
	return UpdateTable(palette);
}

#endif
