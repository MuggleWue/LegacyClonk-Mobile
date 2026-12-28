/*
 * LegacyClonk
 *
 * Copyright (c) 2017-2026, The LegacyClonk Team and contributors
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

#include <Standard.h>
#include <StdBitmap.h>

#include <array>
#include <stdexcept>

// Pictures come from game files, so their size has to be checked before allocating memory for them
static std::size_t GetByteCount(const std::uint32_t width, const std::uint32_t height, const bool useAlpha)
{
	static constexpr std::uint64_t MaxPixels{16384 * 16384};
	if (std::uint64_t{width} * height > MaxPixels)
	{
		throw std::runtime_error{"picture is too large"};
	}
	return std::size_t{width} * height * (useAlpha ? 4 : 3);
}

StdBitmap::StdBitmap(const std::uint32_t width, const std::uint32_t height, const bool useAlpha)
	: width(width), height(height), useAlpha(useAlpha),
	bytes(new uint8_t[GetByteCount(width, height, useAlpha)]) {}

const void *StdBitmap::GetBytes() const
{
	return bytes.get();
}

void *StdBitmap::GetBytes()
{
	return const_cast<void *>(const_cast<const StdBitmap &>(*this).GetBytes());
}

const void *StdBitmap::GetPixelAddr(const std::uint32_t x, const std::uint32_t y) const
{
	return useAlpha ? GetPixelAddr32(x, y) : GetPixelAddr24(x, y);
}

void *StdBitmap::GetPixelAddr(const std::uint32_t x, const std::uint32_t y)
{
	return const_cast<void *>(const_cast<const StdBitmap &>(*this).GetPixelAddr(x, y));
}

const void *StdBitmap::GetPixelAddr24(const std::uint32_t x, const std::uint32_t y) const
{
	return &bytes[(std::size_t{y} * width + x) * 3];
}

void *StdBitmap::GetPixelAddr24(const std::uint32_t x, const std::uint32_t y)
{
	return const_cast<void *>(const_cast<const StdBitmap &>(*this).GetPixelAddr24(x, y));
}

const void *StdBitmap::GetPixelAddr32(const std::uint32_t x, const std::uint32_t y) const
{
	return &bytes[(std::size_t{y} * width + x) * 4];
}

void *StdBitmap::GetPixelAddr32(const std::uint32_t x, const std::uint32_t y)
{
	return const_cast<void *>(const_cast<const StdBitmap &>(*this).GetPixelAddr32(x, y));
}

std::uint32_t StdBitmap::GetPixel(const std::uint32_t x, const std::uint32_t y) const
{
	return useAlpha ? GetPixel32(x, y) : GetPixel24(x, y);
}

std::uint32_t StdBitmap::GetPixel24(const std::uint32_t x, const std::uint32_t y) const
{
	const auto pixel = static_cast<const std::uint8_t *>(GetPixelAddr24(x, y));
	return RGB(pixel[0], pixel[1], pixel[2]);
}

std::uint32_t StdBitmap::GetPixel32(const std::uint32_t x, const std::uint32_t y) const
{
	return *static_cast<const std::uint32_t *>(GetPixelAddr32(x, y));
}

void StdBitmap::SetPixel(const std::uint32_t x, const std::uint32_t y, const std::uint32_t value)
{
	return useAlpha ? SetPixel32(x, y, value) : SetPixel24(x, y, value);
}

void StdBitmap::SetPixel24(const std::uint32_t x, const std::uint32_t y, const std::uint32_t value)
{
	const auto pixel = static_cast<std::uint8_t *>(GetPixelAddr24(x, y));
	pixel[0] = GetRValue(value);
	pixel[1] = GetGValue(value);
	pixel[2] = GetBValue(value);
}

void StdBitmap::SetPixel32(const std::uint32_t x, const std::uint32_t y, const std::uint32_t value)
{
	*static_cast<std::uint32_t *>(GetPixelAddr32(x, y)) = value;
}

std::uint32_t StdBitmap::GetWidth() const noexcept
{
	return width;
}

std::uint32_t StdBitmap::GetHeight() const noexcept
{
	return height;
}

StdBitmap StdBitmap::Scaled(const std::uint32_t targetWidth, const std::uint32_t targetHeight) const
{
	StdBitmap result{targetWidth, targetHeight, useAlpha};

	constexpr auto scaleCoordinate = [](const std::uint32_t target, const std::uint32_t targetSize, const std::uint32_t sourceSize)
	{
		// for this purpose pixels are considered to be positioned in the center between two coordinates
		return static_cast<std::uint32_t>((target + 0.5) * sourceSize / targetSize);
	};

	for (std::uint32_t targetY{0}; targetY < targetHeight; ++targetY)
	{
		for (std::uint32_t targetX{0}; targetX < targetWidth; ++targetX)
		{
			const auto srcX = scaleCoordinate(targetX, targetWidth, width);
			const auto srcY = scaleCoordinate(targetY, targetHeight, height);
			if (width <= targetWidth || height <= targetHeight)
			{
				result.SetPixel(targetX, targetY, GetPixel(srcX, srcY));
				continue;
			}
			// smaller: the average of all pixels that fall together
			const auto left = targetX * width / targetWidth, right = (targetX + 1) * width / targetWidth;
			const auto top = targetY * height / targetHeight, bottom = (targetY + 1) * height / targetHeight;
			std::array<std::uint32_t, 4> sum{};
			for (auto y = top; y < bottom; ++y)
				for (auto x = left; x < right; ++x)
				{
					const std::uint32_t pixel{GetPixel(x, y)};
					for (std::size_t i{0}; i < sum.size(); ++i) sum[i] += pixel >> (8 * i) & 0xff;
				}
			std::uint32_t average{0};
			const auto count = (right - left) * (bottom - top);
			for (std::size_t i{0}; i < sum.size(); ++i) average |= (sum[i] + count / 2) / count << (8 * i);
			result.SetPixel(targetX, targetY, average);
		}
	}

	return result;
}
