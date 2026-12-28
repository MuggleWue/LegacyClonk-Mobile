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
#elif defined(LC_PLATFORM_IOS)
#include "C4MobileIOS.h"
#elif defined(LC_PLATFORM_SAILFISH)
#include "C4Sailfish.h"
#endif

#include "StdFile.h"

#include <array>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <string_view>
#include <utility>

namespace
{
C4SafeInsets SafeInsets;
float DisplayScale{0.0f};
float PixelScale{1.0f}; // pixels per logical unit
bool TouchInput{true};
const void *TextInputOwner{nullptr};
std::string FolderError;

#ifdef LC_PLATFORM_ANDROID
// Calls call(env, activity, class) for the activity of the app
template<typename Function>
void CallActivity(const Function &call)
{
	auto *const env = static_cast<JNIEnv *>(SDL_AndroidGetJNIEnv());
	const auto activity = static_cast<jobject>(SDL_AndroidGetActivity());
	if (!env || !activity) return;
	const jclass clazz{env->GetObjectClass(activity)};
	call(*env, activity, clazz);
	if (env->ExceptionCheck()) env->ExceptionClear();
	env->DeleteLocalRef(clazz);
	env->DeleteLocalRef(activity);
}

float GetSystemDisplayScale()
{
	float result{0.0f};
	CallActivity([&result](JNIEnv &env, const jobject activity, const jclass clazz)
	{
		if (const jmethodID method{env.GetMethodID(clazz, "getDisplayScale", "()F")})
			result = env.CallFloatMethod(activity, method);
	});
	return result;
}

C4SafeInsets GetSystemInsets()
{
	C4SafeInsets result;
	CallActivity([&result](JNIEnv &env, const jobject activity, const jclass clazz)
	{
		const jmethodID method{env.GetMethodID(clazz, "getSafeInsets", "()[I")};
		if (!method) return;
		const auto insets = static_cast<jintArray>(env.CallObjectMethod(activity, method));
		if (!insets || env.ExceptionCheck()) return;
		std::array<jint, 4> values{};
		if (env.GetArrayLength(insets) == values.size())
		{
			env.GetIntArrayRegion(insets, 0, values.size(), values.data());
			result = {values[0], values[1], values[2], values[3]};
		}
		env.DeleteLocalRef(insets);
	});
	return result;
}

// See GameData.kt
std::string GetDataFolder() { return std::string{SDL_AndroidGetInternalStoragePath()} + "/game"; }
std::string GetUserFolder() { return std::string{SDL_AndroidGetInternalStoragePath()} + "/user"; }
#elif defined(LC_PLATFORM_IOS)
using C4MobileIOS::GetSystemDisplayScale;
using C4MobileIOS::GetSystemInsets;
using C4MobileIOS::GetDataFolder;
using C4MobileIOS::GetUserFolder;
#elif defined(LC_PLATFORM_SAILFISH)
float GetSystemDisplayScale() { return C4Sailfish::GetDisplayScale(); }
C4SafeInsets GetSystemInsets() { return C4Sailfish::GetSafeInsets(); }
std::string GetDataFolder() { return C4Sailfish::GetDataFolder(); }
std::string GetUserFolder() { return C4Sailfish::GetUserFolder(); }
#else
float GetSystemDisplayScale() { return 1.0f; }
C4SafeInsets GetSystemInsets() { return {}; }
#endif

// For tests on a computer: LEGACYCLONK_SAFE_INSETS=left,top,right,bottom in pixels
C4SafeInsets GetPixelInsets()
{
	const char *const setting{std::getenv("LEGACYCLONK_SAFE_INSETS")};
	if (!setting) return GetSystemInsets();
	std::array<std::int32_t, 4> values{};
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
	if (DisplayScale == 0.0f) UpdateDisplayScale();
	return DisplayScale;
}

bool C4Mobile::UpdateDisplayScale()
{
	float scale{0.0f};
	if (const char *const setting{std::getenv("LEGACYCLONK_DISPLAY_SCALE")})
		scale = std::strtof(setting, nullptr);
	else
		scale = GetSystemDisplayScale();
	if (!(scale > 0.0f)) scale = DisplayScale > 0.0f ? DisplayScale : 1.0f;
	return std::exchange(DisplayScale, scale) != scale;
}

bool C4Mobile::PrepareFolders()
{
#if defined(LC_PLATFORM_ANDROID) || defined(LC_PLATFORM_IOS) || defined(LC_PLATFORM_SAILFISH)
	namespace fs = std::filesystem;
	try
	{
#ifdef LC_PLATFORM_SAILFISH
		C4Sailfish::KeepHomeFolder();
#endif
		const fs::path data{GetDataFolder()}, user{GetUserFolder()};
		fs::create_directories(user);
		// Whatever is left here from the last time is of no use
		fs::remove_all(user / "Temp");
		fs::create_directories(user / "Temp");
		// Links to files that a former version of the app contained, or to its former place
		for (const auto &entry : fs::directory_iterator{user})
		{
			if (entry.is_symlink()) fs::remove(entry.path());
		}
		for (const auto &entry : fs::directory_iterator{data})
		{
			const fs::path link{user / entry.path().filename()};
			fs::remove_all(link);
			fs::create_symlink(entry.path(), link);
		}
		fs::current_path(user);
		setenv("HOME", user.c_str(), 1);
	}
	catch (const fs::filesystem_error &e)
	{
		FolderError = std::string{"Cannot prepare the folders: "} + e.what();
		return false;
	}
#endif
	return true;
}

const std::string &C4Mobile::GetFolderError()
{
	return FolderError;
}

const C4SafeInsets &C4Mobile::GetSafeInsets()
{
	return SafeInsets;
}

void C4Mobile::UpdateDisplay(const float scale)
{
	PixelScale = scale;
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

void C4Mobile::BeginTextInput(const void *const owner, [[maybe_unused]] const C4Rect &field, [[maybe_unused]] const bool password)
{
	TextInputOwner = owner;
#ifndef USE_CONSOLE
	const auto toPixels = [](const std::int32_t value) { return static_cast<int>(value * PixelScale); };
	SDL_Rect rect{toPixels(field.x), toPixels(field.y), toPixels(field.Wdt), toPixels(field.Hgt)};
#ifdef LC_PLATFORM_SAILFISH
	C4Sailfish::SetTextInput(true, rect, password);
#else
	// SDL moves the picture up if the keyboard would cover the text field. It counts in points.
	if (SDL_Window *const window{SDL_GL_GetCurrentWindow()})
	{
		int width, drawableWidth;
		SDL_GetWindowSize(window, &width, nullptr);
		SDL_GL_GetDrawableSize(window, &drawableWidth, nullptr);
		if (width > 0 && drawableWidth > 0)
		{
			for (int *const value : {&rect.x, &rect.y, &rect.w, &rect.h}) *value = *value * width / drawableWidth;
		}
	}
	SDL_SetTextInputRect(&rect);
#endif
	SDL_StartTextInput();
#ifdef LC_PLATFORM_ANDROID
	CallActivity([](JNIEnv &env, const jobject activity, const jclass clazz)
	{
		if (const jmethodID method{env.GetMethodID(clazz, "ensureKeyboard", "()V")}) env.CallVoidMethod(activity, method);
	});
#endif
#endif
}

void C4Mobile::EndTextInput(const void *const owner)
{
	if (!owner || TextInputOwner != owner) return;
	TextInputOwner = nullptr;
#ifndef USE_CONSOLE
#ifdef LC_PLATFORM_SAILFISH
	C4Sailfish::SetTextInput(false, {}, false);
#endif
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
extern "C" JNIEXPORT void JNICALL Java_io_github_mugglewue_legacyclonk_MainActivity_onDisplayChanged(JNIEnv *, jobject)
{
	SDL_Event event{};
	event.type = SDL_USEREVENT;
	event.user.code = C4Mobile::DisplayChanged;
	SDL_PushEvent(&event);
}

void C4Mobile::SetActiveLogPath(const std::string &path)
{
	CallActivity([&path](JNIEnv &env, const jobject activity, const jclass clazz)
	{
		const jmethodID method{env.GetMethodID(clazz, "setActiveLogPath", "(Ljava/lang/String;)V")};
		if (!method) return;
		const jstring argument{env.NewStringUTF(path.c_str())};
		env.CallVoidMethod(activity, method, argument);
		env.DeleteLocalRef(argument);
	});
}

bool C4Mobile::ExportFile(const std::string &source, std::string &target)
{
	target.clear();
	bool result{false};
	CallActivity([&](JNIEnv &env, const jobject activity, const jclass clazz)
	{
		const jmethodID method{env.GetMethodID(clazz, "exportLogFile", "(Ljava/lang/String;)Z")};
		if (!method) return;
		const jstring argument{env.NewStringUTF(source.c_str())};
		result = env.CallBooleanMethod(activity, method, argument) && !env.ExceptionCheck();
		env.DeleteLocalRef(argument);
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
#ifdef LC_PLATFORM_SAILFISH
	const std::string downloads{C4Sailfish::GetDownloadsFolder()};
#else
	const char *const home{std::getenv("HOME")};
	const std::string downloads{std::string{home ? home : ""} + "/Downloads"};
#endif
	if (DirectoryExists(downloads.c_str())) target = downloads + "/" + name;
	return CopyItem(source.c_str(), target.c_str());
}
#endif
#endif
