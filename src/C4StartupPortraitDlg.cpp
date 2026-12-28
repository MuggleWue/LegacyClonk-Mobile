/*
 * LegacyClonk
 *
 * Copyright (c) 2026, The OpenClonk Team and contributors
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

#include "C4StartupPortraitDlg.h"

#include "C4Application.h"
#include "C4Components.h"
#include "C4Config.h"
#include "C4FileSelDlg.h"
#include "C4Game.h"
#include "C4Group.h"
#include "C4Gui.h"
#include "C4GuiDesign.h"
#include "C4GuiResource.h"
#include "C4GuiResource.h"
#include "C4ImagePicker.h"
#include "C4MouseControl.h"
#include "C4ResStrTable.h"
#include "C4StartupRail.h"
#include "StdFile.h"
#include "StdJpeg.h"
#include "StdPNG.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <utility>

namespace
{
	constexpr float MaxZoom{8.0f}; // relative to the frame that fills with the picture
	constexpr float ZoomStep{1.2f};
	// Photos have up to 200 megapixels. PNG files are decoded as a whole, JPEG files row by row.
	constexpr std::uint64_t MaxPngPixels{40'000'000}, MaxJpegPixels{250'000'000};
	constexpr std::size_t MaxFileSize{100'000'000};

	constexpr std::array<const char *, 13> GamePictures
	{
		"Portrait1.png", "Portrait2.png", "Portrait3.png", "Portrait4.png", "Portrait5.png", "PortraitKnight.png",
		"PortraitKing.png", "PortraitMage.png", "PortraitBandit.png", "PortraitSheriff.png", "PortraitIndianChief.png",
		"PortraitWipf.png", "PortraitPiranha.png"
	};

	// Average color of a square with sides of the given size around a point. Transparent outside of the picture.
	std::uint32_t Sample(const std::uint32_t *pixels, int width, int height, float center_x, float center_y, float size)
	{
		const int steps = std::clamp(int(std::ceil(size)), 1, 16);
		float sum[4] = {};
		for (int step_y = 0; step_y < steps; ++step_y)
			for (int step_x = 0; step_x < steps; ++step_x)
			{
				const float x = center_x + ((step_x + 0.5f) / steps - 0.5f) * size, y = center_y + ((step_y + 0.5f) / steps - 0.5f) * size;
				if (x < 0 || y < 0 || x >= width || y >= height) continue;
				const float left = std::floor(x - 0.5f), top = std::floor(y - 0.5f);
				const float part_x = x - 0.5f - left, part_y = y - 0.5f - top;
				for (int corner = 0; corner < 4; ++corner)
				{
					const int px = std::clamp(int(left) + corner % 2, 0, width - 1), py = std::clamp(int(top) + corner / 2, 0, height - 1);
					const std::uint32_t color = pixels[std::size_t(py) * width + px];
					const float alpha = (corner % 2 ? part_x : 1 - part_x) * (corner / 2 ? part_y : 1 - part_y) * (color >> 24);
					sum[3] += alpha;
					for (int channel = 0; channel < 3; ++channel) sum[channel] += alpha * ((color >> (8 * channel)) & 0xff);
				}
			}
		if (sum[3] <= 0) return 0;
		std::uint32_t result = std::uint32_t(std::clamp(int(std::lround(sum[3] / (steps * steps))), 0, 255)) << 24;
		for (int channel = 0; channel < 3; ++channel)
			result |= std::uint32_t(std::clamp(int(std::lround(sum[channel] / sum[3])), 0, 255)) << (8 * channel);
		return result;
	}
}

/* C4PictureCutout */

namespace
{
	// Collects rows of a large picture and adds up squares of pixels
	class Reducer
	{
	public:
		Reducer(const std::uint32_t sourceWidth, const std::uint32_t sourceHeight, const int maxSize)
			: factor{std::max<std::uint32_t>(1, (std::max(sourceWidth, sourceHeight) + maxSize - 1) / maxSize)},
			width{std::max<std::uint32_t>(1, sourceWidth / factor)}, height{std::max<std::uint32_t>(1, sourceHeight / factor)},
			usedWidth{std::min(sourceWidth, width * factor)}, sums(width), pixels(static_cast<std::size_t>(width) * height)
		{
		}

		// getColor(x) returns 0xAARRGGBB
		template<typename Function>
		void AddRow(const Function &getColor)
		{
			const std::uint32_t targetY{row / factor};
			if (targetY >= height) return;
			for (std::uint32_t x{0}; x < usedWidth; ++x)
			{
				const std::uint32_t color{getColor(x)}, alpha{color >> 24};
				auto &sum = sums[x / factor];
				for (int channel{0}; channel < 3; ++channel) sum[channel] += static_cast<std::uint64_t>((color >> (8 * channel)) & 0xff) * alpha;
				sum[3] += alpha;
				++sum[4];
			}
			++row;
			if (row % factor == 0) FinishRow(targetY);
		}

		// Damaged files may end early
		void Finish()
		{
			if (row % factor) FinishRow(row / factor);
		}

		int GetWidth() const { return static_cast<int>(width); }
		int GetHeight() const { return static_cast<int>(height); }
		std::vector<std::uint32_t> &&TakePixels() { return std::move(pixels); }

	private:
		void FinishRow(const std::uint32_t targetY)
		{
			for (std::uint32_t x{0}; x < width; ++x)
			{
				auto &sum = sums[x];
				std::uint32_t color{0};
				if (sum[3])
				{
					color = static_cast<std::uint32_t>(sum[3] / sum[4]) << 24;
					for (int channel{0}; channel < 3; ++channel) color |= static_cast<std::uint32_t>(sum[channel] / sum[3]) << (8 * channel);
				}
				pixels[static_cast<std::size_t>(targetY) * width + x] = color;
				sum = {};
			}
		}

		std::uint32_t factor, width, height, usedWidth, row{0};
		std::vector<std::array<std::uint64_t, 5>> sums; // color times alpha, alpha, number
		std::vector<std::uint32_t> pixels;
	};

	// Cameras do not turn the pixels of a photo but note how it was held. Returns 1 (upright) to 8.
	int GetJpegOrientation(const std::vector<std::uint8_t> &file)
	{
		const auto big = [&file](const std::size_t pos) { return file[pos] << 8 | file[pos + 1]; };
		std::size_t pos{2};
		while (pos + 4 <= file.size() && file[pos] == 0xff)
		{
			const int marker{file[pos + 1]};
			const std::size_t length{static_cast<std::size_t>(big(pos + 2))}, start{pos + 4}, end{pos + 2 + length};
			if (marker == 0xda || length < 2 || end > file.size()) break;
			pos = end;
			static constexpr std::array<std::uint8_t, 6> Exif{'E', 'x', 'i', 'f', 0, 0};
			if (marker != 0xe1 || end - start < 14 || !std::equal(Exif.begin(), Exif.end(), file.begin() + start)) continue;

			const std::size_t tiff{start + 6}, size{end - tiff};
			const bool littleEndian{file[tiff] == 'I'};
			const auto get = [&](const std::size_t offset, const int bytes)
			{
				std::uint32_t value{0};
				for (int i{0}; i < bytes; ++i) value |= static_cast<std::uint32_t>(file[tiff + offset + i]) << 8 * (littleEndian ? i : bytes - 1 - i);
				return value;
			};
			const std::size_t directory{get(4, 4)};
			if (directory > size - 2) break;
			const std::size_t count{get(directory, 2)};
			for (std::size_t i{0}; i < count; ++i)
			{
				const std::size_t entry{directory + 2 + i * 12};
				if (entry + 12 > size) break;
				if (get(entry, 2) != 0x112) continue;
				const std::uint32_t orientation{get(entry + 8, 2)};
				return orientation >= 1 && orientation <= 8 ? static_cast<int>(orientation) : 1;
			}
			break;
		}
		return 1;
	}
}

bool C4PictureCutout::Load(const char *const filename, const int maxSize)
{
	std::vector<std::uint8_t> file;
	{
		std::ifstream stream{filename, std::ios::binary | std::ios::ate};
		if (!stream) return false;
		const auto size = static_cast<std::streamoff>(stream.tellg());
		if (size < 8 || static_cast<std::uint64_t>(size) > MaxFileSize) return false;
		file.resize(static_cast<std::size_t>(size));
		stream.seekg(0);
		if (!stream.read(reinterpret_cast<char *>(file.data()), size)) return false;
	}
	try
	{
		const bool isJpeg{file[0] == 0xff && file[1] == 0xd8};
		if (isJpeg)
		{
			StdJpeg jpeg{file.data(), file.size()};
			const std::uint32_t sourceWidth{jpeg.Width()}, sourceHeight{jpeg.Height()};
			if (!sourceWidth || !sourceHeight || static_cast<std::uint64_t>(sourceWidth) * sourceHeight > MaxJpegPixels) return false;
			Reducer reducer{sourceWidth, sourceHeight, maxSize};
			for (std::uint32_t y{0}; y < sourceHeight; ++y)
			{
				const auto *const row = static_cast<const std::uint8_t *>(jpeg.DecodeRow());
				if (!row) break;
				reducer.AddRow([row](const std::uint32_t x)
				{
					return 0xff000000u | static_cast<std::uint32_t>(row[x * 3]) << 16 | static_cast<std::uint32_t>(row[x * 3 + 1]) << 8 | row[x * 3 + 2];
				});
			}
			reducer.Finish();
			Set(reducer.GetWidth(), reducer.GetHeight(), reducer.TakePixels());
			// Turn it upright
			const int orientation{GetJpegOrientation(file)};
			if (orientation == 2 || orientation == 4 || orientation == 5 || orientation == 7) Mirror();
			for (int turns{orientation == 6 || orientation == 7 ? 1 : orientation == 3 || orientation == 4 ? 2 : orientation == 8 || orientation == 5 ? 3 : 0}; turns; --turns) Rotate();
			ResetFrame();
		}
		else
		{
			CPNGFile png{file.data(), file.size()};
			const std::uint32_t sourceWidth{png.Width()}, sourceHeight{png.Height()};
			if (!sourceWidth || !sourceHeight || static_cast<std::uint64_t>(sourceWidth) * sourceHeight > MaxPngPixels) return false;
			const bool useAlpha{png.UsesAlpha()};
			StdBitmap bitmap{sourceWidth, sourceHeight, useAlpha};
			png.Decode(bitmap.GetBytes());
			Reducer reducer{sourceWidth, sourceHeight, maxSize};
			for (std::uint32_t y{0}; y < sourceHeight; ++y)
			{
				// Alpha is inverted in pictures of the game
				reducer.AddRow([&](const std::uint32_t x)
				{
					return useAlpha ? bitmap.GetPixel32(x, y) ^ 0xff000000u : bitmap.GetPixel24(x, y) | 0xff000000u;
				});
			}
			reducer.Finish();
			Set(reducer.GetWidth(), reducer.GetHeight(), reducer.TakePixels());
		}
	}
	catch (const std::exception &)
	{
		// Damaged, or too large for the memory
		return false;
	}
	return true;
}

namespace
{
	bool CreatePicture(C4FacetExSurface &target, const int width, const int height, const std::vector<std::uint32_t> &pixels)
	{
		if (!target.Create(width, height)) return false;
		C4Surface &surface{target.GetFace()};
		if (!surface.Lock()) return false;
		for (int y{0}; y < height; ++y)
			for (int x{0}; x < width; ++x)
				surface.SetPixDw(x, y, pixels[static_cast<std::size_t>(y) * width + x] ^ 0xff000000u);
		surface.Unlock();
		return true;
	}
}

bool C4PictureCutout::CopyTo(C4FacetExSurface &target) const
{
	return IsLoaded() && CreatePicture(target, width, height, pixels);
}

bool C4PictureCutout::RenderTo(C4FacetExSurface &target, const int size) const
{
	return IsLoaded() && CreatePicture(target, size, size, Render(size));
}

void C4PictureCutout::Mirror()
{
	for (int y{0}; y < height; ++y) std::reverse(pixels.begin() + static_cast<std::ptrdiff_t>(y) * width, pixels.begin() + static_cast<std::ptrdiff_t>(y + 1) * width);
}

void C4PictureCutout::Set(int new_width, int new_height, std::vector<std::uint32_t> &&new_pixels)
{
	width = new_width;
	height = new_height;
	pixels = std::move(new_pixels);
	ResetFrame();
}

void C4PictureCutout::ResetFrame()
{
	center_x = width / 2.0f;
	center_y = height / 2.0f;
	frame_size = float(std::min(width, height));
}

void C4PictureCutout::LimitFrame()
{
	// At most, the whole picture is in the frame.
	frame_size = std::clamp(frame_size, std::max(1.0f, std::min(width, height) / MaxZoom), float(std::max(width, height)));
	// A side that is shorter than the frame is centered, a longer one fills the frame.
	const auto limit = [this](float center, int side)
	{
		return side <= frame_size ? side / 2.0f : std::clamp(center, frame_size / 2, side - frame_size / 2);
	};
	center_x = limit(center_x, width);
	center_y = limit(center_y, height);
}

void C4PictureCutout::Move(float dx, float dy)
{
	center_x -= dx;
	center_y -= dy;
	LimitFrame();
}

void C4PictureCutout::Zoom(float factor)
{
	if (!(factor > 0)) return;
	frame_size /= factor;
	LimitFrame();
}

void C4PictureCutout::Rotate()
{
	std::vector<std::uint32_t> rotated(pixels.size());
	for (int y = 0; y < height; ++y)
		for (int x = 0; x < width; ++x)
			rotated[std::size_t(x) * height + (height - 1 - y)] = pixels[std::size_t(y) * width + x];
	pixels = std::move(rotated);
	const float old_x = center_x;
	center_x = height - center_y;
	center_y = old_x;
	std::swap(width, height);
	LimitFrame();
}

std::vector<std::uint32_t> C4PictureCutout::Render(int size) const
{
	std::vector<std::uint32_t> result(std::size_t(size) * size);
	const float scale = frame_size / size;
	for (int y = 0; y < size; ++y)
		for (int x = 0; x < size; ++x)
			result[std::size_t(y) * size + x] = Sample(pixels.data(), width, height, GetFrameX() + (x + 0.5f) * scale, GetFrameY() + (y + 0.5f) * scale, scale);
	return result;
}

/* The square with the picture */

class C4StartupPortraitDlg::Preview : public C4GUI::Control
{
public:
	Preview(const C4Rect &bounds, C4PictureCutout &cutout) : Control(bounds), cutout(cutout) {}

	void SetFixedPicture(const C4Facet &newPicture, std::uint32_t color = 0) { fixed_picture = newPicture; fixed_color = color; }
	void UpdatePicture()
	{
		picture.Clear();
		if (cutout.IsLoaded()) cutout.CopyTo(picture);
	}

	bool OnTouchZoom(float factor) override
	{
		if (!cutout.IsLoaded()) return false;
		cutout.Zoom(factor);
		return true;
	}

	void MouseInput(C4GUI::CMouse &mouse, std::int32_t button, std::int32_t x, std::int32_t y, std::uint32_t key_param) override
	{
		Control::MouseInput(mouse, button, x, y, key_param);
		if (!cutout.IsLoaded()) return;
		if (button == C4MC_Button_LeftDown && !mouse.pDragElement)
		{
			mouse.pDragElement = this;
			drag_x = x;
			drag_y = y;
		}
		else if (button == C4MC_Button_Wheel)
			cutout.Zoom(std::int16_t(key_param >> 16) > 0 ? ZoomStep : 1 / ZoomStep);
	}

	void DoDragging(C4GUI::CMouse &, std::int32_t x, std::int32_t y, std::uint32_t) override
	{
		const float scale = cutout.GetFrameSize() / rcBounds.Wdt;
		cutout.Move((x - drag_x) * scale, (y - drag_y) * scale);
		drag_x = x;
		drag_y = y;
	}

protected:
	bool IsFocusOnClick() override { return false; }
	Control *IsFocusElement() override { return nullptr; }

	void DrawElement(C4FacetEx &cgo) override
	{
		const float x0 = float(cgo.TargetX + rcBounds.x), y0 = float(cgo.TargetY + rcBounds.y), size = float(rcBounds.Wdt);
		C4GUI::MenuDesign::DrawInset(cgo.Surface, x0, y0, size, size, C4GUI::MenuDesign::ButtonSecondary, C4GUI::MenuDesign::Stroke, 4.0f);
		if (!cutout.IsLoaded())
		{
			C4Facet target(cgo.Surface, std::int32_t(x0), std::int32_t(y0), rcBounds.Wdt, rcBounds.Hgt);
			fixed_picture.DrawClr(target, true, fixed_color);
			return;
		}
		// the part of the picture that is in the frame
		const float scale = size / cutout.GetFrameSize();
		const float left = std::max(cutout.GetFrameX(), 0.0f), top = std::max(cutout.GetFrameY(), 0.0f);
		const float right = std::min(cutout.GetFrameX() + cutout.GetFrameSize(), float(cutout.GetWidth()));
		const float bottom = std::min(cutout.GetFrameY() + cutout.GetFrameSize(), float(cutout.GetHeight()));
		lpDDraw->Blit(picture.Surface, left, top, right - left, bottom - top, cgo.Surface,
			x0 + (left - cutout.GetFrameX()) * scale, y0 + (top - cutout.GetFrameY()) * scale, (right - left) * scale, (bottom - top) * scale, false, nullptr, true);
		// thirds and frame
		using namespace C4GUI::MenuDesign;
		for (int i{1}; i < 3; ++i)
		{
			DrawStroke(cgo.Surface, x0 + size * i / 3, y0, x0 + size * i / 3, y0 + size, 0.5f, 0x70ffffff);
			DrawStroke(cgo.Surface, x0, y0 + size * i / 3, x0 + size, y0 + size * i / 3, 0.5f, 0x70ffffff);
		}
		DrawStroke(cgo.Surface, x0, y0, x0 + size, y0, 1.0f, Accent);
		DrawStroke(cgo.Surface, x0 + size, y0, x0 + size, y0 + size, 1.0f, Accent);
		DrawStroke(cgo.Surface, x0 + size, y0 + size, x0, y0 + size, 1.0f, Accent);
		DrawStroke(cgo.Surface, x0, y0 + size, x0, y0, 1.0f, Accent);
	}

private:
	C4PictureCutout &cutout;
	C4FacetExSurface picture;
	C4Facet fixed_picture;
	std::uint32_t fixed_color{0};
	std::int32_t drag_x{0}, drag_y{0};
};

/* C4StartupPortraitDlg */

namespace
{
	constexpr std::int32_t Margin{12}, Gap{8}, ControlsWidth{236};

	std::int32_t GetPreviewSize()
	{
		return std::clamp<std::int32_t>(C4GUI::Screen::GetScreenS()->GetClientRect().Hgt - C4GUI::MenuDesign::DialogTitleHeight() - 2 * Margin - 8, 224, 288);
	}

	using PortraitButton = C4GUI::CallbackButton<C4StartupPortraitDlg, C4GUI::IconButton>;
}

C4StartupPortraitDlg::C4StartupPortraitDlg(const C4Facet &shownPicture, const std::uint32_t playerColor)
	: Dialog{GetPreviewSize() + ControlsWidth + 3 * Margin, C4GUI::MenuDesign::DialogTitleHeight() + GetPreviewSize() + 2 * Margin, LoadResStr(C4ResStrTableKey::IDS_DLG_PLAYERPICTURE), false},
	playerColor{playerColor}
{
	UpdateSize();
	const std::int32_t size{GetPreviewSize()};
	preview = new Preview{C4Rect{Margin, Margin, size, size}, cutout};
	preview->SetFixedPicture(shownPicture, playerColor);
	AddElement(preview);

	const std::int32_t x{2 * Margin + size}, height{std::min(C4GUI::MenuDesign::TouchTargetHeight(), (size - 4 * Gap) / 4)};
	std::int32_t y{Margin};
	auto *const chooseButton = new PortraitButton{StartupSymbol::AsIcon(StartupSymbol::Picture), C4Rect{x, y, ControlsWidth, height}, '\0', &C4StartupPortraitDlg::OnChooseBtn};
	chooseButton->SetText(LoadResStr(C4ResStrTableKey::IDS_BTN_CHOOSEPICTURE));
	AddElement(chooseButton);
	y += height + Gap;
	auto *const gameButton = new PortraitButton{StartupSymbol::AsIcon(StartupSymbol::Players), C4Rect{x, y, ControlsWidth, height}, '\0', &C4StartupPortraitDlg::OnGamePictureBtn};
	gameButton->SetText(LoadResStr(C4ResStrTableKey::IDS_BTN_GAMEPICTURE));
	AddElement(gameButton);
	y += height + Gap;

	// The hint is shown as long as there is nothing to move
	CStdFont &font{C4GUI::GetRes()->TextFont};
	hint = new C4GUI::Label{"", C4Rect{x, y + (height - font.GetLineHeight()) / 2, ControlsWidth, font.GetLineHeight()}, ACenter, C4GUI::MenuDesign::TextSecondary, &font, false, false};
	AddElement(hint);
	const std::int32_t toolWidth{(ControlsWidth - 2 * Gap) / 3};
	std::int32_t toolX{x};
	const auto addTool = [&](const StartupSymbol::Type symbol, const char *const tip, const C4GUI::DlgCallback<C4StartupPortraitDlg>::Func callback)
	{
		auto *const button = new PortraitButton{StartupSymbol::AsIcon(symbol), C4Rect{toolX, y, toolWidth, height}, '\0', callback};
		button->SetToolTip(tip);
		AddElement(button);
		toolX += toolWidth + Gap;
		return button;
	};
	smallerButton = addTool(StartupSymbol::Minus, LoadResStr(C4ResStrTableKey::IDS_DLGTIP_PICTURESMALLER), &C4StartupPortraitDlg::OnSmallerBtn);
	largerButton = addTool(StartupSymbol::Plus, LoadResStr(C4ResStrTableKey::IDS_DLGTIP_PICTURELARGER), &C4StartupPortraitDlg::OnLargerBtn);
	rotateButton = addTool(StartupSymbol::Rotate, LoadResStr(C4ResStrTableKey::IDS_DLGTIP_PICTUREROTATE), &C4StartupPortraitDlg::OnRotateBtn);

	y = Margin + size - height;
	const std::int32_t halfWidth{(ControlsWidth - Gap) / 2};
	AddElement(C4GUI::newOKButton(C4Rect{x, y, halfWidth, height}));
	AddElement(C4GUI::newCancelButton(C4Rect{x + halfWidth + Gap, y, halfWidth, height}));
	UpdateControls();
}

C4StartupPortraitDlg::~C4StartupPortraitDlg()
{
	if (waiting) C4ImagePicker::Cancel();
}

const char *C4StartupPortraitDlg::GetGamePicture() const
{
	return GamePictures[gamePicture];
}

void C4StartupPortraitDlg::UpdateControls()
{
	const bool loaded{cutout.IsLoaded()};
	smallerButton->SetVisibility(loaded);
	largerButton->SetVisibility(loaded);
	rotateButton->SetVisibility(loaded);
	hint->SetText(waiting ? LoadResStr(C4ResStrTableKey::IDS_MSG_PICTURELOADING) : "");
}

void C4StartupPortraitDlg::OnChooseBtn(C4GUI::Control *)
{
	if (!C4ImagePicker::IsAvailable())
	{
		std::string path;
		if (C4PortraitSelDlg::SelectPortrait(GetScreen(), path)) LoadPicture(path.c_str());
		return;
	}
	if (waiting) C4ImagePicker::Cancel();
	C4ImagePicker::Start();
	waiting = true;
	UpdateControls();
}

void C4StartupPortraitDlg::OnIdle()
{
	if (!waiting) return;
	std::string path;
	const C4ImagePicker::State state{C4ImagePicker::Poll(path)};
	if (state == C4ImagePicker::State::Pending) return;
	waiting = false;
	UpdateControls();
	if (state == C4ImagePicker::State::Chosen)
	{
		LoadPicture(path.c_str());
		EraseFile(path.c_str());
	}
	else if (state == C4ImagePicker::State::Failed)
		GetScreen()->ShowErrorMessage(LoadResStr(C4ResStrTableKey::IDS_ERR_LOADPICTURE));
}

void C4StartupPortraitDlg::LoadPicture(const char *const filename)
{
	if (!cutout.Load(filename))
	{
		GetScreen()->ShowErrorMessage(LoadResStr(C4ResStrTableKey::IDS_ERR_LOADPICTURE));
		return;
	}
	result = Result::OwnPicture;
	preview->UpdatePicture();
	UpdateControls();
}

// Every press shows the next one
void C4StartupPortraitDlg::OnGamePictureBtn(C4GUI::Control *)
{
	if (result == Result::GamePicture) gamePicture = (gamePicture + 1) % GamePictures.size();
	C4Group group;
	C4Surface source, colored;
	if (!group.Open(Config.AtExePath(C4CFN_Graphics)) || !source.Load(group, GetGamePicture()) || !colored.CreateColorByOwner(&source)) return;
	preview->SetFixedPicture({});
	if (!gamePictureFacet.CopyFromSfcMaxSize(colored, std::max(source.Wdt, source.Hgt), playerColor)) return;
	cutout = {};
	result = Result::GamePicture;
	preview->UpdatePicture();
	preview->SetFixedPicture(gamePictureFacet);
	UpdateControls();
}

void C4StartupPortraitDlg::OnSmallerBtn(C4GUI::Control *)
{
	cutout.Zoom(1 / ZoomStep);
}

void C4StartupPortraitDlg::OnLargerBtn(C4GUI::Control *)
{
	cutout.Zoom(ZoomStep);
}

void C4StartupPortraitDlg::OnRotateBtn(C4GUI::Control *)
{
	cutout.Rotate();
	preview->UpdatePicture();
}
