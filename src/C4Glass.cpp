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

#include "C4Glass.h"

#ifndef USE_CONSOLE

#include "C4Config.h"
#include "C4Game.h"
#include "C4Log.h"
#include "StdGL.h"

#include <algorithm>
#include <array>
#include <iterator>

namespace
{
	// Further layers of a frame share the last backdrop.
	constexpr int MaxLayers{4};
	// Every capture makes a tile-based GPU flush its tiles, and without C4PictureBuffer
	// it copies the whole screen. The blur hides that a backdrop is one frame old, so each layer only
	// takes a new one in every second frame, in turn with the layer below.
	constexpr unsigned int CaptureInterval{2};

	constexpr const char *BlurVertex = R"(
	out vec2 uv;

	void main()
	{
		vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
		gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
		uv = p;
	}
)";

	// Dual filter blur: averages while shrinking, tent filter while growing.
	constexpr const char *BlurFragment = R"(
	in vec2 uv;
	out vec4 fragColor;
	uniform sampler2D source;
	uniform vec2 texel;
	uniform float upsample;

	void main()
	{
		vec3 c;
		if (upsample > 0.5)
		{
			c  = texture(source, uv + vec2(-2.0, 0.0) * texel).rgb;
			c += texture(source, uv + vec2( 2.0, 0.0) * texel).rgb;
			c += texture(source, uv + vec2(0.0, -2.0) * texel).rgb;
			c += texture(source, uv + vec2(0.0,  2.0) * texel).rgb;
			c += texture(source, uv + vec2(-1.0, -1.0) * texel).rgb * 2.0;
			c += texture(source, uv + vec2( 1.0, -1.0) * texel).rgb * 2.0;
			c += texture(source, uv + vec2(-1.0,  1.0) * texel).rgb * 2.0;
			c += texture(source, uv + vec2( 1.0,  1.0) * texel).rgb * 2.0;
			c /= 12.0;
		}
		else
		{
			c  = texture(source, uv + vec2(-1.0, -1.0) * texel).rgb;
			c += texture(source, uv + vec2( 1.0, -1.0) * texel).rgb;
			c += texture(source, uv + vec2(-1.0,  1.0) * texel).rgb;
			c += texture(source, uv + vec2( 1.0,  1.0) * texel).rgb;
			c *= 0.25;
		}
		fragColor = vec4(c, 1.0);
	}
)";

	// The quad is larger than the surface by the reach of its shadow.
	constexpr const char *GlassVertex = R"(
	out vec2 pos;
	uniform vec4 rect;
	uniform vec4 shape;
	uniform vec2 target;

	void main()
	{
		vec2 corner = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1));
		pos = rect.xy - shape.y + corner * (rect.zw + 2.0 * shape.y);
		vec2 ndc = pos / target * 2.0 - 1.0;
		gl_Position = vec4(ndc.x, -ndc.y, 0.0, 1.0);
	}
)";

	constexpr const char *GlassFragment = R"(
	in vec2 pos;
	out vec4 fragColor;
	uniform sampler2D backdrop;
	uniform vec4 rect;
	uniform vec4 shape;
	uniform vec2 target;
	uniform vec4 tint;
	uniform vec4 rim;
	uniform vec2 mode;

	void main()
	{
		vec2 halfSize = rect.zw * 0.5;
		vec2 p = pos - rect.xy - halfSize;
		float radius = shape.x;
		vec2 q = abs(p) - halfSize + radius;
		float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - radius;
		float cover = clamp(0.5 - d, 0.0, 1.0);

		// Outward normal of the bevelled edge.
		vec2 side = vec2(p.x < 0.0 ? -1.0 : 1.0, p.y < 0.0 ? -1.0 : 1.0);
		vec2 n = (q.x > 0.0 && q.y > 0.0) ? normalize(q) * side
			: (q.x > q.y ? vec2(side.x, 0.0) : vec2(0.0, side.y));
		float band = max(shape.z, 1.0);
		float edge = clamp(1.0 + d / band, 0.0, 1.0);
		float bend = edge * edge * edge;
		float light = dot(n, normalize(vec2(-0.55, -0.83)));
		light = light > 0.0 ? light * light : light * light * 0.45;

		vec3 color = tint.rgb;
		float alpha = tint.a;
		if (mode.x > 0.5)
		{
			// The curved edge bends the view inwards; colours split slightly.
			vec2 at = pos - n * bend * band * 1.6;
			vec2 split = n * bend * band * 0.14;
			vec2 flip = vec2(1.0, -1.0);
			vec2 base = vec2(0.0, 1.0);
			vec3 back;
			back.r = texture(backdrop, base + flip * (at - split) / target).r;
			back.g = texture(backdrop, base + flip * at / target).g;
			back.b = texture(backdrop, base + flip * (at + split) / target).b;
			float grey = dot(back, vec3(0.299, 0.587, 0.114));
			back = max(mix(vec3(grey), back, 1.35), 0.0);
			color = mix(back, tint.rgb, tint.a);
			// White text has to stay readable over snow and sky.
			float lum = dot(color, vec3(0.299, 0.587, 0.114));
			color *= 1.0 - 0.45 * smoothstep(0.30, 0.85, lum);
			alpha = 1.0;
		}

		// Sheen towards the top, lit rim, glow inside the bevel.
		float down = clamp((p.y + halfSize.y) / rect.w, 0.0, 1.0);
		float rimWidth = shape.w;
		float ring = smoothstep(-rimWidth - 0.75, -rimWidth * 0.35, d);
		float gloss = clamp(ring * (0.24 + 0.76 * light) * rim.a + bend * light * 0.12 * rim.a
			+ (1.0 - down) * 0.05 * min(1.0, tint.a * 4.0), 0.0, 1.0);
		float body = alpha + gloss * (1.0 - alpha);
		color = body > 0.0 ? mix(color * alpha, rim.rgb, gloss) / max(alpha * (1.0 - gloss) + gloss, 0.001) : color;
		body *= cover;

		// Soft shadow below; only visible outside.
		float shade = 0.0;
		if (shape.y > 0.0)
		{
			vec2 sq = abs(p - vec2(0.0, shape.y * 0.3)) - halfSize + radius;
			float sd = length(max(sq, 0.0)) + min(max(sq.x, sq.y), 0.0) - radius;
			float fall = clamp(1.0 - sd / (shape.y * 0.7), 0.0, 1.0);
			shade = 0.30 * fall * fall * (1.0 - cover);
		}
		float total = body + shade * (1.0 - body);
		if (total <= 0.002) discard;
		fragColor = vec4(color * body / total, total * mode.y);
	}
)";
}

struct C4GlassRenderer::Impl
{
	struct Texture
	{
		GLuint id{0};
		int wdt{0}, hgt{0};
	};
	enum { Copy, Down4, Down8, Down16, Up8, Up4, TextureCount = Up4 + MaxLayers }; // one Up4 for each layer

	CStdGLProgram blur, glass;
	std::array<Texture, TextureCount> textures;
	GLuint vertexArray{0};
	int screenWdt{0}, screenHgt{0}; // that the textures are made for
	bool failed{false};
	bool stale{true};
	int layer{-1};         // that is being drawn, -1 before the first backdrop of a frame
	unsigned int frame{0};
	std::array<unsigned int, MaxLayers> captured{}; // frame of the last capture, 0 if there is none

	bool Prepare();
	void Resize(int wdt, int hgt);
	void Allocate(Texture &texture, int wdt, int hgt);
	void Pass(const Texture &from, const Texture &to, bool upsample);
	bool Capture();
	void FreeTextures();
};

bool C4GlassRenderer::Impl::Prepare()
{
	if (failed) return false;
	if (vertexArray) return true;

	try
	{
		blur.Create(BlurVertex, BlurFragment);
		glass.Create(GlassVertex, GlassFragment);
	}
	catch (const CStdRenderException &e)
	{
		LogNTr(spdlog::level::warn, "Menus are drawn without glass effects: {}", e.what());
		failed = true;
		return false;
	}
	glGenVertexArrays(1, &vertexArray);
	return true;
}

void C4GlassRenderer::Impl::FreeTextures()
{
	for (Texture &texture : textures)
	{
		if (texture.id) glDeleteTextures(1, &texture.id);
		texture = {};
	}
	screenWdt = screenHgt = 0;
	captured.fill(0);
	stale = true;
}

void C4GlassRenderer::Impl::Resize(const int wdt, const int hgt)
{
	if (screenWdt == wdt && screenHgt == hgt) return;
	FreeTextures();
	screenWdt = wdt;
	screenHgt = hgt;
	static constexpr std::array<int, Up4 + 1> Divisors{1, 4, 8, 16, 8, 4};
	// Copy is as large as the screen and only made if it is needed
	for (int i{Down4}; i < TextureCount; ++i)
	{
		const int divisor{Divisors[std::min<int>(i, Up4)]};
		Allocate(textures[i], std::max(1, wdt / divisor), std::max(1, hgt / divisor));
	}
}

void C4GlassRenderer::Impl::Allocate(Texture &texture, const int wdt, const int hgt)
{
	texture.wdt = wdt;
	texture.hgt = hgt;
	glGenTextures(1, &texture.id);
	glBindTexture(GL_TEXTURE_2D, texture.id);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB8, wdt, hgt, 0, GL_RGB, GL_UNSIGNED_BYTE, nullptr);
	// The sampler objects of CStdGL decide about filter and borders.
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
}

void C4GlassRenderer::Impl::Pass(const Texture &from, const Texture &to, const bool upsample)
{
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, to.id, 0);
	// Everything is drawn anew
	const GLenum attachment{GL_COLOR_ATTACHMENT0};
	glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, &attachment);
	glViewport(0, 0, to.wdt, to.hgt);
	glBindTexture(GL_TEXTURE_2D, from.id);
	glUniform2f(blur.GetUniform("texel"), 1.0f / from.wdt, 1.0f / from.hgt);
	glUniform1f(blur.GetUniform("upsample"), upsample ? 1.0f : 0.0f);
	glDrawArrays(GL_TRIANGLES, 0, 3);
}

bool C4GlassRenderer::Impl::Capture()
{
	if (!stale || layer == MaxLayers - 1) return true;
	glActiveTexture(GL_TEXTURE0);
	Resize(pGL->GetScreenWidth(), pGL->GetScreenHeight());
	++layer;
	stale = false;
	const unsigned int age{frame - captured[layer]};
	if (captured[layer] && (age < CaptureInterval || (age == CaptureInterval && (frame + layer) % CaptureInterval)))
	{
		return true;
	}

	Texture screen{pGL->GetScreenTexture(), screenWdt, screenHgt};
	if (!screen.id)
	{
		// Copies from the window; the driver resolves multisampling.
		if (!textures[Copy].id) Allocate(textures[Copy], screenWdt, screenHgt);
		glBindTexture(GL_TEXTURE_2D, textures[Copy].id);
		glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, screenWdt, screenHgt);
		screen = textures[Copy];
	}

	// Framebuffers are not shared between contexts, so do not keep one.
	GLuint framebuffer{0};
	glGenFramebuffers(1, &framebuffer);
	glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, textures[Down4].id, 0);
	const bool complete{glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE};
	if (complete)
	{
		blur.Select();
		glBindVertexArray(vertexArray);
		glDisable(GL_BLEND);
		glDisable(GL_SCISSOR_TEST);
		Pass(screen, textures[Down4], false);
		Pass(textures[Down4], textures[Down8], false);
		Pass(textures[Down8], textures[Down16], false);
		Pass(textures[Down16], textures[Up8], true);
		Pass(textures[Up8], textures[Up4 + layer], true);
		glEnable(GL_SCISSOR_TEST);
		glEnable(GL_BLEND);
		glBindVertexArray(0);
	}
	glBindFramebuffer(GL_FRAMEBUFFER, pGL->GetScreenFramebuffer());
	glDeleteFramebuffers(1, &framebuffer);
	glViewport(0, 0, screenWdt, screenHgt);
	if (!complete)
	{
		LogNTr(spdlog::level::warn, "The glass blur is not supported by this graphics driver.");
		failed = true;
		return false;
	}
	captured[layer] = frame;
	return true;
}

C4GlassRenderer::C4GlassRenderer() : impl{std::make_unique<Impl>()} {}
C4GlassRenderer::~C4GlassRenderer() = default;

void C4GlassRenderer::BeginFrame()
{
	impl->stale = true;
	impl->layer = -1;
	if (!++impl->frame) ++impl->frame; // 0 means never
}

void C4GlassRenderer::BeginLayer()
{
	impl->stale = true;
}

bool C4GlassRenderer::Draw(float x, float y, float wdt, float hgt, const C4GlassStyle &style)
{
	if (!pGL || wdt <= 0.0f || hgt <= 0.0f) return false;
	const C4Rect &clip{pGL->GetClipPixels()};
	if (clip.Wdt <= 0 || clip.Hgt <= 0) return true;
	const C4PerformanceMonitor::Timer timer{C4PerformanceMonitor::Glass};

	const float zoom{pGL->GetPixelScale()};
	x *= zoom;
	y *= zoom;
	wdt *= zoom;
	hgt *= zoom;
	// Do not blur or draw anything for surfaces that are scrolled out of view.
	if (x + wdt < clip.x || y + hgt < clip.y || x > clip.x + clip.Wdt || y > clip.y + clip.Hgt) return true;

	pGL->Flush();
	if (!impl->Prepare()) return false;

	const bool backdrop{style.backdrop && Config.Graphics.GlassEffects};
	if (backdrop && !impl->Capture()) return false;

	const auto channel = [](const uint32_t color, const int shift) { return ((color >> shift) & 0xff) / 255.0f; };
	const float radius{std::min({style.radius * zoom, wdt / 2, hgt / 2})};
	const float shadow{style.shadow ? std::min(18.0f * zoom, std::max(4.0f * zoom, hgt * 0.25f)) : 0.0f};
	float tintAlpha{channel(style.tint, 24)};
	// Without a backdrop the tint has to provide the contrast on its own.
	if (style.backdrop && !backdrop) tintAlpha = std::max(tintAlpha, 0.86f);

	CStdGLProgram &program{impl->glass};
	program.Select();
	if (backdrop)
	{
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, impl->textures[Impl::Up4 + std::max(impl->layer, 0)].id);
	}
	glUniform4f(program.GetUniform("rect"), x, y, wdt, hgt);
	glUniform2f(program.GetUniform("target"), static_cast<float>(pGL->GetScreenWidth()), static_cast<float>(pGL->GetScreenHeight()));
	glUniform4f(program.GetUniform("tint"), channel(style.tint, 16), channel(style.tint, 8), channel(style.tint, 0), tintAlpha);
	glUniform4f(program.GetUniform("rim"), channel(style.rim, 16), channel(style.rim, 8), channel(style.rim, 0), channel(style.rim, 24));
	glUniform4f(program.GetUniform("shape"), radius, shadow, std::min({14.0f * zoom, wdt / 3, hgt / 3}), std::max(1.0f, 0.9f * zoom));
	glUniform2f(program.GetUniform("mode"), backdrop ? 1.0f : 0.0f, style.opacity);
	glBindVertexArray(impl->vertexArray);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	glBindVertexArray(0);
	return true;
}

void C4GlassRenderer::ReleaseTextures()
{
	impl->FreeTextures();
}

void C4GlassRenderer::Clear()
{
	impl->FreeTextures();
	impl->blur.Clear();
	impl->glass.Clear();
	if (impl->vertexArray) glDeleteVertexArrays(1, &impl->vertexArray);
	impl->vertexArray = 0;
	impl->failed = false;
}

#endif
