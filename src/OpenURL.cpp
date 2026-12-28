/*
 * LegacyClonk
 *
 * Copyright (c) RedWolf Design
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

#include "C4OpenURL.h"

#ifdef USE_SDL_MAINLOOP
#include <SDL.h>
#endif

#ifdef LC_PLATFORM_SAILFISH
#include "C4Sailfish.h"
#endif

// open a weblink in the browser of the system
bool OpenURL(const char *const szURL)
{
#ifdef LC_PLATFORM_SAILFISH
	return C4Sailfish::OpenURL(szURL);
#elif defined(USE_SDL_MAINLOOP)
	return SDL_OpenURL(szURL) == 0;
#else
	return false;
#endif
}
