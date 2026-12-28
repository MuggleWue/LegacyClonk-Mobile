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

/* Liquid glass surfaces: blurred and refracted backdrop with a lit rim */

#pragma once

#include <cstdint>
#include <memory>

struct C4GlassStyle
{
	uint32_t tint{0x66182330};    // colour laid over the backdrop; alpha is its strength
	uint32_t rim{0x99ffffff};     // colour of the lit edge; alpha is its strength
	float radius{16.0f};          // corner radius, in drawing units
	bool backdrop{true};          // sample what lies behind. False for controls on top of glass.
	bool shadow{true};
	float opacity{1.0f};
};

// Draws all surfaces of one layer from a single blurred copy of the frame, so
// the cost is one small blur per layer instead of one per surface. Glass is
// never sampled through other glass of the same layer.
class C4GlassRenderer
{
public:
	C4GlassRenderer();
	~C4GlassRenderer();

	// Start of a new frame.
	void BeginFrame();
	// Something was drawn that following glass surfaces should show through.
	void BeginLayer();
	// Coordinates are in drawing units. Returns false if the surface has to be
	// drawn without shaders.
	bool Draw(float x, float y, float wdt, float hgt, const C4GlassStyle &style);
	void ReleaseTextures(); // until the next surface is drawn
	void Clear();

private:
	struct Impl;
	std::unique_ptr<Impl> impl;
};
