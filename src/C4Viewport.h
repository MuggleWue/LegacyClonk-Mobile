/*
 * LegacyClonk
 *
 * Copyright (c) 1998-2000, Matthes Bender (RedWolf Design)
 * Copyright (c) 2017-2023, The LegacyClonk Team and contributors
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

/* A viewport to each player */

#pragma once

#include "C4ForwardDeclarations.h"
#include "C4Rect.h"
#include <C4Region.h>
#include "Fixed.h"
#include "StdColors.h"

// The displays of the player: glass that floats above the landscape
inline constexpr int32_t HudMargin{12}, HudGap{8}, HudTileSize{44}, HudButtonSize{44};
// Messages start below the displays at the top
inline constexpr int32_t HudTopHeight{78};
// A tile for something that can be tapped; picture is the area within it.
void DrawHudTile(C4Surface *sfc, int32_t x, int32_t y, C4Facet &picture, bool highlighted = false);

class C4Viewport
{
	friend class C4GraphicsSystem;
	friend class C4MouseControl;

public:
	C4Viewport();
	~C4Viewport();
	C4RegionList Regions;
	C4Fixed dViewX, dViewY;
	int32_t ViewX, ViewY, ViewWdt, ViewHgt;
	int32_t BorderLeft, BorderTop, BorderRight, BorderBottom;
	int32_t ViewOffsX, ViewOffsY;
	int32_t DrawX, DrawY;
	bool fIsNoOwnerViewport; // this viewport is found for searches of NO_OWNER-viewports; even if it has a player assigned (for network obs)
	void Default();
	void Clear();
	void Execute();
	void ClearPointers(C4Object *pObj);
	void SetOutputSize(int32_t iDrawX, int32_t iDrawY, int32_t iOutX, int32_t iOutY, int32_t iOutWdt, int32_t iOutHgt);
	void UpdateViewPosition(); // update view position: Clip properly; update border variables
	bool Init(int32_t iPlayer, bool fSetTempOnly);
	void NextPlayer();
	// Pixels of the menus per pixel of the landscape
	static constexpr float MinZoom{0.5f}, MaxZoom{3.0f};
	// Small landscapes fill the screen.
	float GetMinZoom() const;
	float GetZoom() const { return Zoom; }
	void SetZoom(float zoom);
	// Size of the visible part of the landscape
	int32_t GetWorldWdt() const;
	int32_t GetWorldHgt() const;
	C4Rect GetOutputRect() { return C4Rect(OutX, OutY, ViewWdt, ViewHgt); }
	bool IsViewportMenu(class C4Menu *pMenu);
	int32_t GetPlayer() { return Player; }
	void CenterPosition();

protected:
	int32_t Player;
	int32_t OutX, OutY;
	float Zoom{1.0f};
	bool ResetMenuPositions;
	C4RegionList *SetRegions;
	CClrModAddMap ClrModMap; // color modulation map for viewport drawing
	void DrawMouseButtons(C4FacetEx &cgo);
	void DrawTouchButtons(C4FacetEx &cgo);
	void DrawPlayerStartup(C4FacetEx &cgo);
	void Draw(C4FacetEx &cgo, bool fDrawOverlay);
	void DrawOverlay(C4FacetEx &cgo);
	void DrawMenu(C4FacetEx &cgo);
	void DrawCursorInfo(C4FacetEx &cgo);
	void DrawPlayerInfo(C4FacetEx &cgo);
	void DrawPlayerControls(C4FacetEx &cgo);
	void DrawPlayerGestures(C4FacetEx &cgo);
	void AdjustPosition();
};
