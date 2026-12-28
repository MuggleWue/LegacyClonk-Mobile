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

// Plays a scene of the help and draws the fingers that operate it

#pragma once

#include "C4FacetEx.h"
#include "C4Gui.h"
#include "C4HelpScene.h"

class C4HelpSceneView : public C4GUI::Window
{
public:
	// The scene must live as long as this.
	C4HelpSceneView(const C4HelpScene &scene, const C4Rect &bounds);
	static int32_t GetNeededHeight(const C4HelpScene &scene, int32_t wdt);

protected:
	void DrawElement(C4FacetEx &cgo) override;

private:
	const C4HelpScene &scene;
	C4FacetExSurface picture;
	std::uint32_t start;

	// Where the scene is drawn. Left-handed players see it mirrored, like their controls.
	struct Area
	{
		C4Surface *surface;
		float x, y, scale;
		int32_t wdt;
		bool mirrored;
		float X(float scene_x) const { return x + (mirrored ? wdt - scene_x : scene_x) * scale; }
		float Y(float scene_y) const { return y + scene_y * scale; }
		float Points(float points) const;
	};

	static int32_t GetCaptionHeight();
	void DrawPicture(const Area &area, int32_t time) const;
	void DrawFinger(const Area &area, const C4HelpScene::Finger &finger, int32_t time) const;
	void DrawMenu(const Area &area, int32_t time) const;
	void DrawCaption(const Area &area, int32_t time) const;
	std::string GetCaption(int32_t time) const;
};

