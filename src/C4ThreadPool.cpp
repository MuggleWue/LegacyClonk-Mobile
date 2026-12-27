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

#include "C4ThreadPool.h"

C4ThreadPool::C4ThreadPool(const std::uint32_t minimum, const std::uint32_t maximum)
{
	threads.reserve(maximum);

	for (std::size_t i{0}; i < maximum; ++i)
	{
		threads.emplace_back(std::thread{&C4ThreadPool::ThreadProc, this});
	}
}

C4ThreadPool::~C4ThreadPool()
{
	quit.store(true, std::memory_order_release);
	availableCallbacks.release(threads.size());

	for (auto &thread : threads)
	{
		if (thread.joinable())
		{
			thread.join();
		}
	}
}

void C4ThreadPool::ThreadProc()
{
	for (;;)
	{
		availableCallbacks.acquire();
		if (quit.load(std::memory_order_acquire))
		{
			return;
		}

		Callback callback;
		{
			std::lock_guard lock{callbackMutex};
			callback = std::move(callbacks.front());
			callbacks.pop();
		}

		callback();
	}
}
