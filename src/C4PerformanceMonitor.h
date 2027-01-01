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

// Writes to the log how smoothly the game runs, and when it stutters

#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <vector>

class C4PerformanceMonitor
{
public:
	// Tags at the start of log messages, used to filter the log
	static constexpr const char *TagSummary = "[PERF]";
	static constexpr const char *TagDrop = "[FPS]";

	void OnFrame();     // a frame was shown
	void OnSec1Timer(); // once per second
	void OnReturn();    // from the background: the time there does not count
	static void LogDevice(); // system data at program start

	// What the main thread is busy with
	enum Section { Other, Simulation, World, Interface, Glass, Output, SectionCount };
	// Measures a section until the end of the block. Time in an inner section only counts there.
	class Timer
	{
	public:
		explicit Timer(Section section);
		~Timer();
		Timer(const Timer &) = delete;
		Timer &operator=(const Timer &) = delete;

	private:
		const Section previous;
	};

private:
	using Clock = std::chrono::steady_clock;

	static constexpr int32_t warmup_seconds{5}; // the first seconds of a game are always uneven

	Section Enter(Section section); // returns the section before
	void ResetTimes();

	static bool IsMeasuring();
	void Interrupt(); // game not running or in the background: measure anew afterwards
	void EndDrop();
	void WriteSummary();

	Clock::time_point last_frame{};
	Section current{Other};
	Clock::time_point section_start{Clock::now()};
	std::array<Clock::duration, SectionCount> section_times{}; // since the last summary
	std::vector<float> frame_times; // since the last summary, in milliseconds
	int32_t frames_this_second{0};
	int32_t seconds{0};        // measured since the last summary
	int32_t warmup{warmup_seconds}; // seconds to wait before drops are looked for
	int32_t min_fps{0};
	int32_t drop_count{0}, stall_count{0};
	float usual_fps{0.0f};     // running average outside of drops
	int32_t drop_seconds{0}, drop_min_fps{0};
	std::clock_t cpu_start{0};
};
