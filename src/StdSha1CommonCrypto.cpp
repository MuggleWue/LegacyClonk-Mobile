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

// SHA-1 calculation using CommonCrypto, which is part of the system on Apple devices.
// So the app does not contain any encryption of its own.

#include <Standard.h>
#include <StdSha1.h>

#include <CommonCrypto/CommonDigest.h>

#include <algorithm>
#include <limits>

static_assert(StdSha1::DigestLength == CC_SHA1_DIGEST_LENGTH);

struct StdSha1::Impl
{
	CC_SHA1_CTX ctx;

	Impl()
	{
		Reset();
	}

	void Update(const void *const buffer, std::size_t len)
	{
		auto data = static_cast<const unsigned char *>(buffer);
		while (len > 0)
		{
			const auto part = static_cast<CC_LONG>(std::min<std::size_t>(len, std::numeric_limits<CC_LONG>::max()));
			CC_SHA1_Update(&ctx, data, part);
			data += part;
			len -= part;
		}
	}

	void GetHash(void *const result)
	{
		CC_SHA1_Final(static_cast<unsigned char *>(result), &ctx);
	}

	void Reset()
	{
		CC_SHA1_Init(&ctx);
	}
};

StdSha1::StdSha1() : impl(new Impl()) {}
StdSha1::~StdSha1() = default;

void StdSha1::Update(const void *const buffer, const std::size_t len) { impl->Update(buffer, len); }
void StdSha1::GetHash(void *const result) { impl->GetHash(result); }
void StdSha1::Reset() { impl->Reset(); }
