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

#pragma once

#ifndef USE_CONSOLE

#include "StdDDraw2.h"
#include "StdGLES.h"

#include <array>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <string_view>
#include <unordered_map>
#include <vector>

class C4GlassRenderer;
class CStdWindow;

// A linked shader program that remembers its uniform locations
class CStdGLProgram
{
public:
	class Exception : public CStdRenderException
	{
	public:
		using CStdRenderException::CStdRenderException;
	};

public:
	CStdGLProgram() = default;
	CStdGLProgram(const CStdGLProgram &) = delete;
	CStdGLProgram &operator=(const CStdGLProgram &) = delete;
	~CStdGLProgram() = default; // the context may be gone; use Clear

	// The sources must not contain a version directive
	void Create(std::string_view vertexSource, std::string_view fragmentSource);
	void Clear();
	void Select() const { glUseProgram(program); }
	GLint GetUniform(const char *name);

	explicit operator bool() const { return program; }

private:
	static GLuint Compile(GLenum type, std::string_view source);

private:
	GLuint program{0};
	std::unordered_map<std::string, GLint> uniforms;
};

// one OpenGL context
class CStdGLCtx
{
public:
	CStdGLCtx();
	~CStdGLCtx();

	void Clear(); // clear objects
	bool Init(CStdWindow *pWindow, CStdApp *pApp);

	bool Select(bool verbose = false, bool selectOnly = false); // select this context
	void Deselect(bool secondary = false); // select this context
	bool UpdateSize(); // get new size from window

	bool PageFlip(); // present scene
	void Finish();

protected:
	void DoDeselect();
	CStdWindow *pWindow; // window to draw in
	/*SDL_GLContext*/ void *ctx;
	int cx, cy; // context window size
	std::unique_ptr<class C4PictureBuffer> picture; // drawn instead of the window, see there
	unsigned int windowFramebuffer{0}; // not 0 on iOS

	void SelectScreen(); // as the target of everything that is drawn

	friend class CStdGL;
	friend class C4Surface;
};

// OpenGL encapsulation
class CStdGL : public CStdDDraw
{
public:
	CStdGL();
	~CStdGL();
	void PageFlip() override;

protected:
	CStdGLCtx MainCtx; // main GL context
	CStdGLCtx *pCurrCtx; // current context
	bool gammaDisabled{false};

public:
	// General
	void Clear() override;
	void Default() override;
	int GetEngine() override { return GFXENGN_OPENGL; }
	std::string_view GetEngineName() const override { return "CStdGL"; }
	bool OnResolutionChanged() override; // reinit OpenGL and window for new resolution

	// Clipper
	bool UpdateClipper() override; // set current clipper to render target

	// Surface
	bool PrepareRendering(C4Surface *sfcToSurface) override; // check if/make rendering possible to given surface
	CStdGLCtx &GetMainCtx() { return MainCtx; }
	CStdGLCtx *CreateContext(CStdWindow *pWindow, CStdApp *pApp) override;

	// Blit
	void PerformBlt(CBltData &rBltData, C4TexRef *pTex, uint32_t dwModClr, bool fMod2, bool fExact) override;
	void BlitLandscape(C4Surface *sfcSource, C4Surface *sfcSource2, C4Surface *sfcLiquidAnimation, int fx, int fy,
		C4Surface *sfcTarget, int tx, int ty, int wdt, int hgt, const C4SharpLandscape *sharp = nullptr) override;
	void FillBG(uint32_t dwClr = 0) override;

	// Drawing
	using CStdDDraw::DrawQuadDw;
	void DrawQuadDw(C4Surface *sfcTarget, const float *vtx, uint32_t dwClr1, uint32_t dwClr2, uint32_t dwClr3, uint32_t dwClr4) override;
	void DrawLineDw(C4Surface *sfcTarget, float x1, float y1, float x2, float y2, uint32_t dwClr) override;
	void DrawPixInt(C4Surface *sfcDest, float tx, float ty, uint32_t dwCol) override;

	// Gamma
	void DisableGamma() override;
	void EnableGamma() override;
	bool ApplyGammaRamp(CGammaControl &ramp, bool force) override;
	bool SaveDefaultGammaRamp(CStdWindow *window) override;

	// device objects
	bool RestoreDeviceObjects() override; // init/restore device dependent objects
	bool InvalidateDeviceObjects() override; // free device dependent objects
	void SetTexture() override {}
	void ResetTexture() override {}
	bool DeviceReady() override { return true; }

	// Everything is collected and drawn at once as long as texture and states stay the same.
	// Has to be called before anything else accesses the GL state or a texture that is in use.
	void Flush();

	C4GlassRenderer &GetGlass() { return *glass; }

	// Enlarges what is drawn from now on, e.g. the landscape. (x|y) is where the point (0|0) is drawn.
	// The clipper uses the enlarged coordinates, too.
	void SetView(float zoom, float x, float y);
	virtual void GetDrawArea(int &width, int &height) const override;
	void ResetView() { SetView(1.0f, 0.0f, 0.0f); }

	// Pixels per unit of the coordinates that are used for drawing
	float GetPixelScale() const { return pixelScale; }
	// Visible part of the screen in pixels
	const C4Rect &GetClipPixels() const { return clipPixels; }
	int GetScreenWidth() const { return screenWidth; }
	int GetScreenHeight() const { return screenHeight; }
	GLuint GetScreenFramebuffer() const { return screenFramebuffer; }
	// 0 if everything is drawn to the window directly, see C4PictureBuffer
	GLuint GetScreenTexture() const { return screenTexture; }
	// When the system needs memory, or before the app goes to the background
	void FreeMemory(bool lowMemory);

	// Reads pixels of the screen, bottom row first, as 0xAARRGGBB
	std::vector<uint32_t> ReadScreen(int x, int y, int wdt, int hgt);
	static void UploadTexture(GLuint texture, const C4Rect &rect, const void *data);
	static void ReadTexture(GLuint texture, int size, void *data);

protected:
	bool CreatePrimarySurfaces() override;
	bool CreateDirectDraw() override;

private:
	enum class TextureMode : std::uint8_t
	{
		Modulate,
		Mod2,
		None
	};

	struct Vertex
	{
		std::array<float, 3> position; // homogeneous
		std::array<float, 3> texture; // homogeneous
		uint32_t color;
		std::array<std::uint8_t, 4> mode;
	};

	struct State
	{
		GLuint texture{0};
		bool detailed{false}; // the texture is one of C4SharpGraphics.h
		GLuint liquidMask{0};
		GLuint liquid{0};
		float liquidScale{1.0f};
		GLuint cells{0}, table{0}, materials{0}; // of C4SharpLandscape
		float originX{0.0f}, originY{0.0f};
		bool landscape{false};
		bool additive{false};

		bool operator==(const State &) const = default;
	};

	// corners in the order of a triangle strip
	void AddQuad(const State &state, const std::array<Vertex, 4> &corners);
	static Vertex MakeVertex(float x, float y, uint32_t color, TextureMode mode = TextureMode::None, float u = 0.0f, float v = 0.0f);
	void SelectBatchObjects();

private:
	std::unique_ptr<C4GlassRenderer> glass;
	CStdGLProgram spriteProgram;
	CStdGLProgram landscapeProgram;
	GLuint gammaTexture{0};
	GLuint vertexArray{0};
	GLuint vertexBuffer{0};
	GLuint indexBuffer{0};
	GLuint spriteSampler{0};
	GLuint detailSampler{0};
	GLuint liquidSampler{0};
	GLuint screenFramebuffer{0}; // of the window or C4PictureBuffer
	GLuint screenTexture{0};

	std::vector<Vertex> vertices;
	State currentState;
	std::array<float, 4> liquidModulation{};
	bool gammaActive{false};
	C4Rect clipPixels{0, 0, 0, 0};
	int screenWidth{0}, screenHeight{0}; // in pixels
	float pixelScale{1.0f};
	float viewZoom{1.0f}, viewX{0.0f}, viewY{0.0f};

	friend class C4Surface;
	friend class C4TexRef;
	friend class CPattern;
	friend class CStdGLCtx;
	friend class C4StartupOptionsDlg;
	friend class C4FullScreen;
	friend class CStdWindow;
};

// Global access pointer
extern CStdGL *pGL;

#endif
