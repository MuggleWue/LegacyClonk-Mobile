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

#include <cstdint>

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
// Pixels per density-independent point, as set by the system for the display
float GetDisplayScale();
// In logical units, like all positions in the menus
const C4SafeInsets &GetSafeInsets();
// The display may have changed, e.g. by turning or unfolding the device. Scale is pixels per logical unit.
void UpdateDisplay(float scale);

// The keyboard of the system is only shown while somebody edits text. Every owner has to end its own input.
void BeginTextInput(const void *owner);
void EndTextInput(const void *owner);
}
