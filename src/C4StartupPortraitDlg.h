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

// Lets the player choose, move, enlarge and rotate the picture of a player

#pragma once

#include "C4FacetEx.h"
#include "C4Gui.h"
#include "C4GuiDialogs.h"

#include <cstdint>
#include <string>
#include <vector>

// A picture in memory, seen through a square frame
class C4PictureCutout
{
public:
	// PNG or JPEG. Scaled down while loading, so that both sides are at most maxSize pixels.
	bool Load(const char *filename, int maxSize = 1024);
	bool IsLoaded() const { return !pixels.empty(); }
	int GetWidth() const { return width; }
	int GetHeight() const { return height; }
	const std::vector<std::uint32_t> &GetPixels() const { return pixels; }

	// The frame in pixels of the picture. It may be larger than the picture.
	float GetFrameSize() const { return frame_size; }
	float GetFrameX() const { return center_x - frame_size / 2; }
	float GetFrameY() const { return center_y - frame_size / 2; }

	void Set(int new_width, int new_height, std::vector<std::uint32_t> &&new_pixels);
	void Move(float dx, float dy); // in pixels of the picture
	void Zoom(float factor);       // larger than one: the picture gets larger
	void Rotate();                 // clockwise by 90 degrees

	// What is in the frame. Outside of the picture, it is transparent.
	std::vector<std::uint32_t> Render(int size) const;

	// A new surface with the whole picture, or with what is in the frame
	bool CopyTo(C4FacetExSurface &target) const;
	bool RenderTo(C4FacetExSurface &target, int size) const;

private:
	void ResetFrame();
	void LimitFrame();
	void Mirror();

	int width{0}, height{0};
	std::vector<std::uint32_t> pixels;
	float center_x{0}, center_y{0}, frame_size{1};
};

class C4StartupPortraitDlg : public C4GUI::Dialog
{
public:
	enum class Result { Unchanged, GamePicture, OwnPicture };

	C4StartupPortraitDlg(const C4Facet &shownPicture, std::uint32_t playerColor);
	~C4StartupPortraitDlg() override;

	Result GetResult() const { return result; }
	const C4PictureCutout &GetCutout() const { return cutout; }
	const char *GetGamePicture() const; // file in Graphics.c4g

protected:
	const char *GetID() override { return "PortraitDlg"; }
	void OnIdle() override;

private:
	class Preview;

	void OnChooseBtn(C4GUI::Control *);
	void OnGamePictureBtn(C4GUI::Control *);
	void OnSmallerBtn(C4GUI::Control *);
	void OnLargerBtn(C4GUI::Control *);
	void OnRotateBtn(C4GUI::Control *);
	void LoadPicture(const char *filename);
	void UpdateControls();

	std::uint32_t playerColor;
	bool waiting{false};
	Result result{Result::Unchanged};
	std::size_t gamePicture{0};
	C4FacetExSurface gamePictureFacet;
	C4PictureCutout cutout;
	Preview *preview;
	C4GUI::Button *smallerButton, *largerButton, *rotateButton;
	C4GUI::Label *hint;
};
