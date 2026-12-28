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

#pragma once

#include "C4Mobile.h"
#include "C4PictureBuffer.h"

#include <SDL.h>

#include <string>

// Connects the engine to the home screen of Sailfish OS (see docs/apps.md).
//
// The home screen never rotates windows of apps: the window always has the size and orientation of the
// screen, which is portrait on phones. The game is always landscape, so it is drawn into a texture
// that is turned when it is shown, and touch positions are turned back.
//
// "Game coordinates" are pixels of the turned picture, as used by the rest of the engine.
namespace C4Sailfish
{
	// Creates the only window. The attributes for OpenGL must be set already.
	SDL_Window *CreateGameWindow(const char *title);
	void WindowDestroyed();
	void GetGameSize(int &width, int &height);
	float GetDisplayScale(); // pixels per density-independent point, 0 if unknown
	C4SafeInsets GetSafeInsets(); // parts of the picture that the camera or round corners may cover, in pixels

	// How to show the next frame on the screen
	C4PictureBuffer::Placement PlacePicture();

	void TurnFinger(SDL_TouchFingerEvent &event);
	void TurnMousePosition(int &x, int &y);

	// Opens or closes the keyboard for a text field at the given place (game coordinates).
	void SetTextInput(bool active, const SDL_Rect &field, bool is_password);

	// Call regularly: receives the keyboard input, follows the device orientation and keeps the screen on.
	void Execute(bool game_is_running);
	bool IsInBackground();

	bool OpenURL(const char *url); // in the browser

	std::string GetDataFolder();
	std::string GetUserFolder();
	std::string GetDownloadsFolder();
	std::string GetHomeFolder(); // of the user, not of the game
	// Call before the environment variable HOME changes: the libraries of the system find their settings there.
	void KeepHomeFolder();
}
