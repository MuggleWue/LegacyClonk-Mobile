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

/* What the engine needs to know about the phone or tablet */

#pragma once

#include "C4Rect.h"

#include <cstdint>
#include <string>

// Borders where nothing important should be drawn: camera, round corners, home indicator
struct C4SafeInsets
{
	std::int32_t Left{0}, Top{0}, Right{0}, Bottom{0};
	bool operator==(const C4SafeInsets &) const = default;
};

namespace C4Mobile
{
// Whether the player uses fingers. A mouse can be connected to most devices, too.
bool IsTouchInput();
// For tests on a computer: the mouse stands in for a finger
bool IsTouchSimulated();
void SetTouchInput(bool touch);
// For recording the scenes of the help: only the landscape is drawn, see tools/help/record_gestures.py
bool IsDisplayHidden();
// The game writes into a folder of its own, which is made the working directory. Links to the game data, which may be
// read-only, are put there. Does nothing in builds for tests on a computer.
bool PrepareFolders();
const std::string &GetFolderError(); // why it has failed
// Pixels per density-independent point, as set by the system for the display
float GetDisplayScale();
// Asks the system again. Returns whether it has changed, e.g. because the device has been unfolded.
bool UpdateDisplayScale();
// Code of the SDL_USEREVENT that tells the game to ask for the insets again
inline constexpr std::int32_t DisplayChanged{1};
// In logical units, like all positions in the menus
const C4SafeInsets &GetSafeInsets();
// The display may have changed, e.g. by turning or unfolding the device. Scale is pixels per logical unit.
void UpdateDisplay(float scale);

// Hands a file, e.g. the log, to the player: with the dialog of the system, or else as a copy that target names.
bool ExportFile(const std::string &source, std::string &target);
// The app writes what crashed outside of the engine to this file (Android)
void SetActiveLogPath(const std::string &path);

// The keyboard of the system is only shown while somebody edits text. Every owner has to end its own input.
// Field is the place of the text on the screen in logical units; it stays visible above the keyboard.
void BeginTextInput(const void *owner, const C4Rect &field, bool password);
void EndTextInput(const void *owner);
}
