/*
 * LegacyClonk
 *
 * Copyright (c) 1998-2000, Matthes Bender (RedWolf Design)
 * Copyright (c) 2017-2024, The LegacyClonk Team and contributors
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

#include <C4Viewport.h>

#include "C4GuiDesign.h"
#include "C4Mobile.h"
#include "C4StartupRail.h"
#include "C4TouchGestures.h"
#include "StdGL.h"

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

#include <C4Object.h>
#include <C4ObjectInfo.h>
#include <C4Wrappers.h>
#include <C4FullScreen.h>
#include <C4Application.h>
#include <C4ObjectCom.h>
#include <C4Stat.h>
#include <C4Gui.h>
#include <C4Network2Dialogs.h>
#include <C4GameDialogs.h>
#include <C4Player.h>
#include <C4ChatDlg.h>
#include <C4ObjectMenu.h>

#include <StdGL.h>

#include <format>
#include "C4UpperBoard.h"

namespace
{
	const int32_t ViewportScrollSpeed = 10;
}

C4Viewport::C4Viewport()
{
	Default();
}

C4Viewport::~C4Viewport()
{
	Clear();
}

void C4Viewport::Clear()
{
	Player = NO_OWNER;
	ViewX = ViewY = ViewWdt = ViewHgt = 0;
	OutX = OutY = ViewWdt = ViewHgt = 0;
	DrawX = DrawY = 0;
	Regions.Clear();
	dViewX = dViewY = -31337;
	ViewOffsX = ViewOffsY = 0;
}

void C4Viewport::DrawOverlay(C4FacetEx &cgo)
{
	if (!Game.C4S.Head.Film || !Game.C4S.Head.Replay)
	{
		// Player info
		C4ST_STARTNEW(CInfoStat, "C4Viewport::DrawOverlay: Cursor Info")
		DrawCursorInfo(cgo);
		C4ST_STOP(CInfoStat)
		C4ST_STARTNEW(PInfoStat, "C4Viewport::DrawOverlay: Player Info")
		DrawPlayerInfo(cgo);
		C4ST_STOP(PInfoStat)
	}
	// Game messages
	C4ST_STARTNEW(MsgStat, "C4Viewport::DrawOverlay: Messages")
	Game.Messages.Draw(cgo, Player, Zoom);
	C4ST_STOP(MsgStat)

	// Menus are above the messages: on small displays, both don't fit next to each other
	if (!Game.C4S.Head.Film || !Game.C4S.Head.Replay)
	{
		C4ST_STARTNEW(MenuStat, "C4Viewport::DrawOverlay: Menu")
		DrawMenu(cgo);
		C4ST_STOP(MenuStat)
	}

	// Control overlays (if not film/replay)
	if (!Game.C4S.Head.Film || !Game.C4S.Head.Replay)
	{
		// Fingers
		if (C4Mobile::IsTouchInput())
		{
			DrawTouchButtons(cgo);
			TouchGestures.Draw(cgo, *this);
		}
		// Mouse control
		else if (Game.MouseControl.IsViewport(this))
		{
			C4ST_STARTNEW(MouseStat, "C4Viewport::DrawOverlay: Mouse")
			if (Config.Graphics.ShowCommands) // Now, ShowCommands is respected even for mouse control...
				DrawMouseButtons(cgo);
			Game.MouseControl.Draw(cgo);
			C4ST_STOP(MouseStat)
		}
		// Keyboard/Gamepad
		else
		{
			// Player menu button
			if (Config.Graphics.ShowCommands)
			{
				int32_t iSymbolSize = C4SymbolSize * 2 / 3;
				C4Facet ccgo; ccgo.Set(cgo.Surface, cgo.X + cgo.Wdt - iSymbolSize, cgo.Y + C4SymbolSize + 2 * C4SymbolBorder, iSymbolSize, iSymbolSize); ccgo.Y += iSymbolSize;
				DrawCommandKey(ccgo, COM_PlayerMenu, false, PlrControlKeyName(Player, Com2Control(COM_PlayerMenu), true).c_str());
			}
		}
	}
}

void DrawHudTile(C4Surface *const sfc, const int32_t x, const int32_t y, C4Facet &picture, const bool highlighted)
{
	using namespace C4GUI;
	MenuDesign::DrawGlass(sfc, x, y, HudTileSize, HudTileSize, highlighted ? MenuDesign::Selection : MenuDesign::Panel, highlighted ? MenuDesign::Accent : MenuDesign::Stroke, 12.0f);
	constexpr int32_t Margin{5};
	picture.Set(sfc, x + Margin, y + Margin, HudTileSize - 2 * Margin, HudTileSize - 2 * Margin);
}

static void DrawHudCount(C4Surface *const sfc, const int32_t x, const int32_t y, const int32_t count)
{
	CStdFont &font{Game.GraphicsResource.FontTiny};
	lpDDraw->TextOut(std::format("{}x", count).c_str(), font, 1.0, sfc, x + HudTileSize - 5, y + HudTileSize - font.GetLineHeight() - 2, C4GUI::MenuDesign::TextPrimary, ARight);
}

void C4Viewport::DrawCursorInfo(C4FacetEx &cgo)
{
	C4Facet ccgo;

	// Get cursor
	C4Player *pPlr = Game.Players.Get(Player);
	if (!pPlr)
		return;

	const auto realCursor = pPlr->Cursor;
	const auto viewCursor = pPlr->ViewCursor;
	const auto cursor = viewCursor ? viewCursor : realCursor;
	if (!cursor)
		return;

	using namespace C4GUI;
	const C4SafeInsets &safe{C4Mobile::GetSafeInsets()};
	CStdFont &font{Game.GraphicsResource.FontRegular};
	const int32_t left{cgo.X + HudMargin + safe.Left};
	int32_t y{cgo.Y + HudMargin + safe.Top};

	// Energy, magic and breath as bars that are filled from the left
	struct Bar
	{
		int32_t level, range;
		uint32_t color;
	};
	std::vector<Bar> bars;
	const auto hideBars = cursor->Def->HideHUDBars;
	if (cursor->ViewEnergy || Config.Graphics.ShowPlayerHUDAlways)
	{
		const auto addBar = [&bars](const int32_t level, const int32_t range, const uint32_t color)
		{ if (range > 0) bars.push_back({std::clamp(level, 0, range), range, color}); };
		if (!(hideBars & C4DefCore::HB_Energy)) addBar(cursor->Energy, cursor->GetPhysical()->Energy, 0xffff6b5e);
		if (cursor->MagicEnergy && !(hideBars & C4DefCore::HB_MagicEnergy)) addBar(cursor->MagicEnergy, cursor->GetPhysical()->Magic, 0xffa58bff);
		if (cursor->Breath && cursor->Breath < cursor->GetPhysical()->Breath && !(hideBars & C4DefCore::HB_Breath)) addBar(cursor->Breath, cursor->GetPhysical()->Breath, 0xff5cc8ff);
	}

	// Panel with the portrait, the name and the bars
	const bool showInfo{Config.Graphics.ShowPlayerHUDAlways && cursor->Info};
	if (showInfo || !bars.empty())
	{
		C4ST_STARTNEW(ObjInfStat, "C4Viewport::DrawCursorInfo: Object info")
		const auto hideElements = cursor->Def->HideHUDElements;
		constexpr int32_t Padding{8}, BarHgt{6}, BarGap{4}, BarWdt{116}, PortraitSize{46};
		C4DefGraphics *const portrait{showInfo && Config.Graphics.ShowPortraits && !(hideElements & C4DefCore::HH_Portrait) ? cursor->Info->Portrait.GetGfx() : nullptr};
		const bool hasPortrait{portrait && portrait->Bitmap->Wdt};
		std::string name, rank;
		if (showInfo)
		{
			if (!(hideElements & C4DefCore::HH_Name)) name = cursor->GetName();
			if (cursor->Info->Rank > 0 && !(hideElements & C4DefCore::HH_Rank)) rank = cursor->Info->sRankName.getData();
			if (name.empty()) name.swap(rank);
		}
		const bool showRank{showInfo && !(hideElements & C4DefCore::HH_RankImage)};
		const int32_t rankSize{showRank ? 20 : 0};
		CStdFont &smallFont{Game.GraphicsResource.FontTiny};
		const int32_t textHgt{name.empty() ? 0 : font.GetLineHeight()};
		const int32_t rankWdt{rank.empty() ? 0 : 6 + smallFont.GetTextWidth(rank.c_str())};
		const int32_t textWdt{(name.empty() ? 0 : font.GetTextWidth(name.c_str())) + rankWdt + (showRank ? rankSize + 4 : 0)};
		const int32_t barsHgt{bars.empty() ? 0 : static_cast<int32_t>(bars.size()) * (BarHgt + BarGap) - BarGap};
		const int32_t contentHgt{textHgt + (textHgt && barsHgt ? 5 : 0) + barsHgt};
		const int32_t innerHgt{std::max(contentHgt, hasPortrait ? PortraitSize : 0)};
		const int32_t contentWdt{std::max(textWdt, bars.empty() ? 0 : BarWdt)};
		const int32_t hgt{innerHgt + 2 * Padding}, wdt{contentWdt + 2 * Padding + 4 + (hasPortrait ? PortraitSize + Padding : 0)};
		MenuDesign::DrawGlass(cgo.Surface, left, y, wdt, hgt, MenuDesign::Panel, MenuDesign::Stroke, 16.0f);
		int32_t x{left + Padding + 2};
		if (hasPortrait)
		{
			ccgo.Set(cgo.Surface, left + Padding, y + (hgt - PortraitSize) / 2, PortraitSize, PortraitSize);
			const C4Player *const owner{Game.Players.Get(cursor->Owner)};
			portrait->DrawClr(ccgo, true, owner ? owner->ColorDw : 0xffffffff);
			x += PortraitSize + Padding - 2;
		}
		int32_t rowY{y + (hgt - contentHgt) / 2};
		if (textHgt)
		{
			int32_t textX{x};
			if (showRank)
			{
				const C4Def *const def{cursor->Def};
				C4RankSystem &ranks{def->pRankNames ? *def->pRankNames : Game.Rank};
				C4FacetEx &symbols{def->pRankSymbols ? *def->pRankSymbols : Game.GraphicsResource.fctRank};
				C4Facet rankFacet;
				rankFacet.Set(cgo.Surface, textX, rowY + (textHgt - rankSize) / 2, rankSize, rankSize);
				ranks.DrawRankSymbol(nullptr, cursor->Info->Rank, &symbols, def->pRankSymbols ? def->iNumRankSymbols : Game.GraphicsResource.iNumRanks, false, 0, &rankFacet);
				textX += rankSize + 4;
			}
			lpDDraw->TextOut(name.c_str(), font, 1.0, cgo.Surface, textX, rowY, MenuDesign::TextPrimary, ALeft);
			if (rankWdt)
				lpDDraw->TextOut(rank.c_str(), smallFont, 1.0, cgo.Surface, textX + font.GetTextWidth(name.c_str()) + 6, rowY + font.GetLineHeight() - smallFont.GetLineHeight() - 2, MenuDesign::TextSecondary, ALeft);
			rowY += textHgt + 5;
		}
		for (const Bar &bar : bars)
		{
			MenuDesign::DrawInset(cgo.Surface, x, rowY, BarWdt, BarHgt, MenuDesign::Shade, 0x4dffffff, BarHgt / 2.0f);
			if (bar.level > 0)
				MenuDesign::DrawInset(cgo.Surface, x, rowY, std::max(static_cast<float>(BarWdt) * bar.level / bar.range, static_cast<float>(BarHgt)), BarHgt, bar.color, 0, BarHgt / 2.0f);
			rowY += BarHgt + BarGap;
		}
		y += hgt + HudGap;
		C4ST_STOP(ObjInfStat)
	}

	// The carried things can be tapped to take them in the hand.
	if (!(cursor->Def->HideHUDElements & C4DefCore::HH_Inventory))
	{
		C4ST_STARTNEW(ContStat, "C4Viewport::DrawCursorInfo: Contents")
		int32_t x{left};
		int32_t count;
		C4ObjectListIterator iterator{cursor->Contents};
		while (C4Object *const object{iterator.GetNext(&count)})
		{
			if (x + HudTileSize > cgo.X + cgo.Wdt / 2) break;
			DrawHudTile(cgo.Surface, x, y, ccgo, x == left);
			object->DrawPicture(ccgo);
			if (count > 1) DrawHudCount(cgo.Surface, x, y, count);
			if (SetRegions) SetRegions->Add(x, y, HudTileSize, HudTileSize, object->GetName(), COM_Contents, object, COM_None, COM_None, object->Number);
			x += HudTileSize + HudGap;
		}
		C4ST_STOP(ContStat)
	}

	// What the Clonk can do here: one row between the stick and the button for jumping
	if (Config.Graphics.ShowCommands && realCursor && !(pPlr->Menu.IsActive()))
	{
		C4ST_STARTNEW(CmdStat, "C4Viewport::DrawCursorInfo: Commands")
		int32_t rowLeft{cgo.X + HudMargin + safe.Left}, rowRight{cgo.X + cgo.Wdt - HudMargin - safe.Right};
		if (C4TouchGestures::IsTouchPlayer(Player))
		{
			float buttonX, buttonY, buttonRadius;
			const int32_t movement{cgo.Wdt * 3 / 10};
			if (Config.Controls.TouchMirrored) rowRight -= movement; else rowLeft += movement;
			if (TouchGestures.GetJumpButton(C4Rect{cgo.X, cgo.Y, cgo.Wdt, cgo.Hgt}, buttonX, buttonY, buttonRadius))
			{
				if (Config.Controls.TouchMirrored) rowLeft = static_cast<int32_t>(buttonX + buttonRadius) + HudMargin;
				else rowRight = static_cast<int32_t>(buttonX - buttonRadius) - HudMargin;
			}
		}
		ccgo.Set(cgo.Surface, rowLeft, cgo.Y + cgo.Hgt - HudMargin - safe.Bottom - HudTileSize, rowRight - rowLeft, HudTileSize);
		realCursor->DrawCommands(ccgo, ccgo, SetRegions);
		C4ST_STOP(CmdStat)
	}
}

void C4Viewport::DrawMenu(C4FacetEx &cgo)
{
	// Get player
	C4Player *pPlr = Game.Players.Get(Player);

	// Player eliminated
	if (pPlr && pPlr->Eliminated)
	{
		C4GUI::MenuDesign::DrawMessage(cgo.Surface, (pPlr->Surrendered ? LoadResStr(C4ResStrTableKey::IDS_PLR_SURRENDERED, pPlr->GetName()) : LoadResStr(C4ResStrTableKey::IDS_PLR_ELIMINATED, pPlr->GetName())).c_str(),
			Game.GraphicsResource.FontRegular, cgo.X + cgo.Wdt / 2, cgo.Y + 2 * cgo.Hgt / 3, C4GUI::MenuDesign::Error, ACenter);
		return;
	}

	// for menus, cgo is using GUI-syntax: TargetX/Y marks the drawing offset; x/y/Wdt/Hgt marks the offset rect
	int32_t iOldTx = cgo.TargetX; int32_t iOldTy = cgo.TargetY;
	cgo.TargetX = cgo.X; cgo.TargetY = cgo.Y;
	cgo.X = 0; cgo.Y = 0;

	// Player cursor object menu
	if (pPlr && pPlr->Cursor && pPlr->Cursor->Menu)
	{
		if (ResetMenuPositions) pPlr->Cursor->Menu->ResetLocation();
		// if mouse is dragging, make it transparent to easy construction site drag+drop
		bool fDragging = false;
		if (Game.MouseControl.IsDragging() && Game.MouseControl.IsViewport(this))
		{
			fDragging = true;
			lpDDraw->ActivateBlitModulation(0xafffffff);
		}
		// draw menu
		pPlr->Cursor->Menu->Draw(cgo);
		// reset modulation for dragging
		if (fDragging) lpDDraw->DeactivateBlitModulation();
	}
	// Player menu
	if (pPlr && pPlr->Menu.IsActive())
	{
		if (ResetMenuPositions) pPlr->Menu.ResetLocation();
		pPlr->Menu.Draw(cgo);
	}
	// Fullscreen menu
	if (FullScreen.pMenu && FullScreen.pMenu->IsActive())
	{
		if (ResetMenuPositions) FullScreen.pMenu->ResetLocation();
		FullScreen.pMenu->Draw(cgo);
	}

	// Flag done
	ResetMenuPositions = false;

	// restore cgo
	cgo.X = cgo.TargetX; cgo.Y = cgo.TargetY;
	cgo.TargetX = iOldTx; cgo.TargetY = iOldTy;
}

extern int32_t iLastControlSize, iPacketDelay, ScreenRate;
extern int32_t ControlQueueSize, ControlQueueDataSize;

void C4Viewport::Draw(C4FacetEx &cgo, bool fDrawOverlay)
{
#ifdef USE_CONSOLE
	// No drawing in console mode
	return;
#endif

	// The landscape is drawn zoomed, everything else is not.
	C4FacetEx cgoWorld{cgo};
	if (fDrawOverlay)
	{
		cgoWorld.Wdt = GetWorldWdt();
		cgoWorld.Hgt = GetWorldHgt();
#ifndef USE_CONSOLE
		pGL->SetView(Zoom, DrawX * (1.0f - Zoom), DrawY * (1.0f - Zoom));
#endif
	}
	const int32_t worldWdt{cgoWorld.Wdt}, worldHgt{cgoWorld.Hgt};

	if (fDrawOverlay)
	{
		// Draw landscape borders. Only if overlay, so complete map screenshots don't get messed up
		if (BorderLeft)  Application.DDraw->BlitSurfaceTile(Game.GraphicsResource.fctBackground.Surface, cgoWorld.Surface, DrawX, DrawY, BorderLeft, worldHgt, -DrawX, -DrawY);
		if (BorderTop)   Application.DDraw->BlitSurfaceTile(Game.GraphicsResource.fctBackground.Surface, cgoWorld.Surface, DrawX + BorderLeft, DrawY, worldWdt - BorderLeft - BorderRight, BorderTop, -DrawX - BorderLeft, -DrawY);
		if (BorderRight) Application.DDraw->BlitSurfaceTile(Game.GraphicsResource.fctBackground.Surface, cgoWorld.Surface, DrawX + worldWdt - BorderRight, DrawY, BorderRight, worldHgt, -DrawX - worldWdt + BorderRight, -DrawY);
		if (BorderBottom)Application.DDraw->BlitSurfaceTile(Game.GraphicsResource.fctBackground.Surface, cgoWorld.Surface, DrawX + BorderLeft, DrawY + worldHgt - BorderBottom, worldWdt - BorderLeft - BorderRight, BorderBottom, -DrawX - BorderLeft, -DrawY - worldHgt + BorderBottom);

		// Set clippers
		Application.DDraw->SetPrimaryClipper(DrawX + BorderLeft, DrawY + BorderTop, DrawX + worldWdt - 1 - BorderRight, DrawY + worldHgt - 1 - BorderBottom);
		cgoWorld.X += BorderLeft; cgoWorld.Y += BorderTop; cgoWorld.Wdt -= BorderLeft + BorderRight; cgoWorld.Hgt -= BorderTop + BorderBottom;
		cgoWorld.TargetX += BorderLeft; cgoWorld.TargetY += BorderTop;
	}

	// landscape mod by FoW
	C4Player *pPlr = Game.Players.Get(Player);
	if (pPlr && pPlr->fFogOfWar)
	{
		ClrModMap.Reset(Game.C4S.Landscape.FoWRes, Game.C4S.Landscape.FoWRes, worldWdt, worldHgt, cgoWorld.TargetX, cgoWorld.TargetY, 0, 0, cgoWorld.X, cgoWorld.Y, Game.FoWColor, cgoWorld.Surface);
		pPlr->FoW2Map(ClrModMap, cgoWorld.X - cgoWorld.TargetX, cgoWorld.Y - cgoWorld.TargetY);
		lpDDraw->SetClrModMap(&ClrModMap);
		lpDDraw->SetClrModMapEnabled(true);
	}
	else
		lpDDraw->SetClrModMapEnabled(false);

	C4ST_STARTNEW(SkyStat, "C4Viewport::Draw: Sky")
	Game.Landscape.Sky.Draw(cgoWorld);
	C4ST_STOP(SkyStat)
	Game.BackObjects.DrawAll(cgoWorld, Player);

	// Draw Landscape
	C4ST_STARTNEW(LandStat, "C4Viewport::Draw: Landscape")
	Game.Landscape.Draw(cgoWorld, Player);
	C4ST_STOP(LandStat)

	// draw PXS (unclipped!)
	C4ST_STARTNEW(PXSStat, "C4Viewport::Draw: PXS")
	Game.PXS.Draw(cgoWorld);
	C4ST_STOP(PXSStat)

	// draw objects
	C4ST_STARTNEW(ObjStat, "C4Viewport::Draw: Objects")
	Game.Objects.Draw(cgoWorld, Player);
	C4ST_STOP(ObjStat)

	// draw global particles
	C4ST_STARTNEW(PartStat, "C4Viewport::Draw: Particles")
	Game.Particles.GlobalParticles.Draw(cgoWorld, nullptr);
	C4ST_STOP(PartStat)

	// draw foreground objects
	Game.ForeObjects.DrawIfCategory(cgoWorld, Player, C4D_Parallax, true);

	// Draw PathFinder
	if (Game.GraphicsSystem.ShowPathfinder) Game.PathFinder.Draw(cgoWorld);

	// Draw overlay
	if (!Game.C4S.Head.Film || !Game.C4S.Head.Replay) Game.DrawCursors(cgoWorld, Player);

	// FogOfWar-mod off
	lpDDraw->SetClrModMapEnabled(false);

	// now restore complete range for overlay drawing
	if (fDrawOverlay)
	{
#ifndef USE_CONSOLE
		pGL->ResetView();
#endif
		Application.DDraw->SetPrimaryClipper(DrawX, DrawY, DrawX + ViewWdt - 1, DrawY + ViewHgt - 1);
	}

	// draw custom GUI objects
	Game.ForeObjects.DrawIfCategory(cgo, Player, C4D_Parallax, false);

	// Draw overlay
	C4ST_STARTNEW(OvrStat, "C4Viewport::Draw: Overlay")

	if (fDrawOverlay && !C4Mobile::IsDisplayHidden()) DrawOverlay(cgo);

	// Netstats
	if (Game.GraphicsSystem.ShowNetstatus)
		Game.Network.DrawStatus(cgo);

	C4ST_STOP(OvrStat)

	// Remove clippers
	if (fDrawOverlay) Application.DDraw->NoPrimaryClipper();
}

void C4Viewport::Execute()
{
	// Update regions
	static int32_t RegionUpdate = 0;
	SetRegions = nullptr;
	RegionUpdate++;
	if (RegionUpdate >= 5)
	{
		RegionUpdate = 0;
		Regions.Clear();
		Regions.SetAdjust(-OutX, -OutY);
		SetRegions = &Regions;
	}
	// Adjust position
	AdjustPosition();
	// Current graphics output
	C4FacetEx cgo;
	cgo.Set(Application.DDraw->lpBack, DrawX, DrawY, ViewWdt, ViewHgt, ViewX, ViewY);
	// Draw
	Draw(cgo, true);
}

void C4Viewport::AdjustPosition()
{
	if (Zoom < GetMinZoom()) SetZoom(Zoom);
	const int32_t worldWdt{GetWorldWdt()}, worldHgt{GetWorldHgt()};
	int32_t ViewportScrollBorder = fIsNoOwnerViewport || C4Mobile::IsDisplayHidden() ? 0 : C4ViewportScrollBorder;
	// View position
	if (ValidPlr(Player))
	{
		C4Player *pPlr = Game.Players.Get(Player);
		int32_t iScrollRange = (std::min)(worldWdt / 10, worldHgt / 10);
		int32_t iExtraBoundsX = 0, iExtraBoundsY = 0;
		if (pPlr->ViewMode == C4PVM_Scrolling)
		{
			iScrollRange = 0;
			iExtraBoundsX = iExtraBoundsY = ViewportScrollBorder;
		}
		else
		{
			// if view is close to border, allow scrolling
			if (pPlr->ViewX < ViewportScrollBorder) iExtraBoundsX = std::min<int32_t>(ViewportScrollBorder - pPlr->ViewX, ViewportScrollBorder);
			else if (pPlr->ViewX >= GBackWdt - ViewportScrollBorder) iExtraBoundsX = std::min<int32_t>(pPlr->ViewX - GBackWdt, 0) + ViewportScrollBorder;
			if (pPlr->ViewY < ViewportScrollBorder) iExtraBoundsY = std::min<int32_t>(ViewportScrollBorder - pPlr->ViewY, ViewportScrollBorder);
			else if (pPlr->ViewY >= GBackHgt - ViewportScrollBorder) iExtraBoundsY = std::min<int32_t>(pPlr->ViewY - GBackHgt, 0) + ViewportScrollBorder;
		}
		if (worldWdt > GBackWdt) iExtraBoundsX = std::max<int32_t>(iExtraBoundsX, (worldWdt - GBackWdt) / 2 + 1);
		if (worldHgt > GBackHgt) iExtraBoundsY = std::max<int32_t>(iExtraBoundsY, (worldHgt - GBackHgt) / 2 + 1);
		// calc target view position
		int32_t iTargetViewX = pPlr->ViewX - worldWdt / 2;
		int32_t iTargetViewY = pPlr->ViewY - worldHgt / 2;
		// add mouse auto scroll
		int32_t iPrefViewX = ViewX - ViewOffsX, iPrefViewY = ViewY - ViewOffsY;
		if (pPlr->MouseControl && !C4Mobile::IsTouchInput() && Game.MouseControl.InitCentered && Config.General.MouseAScroll)
		{
			int32_t iAutoScrollBorder = (std::min)((std::min)(worldWdt / 10, worldHgt / 10), C4SymbolSize);
			if (iAutoScrollBorder)
			{
				iPrefViewX += BoundBy<int32_t>(0, Game.MouseControl.VpX - ViewWdt + iAutoScrollBorder, Game.MouseControl.VpX - iAutoScrollBorder) * iScrollRange * BoundBy<int32_t>(Config.General.MouseAScroll, 0, 100) / 100 / iAutoScrollBorder;
				iPrefViewY += BoundBy<int32_t>(0, Game.MouseControl.VpY - ViewHgt + iAutoScrollBorder, Game.MouseControl.VpY - iAutoScrollBorder) * iScrollRange * BoundBy<int32_t>(Config.General.MouseAScroll, 0, 100) / 100 / iAutoScrollBorder;
			}
		}
		// scroll range
		iTargetViewX = BoundBy(iPrefViewX, iTargetViewX - iScrollRange, iTargetViewX + iScrollRange);
		iTargetViewY = BoundBy(iPrefViewY, iTargetViewY - iScrollRange, iTargetViewY + iScrollRange);
		// bounds
		iTargetViewX = BoundBy<int32_t>(iTargetViewX, -iExtraBoundsX, GBackWdt - worldWdt + iExtraBoundsX);
		iTargetViewY = BoundBy<int32_t>(iTargetViewY, -iExtraBoundsY, GBackHgt - worldHgt + iExtraBoundsY);
		// smooth
		if (dViewX >= 0 && dViewY >= 0)
		{
			dViewX += (itofix(iTargetViewX) - dViewX) / BoundBy<int32_t>(Config.General.ScrollSmooth, 1, 50); ViewX = fixtoi(dViewX);
			dViewY += (itofix(iTargetViewY) - dViewY) / BoundBy<int32_t>(Config.General.ScrollSmooth, 1, 50); ViewY = fixtoi(dViewY);
		}
		else
		{
			dViewX = itofix(ViewX = iTargetViewX);
			dViewY = itofix(ViewY = iTargetViewY);
		}
		// apply offset
		ViewX += ViewOffsX; ViewY += ViewOffsY;
	}
	// NO_OWNER can't scroll
	if (fIsNoOwnerViewport) { ViewOffsX = 0; ViewOffsY = 0; }
	// clip at borders, update vars
	UpdateViewPosition();
}

int32_t C4Viewport::GetWorldWdt() const
{
	return static_cast<int32_t>(std::ceil(ViewWdt / Zoom));
}

int32_t C4Viewport::GetWorldHgt() const
{
	return static_cast<int32_t>(std::ceil(ViewHgt / Zoom));
}

float C4Viewport::GetMinZoom() const
{
	if (GBackWdt <= 0 || GBackHgt <= 0) return MinZoom;
	return std::clamp(std::max(static_cast<float>(ViewWdt) / GBackWdt, static_cast<float>(ViewHgt) / GBackHgt), MinZoom, MaxZoom);
}

void C4Viewport::SetZoom(const float zoom)
{
	const int32_t oldWdt{GetWorldWdt()}, oldHgt{GetWorldHgt()};
	Zoom = std::clamp(zoom, GetMinZoom(), MaxZoom);
	// Stay centered
	const int32_t moveX{(oldWdt - GetWorldWdt()) / 2}, moveY{(oldHgt - GetWorldHgt()) / 2};
	ViewX += moveX;
	ViewY += moveY;
	if (dViewX >= 0 && dViewY >= 0)
	{
		dViewX += itofix(moveX);
		dViewY += itofix(moveY);
	}
	UpdateViewPosition();
}

void C4Viewport::CenterPosition()
{
	const int32_t worldWdt{GetWorldWdt()}, worldHgt{GetWorldHgt()};
	// center viewport position on map
	// set center position
	ViewX = (GBackWdt - worldWdt) / 2;
	ViewY = (GBackHgt - worldHgt) / 2;
	// clips and updates
	UpdateViewPosition();
}

void C4Viewport::UpdateViewPosition()
{
	const int32_t worldWdt{GetWorldWdt()}, worldHgt{GetWorldHgt()};
	// no-owner viewports should not scroll outside viewing area
	if (fIsNoOwnerViewport)
	{
		if (GBackWdt < worldWdt)
		{
			ViewX = (GBackWdt - worldWdt) / 2;
		}
		else
		{
			ViewX = std::min<int32_t>(ViewX, GBackWdt - worldWdt);
			ViewX = std::max<int32_t>(ViewX, 0);
		}
		if (GBackHgt < worldHgt)
		{
			ViewY = (GBackHgt - worldHgt) / 2;
		}
		else
		{
			ViewY = std::min<int32_t>(ViewY, GBackHgt - worldHgt);
			ViewY = std::max<int32_t>(ViewY, 0);
		}
	}
	// update borders
	BorderLeft = std::max<int32_t>(-ViewX, 0);
	BorderTop = std::max<int32_t>(-ViewY, 0);
	BorderRight = std::max<int32_t>(worldWdt - GBackWdt + ViewX, 0);
	BorderBottom = std::max<int32_t>(worldHgt - GBackHgt + ViewY, 0);
}

void C4Viewport::Default()
{
	Player = 0;
	ViewX = ViewY = ViewWdt = ViewHgt = 0;
	BorderLeft = BorderTop = BorderRight = BorderBottom = 0;
	OutX = OutY = ViewWdt = ViewHgt = 0;
	DrawX = DrawY = 0;
	ResetMenuPositions = false;
	SetRegions = nullptr;
	Regions.Default();
	dViewX = dViewY = -31337;
	ViewOffsX = ViewOffsY = 0;
	fIsNoOwnerViewport = false;
}

void C4Viewport::DrawPlayerInfo(C4FacetEx &cgo)
{
	C4Facet ccgo;
	if (!ValidPlr(Player)) return;

	// Wealth, value gain and crew in one capsule next to the buttons
	using namespace C4GUI;
	const C4Player &player{*Game.Players.Get(Player)};
	const C4SafeInsets &safe{C4Mobile::GetSafeInsets()};
	CStdFont &font{Game.GraphicsResource.FontRegular};
	constexpr int32_t SymbolSize{20}, Gap{12}, Hgt{36};
	struct Value
	{
		StartupSymbol::Type symbol;
		std::string text;
		uint32_t color;
	};
	std::vector<Value> values;
	const bool always{Config.Graphics.ShowPlayerHUDAlways};
	if (always) values.push_back({StartupSymbol::Group, std::format("{}/{}", player.SelectCount, const_cast<C4Player &>(player).ActiveCrewCount()), MenuDesign::TextPrimary});
	if (always || (Game.C4S.Game.ValueGain && player.ViewValue)) values.push_back({StartupSymbol::Chart, std::to_string(player.ValueGain), MenuDesign::TextPrimary});
	if (always || player.ViewWealth) values.push_back({StartupSymbol::Coins, std::to_string(player.Wealth), MenuDesign::Gold});
	if (!values.empty())
	{
		int32_t wdt{Gap};
		for (const Value &value : values) wdt += SymbolSize + 4 + font.GetTextWidth(value.text.c_str()) + Gap;
		int32_t right{cgo.X + cgo.Wdt - HudMargin - safe.Right};
		if (C4TouchGestures::IsTouchPlayer(Player)) right -= (C4ChatDlg::IsChatActive() ? 2 : 1) * (HudButtonSize + HudGap);
		int32_t x{right - wdt};
		const int32_t y{cgo.Y + HudMargin + safe.Top + (HudButtonSize - Hgt) / 2};
		MenuDesign::DrawGlass(cgo.Surface, x, y, wdt, Hgt, MenuDesign::Panel, MenuDesign::Stroke, Hgt / 2.0f);
		// Tapping it switches to the next Clonk.
		if (SetRegions && player.LocalControl && const_cast<C4Player &>(player).ActiveCrewCount() > 1)
			SetRegions->Add(x, y - 4, wdt, Hgt + 8, LoadResStr(C4ResStrTableKey::IDS_CTL_SELECTRIGHT), COM_CursorRight);
		x += Gap;
		for (const Value &value : values)
		{
			StartupSymbol::DrawColored(cgo.Surface, value.symbol, x, y + (Hgt - SymbolSize) / 2.0f, SymbolSize, value.color, player.ColorDw);
			x += SymbolSize + 4;
			lpDDraw->TextOut(value.text.c_str(), font, 1.0, cgo.Surface, x, y + (Hgt - font.GetLineHeight()) / 2, MenuDesign::TextPrimary, ALeft);
			x += font.GetTextWidth(value.text.c_str()) + Gap;
		}
	}

	// Controls
	DrawPlayerControls(cgo);
	DrawPlayerStartup(cgo);
}

bool C4Viewport::Init(int32_t iPlayer, bool fSetTempOnly)
{
	// Fullscreen viewport initialization
	// Set Player
	if (!ValidPlr(iPlayer)) iPlayer = NO_OWNER;
	Player = iPlayer;
	if (!fSetTempOnly) fIsNoOwnerViewport = (iPlayer == NO_OWNER);
	// Owned viewport: clear any flash message explaining observer menu
	if (ValidPlr(iPlayer)) Game.GraphicsSystem.FlashMessage("");
	return true;
}

std::string PlrControlKeyName(int32_t iPlayer, int32_t iControl, bool fShort)
{
	// determine player
	C4Player *pPlr = Game.Players.Get(iPlayer);
	// player control
	if (pPlr)
	{
		if (Inside<int32_t>(pPlr->Control, C4P_Control_Keyboard1, C4P_Control_Keyboard4))
			return C4KeyCodeEx::KeyCode2String(Config.Controls.Keyboard[pPlr->Control][iControl], true, fShort);
		if (Inside<int32_t>(pPlr->Control, C4P_Control_GamePad1, C4P_Control_GamePadMax))
			return C4KeyCodeEx::KeyCode2String(Config.Gamepads[pPlr->Control - C4P_Control_GamePad1].Button[iControl], true, fShort);
	}
	// global control
	else
	{
		// look up iControl for a matching mapping in global key map
		// and then display the key name - should at least work for
		// stuff in KEYSCOPE_FullSMenu...
		const char *szKeyID;
		switch (iControl)
		{
		case CON_Throw: szKeyID = "FullscreenMenuOK"; break;
		case CON_Dig:   szKeyID = "FullscreenMenuCancel"; break;
		default: szKeyID = nullptr; break;
		}
		if (szKeyID) return Game.KeyboardInput.GetKeyCodeNameByKeyName(szKeyID, fShort);
	}
	// undefined control
	return "";
}

void C4Viewport::DrawPlayerGestures(C4FacetEx &cgo)
{
	// Tutorials show the keys. Those to press now blink, and with fingers these gestures do the same.
	const C4Player &player = *Game.Players.Get(Player);
	const std::int32_t blinking{(player.ShowControl >> 20) & 0x3ff};
	const auto shown = [blinking](const int control) { return (blinking >> control) & 1; };
	std::vector<std::pair<StartupSymbol::Type, const char *>> lines;
	const bool inside{player.Cursor && (player.Cursor->Contained || player.Cursor->GetProcedure() == DFA_PUSH)};
	if (shown(CON_Up) + shown(CON_Left) + shown(CON_Down) + shown(CON_Right) > 1)
		lines.emplace_back(StartupSymbol::Stick, LoadResStr(C4ResStrTableKey::IDS_TOUCH_MOVE));
	else if (shown(CON_Up))
		lines.emplace_back(StartupSymbol::DragUp, LoadResStr(C4ResStrTableKey::IDS_TOUCH_UP));
	else if (shown(CON_Down))
		lines.emplace_back(StartupSymbol::DragDown, LoadResStr(C4ResStrTableKey::IDS_TOUCH_DOWN));
	else if (shown(CON_Left) || shown(CON_Right))
		lines.emplace_back(StartupSymbol::DragSide, LoadResStrChoice(shown(CON_Left), C4ResStrTableKey::IDS_TOUCH_LEFT, C4ResStrTableKey::IDS_TOUCH_RIGHT));
	if (shown(CON_Throw))
		lines.emplace_back(inside ? StartupSymbol::Tap : StartupSymbol::Swipe, LoadResStrChoice(inside, C4ResStrTableKey::IDS_TOUCH_THROWINSIDE, C4ResStrTableKey::IDS_TOUCH_THROW));
	if (shown(CON_Dig)) lines.emplace_back(StartupSymbol::Hold, LoadResStr(C4ResStrTableKey::IDS_TOUCH_DIG));
	if (shown(CON_CursorLeft) || shown(CON_CursorToggle) || shown(CON_CursorRight))
		lines.emplace_back(StartupSymbol::Players, LoadResStr(C4ResStrTableKey::IDS_TOUCH_CURSOR));
	if (lines.empty()) return;

	CStdFont &font = Game.GraphicsResource.FontRegular;
	const std::int32_t padding{12}, symbolSize{24}, lineHeight{std::max(symbolSize, font.GetLineHeight()) + 6};
	std::int32_t textWdt{0};
	for (const auto &line : lines) textWdt = std::max(textWdt, font.GetTextWidth(line.second));
	const std::int32_t wdt{textWdt + symbolSize + 3 * padding}, hgt{static_cast<std::int32_t>(lines.size()) * lineHeight - 6 + 2 * padding};
	const std::int32_t x{cgo.X + (cgo.Wdt - wdt) / 2};
	std::int32_t y{cgo.Y + cgo.Hgt - hgt - HudMargin};
	C4GUI::MenuDesign::DrawGlass(cgo.Surface, x, y, wdt, hgt);
	y += padding;
	for (const auto &[symbol, text] : lines)
	{
		StartupSymbol::Draw(cgo.Surface, symbol, x + padding, y, symbolSize, C4GUI::MenuDesign::Accent);
		Application.DDraw->TextOut(text, font, 1.0f, cgo.Surface, x + 2 * padding + symbolSize, y + (symbolSize - font.GetLineHeight()) / 2, C4GUI::MenuDesign::TextPrimary, ALeft, false);
		y += lineHeight;
	}
}

void C4Viewport::DrawPlayerControls(C4FacetEx &cgo)
{
	if (!ValidPlr(Player)) return;
	if (!Game.Players.Get(Player)->ShowControl) return;
	if (C4TouchGestures::IsTouchPlayer(Player))
	{
		DrawPlayerGestures(cgo);
		return;
	}
	int32_t size = (std::min)(cgo.Wdt / 3, 7 * cgo.Hgt / 24);
	int32_t tx;
	int32_t ty;
	switch (Game.Players.Get(Player)->ShowControlPos)
	{
	case 1: // Position 1: bottom right corner
		tx = cgo.X + cgo.Wdt * 3 / 4 - size / 2;
		ty = cgo.Y + cgo.Hgt / 2 - size / 2;
		break;
	case 2: // Position 2: bottom left corner
		tx = cgo.X + cgo.Wdt / 4 - size / 2;
		ty = cgo.Y + cgo.Hgt / 2 - size / 2;
		break;
	case 3: // Position 3: top left corner
		tx = cgo.X + cgo.Wdt / 4 - size / 2;
		ty = cgo.Y + 15;
		break;
	case 4: // Position 4: top right corner
		tx = cgo.X + cgo.Wdt * 3 / 4 - size / 2;
		ty = cgo.Y + 15;
		break;
	default: // default: Top center
		tx = cgo.X + cgo.Wdt / 2 - size / 2;
		ty = cgo.Y + 15;
		break;
	}
	int32_t iShowCtrl = Game.Players.Get(Player)->ShowControl;
	int32_t iLastCtrl = Com2Control(Game.Players.Get(Player)->LastCom);
	int32_t scwdt = size / 3, schgt = size / 4;
	bool showtext;

	const int32_t C4MaxShowControl = 10;

	for (int32_t iCtrl = 0; iCtrl < C4MaxShowControl; iCtrl++)
		if (iShowCtrl & (1 << iCtrl))
		{
			showtext = iShowCtrl & (1 << (iCtrl + C4MaxShowControl));
			if (iShowCtrl & (1 << (iCtrl + 2 * C4MaxShowControl)))
				if (Tick35 > 18) showtext = false;
			C4Facet ccgo;
			ccgo.Set(cgo.Surface, tx + scwdt * (iCtrl % 3), ty + schgt * (iCtrl / 3), scwdt, schgt);
			DrawControlKey(ccgo, iCtrl, (iLastCtrl == iCtrl) ? 1 : 0,
				showtext ? PlrControlKeyName(Player, iCtrl, true).c_str() : nullptr);
		}
}

extern int32_t DrawMessageOffset;

void C4Viewport::DrawPlayerStartup(C4FacetEx &cgo)
{
	C4Player *pPlr;
	if (!(pPlr = Game.Players.Get(Player))) return;
	if (!pPlr->LocalControl || !pPlr->ShowStartup) return;
	int32_t iNameHgtOff = 0;

	// Control; fingers need no picture
	if (!C4TouchGestures::IsTouchPlayer(Player))
	{
		constexpr int32_t SymbolSize{40};
		const float x{cgo.X + (cgo.Wdt - SymbolSize) / 2.0f}, y{static_cast<float>(cgo.Y + cgo.Hgt * 2 / 3 + DrawMessageOffset)};
		const bool gamepad{Inside<int32_t>(pPlr->Control, C4P_Control_GamePad1, C4P_Control_GamePad4)};
		StartupSymbol::Draw(cgo.Surface, gamepad ? StartupSymbol::Games : StartupSymbol::Keyboard, x, y, SymbolSize, C4GUI::MenuDesign::TextPrimary);
		if (pPlr->MouseControl) StartupSymbol::Draw(cgo.Surface, StartupSymbol::Mouse, x + SymbolSize + 8, y + 6, SymbolSize - 12, C4GUI::MenuDesign::TextPrimary);
		iNameHgtOff = SymbolSize;
	}

	// Name
	C4GUI::MenuDesign::DrawMessage(cgo.Surface, pPlr->GetName(), Game.GraphicsResource.FontRegular,
		cgo.X + cgo.Wdt / 2, cgo.Y + cgo.Hgt * 2 / 3 + iNameHgtOff + DrawMessageOffset,
		pPlr->ColorDw | 0xff000000, ACenter);
}

void C4Viewport::SetOutputSize(int32_t iDrawX, int32_t iDrawY, int32_t iOutX, int32_t iOutY, int32_t iOutWdt, int32_t iOutHgt)
{
	// update view position: Remain centered at previous position
	ViewX += static_cast<int32_t>((ViewWdt - iOutWdt) / 2 / Zoom);
	ViewY += static_cast<int32_t>((ViewHgt - iOutHgt) / 2 / Zoom);
	// update output parameters
	DrawX = iDrawX; DrawY = iDrawY;
	OutX = iOutX; OutY = iOutY;
	ViewWdt = iOutWdt; ViewHgt = iOutHgt;
	UpdateViewPosition();
	// Reset menus
	ResetMenuPositions = true;
	// player uses mouse control? then clip the cursor
	C4Player *pPlr;
	if ((pPlr = Game.Players.Get(Player)))
		if (pPlr->MouseControl)
		{
			Game.MouseControl.UpdateClip();
			// and inform GUI
			if (Game.pGUI)
				Game.pGUI->SetPreferredDlgRect(C4Rect(iOutX, iOutY, iOutWdt, iOutHgt));
		}
}

void C4Viewport::ClearPointers(C4Object *pObj)
{
	Regions.ClearPointers(pObj);
}

void C4Viewport::DrawMouseButtons(C4FacetEx &cgo)
{
	C4Facet ccgo;
	C4Region rgn;
	int32_t iSymbolSize = C4SymbolSize * 2 / 3;
	const auto drawButton = [&](const StartupSymbol::Type symbol)
	{
		C4GUI::MenuDesign::DrawGlass(ccgo.Surface, ccgo.X + 1, ccgo.Y + 1, iSymbolSize - 2, iSymbolSize - 2, C4GUI::MenuDesign::Panel, C4GUI::MenuDesign::Stroke, iSymbolSize / 4.0f);
		StartupSymbol::Draw(ccgo.Surface, symbol, ccgo.X + iSymbolSize / 4.0f, ccgo.Y + iSymbolSize / 4.0f, iSymbolSize / 2.0f, C4GUI::MenuDesign::TextPrimary);
	};
	// Help
	ccgo.Set(cgo.Surface, cgo.X + cgo.Wdt - iSymbolSize, cgo.Y + C4SymbolSize + 2 * C4SymbolBorder, iSymbolSize, iSymbolSize);
	drawButton(StartupSymbol::Question);
	if (SetRegions) { rgn.Default(); rgn.Set(ccgo, LoadResStr(C4ResStrTableKey::IDS_CON_HELP)); rgn.Com = COM_Help; SetRegions->Add(rgn); }
	// Player menu
	ccgo.Y += iSymbolSize;
	DrawCommandKey(ccgo, COM_PlayerMenu, false, PlrControlKeyName(Player, Com2Control(COM_PlayerMenu), true).c_str());
	if (SetRegions) { rgn.Default(); rgn.Set(ccgo, LoadResStr(C4ResStrTableKey::IDS_CON_PLAYERMENU)); rgn.Com = COM_PlayerMenu; SetRegions->Add(rgn); }
	// Chat
	if (C4ChatDlg::IsChatActive())
	{
		ccgo.Y += iSymbolSize;
		drawButton(StartupSymbol::Chat);
		if (SetRegions) { rgn.Default(); rgn.Set(ccgo, LoadResStr(C4ResStrTableKey::IDS_DLG_CHAT)); rgn.Com = COM_Chat; SetRegions->Add(rgn); }
	}
}

void C4Viewport::DrawTouchButtons(C4FacetEx &cgo)
{
	// Observers have the menu, too.
	if (!fIsNoOwnerViewport && !C4TouchGestures::IsTouchPlayer(Player)) return;
	if (C4ChatInputDialog::IsShown()) return;
	const C4SafeInsets &safe{C4Mobile::GetSafeInsets()};
	const int32_t size{HudButtonSize}, margin{HudMargin};
	C4Facet ccgo;
	ccgo.Set(cgo.Surface, cgo.X + cgo.Wdt - margin - size - safe.Right, cgo.Y + margin + safe.Top, size, size);
	const auto addButton = [&](const StartupSymbol::Type symbol, const int com, const char *const text)
	{
		C4GUI::MenuDesign::DrawGlass(ccgo.Surface, ccgo.X, ccgo.Y, size, size, C4GUI::MenuDesign::Panel, C4GUI::MenuDesign::Stroke, size / 2.0f);
		StartupSymbol::Draw(ccgo.Surface, symbol, ccgo.X + 11.0f, ccgo.Y + 11.0f, size - 22.0f, C4GUI::MenuDesign::TextPrimary);
		if (SetRegions)
		{
			C4Region region;
			region.Default();
			region.Set(ccgo, text);
			region.Com = com;
			SetRegions->Add(region);
		}
		ccgo.X -= size + HudGap;
	};
	addButton(StartupSymbol::Settings, COM_PlayerMenu, LoadResStr(C4ResStrTableKey::IDS_CON_PLAYERMENU));
	if (C4ChatDlg::IsChatActive()) addButton(StartupSymbol::Chat, COM_Chat, LoadResStr(C4ResStrTableKey::IDS_DLG_CHAT));
}

void C4Viewport::NextPlayer()
{
	C4Player *pPlr; int32_t iPlr;
	if (!(pPlr = Game.Players.Get(Player)))
	{
		if (!(pPlr = Game.Players.First)) return;
	}
	else if (!(pPlr = pPlr->Next))
		if (Game.C4S.Head.Film && Game.C4S.Head.Replay)
			pPlr = Game.Players.First; // cycle to first in film mode only; in network obs mode allow NO_OWNER-view
	if (pPlr) iPlr = pPlr->Number; else iPlr = NO_OWNER;
	if (iPlr != Player) Init(iPlr, true);
}

bool C4Viewport::IsViewportMenu(class C4Menu *pMenu)
{
	// check all associated menus
	// Get player
	C4Player *pPlr = Game.Players.Get(Player);
	// Player eliminated: No menu
	if (pPlr && pPlr->Eliminated) return false;
	// Player cursor object menu
	if (pPlr && pPlr->Cursor && pPlr->Cursor->Menu == pMenu) return true;
	// Player menu
	if (pPlr && pPlr->Menu.IsActive() && &(pPlr->Menu) == pMenu) return true;
	// Fullscreen menu (if active, only one viewport can exist)
	if (FullScreen.pMenu && FullScreen.pMenu->IsActive() && FullScreen.pMenu == pMenu) return true;
	// no match
	return false;
}
