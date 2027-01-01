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

#include "C4SharpGraphics.h"

#ifndef USE_CONSOLE

#include "C4Config.h"
#include "C4Log.h"
#include "C4Surface.h"
#include "StdApp.h"
#include "StdGL.h"
#include "StdJpeg.h"
#include "StdPNG.h"

#include <SDL_cpuinfo.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <fstream>
#include <map>
#include <mutex>
#include <random>
#include <stdexcept>
#include <thread>

namespace
{
constexpr const char *FileName{"HighRes.dat"};
constexpr std::array<char, 8> Magic{'L', 'C', 'S', 'H', 'A', 'R', 'P', '1'};
constexpr std::uint32_t MaxEntries{100000};
constexpr std::uint32_t MaxSize{16383}; // of a side of the original. Animations can be long.
constexpr std::uint64_t MaxPixels{32 * 1024 * 1024}; // of the detailed picture
constexpr std::uint32_t MaxFileSize{64 * 1024 * 1024};

// Uploading takes time: large pictures appear one after the other
constexpr std::size_t UploadPerFrame{12 * 1024 * 1024};
constexpr std::uint32_t FramesUntilUnused{120};
constexpr std::size_t KeptImages{12};

// All numbers are little endian, like on all supported devices
struct FileEntry
{
	std::uint32_t Checksum, FileSize, Part;
	std::uint32_t Width, Height; // of the original
	std::uint32_t Offset; // of the colors as JPEG, followed by the opacity as gray PNG
	std::uint32_t ColorSize, OpacitySize; // the latter is 0 if everything is opaque
};
static_assert(sizeof(FileEntry) == 32);

// How much of the texture of the original the detailed pictures show, the same as in tools/scenario_icons
constexpr float PixelStrength{0.9f}, GrainStrength{0.8f}, MaxGrain{0.05f * 255};
constexpr int NoiseSize{128};

using Plane = std::vector<float>;

// Continues at the other side if wrap is set, otherwise repeats the border
Plane Blur(const Plane &source, const int width, const int height, const float sigma, const bool wrap)
{
	const int radius{static_cast<int>(sigma * 3 + 0.5f)};
	std::vector<float> weights;
	float sum{0};
	for (int i{-radius}; i <= radius; ++i) sum += weights.emplace_back(std::exp(-0.5f * i * i / (sigma * sigma)));
	for (float &weight : weights) weight /= sum;
	const auto at = [wrap](const int position, const int size) { return wrap ? (position + size) % size : std::clamp(position, 0, size - 1); };

	Plane rows(source.size()), result(source.size());
	for (int y{0}; y < height; ++y)
		for (int x{0}; x < width; ++x)
			for (int i{-radius}; i <= radius; ++i)
				rows[y * width + x] += source[y * width + at(x + i, width)] * weights[i + radius];
	for (int y{0}; y < height; ++y)
		for (int i{-radius}; i <= radius; ++i)
		{
			const float *const row{&rows[at(y + i, height) * width]};
			for (int x{0}; x < width; ++x) result[y * width + x] += row[x] * weights[i + radius];
		}
	return result;
}

// Fine grain that can be repeated, with a standard deviation of 1
const Plane &GetNoise()
{
	static const Plane noise{[]
	{
		Plane random(NoiseSize * NoiseSize);
		std::minstd_rand generator{1};
		std::normal_distribution<float> distribution;
		for (float &value : random) value = distribution(generator);
		Plane result{Blur(random, NoiseSize, NoiseSize, 0.7f, true)};
		const Plane coarse{Blur(random, NoiseSize, NoiseSize, 2.2f, true)};
		float sum{0};
		for (std::size_t i{0}; i < result.size(); ++i)
		{
			result[i] -= coarse[i];
			sum += result[i] * result[i];
		}
		const float deviation{std::sqrt(sum / result.size())};
		for (float &value : result) value /= deviation;
		return result;
	}()};
	return noise;
}

// The detailed pictures have clear shapes, but smooth surfaces. This brings back the pixels of the original, and adds
// a fine grain where the original has a texture. The shapes stay sharp, because the opacity does not change.
void RestoreTexture(C4SharpImage &image, const bool addGrain)
{
	const int factor{image.Factor}, width{image.Width / factor}, height{image.Height / factor};
	const std::size_t count{static_cast<std::size_t>(width) * height};

	// Made smaller, the detailed picture is the same as the original
	std::array<Plane, 3> original;
	for (Plane &plane : original) plane.resize(count);
	for (int y{0}; y < image.Height; ++y)
	{
		const std::uint8_t *source{&image.Pixels[static_cast<std::size_t>(y) * image.Width * 4]};
		for (int x{0}; x < image.Width; ++x, source += 4)
			for (int i{0}; i < 3; ++i) original[i][static_cast<std::size_t>(y / factor) * width + x / factor] += source[i];
	}
	Plane light(count);
	for (Plane &plane : original)
		for (std::size_t i{0}; i < count; ++i)
		{
			plane[i] /= factor * factor;
			light[i] += plane[i] / 3;
		}

	Plane grain{Blur(light, width, height, 0.9f, false)};
	for (std::size_t i{0}; i < count; ++i) grain[i] = (light[i] - grain[i]) * (light[i] - grain[i]);
	grain = Blur(grain, width, height, 1.2f, false);
	for (float &value : grain) value = std::min(std::sqrt(value), MaxGrain) * (addGrain ? GrainStrength : 0);

	const Plane &noise{GetNoise()};
	for (int y{0}; y < image.Height; ++y)
	{
		const float sourceY{std::clamp((y + 0.5f) / factor - 0.5f, 0.0f, height - 1.0f)};
		const std::size_t top{static_cast<std::size_t>(sourceY) * width}, bottom{std::min<std::size_t>(top + width, count - width)};
		const std::size_t row{static_cast<std::size_t>(y / factor) * width};
		const float partY{sourceY - std::floor(sourceY)};
		std::uint8_t *target{&image.Pixels[static_cast<std::size_t>(y) * image.Width * 4]};
		for (int x{0}; x < image.Width; ++x, target += 4)
		{
			if (target[3] == 0xff) continue;
			const float sourceX{std::clamp((x + 0.5f) / factor - 0.5f, 0.0f, width - 1.0f)};
			const int left{static_cast<int>(sourceX)}, right{std::min(left + 1, width - 1)};
			const float partX{sourceX - left};
			const auto smooth = [&](const Plane &plane)
			{
				return (plane[top + left] * (1 - partX) + plane[top + right] * partX) * (1 - partY)
					+ (plane[bottom + left] * (1 - partX) + plane[bottom + right] * partX) * partY;
			};
			const float speckle{smooth(grain) * noise[(y % NoiseSize) * NoiseSize + x % NoiseSize]};
			for (int i{0}; i < 3; ++i)
			{
				const float pixel{original[i][row + x / factor] - smooth(original[i])};
				target[i] = static_cast<std::uint8_t>(std::clamp(target[i] + pixel * PixelStrength + speckle + 0.5f, 0.0f, 255.0f));
			}
		}
	}
}

class Archive
{
public:
	Archive()
	{
		std::array<char, 8> magic;
		std::uint32_t count;
		file.open(Config.AtExePath(FileName), std::ios::binary);
		if (!file.read(magic.data(), magic.size()) || magic != Magic) return;
		if (!file.read(reinterpret_cast<char *>(&count), sizeof(count)) || count > MaxEntries) return;
		std::vector<FileEntry> list(count);
		if (!file.read(reinterpret_cast<char *>(list.data()), static_cast<std::streamsize>(count * sizeof(FileEntry)))) return;
		for (const FileEntry &entry : list)
		{
			if (!entry.Width || !entry.Height || entry.Width > MaxSize || entry.Height > MaxSize) continue;
			if (entry.ColorSize > MaxFileSize || entry.OpacitySize > MaxFileSize) continue;
			entries.emplace(C4SharpKey{entry.Checksum, entry.FileSize, static_cast<C4SharpPart>(entry.Part)}, entry);
		}
		LogNTr("Detailed graphics: {} pictures", entries.size());
	}

	const FileEntry *Find(const C4SharpKey &key) const
	{
		const auto it = entries.find(key);
		return it == entries.end() ? nullptr : &it->second;
	}

	// Can be called from any thread
	std::shared_ptr<const C4SharpImage> Load(const C4SharpKey &key, const bool addGrain = true)
	{
		const FileEntry *const entry{Find(key)};
		if (!entry) return nullptr;
		std::vector<std::uint8_t> color(entry->ColorSize), opacity(entry->OpacitySize);
		{
			const std::lock_guard lock{mutex};
			file.clear();
			file.seekg(entry->Offset);
			file.read(reinterpret_cast<char *>(color.data()), static_cast<std::streamsize>(color.size()));
			file.read(reinterpret_cast<char *>(opacity.data()), static_cast<std::streamsize>(opacity.size()));
			if (!file) return nullptr;
		}

		try
		{
			auto image = std::make_shared<C4SharpImage>();
			StdJpeg jpeg{color.data(), color.size()};
			image->Factor = static_cast<int>(jpeg.Width() / entry->Width);
			if (image->Factor != C4SharpPicture::MaxFactor && image->Factor != 2) return nullptr;
			if (std::uint64_t{jpeg.Width()} * jpeg.Height() > MaxPixels) return nullptr;
			if (jpeg.Width() != entry->Width * image->Factor || jpeg.Height() != entry->Height * image->Factor) return nullptr;
			image->Width = static_cast<int>(jpeg.Width());
			image->Height = static_cast<int>(jpeg.Height());
			const std::size_t width{static_cast<std::size_t>(image->Width)}, count{width * image->Height};
			image->Pixels.resize(count * 4);

			std::uint8_t *target{image->Pixels.data()};
			for (int y{0}; y < image->Height; ++y)
			{
				const auto *source = static_cast<const std::uint8_t *>(jpeg.DecodeRow());
				if (!source) return nullptr;
				for (std::size_t x{0}; x < width; ++x, source += 3, target += 4)
				{
					std::copy_n(source, 3, target);
					target[3] = 0;
				}
			}
			jpeg.Finish();

			if (!opacity.empty())
			{
				CPNGFile png{opacity.data(), opacity.size()};
				if (png.Width() != width || png.Height() != static_cast<std::uint32_t>(image->Height) || png.UsesAlpha()) return nullptr;
				std::vector<std::uint8_t> gray(count * 3);
				png.Decode(gray.data());
				for (std::size_t i{0}; i < count; ++i) image->Pixels[i * 4 + 3] = 0xff - gray[i * 3];
			}
			RestoreTexture(*image, addGrain);
			return image;
		}
		catch (const std::exception &e)
		{
			LogNTr(spdlog::level::err, "Detailed graphics: {}", e.what());
			return nullptr;
		}
	}

private:
	std::ifstream file;
	std::mutex mutex;
	std::map<C4SharpKey, FileEntry> entries;
};

Archive &GetArchive()
{
	static Archive archive;
	return archive;
}

std::size_t LimitDivisor{1};

std::size_t GetMemoryLimit()
{
	// SDL returns megabytes
	static const std::size_t limit{static_cast<std::size_t>(std::clamp(SDL_GetSystemRAM() / 14, 128, 448)) * 1024 * 1024};
	return limit / LimitDivisor;
}

std::vector<C4SharpPicture *> Loaded;
std::size_t LoadedMemory{0}, UploadedInFrame{0};
std::uint32_t Frame{0};

// Menus draw several parts of the same picture one after the other
std::deque<std::pair<C4SharpKey, std::shared_ptr<const C4SharpImage>>> RecentImages;
}

struct C4SharpPicture::Request
{
	C4SharpKey Key;
	std::shared_ptr<const C4SharpImage> Image;
	std::atomic_bool Done{false};
};

namespace
{
template<typename Request>
class Loader
{
public:
	~Loader() { Stop(); }

	void Add(std::shared_ptr<Request> request)
	{
		{
			const std::lock_guard lock{mutex};
			queue.emplace_back(std::move(request));
		}
		if (!thread.joinable())
		{
			stop = false;
			thread = std::thread{[this] { Run(); }};
		}
		condition.notify_one();
	}

	void Stop()
	{
		{
			const std::lock_guard lock{mutex};
			stop = true;
			queue.clear();
		}
		condition.notify_one();
		if (thread.joinable()) thread.join();
	}

private:
	void Run()
	{
		for (;;)
		{
			std::shared_ptr<Request> request;
			{
				std::unique_lock lock{mutex};
				condition.wait(lock, [this] { return stop || !queue.empty(); });
				if (stop) return;
				request = std::move(queue.front());
				queue.pop_front();
			}
			// Nobody else waits for it if the surface is gone
			if (request.use_count() > 1) request->Image = GetArchive().Load(request->Key);
			request->Done.store(true, std::memory_order_release);
		}
	}

	std::deque<std::shared_ptr<Request>> queue;
	std::mutex mutex;
	std::condition_variable condition;
	std::thread thread;
	bool stop{false};
};
}

// Deliberately not destroyed before the surfaces, which may be static, too
template<typename Request>
static Loader<Request> &GetLoader()
{
	static auto *const loader = new Loader<Request>;
	return *loader;
}

std::uint32_t C4SharpImage::Sample(const float x, const float y, const float size) const
{
	// The mean of a grid of points, each interpolated between four pixels
	const int count{std::clamp(static_cast<int>(std::ceil(size)), 1, 16)};
	std::array<float, 4> sum{};
	for (int row{0}; row < count; ++row)
	{
		for (int column{0}; column < count; ++column)
		{
			const float px{std::clamp(x + ((column + 0.5f) / count - 0.5f) * size - 0.5f, 0.0f, Width - 1.0f)};
			const float py{std::clamp(y + ((row + 0.5f) / count - 0.5f) * size - 0.5f, 0.0f, Height - 1.0f)};
			const int left{static_cast<int>(px)}, top{static_cast<int>(py)};
			const int right{std::min(left + 1, Width - 1)}, bottom{std::min(top + 1, Height - 1)};
			const float fx{px - left}, fy{py - top};
			const auto add = [&](const int ix, const int iy, const float weight)
			{
				const std::uint8_t *const pixel{&Pixels[(static_cast<std::size_t>(iy) * Width + ix) * 4]};
				const float opacity{(0xff - pixel[3]) * weight};
				for (int i{0}; i < 3; ++i) sum[i] += pixel[i] * opacity;
				sum[3] += opacity;
			};
			add(left, top, (1 - fx) * (1 - fy));
			add(right, top, fx * (1 - fy));
			add(left, bottom, (1 - fx) * fy);
			add(right, bottom, fx * fy);
		}
	}
	const auto alpha = static_cast<std::uint32_t>(sum[3] / (count * count) + 0.5f);
	if (!alpha) return 0xff000000;
	const auto channel = [&](const int i) { return std::min<std::uint32_t>(static_cast<std::uint32_t>(sum[i] / sum[3] + 0.5f), 0xff); };
	return (0xff - std::min<std::uint32_t>(alpha, 0xff)) << 24 | channel(0) << 16 | channel(1) << 8 | channel(2);
}

std::unique_ptr<C4SharpPicture> C4SharpPicture::Find(const C4SharpKey &key, const int width, const int height)
{
	const FileEntry *const entry{GetArchive().Find(key)};
	if (!entry || static_cast<int>(entry->Width) != width || static_cast<int>(entry->Height) != height) return nullptr;
	return std::unique_ptr<C4SharpPicture>{new C4SharpPicture{key}};
}

C4SharpPicture::~C4SharpPicture()
{
	Unload();
}

void C4SharpPicture::Unload()
{
	if (textures.empty()) return;
	for (C4TexRef *const texture : textures) texture->ClearSharp();
	textures.clear();
	LoadedMemory -= memory;
	memory = 0;
	std::erase(Loaded, this);
}

bool C4SharpPicture::Use(C4Surface &surface)
{
	if (!Config.Graphics.DetailedGraphics) return false; // unloaded in BeginFrame
	lastUse = Frame;
	if (!textures.empty()) return true;
	if (failed || !surface.ppTex || !lpDDraw->pApp->IsMainThread()) return false;

	if (!request)
	{
		if (LoadedMemory > GetMemoryLimit()) return false;
		request = std::make_shared<Request>();
		request->Key = key;
		GetLoader<Request>().Add(request);
		return false;
	}
	if (!request->Done.load(std::memory_order_acquire) || UploadedInFrame > UploadPerFrame) return false;

	const auto image = std::move(request->Image);
	request.reset();
	GLint maxTextureSize{0};
	glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTextureSize);
	if (!image || surface.iTexSize * image->Factor > maxTextureSize)
	{
		failed = true;
		return false;
	}
	factor = image->Factor;

	for (int y{0}; y < surface.iTexY; ++y)
	{
		for (int x{0}; x < surface.iTexX; ++x)
		{
			C4TexRef *const texture{surface.ppTex[y * surface.iTexX + x]};
			// The last textures of a surface are only partly in use
			const int left{x * surface.iTexSize}, top{y * surface.iTexSize};
			const int width{std::min(surface.Wdt - left, texture->iSize)}, height{std::min(surface.Hgt - top, texture->iSize)};
			if (width <= 0 || height <= 0) continue;
			texture->SetSharp(&image->Pixels[(static_cast<std::size_t>(top) * factor * image->Width + left * factor) * 4],
				image->Width, width, height, factor);
			textures.push_back(texture);
			memory += static_cast<std::size_t>(width) * height * factor * factor * 4 * 4 / 3;
		}
	}
	LoadedMemory += memory;
	UploadedInFrame += memory;
	Loaded.push_back(this);
	return true;
}

std::shared_ptr<const C4SharpImage> C4SharpPicture::GetImage(const bool addGrain)
{
	if (!Config.Graphics.DetailedGraphics) return nullptr;
	const auto it = std::find_if(RecentImages.begin(), RecentImages.end(), [this](const auto &recent) { return recent.first == key; });
	if (it != RecentImages.end()) return it->second;
	auto image = GetArchive().Load(key, addGrain);
	RecentImages.emplace_front(key, image);
	if (RecentImages.size() > KeptImages) RecentImages.pop_back();
	return image;
}

void C4SharpPicture::BeginFrame()
{
	++Frame;
	UploadedInFrame = 0;
	// The images are only needed while a menu is being filled
	if (!(Frame % FramesUntilUnused)) RecentImages.clear();
	if (!Config.Graphics.DetailedGraphics)
	{
		while (!Loaded.empty()) Loaded.back()->Unload();
		return;
	}
	if (LoadedMemory <= GetMemoryLimit()) return;

	std::sort(Loaded.begin(), Loaded.end(), [](const auto *const a, const auto *const b) { return Frame - a->lastUse > Frame - b->lastUse; });
	const std::vector<C4SharpPicture *> oldest{Loaded};
	for (C4SharpPicture *const picture : oldest)
	{
		if (LoadedMemory <= GetMemoryLimit() || Frame - picture->lastUse < FramesUntilUnused) break;
		picture->Unload();
	}
}

void C4SharpPicture::FreeMemory(const bool lowMemory)
{
	if (lowMemory) LimitDivisor = std::min<std::size_t>(LimitDivisor * 2, 4);
	const std::size_t memory{LoadedMemory};
	while (!Loaded.empty()) Loaded.back()->Unload();
	RecentImages.clear();
	LogNTr(spdlog::level::info, "Detailed graphics: released {} MiB, limit {} MiB", memory / (1024 * 1024), GetMemoryLimit() / (1024 * 1024));
}

void C4SharpPicture::Shutdown()
{
	GetLoader<Request>().Stop();
	RecentImages.clear();
}

#endif
