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

#pragma once

#include <bit>
#include <coroutine>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <utility>
#include <unordered_map>

#include <mutex>
#include <queue>
#include <semaphore>
#include <thread>
#include <vector>

class C4ThreadPool
{
private:
	using Callback = std::function<void()>;

public:
	C4ThreadPool() = default;
	C4ThreadPool(std::uint32_t minimum, std::uint32_t maximum);
	~C4ThreadPool();

	C4ThreadPool(const C4ThreadPool &) = delete;
	C4ThreadPool &operator=(const C4ThreadPool &) = delete;

	C4ThreadPool(C4ThreadPool &&) = delete;
	C4ThreadPool &operator=(C4ThreadPool &&) = delete;

public:
	template<typename T>
	void SubmitCallback(T &&callback)
	{
		{
			const std::lock_guard lock{callbackMutex};
			callbacks.push(std::move(callback));
		}

		availableCallbacks.release();
	}

	auto operator co_await() & noexcept
	{
		struct Awaiter
		{
			C4ThreadPool &ThreadPool;

			constexpr bool await_ready() const noexcept
			{
				return false;
			}

			void await_suspend(const std::coroutine_handle<> handle) const noexcept
			{
				ThreadPool.SubmitCallback(handle);
			}

			constexpr void await_resume() const noexcept
			{
			}
		};

		return Awaiter{*this};
	}

private:
	void ThreadProc();

public:
	static inline std::shared_ptr<C4ThreadPool> Global{};

private:
	std::vector<std::thread> threads;
	std::atomic_bool quit{false};
	std::queue<Callback> callbacks;
	std::counting_semaphore<> availableCallbacks{0};
	std::mutex callbackMutex;
};
