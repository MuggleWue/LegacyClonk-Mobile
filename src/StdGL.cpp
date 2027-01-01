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

/* OpenGL ES 3.0 implementation of NewGfx */

#include "C4Config.h"
#include "C4Glass.h"
#include "C4Log.h"
#include "C4SharpGraphics.h"
#include "C4SharpLandscape.h"
#include "C4Surface.h"
#include "Standard.h"
#include "StdApp.h"
#include "StdGL.h"
#include "StdWindow.h"

#ifndef USE_CONSOLE

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace
{
	// The index buffer uses 16 bits
	constexpr std::size_t MaxQuads{65536 / 4};

	constexpr GLuint UnitTexture{0};
	constexpr GLuint UnitMask{1};
	constexpr GLuint UnitLiquid{2};
	constexpr GLuint UnitGamma{3};
	// Without sampler objects
	constexpr GLuint UnitCells{4};
	constexpr GLuint UnitTable{5};
	constexpr GLuint UnitMaterials{6};

	constexpr const char *VertexSource = R"(
		layout(location = 0) in vec3 position;
		layout(location = 1) in vec3 texturePosition;
		layout(location = 2) in vec4 color;
		layout(location = 3) in vec4 mode;

		uniform vec4 view; // scale and offset

		out vec3 vTexture;
		out vec4 vColor;
		flat out int vMode;

		void main()
		{
			gl_Position = vec4(position.xy * view.xy + view.zw * position.z, 0.0, position.z);
			vTexture = texturePosition;
			vColor = color.bgra; // is 0xAARRGGBB in memory
			vMode = int(mode.x + 0.5);
		}
	)";

	constexpr const char *FragmentHeader = R"(
		in vec3 vTexture;
		in vec4 vColor;
		flat in int vMode;

		uniform sampler2D textureSampler;
		uniform sampler2D gammaSampler;
		uniform bool useGamma;

		out vec4 fragColor;

		// Enlarged pictures keep even, sharp pixels; only the edge between two pixels is smoothed.
		// This is a plain linear filter for pictures that are not enlarged.
		vec2 sharpPosition(vec2 size, vec2 position, float softness)
		{
			vec2 pixel = position * size;
			vec2 width = clamp(fwidth(pixel), vec2(softness), vec2(1.0));
			vec2 edge = floor(pixel + 0.5);
			pixel = edge + clamp((pixel - edge) / width, -0.5, 0.5);
			return pixel / size;
		}

		// No function: some drivers do not know the size of a sampler that was passed as a parameter.
		#define sharpTexture(source, position, softness) \
			texture(source, sharpPosition(vec2(textureSize(source, 0)), position, softness))

		vec3 applyGamma(vec3 c)
		{
			if (!useGamma) return c;
			ivec3 index = ivec3(clamp(c, 0.0, 1.0) * 255.0 + 0.5);
			return vec3(
				texelFetch(gammaSampler, ivec2(index.r, 0), 0).r,
				texelFetch(gammaSampler, ivec2(index.g, 0), 0).g,
				texelFetch(gammaSampler, ivec2(index.b, 0), 0).b);
		}
	)";

	// Alpha is inverted everywhere: 0 is opaque
	constexpr const char *SpriteFragmentSource = R"(
		void main()
		{
			vec4 c = vColor;
			if (vMode != 2)
			{
				vec4 pixel = sharpTexture(textureSampler, vTexture.xy / vTexture.z, 0.7);
				if (vMode == 1)
				{
					c = vec4(clamp((pixel.rgb + vColor.rgb) * 2.0 - 1.0, 0.0, 1.0), pixel.a);
				}
				else
				{
					c = vec4(pixel.rgb * vColor.rgb, min(pixel.a + vColor.a, 1.0));
				}
			}
			fragColor = vec4(applyGamma(c.rgb), c.a);
		}
	)";

	constexpr const char *LandscapeFragmentSource = R"(
		uniform sampler2D maskSampler;
		uniform sampler2D liquidSampler;
		uniform vec4 modulation;
		uniform float liquidScale; // 0 without animation

		// See C4SharpLandscape
		uniform bool detailed;
		uniform vec2 origin; // of the texture in the landscape
		uniform sampler2D cellSampler; // material and light of each pixel
		uniform highp usampler2D tableSampler; // properties of the materials
		uniform highp sampler2DArray materialSampler;

		ivec2 getCell(ivec2 position, ivec2 last)
		{
			return ivec2(texelFetch(cellSampler, clamp(position, ivec2(0), last), 0).rg * 255.0 + 0.5);
		}

		vec4 getMaterial(int material, float light, vec2 position, vec2 dx, vec2 dy)
		{
			vec4 color = vec4(texelFetch(tableSampler, ivec2(material, 0), 0)) / 255.0;
			ivec4 info = ivec4(texelFetch(tableSampler, ivec2(material, 1), 0));
			ivec4 width = ivec4(texelFetch(tableSampler, ivec2(material, 2), 0));
			ivec4 height = ivec4(texelFetch(tableSampler, ivec2(material, 3), 0));
			// The same as CPattern::PatternClr
			if (info.r > 0)
			{
				vec2 size = vec2(width.r + width.g * 256, height.r + height.g * 256);
				vec4 pixel = textureGrad(materialSampler, vec3(position / size, float(info.r - 1)), dx / size, dy / size);
				if ((info.a & 1) != 0) pixel.rgb = pixel.bbb;
				color = min(vec4(color.rgb * pixel.rgb * 2.0, color.a + pixel.a), 1.0);
			}
			if (info.g > 0)
			{
				vec2 size = vec2(width.b + width.a * 256, height.b + height.a * 256);
				vec4 pixel = textureGrad(materialSampler, vec3(position / size, float(info.g - 1)), dx / size, dy / size);
				if ((info.a & 2) != 0) pixel.rgb = pixel.bbb;
				color = min(vec4(color.rgb * pixel.rgb * 2.0, color.a + pixel.a), 1.0);
			}
			color.rgb = clamp(color.rgb + light / 255.0, 0.0, 1.0);
			if (liquidScale > 0.0 && (info.a & 4) != 0)
			{
				vec3 liquid = textureLod(liquidSampler, vTexture.xy * liquidScale, 0.0).rgb - 0.5;
				color.rgb = clamp(color.rgb + dot(liquid, modulation.rgb), 0.0, 1.0);
			}
			return color;
		}

		// Returns false for pixels that only have a color
		bool getDetailed(out vec4 result)
		{
			ivec2 last = textureSize(cellSampler, 0) - 1;
			vec2 position = vTexture.xy * vec2(last + 1);
			vec2 dx = dFdx(position), dy = dFdy(position);
			vec2 corner = floor(position - 0.5);
			vec2 part = position - 0.5 - corner;
			ivec2 first = ivec2(corner);
			ivec2 a = getCell(first, last), b = getCell(first + ivec2(1, 0), last);
			ivec2 c = getCell(first + ivec2(0, 1), last), d = getCell(first + ivec2(1, 1), last);
			ivec4 materials = ivec4(a.x, b.x, c.x, d.x);
			vec4 lights = vec4(a.y, b.y, c.y, d.y);
			if (any(equal(lights, vec4(0.0)))) return false;
			lights -= 128.0;
			vec4 weights = vec4((1.0 - part.x) * (1.0 - part.y), part.x * (1.0 - part.y), (1.0 - part.x) * part.y, part.x * part.y);
			vec2 landscapePosition = position + origin;

			if (materials == materials.xxxx)
			{
				if (materials.x == 0) result = vec4(0.0, 0.0, 0.0, 1.0);
				else
				{
					if ((texelFetch(tableSampler, ivec2(materials.x, 1), 0).a & 8u) != 0u) return false;
					result = getMaterial(materials.x, dot(lights, weights), landscapePosition, dx, dy);
				}
				return true;
			}

			// At an edge, all pixels around decide which material is here. That rounds the steps between them.
			vec2 center = floor(position);
			vec2 offset = position - center - 0.5;
			vec3 weightX = vec3(0.5 * (0.5 - offset.x) * (0.5 - offset.x), 0.75 - offset.x * offset.x, 0.5 * (0.5 + offset.x) * (0.5 + offset.x));
			vec3 weightY = vec3(0.5 * (0.5 - offset.y) * (0.5 - offset.y), 0.75 - offset.y * offset.y, 0.5 * (0.5 + offset.y) * (0.5 + offset.y));
			vec4 votes = vec4(0.0);
			for (int y = 0; y < 3; ++y)
			{
				for (int x = 0; x < 3; ++x)
				{
					int material = getCell(ivec2(center) + ivec2(x - 1, y - 1), last).x;
					votes += vec4(equal(materials, ivec4(material))) * weightX[x] * weightY[y];
				}
			}
			float most = max(max(votes.x, votes.y), max(votes.z, votes.w));
			int best = votes.x == most ? materials.x : votes.y == most ? materials.y : votes.z == most ? materials.z : materials.w;
			votes *= vec4(notEqual(materials, ivec4(best)));
			float second = max(max(votes.x, votes.y), max(votes.z, votes.w));
			int other = votes.x == second ? materials.x : votes.y == second ? materials.y : votes.z == second ? materials.z : materials.w;

			vec4 color[2];
			for (int i = 0; i < 2; ++i)
			{
				int material = i == 0 ? best : other;
				if (material == 0)
				{
					color[i] = vec4(0.0, 0.0, 0.0, 1.0);
					continue;
				}
				if ((texelFetch(tableSampler, ivec2(material, 1), 0).a & 8u) != 0u) return false;
				vec4 share = vec4(equal(materials, ivec4(material))) * (weights + 0.001);
				color[i] = getMaterial(material, dot(lights, share) / dot(share, vec4(1.0)), landscapePosition, dx, dy);
			}
			// Soft for one pixel of the screen. Transparent colors do not count.
			float share = clamp(0.5 + (most - second) / (3.0 * max(length(dx), 0.0001)), 0.5, 1.0);
			vec2 opacity = vec2(1.0 - color[0].a, 1.0 - color[1].a) * vec2(share, 1.0 - share);
			float sum = opacity.x + opacity.y;
			result = vec4(sum > 0.0 ? (color[0].rgb * opacity.x + color[1].rgb * opacity.y) / sum : vec3(0.0), 1.0 - sum);
			return true;
		}

		void main()
		{
			vec4 result;
			if (detailed && getDetailed(result))
			{
				fragColor = vec4(applyGamma(result.rgb * vColor.rgb), min(result.a + vColor.a, 1.0));
				return;
			}
			vec4 pixel = sharpTexture(textureSampler, vTexture.xy, 0.0);
			if (liquidScale > 0.0)
			{
				float mask = sharpTexture(maskSampler, vTexture.xy, 0.0).a;
				vec3 liquid = texture(liquidSampler, vTexture.xy * liquidScale).rgb - 0.5;
				pixel.rgb += dot(liquid, modulation.rgb) * mask;
			}
			fragColor = vec4(applyGamma(clamp(pixel.rgb, 0.0, 1.0) * vColor.rgb), min(pixel.a + vColor.a, 1.0));
		}
	)";
}

/* CStdGLProgram */

GLuint CStdGLProgram::Compile(const GLenum type, const std::string_view source)
{
	static constexpr std::string_view Header{"#version 300 es\nprecision highp float;\nprecision highp int;\nprecision highp sampler2D;\n"};

	const GLuint shader{glCreateShader(type)};
	if (!shader) throw Exception{"Could not create shader"};

	const std::array<const char *, 2> strings{Header.data(), source.data()};
	const std::array<GLint, 2> lengths{static_cast<GLint>(Header.size()), static_cast<GLint>(source.size())};
	glShaderSource(shader, strings.size(), strings.data(), lengths.data());
	glCompileShader(shader);

	GLint status{0};
	glGetShaderiv(shader, GL_COMPILE_STATUS, &status);
	if (!status)
	{
		std::array<char, 2048> message{};
		glGetShaderInfoLog(shader, message.size() - 1, nullptr, message.data());
		glDeleteShader(shader);
		throw Exception{std::string{"Could not compile shader: "} + message.data()};
	}
	return shader;
}

void CStdGLProgram::Create(const std::string_view vertexSource, const std::string_view fragmentSource)
{
	Clear();

	const GLuint vertexShader{Compile(GL_VERTEX_SHADER, vertexSource)};
	GLuint fragmentShader;
	try
	{
		fragmentShader = Compile(GL_FRAGMENT_SHADER, fragmentSource);
	}
	catch (const Exception &)
	{
		glDeleteShader(vertexShader);
		throw;
	}

	program = glCreateProgram();
	glAttachShader(program, vertexShader);
	glAttachShader(program, fragmentShader);
	glLinkProgram(program);
	glDeleteShader(vertexShader);
	glDeleteShader(fragmentShader);

	GLint status{0};
	glGetProgramiv(program, GL_LINK_STATUS, &status);
	if (!status)
	{
		std::array<char, 2048> message{};
		glGetProgramInfoLog(program, message.size() - 1, nullptr, message.data());
		Clear();
		throw Exception{std::string{"Could not link shader program: "} + message.data()};
	}
}

void CStdGLProgram::Clear()
{
	if (program)
	{
		glDeleteProgram(program);
		program = 0;
	}
	uniforms.clear();
}

GLint CStdGLProgram::GetUniform(const char *const name)
{
	if (const auto it = uniforms.find(name); it != uniforms.end())
	{
		return it->second;
	}

	const GLint location{glGetUniformLocation(program, name)};
	uniforms.emplace(name, location);
	return location;
}

/* CStdGL */

CStdGL *pGL = nullptr;

CStdGL::CStdGL() : glass{std::make_unique<C4GlassRenderer>()}
{
	Default();
	// global ptr
	pGL = this;
}

CStdGL::~CStdGL()
{
	Clear();
	pGL = nullptr;
}

void CStdGL::Default()
{
	CStdDDraw::Default();
	pCurrCtx = nullptr;
	MainCtx.Clear();
}

void CStdGL::Clear()
{
	NoPrimaryClipper();
	C4SharpPicture::Shutdown();
	if (pTexMgr) pTexMgr->IntUnlock();
	InvalidateDeviceObjects();
	NoPrimaryClipper();
	// del main surfaces
	delete lpPrimary;
	lpPrimary = lpBack = nullptr;
	RenderTarget = nullptr;
	// clear context
	if (pCurrCtx) pCurrCtx->Deselect();
	MainCtx.Clear();
	pCurrCtx = nullptr;
	CStdDDraw::Clear();
}

void CStdGL::PageFlip()
{
	// call from gfx thread only!
	if (!pApp || !pApp->AssertMainThread()) return;
	// safety
	if (!pCurrCtx) return;
	Flush();
	// end the scene and present it
	pCurrCtx->PageFlip();
	C4SharpPicture::BeginFrame();
	glass->BeginFrame();
}

void CStdGL::FreeMemory(const bool lowMemory)
{
	if (!Active || !pCurrCtx) return;
	Flush();
	glass->ReleaseTextures();
	C4SharpPicture::FreeMemory(lowMemory);
	// Before the system stops the app
	glFinish();
}

void CStdGL::FillBG(const uint32_t dwClr)
{
	if (!pCurrCtx && !MainCtx.Select()) return;
	vertices.clear(); // would not be visible anyway
	glDisable(GL_SCISSOR_TEST);
	glClearColor(
		GetBValue(dwClr) / 255.0f,
		GetGValue(dwClr) / 255.0f,
		GetRValue(dwClr) / 255.0f,
		1.0f);
	glClear(GL_COLOR_BUFFER_BIT);
	glEnable(GL_SCISSOR_TEST);
}

void CStdGL::GetDrawArea(int &width, int &height) const
{
	CStdDDraw::GetDrawArea(width, height);
	width = static_cast<int>(std::ceil((width - viewX) / viewZoom));
	height = static_cast<int>(std::ceil((height - viewY) / viewZoom));
}

void CStdGL::SetView(const float zoom, const float x, const float y)
{
	if (zoom == viewZoom && x == viewX && y == viewY) return;
	Flush();
	viewZoom = zoom;
	viewX = x;
	viewY = y;
	UpdateClipper();
}

bool CStdGL::UpdateClipper()
{
	int iX, iY, iWdt, iHgt;
	// no render target or clip all? do nothing
	if (!pCurrCtx || !CalculateClipper(&iX, &iY, &iWdt, &iHgt)) return true;

	const float scale{pApp->GetScale()};
	const auto toPixelX = [scale, this](const int x) { return std::clamp(static_cast<int>(std::lround((x * viewZoom + viewX) * scale)), 0, screenWidth); };
	const auto toPixelY = [scale, this](const int y) { return std::clamp(static_cast<int>(std::lround((y * viewZoom + viewY) * scale)), 0, screenHeight); };
	const int left{toPixelX(iX)};
	const int top{toPixelY(iY)};
	const C4Rect newClip{left, top, toPixelX(iX + iWdt) - left, toPixelY(iY + iHgt) - top};
	if (newClip == clipPixels && pixelScale == scale * viewZoom) return true;

	Flush();
	pixelScale = scale * viewZoom;
	clipPixels = newClip;
	glScissor(clipPixels.x, screenHeight - clipPixels.y - clipPixels.Hgt, clipPixels.Wdt, clipPixels.Hgt);
	return true;
}

bool CStdGL::PrepareRendering(C4Surface *const sfcToSurface)
{
	// call from gfx thread only!
	if (!pApp || !pApp->AssertMainThread()) return false;
	// device?
	if (!pCurrCtx && !MainCtx.Select()) return false;
	// not ready?
	if (!Active) return false;
	// target?
	if (!sfcToSurface) return false;
	// target locked?
	assert(!sfcToSurface->Locked);
	// target is already set as render target?
	if (sfcToSurface != RenderTarget)
	{
		// target is a render-target?
		if (!sfcToSurface->IsRenderTarget()) return false;
		// set target
		RenderTarget = sfcToSurface;
		// new target has different size; needs other clipping rect
		UpdateClipper();
	}
	// done
	return true;
}

CStdGL::Vertex CStdGL::MakeVertex(const float x, const float y, const uint32_t color, const TextureMode mode, const float u, const float v)
{
	return {{x, y, 1.0f}, {u, v, 1.0f}, color, {std::to_underlying(mode), 0, 0, 0}};
}

void CStdGL::AddQuad(const State &state, const std::array<Vertex, 4> &corners)
{
	State newState{state};
	// Shapes without a texture do not care which one is bound
	if (!newState.texture && !currentState.landscape)
	{
		newState.texture = currentState.texture;
		newState.detailed = currentState.detailed;
	}

	if (!vertices.empty() && !(newState == currentState))
	{
		// Shapes may have been collected before the first texture was needed
		State textured{currentState};
		textured.texture = newState.texture;
		textured.detailed = newState.detailed;
		if (currentState.texture || !(textured == newState)) Flush();
	}
	if (vertices.size() >= MaxQuads * 4) Flush();

	currentState = newState;
	vertices.insert(vertices.end(), corners.begin(), corners.end());
}

void CStdGL::SelectBatchObjects()
{
	glBindVertexArray(vertexArray);
	glBindBuffer(GL_ARRAY_BUFFER, vertexBuffer);
}

void CStdGL::Flush()
{
	if (vertices.empty()) return;
	// The batch belongs to the main thread. Other threads only load textures that are not drawn yet.
	if (!pApp->IsMainThread()) return;

	if (!pCurrCtx || !Active || clipPixels.Wdt <= 0 || clipPixels.Hgt <= 0)
	{
		vertices.clear();
		return;
	}

	SelectBatchObjects();
	glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(Vertex), vertices.data(), GL_STREAM_DRAW);

	CStdGLProgram &program{currentState.landscape ? landscapeProgram : spriteProgram};
	program.Select();
	const float scale{pApp->GetScale()};
	glUniform4f(program.GetUniform("view"),
		2.0f * pixelScale / screenWidth, -2.0f * pixelScale / screenHeight,
		2.0f * viewX * scale / screenWidth - 1.0f, 1.0f - 2.0f * viewY * scale / screenHeight);
	glUniform1i(program.GetUniform("useGamma"), gammaActive);

	if (gammaActive)
	{
		glActiveTexture(GL_TEXTURE0 + UnitGamma);
		glBindTexture(GL_TEXTURE_2D, gammaTexture);
	}

	if (currentState.landscape)
	{
		glUniform4fv(program.GetUniform("modulation"), 1, liquidModulation.data());
		glUniform1f(program.GetUniform("liquidScale"), currentState.liquid ? currentState.liquidScale : 0.0f);
		glUniform1i(program.GetUniform("detailed"), currentState.cells != 0);
		if (currentState.cells)
		{
			glUniform2f(program.GetUniform("origin"), currentState.originX, currentState.originY);
			glActiveTexture(GL_TEXTURE0 + UnitCells);
			glBindTexture(GL_TEXTURE_2D, currentState.cells);
			glActiveTexture(GL_TEXTURE0 + UnitTable);
			glBindTexture(GL_TEXTURE_2D, currentState.table);
			glActiveTexture(GL_TEXTURE0 + UnitMaterials);
			glBindTexture(GL_TEXTURE_2D_ARRAY, currentState.materials);
		}
		if (currentState.liquid)
		{
			glActiveTexture(GL_TEXTURE0 + UnitMask);
			glBindTexture(GL_TEXTURE_2D, currentState.liquidMask);
			glActiveTexture(GL_TEXTURE0 + UnitLiquid);
			glBindTexture(GL_TEXTURE_2D, currentState.liquid);
		}
	}

	glActiveTexture(GL_TEXTURE0 + UnitTexture);
	glBindTexture(GL_TEXTURE_2D, currentState.texture);
	if (currentState.detailed) glBindSampler(UnitTexture, detailSampler);

	glBlendFunc(GL_ONE_MINUS_SRC_ALPHA, currentState.additive ? GL_ONE : GL_SRC_ALPHA);
	glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(vertices.size() / 4 * 6), GL_UNSIGNED_SHORT, nullptr);
	if (currentState.detailed) glBindSampler(UnitTexture, spriteSampler);
	vertices.clear();
	glBindVertexArray(0);
}

void CStdGL::PerformBlt(CBltData &rBltData, C4TexRef *const pTex,
	const uint32_t dwModClr, bool fMod2, const bool fExact)
{
	// global modulation map
	bool fAnyModNotBlack;
	if (fUseClrModMap && dwModClr)
	{
		fAnyModNotBlack = false;
		for (auto &vertex : rBltData.vtVtx)
		{
			float x{vertex.ftx};
			float y{vertex.fty};
			if (rBltData.pTransform)
			{
				rBltData.pTransform->TransformPoint(x, y);
			}
			vertex.dwModClr = pClrModMap->GetModAt(static_cast<int>(x), static_cast<int>(y));
			ModulateClr(vertex.dwModClr, dwModClr);
			if (vertex.dwModClr) fAnyModNotBlack = true;
		}
	}
	else
	{
		fAnyModNotBlack = !!dwModClr;
		for (auto &vertex : rBltData.vtVtx)
		{
			vertex.dwModClr = dwModClr;
		}
	}
	// reset MOD2 for completely black modulations
	if (fMod2 && !fAnyModNotBlack) fMod2 = false;

	State state;
	state.detailed = pTex->sharpName != 0;
	state.texture = state.detailed ? pTex->sharpName : pTex->texName;
	state.additive = dwBlitMode & C4GFXBLIT_ADDITIVE;

	const float *const texture{rBltData.TexPos.mat};
	const float scaleU{state.detailed ? pTex->sharpScaleX : 1.0f}, scaleV{state.detailed ? pTex->sharpScaleY : 1.0f};
	std::array<Vertex, 4> corners;
	for (std::size_t i{0}; i < corners.size(); ++i)
	{
		const CBltVertex &vertex{rBltData.vtVtx[i]};
		Vertex &corner{corners[i]};
		const float x{vertex.ftx}, y{vertex.fty};
		corner = MakeVertex(x, y, vertex.dwModClr, fMod2 ? TextureMode::Mod2 : TextureMode::Modulate);
		corner.texture = {
			(texture[0] * x + texture[1] * y + texture[2]) * scaleU,
			(texture[3] * x + texture[4] * y + texture[5]) * scaleV,
			texture[6] * x + texture[7] * y + texture[8]
		};
		if (rBltData.pTransform)
		{
			const float *const mat{rBltData.pTransform->mat};
			corner.position = {
				mat[0] * x + mat[1] * y + mat[2],
				mat[3] * x + mat[4] * y + mat[5],
				mat[6] * x + mat[7] * y + mat[8]
			};
		}
	}
	AddQuad(state, corners);
}

void CStdGL::BlitLandscape(C4Surface *const sfcSource, C4Surface *const sfcSource2,
	C4Surface *const sfcLiquidAnimation, const int fx, const int fy,
	C4Surface *const sfcTarget, const int tx, const int ty, const int wdt, const int hgt, const C4SharpLandscape *const sharp)
{
	// safety
	if (!sfcSource || !sfcTarget || !wdt || !hgt) return;
	assert(sfcTarget->IsRenderTarget());
	assert(!(dwBlitMode & C4GFXBLIT_MOD2));
	// bound
	if (ClipAll) return;
	// inside screen?
	if (wdt <= 0 || hgt <= 0) return;
	// prepare rendering to surface
	if (!PrepareRendering(sfcTarget)) return;
	// texture present?
	if (!sfcSource->ppTex) return;
	// get involved texture offsets
	int iTexSize = sfcSource->iTexSize;
	const int iTexX = (std::max)(fx / iTexSize, 0);
	const int iTexY = (std::max)(fy / iTexSize, 0);
	const int iTexX2 = (std::min)((fx + wdt - 1) / iTexSize + 1, sfcSource->iTexX);
	const int iTexY2 = (std::min)((fy + hgt - 1) / iTexSize + 1, sfcSource->iTexY);

	State state;
	state.landscape = true;
	state.additive = dwBlitMode & C4GFXBLIT_ADDITIVE;

	if (sfcSource2 && sfcLiquidAnimation)
	{
		Flush();
		static std::array<float, 3> value{-0.6f / 3, 0.0f, 0.6f / 3};
		for (std::size_t i{0}; i < value.size(); ++i)
		{
			value[i] += 0.05f;
			if (value[i] > 0.9f) value[i] = -0.3f;
			liquidModulation[i] = (value[i] > 0.3f ? 0.6f - value[i] : value[i]) / 3.0f;
		}
		state.liquid = (*sfcLiquidAnimation->ppTex)->texName;
	}

	const uint32_t dwModClr = BlitModulated ? BlitModulateClr : 0xffffff;
	int chunkSize = iTexSize;
	if (fUseClrModMap && dwModClr)
	{
		chunkSize = std::min(iTexSize, 64);
	}

	// blit from all these textures
	for (int iY = iTexY; iY < iTexY2; ++iY)
	{
		for (int iX = iTexX; iX < iTexX2; ++iX)
		{
			const auto *const pTex = *(sfcSource->ppTex + iY * sfcSource->iTexX + iX);
			// get current blitting offset in texture (before any last-tex-size-changes)
			const int iBlitX = iTexSize * iX;
			const int iBlitY = iTexSize * iY;
			state.texture = pTex->texName;
			if (sharp)
			{
				state.cells = sharp->GetCells(iY * sfcSource->iTexX + iX);
				state.table = sharp->GetTable();
				state.materials = sharp->GetTextures();
				state.originX = static_cast<float>(iBlitX);
				state.originY = static_cast<float>(iBlitY);
			}
			if (state.liquid)
			{
				state.liquidMask = (*(sfcSource2->ppTex + iY * sfcSource2->iTexX + iX))->texName;
				state.liquidScale = static_cast<float>(pTex->iSize) / sfcLiquidAnimation->iTexSize;
			}

			const int maxXChunk = std::min<int>((fx + wdt - iBlitX - 1) / chunkSize + 1, iTexSize / chunkSize);
			const int maxYChunk = std::min<int>((fy + hgt - iBlitY - 1) / chunkSize + 1, iTexSize / chunkSize);

			// size changed? recalc dependent, relevant (!) values
			if (iTexSize != pTex->iSize) iTexSize = pTex->iSize;
			for (int yChunk = std::max<int>((fy - iBlitY) / chunkSize, 0); yChunk < maxYChunk; ++yChunk)
			{
				for (int xChunk = std::max<int>((fx - iBlitX) / chunkSize, 0); xChunk < maxXChunk; ++xChunk)
				{
					const int xOffset = xChunk * chunkSize;
					const int yOffset = yChunk * chunkSize;
					// Get new texture source bounds
					const auto left = static_cast<float>(std::max(xOffset, fx - iBlitX));
					const auto top = static_cast<float>(std::max(yOffset, fy - iBlitY));
					const auto right = static_cast<float>(std::min(fx + wdt - iBlitX, xOffset + chunkSize));
					const auto bottom = static_cast<float>(std::min(fy + hgt - iBlitY, yOffset + chunkSize));

					const auto corner = [&, this](const float x, const float y)
					{
						// Get new dest position
						const float targetX{x + iBlitX - fx + tx};
						const float targetY{y + iBlitY - fy + ty};
						uint32_t color{dwModClr};
						// global modulation map
						if (fUseClrModMap && dwModClr)
						{
							color = pClrModMap->GetModAt(static_cast<int>(targetX), static_cast<int>(targetY));
							ModulateClr(color, dwModClr);
						}
						return MakeVertex(targetX, targetY, color, TextureMode::Modulate, x / iTexSize, y / iTexSize);
					};
					AddQuad(state, {corner(left, top), corner(right, top), corner(left, bottom), corner(right, bottom)});
				}
			}
		}
	}
}

bool CStdGL::CreateDirectDraw()
{
	logger->info("Using OpenGL ES...");
	return true;
}

CStdGLCtx *CStdGL::CreateContext(CStdWindow *const pWindow, CStdApp *const pApp)
{
	// safety
	if (!pWindow) return nullptr;

	if (SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 1) != 0)
	{
		logger->error("SDL: Enabling context sharing failed: {}", SDL_GetError());
	}

	// create it
	auto ctx = std::make_unique<CStdGLCtx>();
	if (!ctx->Init(pWindow, pApp))
	{
		logger->error("Error creating secondary context!");
		return nullptr;
	}
	// done
	return ctx.release();
}

bool CStdGL::CreatePrimarySurfaces()
{
	// create lpPrimary and lpBack (used in first context selection)
	lpPrimary = lpBack = new C4Surface();
	lpPrimary->fPrimary = true;
	lpPrimary->AttachSfc(nullptr);

	// create+select gl context
	if (!MainCtx.Init(pApp->pWindow, pApp))
	{
		logger->error("Error initializing context");
		return false;
	}

	// done, init device stuff
	return RestoreDeviceObjects();
}

void CStdGL::DrawQuadDw(C4Surface *const sfcTarget, const float *const vtx,
	uint32_t dwClr1, uint32_t dwClr2, uint32_t dwClr3, uint32_t dwClr4)
{
	// prepare rendering to target
	if (!PrepareRendering(sfcTarget)) return;

	const std::array<uint32_t, 4> colors{dwClr1, dwClr2, dwClr3, dwClr4};
	std::array<Vertex, 4> corners;
	for (std::size_t i{0}; i < corners.size(); ++i)
	{
		uint32_t color{colors[i]};
		// apply global modulation
		ClrByCurrentBlitMod(color);
		// apply modulation map
		if (fUseClrModMap)
		{
			ModulateClr(color, pClrModMap->GetModAt(static_cast<int>(vtx[i * 2]), static_cast<int>(vtx[i * 2 + 1])));
		}
		corners[i] = MakeVertex(vtx[i * 2], vtx[i * 2 + 1], color);
	}
	// The corners are given in circular order
	std::swap(corners[2], corners[3]);

	State state;
	state.additive = dwBlitMode & C4GFXBLIT_ADDITIVE;
	AddQuad(state, corners);
}

void CStdGL::DrawLineDw(C4Surface *const sfcTarget,
	const float x1, const float y1, const float x2, const float y2, uint32_t dwClr)
{
	// render target?
	assert(sfcTarget->IsRenderTarget());
	// prepare rendering to target
	if (!PrepareRendering(sfcTarget)) return;

	// apply color modulation
	ClrByCurrentBlitMod(dwClr);
	uint32_t dwClr1{dwClr}, dwClr2{dwClr};
	if (fUseClrModMap)
	{
		ModulateClr(dwClr1, pClrModMap->GetModAt(static_cast<int>(x1), static_cast<int>(y1)));
		ModulateClr(dwClr2, pClrModMap->GetModAt(static_cast<int>(x2), static_cast<int>(y2)));
	}

	// A line is as wide as one unit. Lines longer than one pixel include both ends.
	float dx{x2 - x1}, dy{y2 - y1};
	const float length{std::hypot(dx, dy)};
	if (length > 0.0f)
	{
		dx /= 2 * length;
		dy /= 2 * length;
	}
	else
	{
		dx = 0.5f;
		dy = 0.0f;
	}
	const float startX{x1 + 0.5f - dx}, startY{y1 + 0.5f - dy}, endX{x2 + 0.5f + dx}, endY{y2 + 0.5f + dy};

	State state;
	state.additive = dwBlitMode & C4GFXBLIT_ADDITIVE;
	AddQuad(state, {
		MakeVertex(startX + dy, startY - dx, dwClr1),
		MakeVertex(endX + dy, endY - dx, dwClr2),
		MakeVertex(startX - dy, startY + dx, dwClr1),
		MakeVertex(endX - dy, endY + dx, dwClr2)
	});
}

void CStdGL::DrawPixInt(C4Surface *const sfcTarget,
	const float tx, const float ty, const uint32_t dwClr)
{
	// render target?
	assert(sfcTarget->IsRenderTarget());

	if (!PrepareRendering(sfcTarget)) return;

	State state;
	state.additive = dwBlitMode & C4GFXBLIT_ADDITIVE;
	AddQuad(state, {
		MakeVertex(tx, ty, dwClr),
		MakeVertex(tx + 1.0f, ty, dwClr),
		MakeVertex(tx, ty + 1.0f, dwClr),
		MakeVertex(tx + 1.0f, ty + 1.0f, dwClr)
	});
}

void CStdGL::DisableGamma()
{
	if (!gammaDisabled) CStdDDraw::DisableGamma();
}

void CStdGL::EnableGamma()
{
	if (!gammaDisabled) CStdDDraw::EnableGamma();
}

bool CStdGL::ApplyGammaRamp(CGammaControl &ramp, bool)
{
	if (gammaDisabled || !gammaTexture || !pCurrCtx) return true;

	Flush();

	std::array<std::uint8_t, 256 * 4> pixels;
	bool changes{false};
	for (int i{0}; i < 256; ++i)
	{
		const int index{i * (ramp.size - 1) / 255};
		const std::array<std::uint8_t, 4> color{
			static_cast<std::uint8_t>(ramp.red[index] >> 8),
			static_cast<std::uint8_t>(ramp.green[index] >> 8),
			static_cast<std::uint8_t>(ramp.blue[index] >> 8),
			0xff
		};
		std::copy(color.begin(), color.end(), pixels.begin() + i * 4);
		// Rounding is no correction
		changes |= std::abs(color[0] - i) > 1 || std::abs(color[1] - i) > 1 || std::abs(color[2] - i) > 1;
	}
	gammaActive = changes;

	glActiveTexture(GL_TEXTURE0 + UnitGamma);
	glBindTexture(GL_TEXTURE_2D, gammaTexture);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
	glActiveTexture(GL_TEXTURE0);
	return true;
}

bool CStdGL::SaveDefaultGammaRamp(CStdWindow *)
{
	DefRamp.Default();
	Gamma.Set(0x000000, 0x808080, 0xffffff, 256, &DefRamp);
	return true;
}

bool CStdGL::RestoreDeviceObjects()
{
	// safety
	if (!lpPrimary) return false;
	// restore primary/back
	RenderTarget = lpPrimary;
	lpPrimary->AttachSfc(nullptr);

	// set states
	Active = pCurrCtx ? pCurrCtx->Select() : MainCtx.Select();
	if (!Active) return false;
	// reset blit states
	dwBlitMode = 0;

	blitOffset = static_cast<float>(Config.Graphics.BlitOffset) / 100;
	texIndent = static_cast<float>(Config.Graphics.TexIndent) / 1000;
	gammaDisabled = Config.Graphics.DisableGamma;

	if (!spriteProgram)
	{
		try
		{
			const std::string header{FragmentHeader};
			spriteProgram.Create(VertexSource, header + SpriteFragmentSource);
			landscapeProgram.Create(VertexSource, header + LandscapeFragmentSource);
		}
		catch (const CStdRenderException &e)
		{
			LogFatalNTr(e.what());
			return Active = false;
		}

		for (CStdGLProgram *const program : {&spriteProgram, &landscapeProgram})
		{
			program->Select();
			glUniform1i(program->GetUniform("textureSampler"), UnitTexture);
			glUniform1i(program->GetUniform("gammaSampler"), UnitGamma);
		}
		glUniform1i(landscapeProgram.GetUniform("maskSampler"), UnitMask);
		glUniform1i(landscapeProgram.GetUniform("liquidSampler"), UnitLiquid);
		glUniform1i(landscapeProgram.GetUniform("cellSampler"), UnitCells);
		glUniform1i(landscapeProgram.GetUniform("tableSampler"), UnitTable);
		glUniform1i(landscapeProgram.GetUniform("materialSampler"), UnitMaterials);

		const auto createSampler = [](GLuint &sampler, const GLint wrap, const GLuint unit)
		{
			glGenSamplers(1, &sampler);
			glSamplerParameteri(sampler, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
			glSamplerParameteri(sampler, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
			glSamplerParameteri(sampler, GL_TEXTURE_WRAP_S, wrap);
			glSamplerParameteri(sampler, GL_TEXTURE_WRAP_T, wrap);
			glBindSampler(unit, sampler);
		};
		createSampler(spriteSampler, GL_CLAMP_TO_EDGE, UnitTexture);
		glBindSampler(UnitMask, spriteSampler);
		createSampler(detailSampler, GL_CLAMP_TO_EDGE, UnitTexture);
		glSamplerParameteri(detailSampler, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
		glBindSampler(UnitTexture, spriteSampler);
		createSampler(liquidSampler, GL_REPEAT, UnitLiquid);

		// 256 entries for each color channel
		glGenTextures(1, &gammaTexture);
		glActiveTexture(GL_TEXTURE0 + UnitGamma);
		glBindTexture(GL_TEXTURE_2D, gammaTexture);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 256, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
		glActiveTexture(GL_TEXTURE0);

		glGenVertexArrays(1, &vertexArray);
		glGenBuffers(1, &vertexBuffer);
		glGenBuffers(1, &indexBuffer);
		SelectBatchObjects();

		std::vector<std::uint16_t> indices;
		indices.reserve(MaxQuads * 6);
		for (std::size_t quad{0}; quad < MaxQuads; ++quad)
		{
			for (const std::size_t corner : {0, 1, 2, 2, 1, 3})
			{
				indices.push_back(static_cast<std::uint16_t>(quad * 4 + corner));
			}
		}
		glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, indexBuffer);
		glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(indices[0]), indices.data(), GL_STATIC_DRAW);

		const auto attribute = [](const GLuint index, const GLint size, const GLenum type, const GLboolean normalized, const std::size_t offset)
		{
			glEnableVertexAttribArray(index);
			glVertexAttribPointer(index, size, type, normalized, sizeof(Vertex), reinterpret_cast<const void *>(offset));
		};
		attribute(0, 3, GL_FLOAT, GL_FALSE, offsetof(Vertex, position));
		attribute(1, 3, GL_FLOAT, GL_FALSE, offsetof(Vertex, texture));
		attribute(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, offsetof(Vertex, color));
		attribute(3, 4, GL_UNSIGNED_BYTE, GL_FALSE, offsetof(Vertex, mode));
		glBindVertexArray(0);
	}
	// restore gamma if active
	EnableGamma();
	// done
	return Active;
}

bool CStdGL::InvalidateDeviceObjects()
{
	vertices.clear();
	currentState = {};
	// deactivate
	Active = false;
	// invalidate primary surfaces
	if (lpPrimary) lpPrimary->Clear();

	if (spriteProgram && pCurrCtx)
	{
		glass->Clear();
		spriteProgram.Clear();
		landscapeProgram.Clear();
		glDeleteSamplers(1, &spriteSampler);
		glDeleteSamplers(1, &detailSampler);
		glDeleteSamplers(1, &liquidSampler);
		glDeleteTextures(1, &gammaTexture);
		glDeleteVertexArrays(1, &vertexArray);
		glDeleteBuffers(1, &vertexBuffer);
		glDeleteBuffers(1, &indexBuffer);
		spriteSampler = detailSampler = liquidSampler = gammaTexture = vertexArray = vertexBuffer = indexBuffer = 0;
	}

	gammaDisabled = false;
	gammaActive = false;
	return true;
}

bool CStdGL::OnResolutionChanged()
{
	Flush();
	if (pCurrCtx) pCurrCtx->UpdateSize();
	// Re-create primary clipper to adapt to new size.
	CreatePrimaryClipper();
	return true;
}

std::vector<uint32_t> CStdGL::ReadScreen(const int x, const int y, const int wdt, const int hgt)
{
	Flush();
	std::vector<uint32_t> pixels(static_cast<std::size_t>(wdt) * hgt);
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glReadPixels(x, y, wdt, hgt, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
	// The order in memory is red, green, blue, alpha
	for (uint32_t &pixel : pixels)
	{
		pixel = 0xff000000 | (pixel & 0xff00) | ((pixel & 0xff) << 16) | ((pixel >> 16) & 0xff);
	}
	return pixels;
}

void CStdGL::UploadTexture(const GLuint texture, const C4Rect &rect, const void *const data)
{
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, texture);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
	glTexSubImage2D(GL_TEXTURE_2D, 0, rect.x, rect.y, rect.Wdt, rect.Hgt, GL_RGBA, GL_UNSIGNED_BYTE, data);
}

void CStdGL::ReadTexture(const GLuint texture, const int size, void *const data)
{
	// OpenGL ES can only read from framebuffers. The bytes are returned as they were uploaded.
	GLint previous{0};
	GLuint framebuffer{0};
	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previous);
	glGenFramebuffers(1, &framebuffer);
	glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glReadPixels(0, 0, size, size, GL_RGBA, GL_UNSIGNED_BYTE, data);
	glBindFramebuffer(GL_FRAMEBUFFER, previous);
	glDeleteFramebuffers(1, &framebuffer);
}

#endif
