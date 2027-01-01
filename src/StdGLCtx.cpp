/*
 * LegacyClonk
 *
 * Copyright (c) RedWolf Design
 * Copyright (c) 2001, Sven2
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

/* OpenGL ES contexts in SDL windows */

#include "C4Config.h"
#include "C4PictureBuffer.h"
#include "C4Rect.h"
#ifdef LC_PLATFORM_SAILFISH
#include "C4Sailfish.h"
#endif
#include "C4Surface.h"
#include "Standard.h"
#include "StdApp.h"
#include "StdGL.h"
#include "StdWindow.h"

#ifndef USE_CONSOLE

#include <cmath>
#include <stdexcept>
#include <string>

CStdGLCtx::CStdGLCtx() : pWindow{}, ctx{}, cx{}, cy{} {}

CStdGLCtx::~CStdGLCtx()
{
	Clear();
}

void CStdGLCtx::Deselect(const bool secondary)
{
	if (pGL && pGL->pCurrCtx == this)
	{
		pGL->Flush();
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

void CStdGLCtx::Clear()
{
	if (ctx && picture && pWindow && SDL_GL_MakeCurrent(pWindow->sdlWindow, ctx) == 0) picture->Clear();
	picture.reset();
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
	pGL->Flush();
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
		// The screen has a framebuffer of its own on iOS
		GLint framebuffer{0};
		glGetIntegerv(GL_FRAMEBUFFER_BINDING, &framebuffer);
		windowFramebuffer = pGL->screenFramebuffer = framebuffer;
		if (C4PictureBuffer::IsNeeded()) picture = std::make_unique<C4PictureBuffer>();

		const auto info = [](const GLenum name)
		{
			const auto *const text = reinterpret_cast<const char *>(glGetString(name));
			return text ? text : "unknown";
		};
		pGL->logger->info("{} on {} ({})", info(GL_VERSION), info(GL_RENDERER), info(GL_VENDOR));

		// No luck at all?
		if (!Select(true))
		{
			pGL->logger->error("Unable to select context");
			return false;
		}
	}
	return true;
}

bool CStdGLCtx::Select(const bool verbose, const bool selectOnly)
{
	if (SDL_GL_MakeCurrent(this->pWindow->sdlWindow, ctx) != 0)
	{
		if (verbose) pGL->logger->error("SDL_GL_MakeCurrent failed: {}", SDL_GetError());
		return false;
	}
	if (!selectOnly)
	{
		pGL->pCurrCtx = this;
		UpdateSize();
		// set some default states
		glDisable(GL_DEPTH_TEST);
		glDisable(GL_CULL_FACE);
		glDisable(GL_DITHER);
		glEnable(GL_BLEND);
		glEnable(GL_SCISSOR_TEST);
		// The window must not become transparent
		glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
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
	cx = static_cast<int32_t>(std::ceil(rc.Wdt / scale));
	cy = static_cast<int32_t>(std::ceil(rc.Hgt / scale));

	pGL->screenWidth = rc.Wdt;
	pGL->screenHeight = rc.Hgt;
	pGL->lpPrimary->Wdt = cx;
	pGL->lpPrimary->Hgt = cy;
	SelectScreen();
	// Set the scissor box in any case, as it depends on the height
	pGL->clipPixels = {-1, -1, 0, 0};
	pGL->UpdateClipper();
	// success
	return true;
}

bool CStdGLCtx::PageFlip()
{
	if (!pWindow) return false;
	if (picture && picture->GetFramebuffer())
	{
		int width, height;
		SDL_GL_GetDrawableSize(pWindow->sdlWindow, &width, &height);
#ifdef LC_PLATFORM_SAILFISH
		const C4PictureBuffer::Placement placement{C4Sailfish::PlacePicture()};
#else
		const C4PictureBuffer::Placement placement;
#endif
		picture->Present(windowFramebuffer, width, height, placement);
	}
	SDL_GL_SwapWindow(this->pWindow->sdlWindow);
	if (picture) SelectScreen();
	return true;
}

void CStdGLCtx::SelectScreen()
{
	if (picture)
	{
		const bool bound{picture->Bind(pGL->screenWidth, pGL->screenHeight)};
		if (!bound) glBindFramebuffer(GL_FRAMEBUFFER, windowFramebuffer);
		pGL->screenFramebuffer = bound ? picture->GetFramebuffer() : windowFramebuffer;
		pGL->screenTexture = bound ? picture->GetTexture() : 0;
	}
	glViewport(0, 0, pGL->screenWidth, pGL->screenHeight);
}

#endif
