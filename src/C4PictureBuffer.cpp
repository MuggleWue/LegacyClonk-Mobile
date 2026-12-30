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

#include "C4PictureBuffer.h"

#include "C4Log.h"

#include <cstdlib>

#ifndef USE_CONSOLE

namespace
{
// One triangle that covers the screen
constexpr const char *VertexSource = R"(
	uniform vec3 pictureX, pictureY;
	out vec2 position;

	void main()
	{
		vec2 corner = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
		gl_Position = vec4(corner * 2.0 - 1.0, 0.0, 1.0);
		vec3 screen = vec3(corner.x, 1.0 - corner.y, 1.0);
		position = vec2(dot(pictureX, screen), 1.0 - dot(pictureY, screen));
	}
)";

constexpr const char *FragmentSource = R"(
	uniform sampler2D picture;
	in vec2 position;
	out vec4 fragColor;

	void main()
	{
		fragColor = position.y < 0.0 ? vec4(0.0, 0.0, 0.0, 1.0) : vec4(texture(picture, position).rgb, 1.0);
	}
)";
}

bool C4PictureBuffer::IsNeeded()
{
#if defined(LC_PLATFORM_IOS) || defined(LC_PLATFORM_SAILFISH)
	return true;
#else
	static const bool needed{std::getenv("LEGACYCLONK_PICTURE_BUFFER") != nullptr};
	return needed;
#endif
}

bool C4PictureBuffer::CreateProgram()
{
	try
	{
		program.Create(VertexSource, FragmentSource);
	}
	catch (const CStdRenderException &e)
	{
		LogNTr(spdlog::level::err, "Screen shader: {}", e.what());
		return false;
	}
	glGenVertexArrays(1, &vertexArray);
	return true;
}

bool C4PictureBuffer::Create()
{
	if (!program && !CreateProgram()) return false;
	glActiveTexture(GL_TEXTURE0);
	glGenTextures(1, &color);
	glBindTexture(GL_TEXTURE_2D, color);
	glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, width, height);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glBindTexture(GL_TEXTURE_2D, 0);
	glGenFramebuffers(1, &framebuffer);
	glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
	return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

bool C4PictureBuffer::Bind(const int newWidth, const int newHeight)
{
	if (newWidth <= 0 || newHeight <= 0 || failed) return false;
	if (framebuffer && (width != newWidth || height != newHeight)) Clear();
	if (!framebuffer)
	{
		width = newWidth;
		height = newHeight;
		if (!Create())
		{
			LogNTr(spdlog::level::err, "The picture for the screen could not be created.");
			Clear();
			failed = true;
			return false;
		}
	}
	glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
	return true;
}

void C4PictureBuffer::Present(const GLuint windowFramebuffer, const int screenWidth, const int screenHeight, const Placement &placement)
{
	if (!framebuffer) return;
	glBindFramebuffer(GL_FRAMEBUFFER, windowFramebuffer);
	// Everything is drawn anew, so the last picture does not have to be read from the memory
	const GLenum attachment{static_cast<GLenum>(windowFramebuffer ? GL_COLOR_ATTACHMENT0 : GL_COLOR)};
	glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, &attachment);
	glViewport(0, 0, screenWidth, screenHeight);
	glDisable(GL_BLEND);
	glDisable(GL_SCISSOR_TEST);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
	program.Select();
	glUniform1i(program.GetUniform("picture"), 0);
	glUniform3fv(program.GetUniform("pictureX"), 1, placement.x);
	glUniform3fv(program.GetUniform("pictureY"), 1, placement.y);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, color);
	glBindVertexArray(vertexArray);
	glDrawArrays(GL_TRIANGLES, 0, 3);
	glBindVertexArray(0);
	glBindTexture(GL_TEXTURE_2D, 0);
	glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_FALSE);
	glEnable(GL_SCISSOR_TEST);
	glEnable(GL_BLEND);
}

void C4PictureBuffer::Clear()
{
	if (framebuffer) glDeleteFramebuffers(1, &framebuffer);
	if (color) glDeleteTextures(1, &color);
	if (vertexArray) glDeleteVertexArrays(1, &vertexArray);
	program.Clear();
	framebuffer = color = vertexArray = 0;
	width = height = 0;
}

#endif
