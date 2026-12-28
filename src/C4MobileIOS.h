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

#include <string>

#ifdef __OBJC__
#import <UIKit/UIKit.h>
#endif

// System functions of the iPhone and iPad app; windows and events are handled by SDL
namespace C4MobileIOS
{
float GetSystemDisplayScale();
C4SafeInsets GetSystemInsets();
std::string GetDataFolder();
std::string GetUserFolder();

#ifdef __OBJC__
// The one that is visible, to show pages of the system
UIViewController *GetTopViewController();
#endif
}
