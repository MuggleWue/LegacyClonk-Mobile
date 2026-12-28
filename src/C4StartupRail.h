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

/* Navigation rail, cards and line symbols of the startup menus */

#pragma once

#include "C4GuiDesign.h"
#include "C4Startup.h"

#include <functional>
#include <string>
#include <string_view>

namespace StartupSymbol
{
	enum Type
	{
		Home, Play, Learn, Network, Players, Mods, Settings, About, Exit, Notes, Editor,
		Record, Games, Chat, Comment, League, Lock, Unlock, Update, Clock, Join, Star, Folder, Book, Save, Warning,
		Picture, Sound, Keyboard, Cube, Package, Group, Check, Question, Search, Next,
		Paw, Leaf, Cart, Tool, Sword, Flag, SandCastle, Plus, Minus, Rotate, Block,
		Mountain, Planet, Castle, Cactus, Radiation, RaceFlag,
		Eye, Music, Monitor, Mouse, Target, Server, Device, Hand, Take, ArrowUp, ArrowDown, ArrowLeft, ArrowRight, ArrowThrow, ArrowDig, Stop,
		Leave, Coins, Bolt, Chart, Hammer, Axe, Menu, Cross, Tick, Gear, Shield, Tag,
		// Touch gestures
		Tap, Hold, DragSide, DragUp, DragDown, HoldDrag, Stick, Swipe, TwoFingers, ThreeFingers
	};
	// Line symbol in the given square
	void Draw(C4Surface *sfc, Type type, float x, float y, float size, uint32_t clr);
	inline constexpr float PictureSize{44}; // enough for all places in menus
	// The same with the body of a player or the cloth of a flag in another color
	void DrawColored(C4Surface *sfc, Type type, float x, float y, float size, uint32_t clr, uint32_t fill);
	// The same symbols as pictures, for menus that show facets. They stay valid until ClearPictures.
	// fill colors the body of a player or the cloth of a flag.
	C4FacetEx GetPicture(Type type, uint32_t clr = C4GUI::MenuDesign::TextPrimary, uint32_t fill = 0, bool crossed = false, float size = PictureSize);
	C4FacetEx GetSwitch(Type type, bool on); // crossed out while switched off
	C4FacetEx GetBadge(Type type, uint32_t clr = C4GUI::MenuDesign::TextPrimary); // on a dark disc, for the corner of another picture
	C4FacetEx GetNumber(int32_t number, uint32_t clr = C4GUI::MenuDesign::TextPrimary);
	C4FacetEx GetIconPicture(int32_t icon); // empty for icons without a symbol
	C4FacetEx GetDefPicture(std::string_view id); // for definitions that are only a symbol in menus; empty for all others
	void ClearPictures();
	// Glass folder with a line symbol on its front
	void DrawFolder(C4Surface *sfc, float x, float y, float size);
	void DrawFolder(C4Surface *sfc, Type type, float x, float y, float size);
	// Turning globe with a light running around it: waiting for the network
	void DrawSearching(C4Surface *sfc, float x, float y, float size);
	// Globe with a small cross: no connection
	void DrawNoConnection(C4Surface *sfc, float x, float y, float size);

	// Menus show these symbols instead of the painted icons. Both return false for icons without a symbol.
	bool HasSymbol(int32_t icon);
	// Any symbol as an icon, for places without a matching standard icon
	constexpr C4GUI::Icons AsIcon(Type type) { return C4GUI::Icons(C4GUI::Ico_Symbol + type); }
	bool DrawIcon(C4Surface *sfc, int32_t icon, float x, float y, float size, bool enabled = true);
	// Options that are switched on are drawn highlighted.
	bool IsSwitchedOn(int32_t icon);
}

// The rail itself. Every entry leads to one of the main screens.
class C4StartupRail : public C4GUI::Window
{
public:
	static int32_t GetWidth();
	C4StartupRail(const C4Rect &bounds);

	void Draw(C4FacetEx &cgo) override; // stays the same while the screens next to it fade

protected:
	void DrawElement(C4FacetEx &cgo) override;
};

// Large glass card with a symbol, a title and a description
class C4StartupCard : public C4GUI::Button
{
public:
	C4StartupCard(StartupSymbol::Type symbol, const char *title, const char *description, const C4Rect &bounds, std::function<void()> action, bool primary = false);
	const char *GetText() const { return sText.getData(); }
	// Cards next to each other have titles of the same size, so that the widest one fits
	void SetWidestTitle(const std::string &title) { widest_title = title; }

protected:
	void DrawElement(C4FacetEx &cgo) override;
	void OnPress() override;

private:
	StartupSymbol::Type symbol;
	std::string description, widest_title;
	std::function<void()> action;
	bool primary;
};

// Small glass button with a symbol and a text, as wide as needed
class C4StartupChip : public C4GUI::Button
{
public:
	C4StartupChip(StartupSymbol::Type symbol, const char *text, const C4Rect &bounds, std::function<void()> action);
	static int32_t GetNeededWidth(const char *text, int32_t height);

protected:
	void DrawElement(C4FacetEx &cgo) override;
	void OnPress() override;

private:
	StartupSymbol::Type symbol;
	std::function<void()> action;
};

