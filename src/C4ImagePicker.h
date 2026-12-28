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

#include <string>

// Lets the player choose one of their own pictures with the photo picker of Android, iPhone and iPad.
// The app sees nothing but the chosen picture and needs no permission.
// The result arrives later: call Poll in the main thread until it is no longer Pending.
namespace C4ImagePicker
{
	enum class State
	{
		Idle,     // nothing was asked for, or the result has been fetched
		Pending,  // the player is still choosing, or the picture is being prepared
		Chosen,
		Canceled,
		Failed    // the picture cannot be read
	};

	// Whether the system has a photo picker for this app. Otherwise, C4PortraitSelDlg lists the pictures.
	bool IsAvailable();
	void Start();
	// If the state is Chosen, path is a PNG file that the caller deletes.
	State Poll(std::string &path);
	void Cancel(); // ignore the result
}
