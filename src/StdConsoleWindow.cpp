/*
 * LegacyClonk
 *
 * Copyright (c) 2017-2026, The LegacyClonk Team and contributors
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

/* Window interface of the dedicated server, which has no window */

#include <Standard.h>
#include <StdWindow.h>

CStdWindow::~CStdWindow()
{
	Clear();
}

bool CStdWindow::Init(CStdApp *, const char *, const C4Rect &, CStdWindow *)
{
	return true;
}

void CStdWindow::Clear() {}

bool CStdWindow::GetSize(C4Rect &rect)
{
	rect = {0, 0, 0, 0};
	return true;
}

void CStdWindow::SetSize(unsigned int, unsigned int) {}
void CStdWindow::SetTitle(const char *) {}
void CStdWindow::FlashWindow() {}
void CStdWindow::SetDisplayMode(DisplayMode) {}
void CStdWindow::SetProgress(uint32_t) {}
