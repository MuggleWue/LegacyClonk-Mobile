/*
 * LegacyClonk
 *
 * Copyright (c) RedWolf Design
 * Copyright (c) 2001, Sven2
 * Copyright (c) 2017-2024, The LegacyClonk Team and contributors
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

/* glx conversion by Guenther, 2005 */

/* OpenGL implementation of NewGfx, the context */

#include <Standard.h>
#include "StdApp.h"
#include <StdGL.h>
#include <C4Log.h>
#include "C4Rect.h"
#include <C4Surface.h>
#include <StdWindow.h>

#include "C4Config.h"

#ifndef USE_CONSOLE

void CStdGLCtx::Deselect(bool secondary)
{
	if (pGL && pGL->pCurrCtx == this)
	{
		DoDeselect();
		pGL->pCurrCtx = nullptr;
	}
	else if (secondary)
	{
		DoDeselect();
	}
}

void CStdGLCtx::Finish()
{
	glFinish();
}

#if defined(USE_SDL_MAINLOOP)

#include <stdexcept>
#include <string>

CStdGLCtx::CStdGLCtx() : pWindow{}, ctx{}, cx{}, cy{} {}

void CStdGLCtx::Clear()
{
	Deselect();
	if (ctx)
	{
		SDL_GL_DeleteContext(ctx);
		ctx = nullptr;
	}
	pWindow = nullptr;
	cx = cy = 0;
}

bool CStdGLCtx::Init(CStdWindow *pWindow, CStdApp *)
{
	// safety
	if (!pGL) return false;
	ctx = SDL_GL_CreateContext(pWindow->sdlWindow);
	if (!ctx)
	{
		pGL->logger->error("Unable to create context: {}", SDL_GetError());
		return false;
	}
	// store window
	this->pWindow = pWindow;

	if (this == &pGL->MainCtx)
	{
		// No luck at all?
		if (!Select(true))
		{
			pGL->logger->error("Unable to select context");
			return false;
		}
		// init extensions
		GLenum err = glewInit();
		if (GLEW_OK != err)
		{
			// Problem: glewInit failed, something is seriously wrong.
			pGL->logger->error(reinterpret_cast<const char *>(glewGetErrorString(err)));
		}
	}
	return true;
}

bool CStdGLCtx::Select(bool verbose, bool selectOnly)
{
	SDL_GL_MakeCurrent(this->pWindow->sdlWindow, ctx);
	if (!selectOnly)
	{
		pGL->pCurrCtx = this;
		// update size FIXME: Don't call this every frame
		UpdateSize();
		// assign size
		pGL->lpPrimary->Wdt = cx; pGL->lpPrimary->Hgt = cy;
		// set some default states
		glDisable(GL_DEPTH_TEST);
		glShadeModel(GL_FLAT);
		glDisable(GL_ALPHA_TEST);
		glDisable(GL_CULL_FACE);
		glEnable(GL_BLEND);
		// update clipper - might have been done by UpdateSize
		// however, the wrong size might have been assumed
		if (!pGL->UpdateClipper())
		{
			if (verbose) pGL->logger->error("UpdateClipper failed");
			return false;
		}
	}
	// success
	return true;
}

void CStdGLCtx::DoDeselect()
{
	if (SDL_GL_MakeCurrent(this->pWindow->sdlWindow, nullptr) != 0)
	{
		throw std::runtime_error{std::string{"SDL_GL_MakeCurrent failed: "} + SDL_GetError()};
	}
}

bool CStdGLCtx::UpdateSize()
{
	// safety
	if (!pWindow) return false;
	// get size
	C4Rect rc;
	if (!pWindow->GetSize(rc)) return false;
	const auto scale = pGL->pApp->GetScale();
	int width = static_cast<int32_t>(ceilf(rc.Wdt / scale)), height = static_cast<int32_t>(ceilf(rc.Hgt / scale));
	// assign if different
	if (cx != width || cy != height)
	{
		cx = width; cy = height;
		if (pGL) pGL->UpdateClipper();
	}
	// success
	return true;
}

bool CStdGLCtx::PageFlip()
{
	// flush GL buffer
	glFlush();
	if (!pWindow) return false;
	SDL_GL_SwapWindow(this->pWindow->sdlWindow);
	return true;
}

bool CStdGL::ApplyGammaRampToMonitor(CGammaControl &ramp, bool fForce)
{
	assert(ramp.size == 256);
	return SDL_SetWindowGammaRamp(MainCtx.pWindow->sdlWindow, ramp.red, ramp.green, ramp.blue) == 0;
}

bool CStdGL::SaveDefaultGammaRampToMonitor(CStdWindow *pWindow)
{
	assert(DefRamp.size == 256);
	return SDL_GetWindowGammaRamp(MainCtx.pWindow->sdlWindow, DefRamp.red, DefRamp.green, DefRamp.blue) == 0;
}

#endif // USE_SDL_MAINLOOP

#endif
