/*
 * LegacyClonk
 *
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

/* Conversion of texts between the character sets of the game and Unicode. The iconv of Android only knows Unicode. */

#pragma once

#include <cstddef>

namespace StdIconv
{
struct Converter;
using Handle = const Converter *;

// Like iconv_open, iconv and iconv_close, for CP1252, UTF-8 and UCS-4LE
Handle Open(const char *to, const char *from) noexcept;
std::size_t Convert(Handle handle, const char **in, std::size_t *inSize, char **out, std::size_t *outSize) noexcept;
}

// Android only knows Unicode. On Sailfish OS, the tables of the C library may not be installed.
#if defined(__ANDROID__) || defined(LC_PLATFORM_SAILFISH)
using iconv_t = StdIconv::Handle;
inline iconv_t iconv_open(const char *const to, const char *const from) noexcept { return StdIconv::Open(to, from); }
inline int iconv_close(iconv_t) noexcept { return 0; }
inline std::size_t iconv(const iconv_t handle, char **const in, std::size_t *const inSize, char **const out, std::size_t *const outSize) noexcept
{
	return StdIconv::Convert(handle, const_cast<const char **>(in), inSize, out, outSize);
}
#else
#include <iconv.h>
#endif
