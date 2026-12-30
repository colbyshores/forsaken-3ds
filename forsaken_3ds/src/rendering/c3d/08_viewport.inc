/* ============================================================================
 * 08_viewport.inc -- part of render_c3d.cpp (SINGLE TRANSLATION UNIT).
 *
 * Clears (including the scissored quad clear), viewports and the matrix
 * state calls.
 *
 * Not a standalone header: no include guard and no includes of its own. It is
 * #included in a fixed order from render_c3d.cpp, which says why.
 * ========================================================================== */

/*===================================================================
	Clear
===================================================================*/

/* Scissored sub-viewport clear via rasterized quad. C3D_RenderTargetClear
 * can only clear the entire render target (no scissor support), so a
 * sub-viewport (missile cam, PIP, rear view) can't rely on it to wipe
 * just its inset rectangle. Instead we draw a full-NDC black quad at
 * z=1 with GPU_ALWAYS + depth write: the rasterizer naturally clips it
 * to the currently-bound C3D_SetViewport, writing black color and
 * far-plane depth only within the inset. This kills primary's
 * color-bleed-through and gives secondary's GPU_LESS draws a clean
 * depth slate. */
static void clear_sub_viewport_via_quad(void)
{
	if (!g_scratch.scratch || g_scratch.scratchUsed + 6 > g_scratch.scratchMax) return;

	gpu_vertex_t *dst = g_scratch.scratch + g_scratch.scratchUsed;
	g_scratch.scratchUsed += 6;

	/* PICA's clip range is [-1, 0] in z (not [-1, 1] like GL), so
	 * z=1 would be clipped. Use z=0 (far plane in this convention). */
	static const float verts[6][3] = {
		{-1.0f, -1.0f, 0.0f},
		{ 1.0f, -1.0f, 0.0f},
		{ 1.0f,  1.0f, 0.0f},
		{-1.0f, -1.0f, 0.0f},
		{ 1.0f,  1.0f, 0.0f},
		{-1.0f,  1.0f, 0.0f},
	};

	for (int i = 0; i < 6; i++) {
		dst[i].pos[0] = verts[i][0];
		dst[i].pos[1] = verts[i][1];
		dst[i].pos[2] = verts[i][2];
		dst[i].color[0] = 0.0f;
		dst[i].color[1] = 0.0f;
		dst[i].color[2] = 0.0f;
		dst[i].color[3] = 1.0f;
		dst[i].texcoord[0] = 0.0f;
		dst[i].texcoord[1] = 0.0f;
	}

	/* Identity MVP so NDC vertices go straight to clip space; the
	 * viewport transform maps them onto the inset rectangle. */
	C3D_Mtx identity;
	Mtx_Identity(&identity);
	C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, UNIFORM_PROJECTION, &identity);
	C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, UNIFORM_MODELVIEW,  &identity);

	C3D_DepthTest(true, GPU_ALWAYS, s_colorMask);
	C3D_CullFace(GPU_CULL_NONE);

	C3D_TexEnv *env = C3D_GetTexEnv(0);
	C3D_TexEnvInit(env);
	C3D_TexEnvSrc(env, C3D_Both, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
	C3D_TexEnvFunc(env, C3D_Both, GPU_REPLACE);
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD,
		GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);

	bind_vertex_buffer(dst);
	C3D_DrawArrays(GPU_TRIANGLES, 0, 6);

	/* Restore standard game-draw state */
	C3D_DepthTest(true, GPU_LESS, s_colorMask);
	C3D_CullFace(GPU_CULL_FRONT_CCW);

	/* Quad clear writes TexEnv stage 0 directly without going through
	 * g_texenv.apply_*. Invalidate the TexEnv cache so the next textured
	 * draw re-runs configure_texenv_* — otherwise the cache lies and
	 * subsequent walls render untextured (chase-cam regression). */
	g_texenv.lastTexEnvMode     = TEXENV_MODE_NONE;
	g_texenv.lastBoundTexture   = nullptr;
	g_texenv.lastTexEnvTextured = false;
	g_texenv.lastMatClass       = -1;
	g_texenv.lastPhaseBucket    = -1;
}

/* C3D_RenderTargetClear outside a frame queues a GX memory fill that only
 * runs with the next frame, and citro3d's GX command queue has a fixed
 * number of slots: gxCmdQueueAdd svcBreaks (PANIC) when it is full. A
 * screen that clears on every pass without opening a frame fills it -- the
 * multiplayer "all players synching" wait (RenderStatusStartingMultiplayer-
 * Synch, clear_black) did within about half a second on a joining 3DS.
 * Between frames only the first of identical clears is queued; the rest
 * would repeat the same fill. Clears inside a frame are untouched. */
static void clear_target(C3D_RenderTarget *target, C3D_ClearBits bits, u32 color, u32 depth)
{
	if (!g_frame.inFrame)
	{
		if (g_frame.pendingClearTarget == target && g_frame.pendingClearBits == (u32)bits)
			return;
		g_frame.pendingClearTarget = target;
		g_frame.pendingClearBits = (u32)bits;
	}
	C3D_RenderTargetClear(target, bits, color, depth);
}

bool FSClear(XYRECT *rect)
{
	(void)rect;
	if (!g_frame.targetCurrent) return true;

	/* Sub-viewports (missile cam, PIP, rear view) render AFTER the main
	 * camera. Rasterized quad clear scissored to viewport via the
	 * rasterizer — wipes color + depth inside just the inset rect.
	 * See clear_sub_viewport_via_quad comment for why. */
	if (CameraRendering != CamRendering::None &&
		CameraRendering != CamRendering::Main)
	{
		clear_sub_viewport_via_quad();
		return true;
	}

	clear_target(g_frame.targetCurrent, C3D_CLEAR_ALL, 0x000000FF, 0xFFFFFF);
	return true;
}

bool FSClearBlack(void)
{
	if (!g_frame.targetCurrent) return true;
	clear_target(g_frame.targetCurrent, C3D_CLEAR_COLOR, 0x000000FF, 0);
	return true;
}

bool FSClearDepth(XYRECT *rect)
{
	(void)rect;
	if (g_frame.targetCurrent)
		clear_target(g_frame.targetCurrent, C3D_CLEAR_DEPTH, 0, 0xFFFFFF);
	return true;
}

/*===================================================================
	Viewport
===================================================================*/

bool FSGetViewPort(render_viewport_t *view)
{
	*view = g_frame.viewport;
	return true;
}

void FSSetNextViewPortScissorMode(bool scissor_mode)
{
	g_frame.next_view_use_scissor = scissor_mode;
}

bool FSSetViewPort(render_viewport_t *view)
{
	g_frame.viewport = *view;

	/* Translate game-space sub-rect into PICA portrait coordinates.
	 * The engine viewport is 400×240 landscape; PICA top-screen target
	 * is 240×400 portrait (Y is across the long edge after the 90°
	 * rotation). Compute the same x/y/w/h pair regardless of which
	 * dispatch path we take below.
	 *
	 * In 800px mode (issue #8) the logical picture is still 400×240 — the
	 * projection, the HUD and the 2D layout all keep the 5:3 they have always
	 * had — but the long edge of the target is 800 rows instead of 400, so the
	 * axis that runs along it (game X) is scaled by two and the axis across it
	 * (game Y) is not. That is what makes the picture fill an 800-column panel
	 * without stretching the geometry: the pixels are twice as tall as they are
	 * wide, which is the trade the mode is.
	 *
	 * 2x antialiasing scales the OTHER axis, and it scales it on the target rather
	 * than on the panel: the target is 480 columns across instead of 240, and the
	 * display transfer averages each pair back down to one panel pixel. So the game
	 * Y mapping (pica_x / pica_w, the short-axis pair) is multiplied by the live AA
	 * scale, the long-edge mapping is not, and the projection still maps the logical
	 * 400×240 to all of NDC — the same picture rasterized over twice the samples is
	 * the antialiasing. A full-screen rect therefore becomes 480×400 (or 480×800
	 * wide) instead of 240×400, and a sub-rect lands at twice its offset across with
	 * twice its width across, which is the same physical rectangle at double sample
	 * density.
	 *
	 * Both checks are against the live targets, not the mode flags: during the
	 * bottom-screen HUD pass targetCurrent is the bottom target, where a null would
	 * otherwise compare equal to a null targetWide, and the bottom is never
	 * supersampled — its viewport stays 240×320 whatever AA is set to. */
	const bool wide_vp = g_frame.wideActive && g_frame.targetCurrent == g_frame.targetWide;
	const int long_edge  = wide_vp ? TOP_LONG_EDGE_WIDE : TOP_LONG_EDGE;
	const int long_scale = wide_vp ? 2 : 1;

	const bool top_vp = g_frame.targetCurrent == g_frame.targetLeft ||
						g_frame.targetCurrent == g_frame.targetRight ||
						g_frame.targetCurrent == g_frame.targetWide;
	const int aa_scale = top_vp ? g_frame.topScale : 1;

	int bottom = (int)render_info.ThisMode.h - (int)(view->Y + view->Height);
	int gl_x = (int)view->X;
	int pica_x = (bottom < 0 ? 0 : bottom) * aa_scale;
	int pica_y = (long_edge - (int)view->Width * long_scale) - gl_x * long_scale;
	if (pica_y < 0) pica_y = 0;
	int pica_w = (int)view->Height * aa_scale;
	int pica_h = (int)view->Width * long_scale;

	bool use_scissor = g_frame.next_view_use_scissor;
	g_frame.next_view_use_scissor = false;	/* one-shot — reset after consume */

	g_frame.current_view_used_scissor = use_scissor;
	if (use_scissor)
	{
		/* Per-group draws (level-mesh visibility groups). Full-screen
		 * GPU viewport + scissor to the sub-rect, paired with the
		 * unmagnified cam->Proj that visi.cpp uploads. Every visible
		 * group shares the same projection — eliminates the per-group
		 * magnified-projection flicker / cracks at portal boundaries
		 * that PICA200 produced under the sub-rect-viewport path. */
		/* Whole-target viewport — 480 columns across when the top target is
		 * supersampled — and the scissor below is already in the scaled portrait
		 * units, so it needs no separate wide or AA case. */
		C3D_SetViewport(0, 0, TOP_PICA_W * aa_scale, (u32)long_edge);
		C3D_SetScissor(GPU_SCISSOR_NORMAL,
					   (u32)pica_x, (u32)pica_y,
					   (u32)(pica_x + pica_w), (u32)(pica_y + pica_h));
	}
	else
	{
		/* HUD / 2D / orthographic dispatch — sub-rect viewport, no
		 * scissor. Used for non-3D-mesh draws which don't go through
		 * visi.cpp's per-group projection setup. */
		C3D_SetScissor(GPU_SCISSOR_DISABLE, 0, 0, 0, 0);
		C3D_SetViewport((u32)pica_x, (u32)pica_y,
						(u32)pica_w, (u32)pica_h);
	}

	return true;
}

/*===================================================================
	Matrix state
===================================================================*/

bool FSSetView(RENDERMATRIX *matrix)
{
	memmove(&view_matrix, &matrix->m, sizeof(view_matrix));
	return true;
}

bool FSSetWorld(RENDERMATRIX *matrix)
{
	memmove(&world_matrix, &matrix->m, sizeof(world_matrix));
	return true;
}

bool FSGetWorld(RENDERMATRIX *matrix)
{
	memmove(&matrix->m, &world_matrix, sizeof(matrix->m));
	return true;
}

bool FSSetProjection(RENDERMATRIX *matrix)
{
	memmove(&proj_matrix, &matrix->m, sizeof(proj_matrix));
	return true;
}
