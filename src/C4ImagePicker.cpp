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

#include "C4ImagePicker.h"

#if defined(LC_PLATFORM_IOS)

// See C4ImagePickerIOS.mm

#elif defined(LC_PLATFORM_ANDROID)

#include <SDL_system.h>

#include <jni.h>

// The work is done by PicturePicker.kt.
namespace
{
	bool is_active = false;

	// Calls a method of MainActivity without arguments.
	template <typename Function> bool CallActivity(const char *name, const char *signature, Function call)
	{
		JNIEnv *env = static_cast<JNIEnv *>(SDL_AndroidGetJNIEnv());
		jobject activity = static_cast<jobject>(SDL_AndroidGetActivity());
		if (!env || !activity) return false;
		jclass clazz = env->GetObjectClass(activity);
		jmethodID method = clazz ? env->GetMethodID(clazz, name, signature) : nullptr;
		if (method) call(env, activity, method);
		const bool failed = !method || env->ExceptionCheck();
		if (env->ExceptionCheck()) env->ExceptionClear();
		if (clazz) env->DeleteLocalRef(clazz);
		env->DeleteLocalRef(activity);
		return !failed;
	}
}

void C4ImagePicker::Start()
{
	// If this fails, Poll fails, too.
	CallActivity("pickPicture", "()V", [](JNIEnv *env, jobject activity, jmethodID method) { env->CallVoidMethod(activity, method); });
	is_active = true;
}

C4ImagePicker::State C4ImagePicker::Poll(std::string &path)
{
	if (!is_active) return State::Idle;
	// null: not finished, empty: canceled, "!": failed, otherwise the path
	std::string result;
	bool finished = false;
	const bool success = CallActivity("pickedPicture", "()Ljava/lang/String;", [&](JNIEnv *env, jobject activity, jmethodID method)
	{
		jstring string = static_cast<jstring>(env->CallObjectMethod(activity, method));
		if (!string || env->ExceptionCheck()) return;
		if (const char *chars = env->GetStringUTFChars(string, nullptr))
		{
			result = chars;
			env->ReleaseStringUTFChars(string, chars);
		}
		env->DeleteLocalRef(string);
		finished = true;
	});
	if (success && !finished) return State::Pending;
	is_active = false;
	if (!success || result == "!") return State::Failed;
	if (result.empty()) return State::Canceled;
	path = result;
	return State::Chosen;
}

void C4ImagePicker::Cancel()
{
	is_active = false;
}

bool C4ImagePicker::IsAvailable()
{
	return true;
}

#else

bool C4ImagePicker::IsAvailable() { return false; }
void C4ImagePicker::Start() {}
C4ImagePicker::State C4ImagePicker::Poll(std::string &) { return State::Idle; }
void C4ImagePicker::Cancel() {}

#endif
