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

#include "C4MobileIOS.h"

#include <cmath>

#import <UIKit/UIKit.h>

#if !__has_feature(objc_arc)
#error "This file needs automatic reference counting"
#endif

namespace
{
UIWindow *GetWindow()
{
	for (UIScene *scene in UIApplication.sharedApplication.connectedScenes)
	{
		if (![scene isKindOfClass:UIWindowScene.class]) continue;
		if (UIWindow *const window = static_cast<UIWindowScene *>(scene).keyWindow) return window;
	}
	return nil;
}
}

UIViewController *C4MobileIOS::GetTopViewController()
{
	UIViewController *controller = GetWindow().rootViewController;
	while (controller.presentedViewController) controller = controller.presentedViewController;
	return controller;
}

float C4MobileIOS::GetSystemDisplayScale()
{
	UIScreen *const screen = GetWindow().windowScene.screen ?: UIScreen.mainScreen;
	return static_cast<float>(screen.nativeScale);
}

C4SafeInsets C4MobileIOS::GetSystemInsets()
{
	UIWindow *const window = GetWindow();
	if (!window) return {};
	const UIEdgeInsets insets = window.safeAreaInsets;
	const CGFloat scale = GetSystemDisplayScale();
	const auto toPixels = [scale](const CGFloat points) { return static_cast<std::int32_t>(std::lround(points * scale)); };
	return {toPixels(insets.left), toPixels(insets.top), toPixels(insets.right), toPixels(insets.bottom)};
}

std::string C4MobileIOS::GetDataFolder()
{
	return [NSBundle.mainBundle.resourcePath stringByAppendingPathComponent:@"game"].fileSystemRepresentation;
}

std::string C4MobileIOS::GetUserFolder()
{
	NSString *const folder = NSSearchPathForDirectoriesInDomains(NSApplicationSupportDirectory, NSUserDomainMask, YES).firstObject;
	return [folder stringByAppendingPathComponent:@"LegacyClonk"].fileSystemRepresentation;
}

// Lets the player choose where to save the file, for example in the Files app
bool C4Mobile::ExportFile(const std::string &source, std::string &target)
{
	target.clear();
	UIViewController *const parent = C4MobileIOS::GetTopViewController();
	NSString *const path = [NSFileManager.defaultManager stringWithFileSystemRepresentation:source.c_str() length:source.size()];
	// The path may be relative to the folder of the game
	NSURL *const url = [NSURL fileURLWithPath:path].absoluteURL;
	if (!parent || ![NSFileManager.defaultManager isReadableFileAtPath:url.path]) return false;
	UIDocumentPickerViewController *const picker = [[UIDocumentPickerViewController alloc] initForExportingURLs:@[url] asCopy:YES];
	[parent presentViewController:picker animated:YES completion:nil];
	return true;
}
