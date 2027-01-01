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

#pragma once

#ifndef USE_CONSOLE

#include "StdGL.h"

// Used where the framebuffer of the window has drawbacks:
// - iOS: copying from a framebuffer for the glass effects goes through the processor (more than
//   50 ms on an iPad with A12). The texture is read by the graphics chip directly, without a copy.
// - Sailfish OS: the picture has to be turned.
// Belongs to one context, which has to be current for all functions.
class C4PictureBuffer
{
public:
	// How positions on the screen (0 to 1, from the top left; third component 1) become
	// positions in the picture
	struct Placement
	{
		float x[3]{1, 0, 0}, y[3]{0, 1, 0};
	};

	// Whether this device needs it. For tests on a computer: LEGACYCLONK_PICTURE_BUFFER=1
	static bool IsNeeded();

	// Makes the texture the target for everything drawn to the screen
	bool Bind(int newWidth, int newHeight);
	// Draws the texture into the framebuffer of the window
	void Present(GLuint windowFramebuffer, int screenWidth, int screenHeight, const Placement &placement);
	void Clear();

	GLuint GetFramebuffer() const { return framebuffer; }
	// With everything that was drawn so far. May only be read while another framebuffer is bound.
	GLuint GetTexture() const { return color; }

private:
	bool Create();
	bool CreateProgram();

	CStdGLProgram program;
	GLuint framebuffer{0}, color{0}, vertexArray{0};
	int width{0}, height{0};
	bool failed{false};
};

#endif
