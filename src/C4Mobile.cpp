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

#include "C4Mobile.h"

#ifndef USE_CONSOLE
#include <SDL.h>
#endif

#ifdef LC_PLATFORM_ANDROID
#include <SDL_system.h>
#include <jni.h>
#endif

#include "StdFile.h"

#include <array>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <string_view>

namespace
{
C4SafeInsets SafeInsets;
bool TouchInput{true};
const void *TextInputOwner{nullptr};

// For tests on a computer: LEGACYCLONK_SAFE_INSETS=left,top,right,bottom in pixels
C4SafeInsets GetPixelInsets()
{
	std::array<std::int32_t, 4> values{};
	if (const char *const setting{std::getenv("LEGACYCLONK_SAFE_INSETS")})
	{
		const std::string_view text{setting};
		const char *pos{text.data()}, *const end{text.data() + text.size()};
		for (auto &value : values)
		{
			const auto result = std::from_chars(pos, end, value);
			if (result.ec != std::errc{} || result.ptr == end) break;
			pos = result.ptr + 1;
		}
	}
	return {values[0], values[1], values[2], values[3]};
}
}

float C4Mobile::GetDisplayScale()
{
	if (const char *const setting{std::getenv("LEGACYCLONK_DISPLAY_SCALE")})
	{
		if (const float scale{std::strtof(setting, nullptr)}; scale > 0.0f) return scale;
	}
	return 1.0f;
}

const C4SafeInsets &C4Mobile::GetSafeInsets()
{
	return SafeInsets;
}

void C4Mobile::UpdateDisplay(const float scale)
{
	const C4SafeInsets pixels{GetPixelInsets()};
	const auto toLogical = [scale](const std::int32_t value) { return static_cast<std::int32_t>(std::ceil(value / scale - 0.001f)); };
	SafeInsets = {toLogical(pixels.Left), toLogical(pixels.Top), toLogical(pixels.Right), toLogical(pixels.Bottom)};
}

bool C4Mobile::IsTouchInput()
{
	return TouchInput || IsTouchSimulated();
}

bool C4Mobile::IsTouchSimulated()
{
	static const bool simulateTouch{std::getenv("LEGACYCLONK_TOUCH") != nullptr};
	return simulateTouch;
}

void C4Mobile::BeginTextInput(const void *const owner)
{
	TextInputOwner = owner;
#ifndef USE_CONSOLE
	SDL_StartTextInput();
#endif
}

void C4Mobile::EndTextInput(const void *const owner)
{
	if (!owner || TextInputOwner != owner) return;
	TextInputOwner = nullptr;
#ifndef USE_CONSOLE
	SDL_StopTextInput();
#endif
}

bool C4Mobile::IsDisplayHidden()
{
	static const bool hidden{std::getenv("LEGACYCLONK_HIDE_DISPLAY") != nullptr};
	return hidden;
}

void C4Mobile::SetTouchInput(const bool touch)
{
	TouchInput = touch;
}

#ifdef LC_PLATFORM_ANDROID
namespace
{
// Calls a method of the activity that takes a path
template<typename Function>
void CallActivity(const char *const name, const char *const signature, const std::string &path, const Function &call)
{
	auto *const env = static_cast<JNIEnv *>(SDL_AndroidGetJNIEnv());
	const auto activity = static_cast<jobject>(SDL_AndroidGetActivity());
	if (!env || !activity) return;
	const jclass clazz{env->GetObjectClass(activity)};
	if (const jmethodID method{env->GetMethodID(clazz, name, signature)})
	{
		const jstring argument{env->NewStringUTF(path.c_str())};
		call(*env, activity, method, argument);
		env->DeleteLocalRef(argument);
	}
	if (env->ExceptionCheck()) env->ExceptionClear();
	env->DeleteLocalRef(clazz);
	env->DeleteLocalRef(activity);
}
}

void C4Mobile::SetActiveLogPath(const std::string &path)
{
	CallActivity("setActiveLogPath", "(Ljava/lang/String;)V", path, [](JNIEnv &env, const jobject activity, const jmethodID method, const jstring argument)
	{
		env.CallVoidMethod(activity, method, argument);
	});
}

bool C4Mobile::ExportFile(const std::string &source, std::string &target)
{
	target.clear();
	bool result{false};
	CallActivity("exportLogFile", "(Ljava/lang/String;)Z", source, [&result](JNIEnv &env, const jobject activity, const jmethodID method, const jstring argument)
	{
		result = env.CallBooleanMethod(activity, method, argument) && !env.ExceptionCheck();
	});
	return result;
}
#else
void C4Mobile::SetActiveLogPath(const std::string &) {}

#ifndef LC_PLATFORM_IOS // see C4MobileIOS.mm
bool C4Mobile::ExportFile(const std::string &source, std::string &target)
{
	std::string name{GetFilename(source.c_str())};
	name = name.substr(0, name.rfind(".log")) + "-export.log";
	target = name;
	// Other apps cannot see the folder of the app.
	if (const char *const home{std::getenv("HOME")})
	{
		if (const std::string downloads{std::string{home} + "/Downloads"}; DirectoryExists(downloads.c_str())) target = downloads + "/" + name;
	}
	return CopyItem(source.c_str(), target.c_str());
}
#endif
#endif
