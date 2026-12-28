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

/* Text messages drawn inside the viewport */

#include "C4GuiDesign.h"
#include "C4Viewport.h"
#include <C4GameMessage.h>

#include <C4Object.h>
#include <C4Application.h>
#include <C4Game.h>
#include <C4Player.h>

#include <algorithm>

const int32_t TextMsgDelayFactor = 2; // frames per char message display time

C4GameMessage::C4GameMessage() : pFrameDeco(nullptr) {}

C4GameMessage::~C4GameMessage()
{
	delete pFrameDeco;
}

void C4GameMessage::Init(int32_t iType, const StdStrBuf &sText, C4Object *pTarget, int32_t iPlayer, int32_t iX, int32_t iY, uint32_t dwClr, C4ID idDecoID, const char *szPortraitDef, uint32_t dwFlags, int width)
{
	// safety!
	if (pTarget && !pTarget->Status) pTarget = nullptr;
	// Set data
	Text.Copy(sText);
	Target = pTarget;
	X = iX; Y = iY; Wdt = width;
	Player = iPlayer;
	ColorDw = dwClr;
	Type = iType;
	Delay = std::max<int32_t>(C4GM_MinDelay, Text.getLength() * TextMsgDelayFactor);
	DecoID = idDecoID;
	this->dwFlags = dwFlags;
	if (szPortraitDef && *szPortraitDef) PortraitDef.Copy(szPortraitDef); else PortraitDef.Clear();
	// Permanent message
	if ('@' == Text[0])
	{
		Delay = -1;
		Text.Move(1, Text.getLength());
		Text.Shrink(1);
	}
	// frame decoration
	delete pFrameDeco; pFrameDeco = nullptr;
	if (DecoID)
	{
		pFrameDeco = new C4GUI::FrameDecoration();
		if (!pFrameDeco->SetByDef(DecoID))
		{
			delete pFrameDeco;
			pFrameDeco = nullptr;
		}
	}
}

void C4GameMessage::Append(const char *szText, bool fNoDuplicates)
{
	// Check for duplicates
	if (fNoDuplicates)
		for (const char *pPos = Text.getData(); *pPos; pPos = SAdvancePast(pPos, '|'))
			if (SEqual2(pPos, szText))
				return;
	// Append new line
	Text.AppendChar('|');
	Text.Append(szText);
	Delay += SLen(szText) * TextMsgDelayFactor;
}

bool C4GameMessage::Execute()
{
	// Delay / removal
	if (Delay > 0) Delay--;
	if (Delay == 0) return false;
	// Done
	return true;
}

int32_t DrawMessageOffset = -35; // For finding the optimum place to draw startup info & player messages...
int32_t PortraitWidth = 64;
int32_t PortraitIndent = 10;

void C4GameMessage::Draw(C4FacetEx &cgo, int32_t iPlayer, const float zoom)
{
	int32_t alignment = dwFlags & C4GM_ALeft ? ALeft : dwFlags & C4GM_ACenter ? ACenter : dwFlags & C4GM_ARight ? ARight : -1;

	// Globals or player
	if (Type == C4GM_Global || ((Type == C4GM_GlobalPlayer) && (iPlayer == Player)))
	{
		int32_t iTextWdt, iTextHgt;
		StdStrBuf sText;
		int32_t x, y, wdt;
		if (dwFlags & C4GM_XRel) x = X * cgo.Wdt / 100; else x = X;
		if (dwFlags & C4GM_YRel) y = Y * cgo.Hgt / 100; else y = Y;
		if (dwFlags & C4GM_WidthRel) wdt = Wdt * cgo.Wdt / 100; else wdt = Wdt;
		if (~dwFlags & C4GM_NoBreak)
		{
			// Word wrap to cgo width
			if (PortraitDef)
			{
				if (!wdt) wdt = BoundBy<int32_t>(cgo.Wdt / 2, 50, std::min<int32_t>(500, cgo.Wdt - 10));
				int32_t iUnbrokenTextWidth = Game.GraphicsResource.FontRegular.GetTextWidth(Text.getData(), true);
				wdt = std::min<int32_t>(wdt, iUnbrokenTextWidth + 10);
			}
			else
			{
				if (!wdt)
					wdt = BoundBy<int32_t>(cgo.Wdt - 50, 50, 500);
				else
					wdt = BoundBy<int32_t>(wdt, 10, cgo.Wdt - 10);
			}
			iTextWdt = wdt;
			iTextHgt = Game.GraphicsResource.FontRegular.BreakMessage(Text.getData(), iTextWdt, &sText, true);
		}
		else
		{
			Game.GraphicsResource.FontRegular.GetTextExtent(Text.getData(), iTextWdt, iTextHgt, true);
			sText.Ref(Text);
		}
		int32_t iDrawX = cgo.X + x;
		int32_t iDrawY = cgo.Y + y;

		// draw message
		if (PortraitDef)
		{
			// message with portrait
			// bottom-placed portrait message: Y-Positioning 0 refers to bottom of viewport
			if (dwFlags & C4GM_Bottom) iDrawY += cgo.Hgt;
			else if (dwFlags & C4GM_VCenter) iDrawY += cgo.Hgt / 2;
			if (dwFlags & C4GM_Right) iDrawX += cgo.Wdt;
			else if (dwFlags & C4GM_HCenter) iDrawX += cgo.Wdt / 2;
			// All frames are glass, like the other displays, whatever decoration the script asks for.
			constexpr int32_t padding{12};
			const int32_t frameWdt{iTextWdt + PortraitWidth + PortraitIndent + 2 * padding}, frameHgt{std::max<int32_t>(iTextHgt, PortraitWidth) + 2 * padding};
			if (pFrameDeco)
			{
				if (dwFlags & C4GM_Bottom) iDrawY -= frameHgt;
				else if (dwFlags & C4GM_VCenter) iDrawY -= frameHgt / 2;
				if (dwFlags & C4GM_Right) iDrawX -= frameWdt;
				else if (dwFlags & C4GM_HCenter) iDrawX -= frameWdt / 2;
			}
			else
				iDrawY -= iTextHgt;
			// below the displays at the top of the screen
			iDrawY = std::max<int32_t>(iDrawY, cgo.Y + std::min<int32_t>(HudTopHeight, std::max<int32_t>(cgo.Hgt - frameHgt, 0)));
			iDrawX = std::max<int32_t>(std::min<int32_t>(iDrawX, cgo.X + cgo.Wdt - frameWdt - padding), cgo.X + padding);
			C4GUI::MenuDesign::DrawGlass(cgo.Surface, iDrawX, iDrawY, frameWdt, frameHgt, C4GUI::MenuDesign::MessagePlate);
			iDrawX += padding;
			iDrawY += padding;
			// draw portrait
			C4FacetExSurface fctPortrait;
			Game.DrawTextSpecImage(fctPortrait, PortraitDef.getData());
			C4Facet facet(cgo.Surface, iDrawX, iDrawY, PortraitWidth, PortraitWidth);
			fctPortrait.Draw(facet);
			// draw message
			Application.DDraw->TextOut(C4GUI::MenuDesign::ReadableMarkup(sText.getData()).c_str(), Game.GraphicsResource.FontRegular, 1.0, cgo.Surface, iDrawX + PortraitWidth + PortraitIndent, iDrawY + std::max<int32_t>(PortraitWidth - iTextHgt, 0) / 2, C4GUI::MenuDesign::ReadableColor(ColorDw), alignment != -1 ? alignment : ALeft);
		}
		else
		{
			// message without portrait
			iDrawX += cgo.Wdt / 2;
			iDrawY += 2 * cgo.Hgt / 3 + 50;
			if (!(dwFlags & C4GM_Bottom)) iDrawY += DrawMessageOffset;
			C4GUI::MenuDesign::DrawMessage(cgo.Surface, sText.getData(), Game.GraphicsResource.FontRegular, iDrawX, iDrawY, ColorDw, alignment != -1 ? alignment : ACenter);
		}
	}
	// Positioned
	else if (Type == C4GM_Target || ((Type == C4GM_TargetPlayer) && (iPlayer == Player)))
	{
		// adjust position by object; care about parallaxity
		int32_t iMsgX, iMsgY;
		if (Type == C4GM_Target || Type == C4GM_TargetPlayer)
		{
			Target->GetViewPos(iMsgX, iMsgY, cgo.TargetX, cgo.TargetY, cgo);
			iMsgY -= Target->Def->Shape.Hgt / 2 + 5;
			iMsgX += X; iMsgY += Y;
		}
		else
		{
			iMsgX = X; iMsgY = Y;
		}
		// position in the landscape and on the zoomed screen
		const int32_t screenX{static_cast<int32_t>((iMsgX - cgo.TargetX) * zoom)}, screenY{static_cast<int32_t>((iMsgY - cgo.TargetY) * zoom)};
		// check output bounds
		if (Inside(screenX, 0, cgo.Wdt - 1))
			if (Inside(screenY, 0, cgo.Hgt - 1))
			{
				// if the message is attached to an object and the object
				// is invisible for that player, the message won't be drawn
				if (Type == C4GM_Target)
					if (!Target->IsVisible(iPlayer, false))
						return;
				// check fog of war
				C4Player *pPlr = Game.Players.Get(iPlayer);
				if (pPlr && pPlr->fFogOfWar)
					if (!pPlr->FoWIsVisible(iMsgX, iMsgY))
					{
						// special: Target objects that ignore FoW should display the message even if within FoW
						if (Type != C4GM_Target && Type != C4GM_TargetPlayer) return;
						if (~Target->Category & C4D_IgnoreFoW) return;
					}
				// Word wrap to cgo width
				StdStrBuf sText;
				if (~dwFlags & C4GM_NoBreak)
					Game.GraphicsResource.FontRegular.BreakMessage(Text.getData(), BoundBy<int32_t>(cgo.Wdt, 50, 200), &sText, true);
				else
					sText.Ref(Text);
				// Adjust position by output boundaries
				int32_t iTX, iTY, iTWdt, iTHgt;
				Game.GraphicsResource.FontRegular.GetTextExtent(sText.getData(), iTWdt, iTHgt, true);
				const int32_t marginX{iTWdt / 2 + C4GUI::MenuDesign::MessagePaddingX}, marginY{C4GUI::MenuDesign::MessagePaddingY};
				iTX = BoundBy<int32_t>(screenX, marginX, cgo.Wdt - marginX);
				iTY = BoundBy<int32_t>(screenY - iTHgt - marginY, marginY, cgo.Hgt - iTHgt - marginY);
				// Draw
				C4GUI::MenuDesign::DrawMessage(cgo.Surface, sText.getData(), Game.GraphicsResource.FontRegular,
					cgo.X + iTX,
					cgo.Y + iTY,
					ColorDw, alignment != -1 ? alignment : ACenter);
			}
	}
}

void C4GameMessage::UpdateDef(C4ID idUpdDef)
{
	// frame deco might be using updated/deleted def
	if (pFrameDeco)
	{
		if (!pFrameDeco->UpdateGfx())
		{
			delete pFrameDeco;
			pFrameDeco = nullptr;
		}
	}
}

C4GameMessageList::C4GameMessageList()
{
	Clear();
}

C4GameMessageList::~C4GameMessageList()
{
	Clear();
}

void C4GameMessageList::ClearPointers(C4Object *pObj)
{
	std::erase_if(Messages, [pObj](const auto &msg)
	{
		return msg->Target == pObj;
	});
}

void C4GameMessageList::Clear()
{
	Messages.clear();
}

void C4GameMessageList::Execute()
{
	std::erase_if(Messages, [](const auto &msg)
	{
		return !msg->Execute();
	});
}

bool C4GameMessageList::New(int32_t iType, const char *szText,
	C4Object *pTarget, int32_t iPlayer,
	int32_t iX, int32_t iY,
	uint8_t bCol)
{
	return New(iType, StdStrBuf::MakeRef(szText), pTarget, iPlayer, iX, iY, 0xff000000 | Application.DDraw->Pal.GetClr(FColors[bCol]));
}

bool C4GameMessageList::New(int32_t iType, const char *szText, C4Object *pTarget, int32_t iPlayer, int32_t iX, int32_t iY, uint32_t dwClr, C4ID idDecoID, const char *szPortraitDef, uint32_t dwFlags, int32_t width)
{
	return New(iType, StdStrBuf::MakeRef(szText), pTarget, iPlayer, iX, iY, dwClr, idDecoID, szPortraitDef, dwFlags, width);
}

bool C4GameMessageList::New(int32_t iType, const StdStrBuf &sText, C4Object *pTarget, int32_t iPlayer, int32_t iX, int32_t iY, uint32_t dwClr, C4ID idDecoID, const char *szPortraitDef, uint32_t dwFlags, int32_t width)
{
	if (!(dwFlags & C4GM_Multiple))
	{
		// Clear messages with same target
		if (pTarget) ClearPointers(pTarget);

		// Clear other player messages
		if (iType == C4GM_Global || iType == C4GM_GlobalPlayer) ClearPlayers(iPlayer, dwFlags & C4GM_PositioningFlags);
	}

	// Object deleted?
	if (pTarget && !pTarget->Status) return false;

	// Empty message? (only deleting old message)
	if (!sText.getLength()) return true;

	// Add new message
	C4GameMessage *msgNew = new C4GameMessage;
	msgNew->Init(iType, sText, pTarget, iPlayer, iX, iY, dwClr, idDecoID, szPortraitDef, dwFlags, width);
	Messages.emplace_back(msgNew);

	return true;
}

bool C4GameMessageList::Append(int32_t iType, const char *szText, C4Object *pTarget, int32_t iPlayer, int32_t iX, int32_t iY, uint8_t bCol, bool fNoDuplicates)
{
	if (const auto &msg = std::find_if(Messages.begin(), Messages.end(), [iType, pTarget, iPlayer](const auto &msg)
	{
		return (iType == C4GM_Target && msg->Target == pTarget)
			|| ((iType == C4GM_Global || iType == C4GM_GlobalPlayer) && msg->Player == iPlayer);
	}); msg != Messages.end() && (*msg)->Target == pTarget)
	{
		(*msg)->Append(szText, fNoDuplicates);
	}
	else
	{
		New(iType, szText, pTarget, iPlayer, iX, iY, bCol);
	}
	return true;
}

void C4GameMessageList::ClearPlayers(int32_t iPlayer, int32_t dwPositioningFlags)
{
	std::erase_if(Messages, [iPlayer, dwPositioningFlags](const auto &msg)
	{
		return msg->Player == iPlayer && msg->GetPositioningFlags() == dwPositioningFlags;
	});
}

void C4GameMessageList::UpdateDef(C4ID idUpdDef)
{
	for (const auto &it : Messages)
	{
		it->UpdateDef(idUpdDef);
	}
}

void C4GameMessageList::Draw(C4FacetEx &cgo, int32_t iPlayer, const float zoom)
{
	for (const auto &it : Messages)
	{
		it->Draw(cgo, iPlayer, zoom);
	}
}
