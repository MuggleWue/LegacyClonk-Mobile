/*
 * LegacyClonk
 *
 * Copyright (c) 2023-2024, The LegacyClonk Team and contributors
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

#include "C4Thread.h"

#include <pthread.h>

#include <string>

void C4Thread::SetCurrentThreadName(const std::string_view name)
{
#if defined(__linux__)
	pthread_setname_np(pthread_self(), std::string{name, 0, 15}.c_str());
#elif defined(__APPLE__)
	pthread_setname_np(std::string{name}.c_str());
#endif
}
