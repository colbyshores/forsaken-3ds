/* ============================================================================
 * 04_hud_screen.inc -- part of render_c3d.cpp (SINGLE TRANSLATION UNIT).
 *
 * HUD bottom-screen redirection, the level-cache release
 * (c3d_release_level_cache) and the stereo eye transfer (c3d_transfer_eye).
 *
 * Not a standalone header: no include guard and no includes of its own. It is
 * #included in a fixed order from render_c3d.cpp, which says why.
 * ========================================================================== */

/*===================================================================
	HUD bottom-screen redirection
	-------------------------------------------------------------------
	The gameplay HUD (ammo / weapons / shield / messages) is rendered
	on the mono bottom screen instead of overlaying the stereo top
	screen. c3d_hud_begin_bottom() stashes the current top-screen target,
	clears the bottom target, switches C3D's draw target to it, and
	returns true if the caller should actually issue draws. It returns
	false on the second eye's pass so we only draw the HUD once per
	frame (bottom is mono — one copy is all we need).
===================================================================*/
bool c3d_hud_begin_bottom(void)
{
	if (!g_frame.targetBottom || !g_frame.inFrame)
		return false;
	if (g_frame.hudDrawnThisFrame)
		return false;
	g_frame.hudDrawnThisFrame = true;

	/* Save + override dimensions so Print4x5Text / 2D layout math
	   targets 320×240 instead of 400×240. */
	g_frame.hudSavedThisModeW = (int)render_info.ThisMode.w;
	g_frame.hudSavedThisModeH = (int)render_info.ThisMode.h;
	g_frame.hudSavedWinCx     = (int)render_info.window_size.cx;
	g_frame.hudSavedWinCy     = (int)render_info.window_size.cy;
	render_info.ThisMode.w    = 320;
	render_info.ThisMode.h    = 240;
	render_info.window_size.cx = 320;
	render_info.window_size.cy = 240;

	g_frame.targetSaved = g_frame.targetCurrent;
	C3D_RenderTargetClear(g_frame.targetBottom, C3D_CLEAR_ALL, 0x000000FF, 0xFFFFFF);
	C3D_FrameDrawOn(g_frame.targetBottom);
	g_frame.targetCurrent = g_frame.targetBottom;
	/* PICA portrait viewport for the 240×320 bottom target. */
	C3D_SetViewport(0, 0, 240, 320);

	/* Re-bind shader state for the new target (matches c3d_transfer_eye). */
	C3D_BindProgram(&g_shader.shaderProgram);
	{
		C3D_AttrInfo *ai = C3D_GetAttrInfo();
		AttrInfo_Init(ai);
		AttrInfo_AddLoader(ai, 0, GPU_FLOAT, 3);
		AttrInfo_AddLoader(ai, 1, GPU_FLOAT, 4);
		AttrInfo_AddLoader(ai, 2, GPU_FLOAT, 2);
	}
	C3D_DepthTest(true, GPU_LESS, s_colorMask);
	C3D_CullFace(GPU_CULL_FRONT_CCW);
	C3D_DepthMap(true, 1.0f, 1.0f);
	return true;
}

/* Wipe the bottom-screen render target via the same GPU-side pattern
 * used in render_init().  Call this when leaving gameplay for the
 * title screen — without it, the gameplay HUD's last frame stays
 * frozen on the bottom screen until the next gameplay session draws
 * over it (the title screen never touches the bottom target).
 *
 * Safe to call between frames; if the engine is in an open frame,
 * close it first so the C3D_FrameBegin below doesn't conflict. */
void c3d_clear_bottom_screen(void)
{
	if (!g_frame.targetBottom)
		return;

	if (g_frame.inFrame)
	{
		C3D_FrameEnd(0);
		g_frame.inFrame = false;
	}

	int i;
	for (i = 0; i < 3; i++)
	{
		C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
		C3D_RenderTargetClear(g_frame.targetBottom, C3D_CLEAR_ALL, 0x000000FF, 0xFFFFFF);
		C3D_FrameDrawOn(g_frame.targetBottom);
		C3D_FrameEnd(0);
	}

	g_frame.targetCurrent = nullptr;
	g_frame.hudDrawnThisFrame = false;
}

/* Level release: the persistent cache's buffers belong to the level
 * being released. Wait until the GPU has finished every queued draw
 * that may still read them (an empty SYNCDRAW frame waits for the
 * queue, as c3d_clear_bottom_screen does), then free them, so the next
 * level loads with that linear memory back.
 *
 * Not when the app is closing (HOME -> Close Software, power off): the
 * HOME menu holds the GPU by then, so the empty frame never completes and
 * teardown hung there with the music still playing. Nothing of ours will
 * draw again, so the buffers are freed without waiting.
 *
 * The bottom-screen map's companion (automap_3ds.cpp) is level data the GPU
 * reads from linear memory too, so it retires here as well, after the same
 * wait, including when it is the only thing left to free. That frame also
 * clears the bottom screen, so the released level's map is not left on it
 * through the loading screens. */
void c3d_release_level_cache(void)
{
	bool map = automap_holds_gpu_data();
	if (g_persist.bytes == 0 && !map)
		return;
	if (!aptShouldClose())
	{
		if (g_frame.inFrame)
		{
			C3D_FrameEnd(0);
			g_frame.inFrame = false;
		}
		C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
		if (map && g_frame.targetBottom)
		{
			C3D_RenderTargetClear(g_frame.targetBottom, C3D_CLEAR_ALL, 0x000000FF, 0xFFFFFF);
			C3D_FrameDrawOn(g_frame.targetBottom);
		}
		C3D_FrameEnd(0);
	}
	g_persist.free_all();
	if (map)
		automap_free_gpu_data();
}

/* True once the bottom pass of this frame has begun (the second stereo eye
 * pass must not queue bottom-screen text again). */
bool c3d_hud_bottom_done(void)
{
	return g_frame.hudDrawnThisFrame;
}

void c3d_hud_end_bottom(void)
{
	if (!g_frame.targetSaved)
		return;

	/* Which top-screen target is coming back decides the viewport restored at the
	 * bottom of this function, and the answer has to be taken BEFORE targetSaved
	 * is cleared below: comparing it afterwards compares a null with targetWide
	 * and is false in every frame, wide or not, which would leave a wide frame
	 * drawing into its 240x800 target through a 240x400 viewport. */
	const bool restore_wide = g_frame.wideActive && g_frame.targetSaved == g_frame.targetWide;

	C3D_FrameDrawOn(g_frame.targetSaved);
	g_frame.targetCurrent = g_frame.targetSaved;
	g_frame.targetSaved = nullptr;

	/* Restore saved dimensions. */
	render_info.ThisMode.w     = g_frame.hudSavedThisModeW;
	render_info.ThisMode.h     = g_frame.hudSavedThisModeH;
	render_info.window_size.cx = g_frame.hudSavedWinCx;
	render_info.window_size.cy = g_frame.hudSavedWinCy;

	/* Restore the top-screen PICA portrait viewport. Its long edge is 800 rows when
	 * the target being restored is the wide one (issue #8) and 400 otherwise, and its
	 * short edge is 240 * g_frame.topScale — 480 with 2x antialiasing, because the
	 * target is supersampled across that axis and the display transfer averages it
	 * back to the panel's 240 lines. The bottom pass has just left the viewport at
	 * the bottom screen's 240×320, and the rest of the frame assumes its own target's
	 * geometry, so both axes have to come back from the state that describes it.
	 *
	 * topScale is read here rather than the requested AA setting: if VRAM could not
	 * hold the doubled target the one being restored is 240 across, and the viewport
	 * has to match the target that exists, not the one that was asked for.
	 *
	 * The geometry constants live in 05_shader.inc, which this file is included
	 * BEFORE, so the numbers are spelled out here rather than named. */
	if (restore_wide)
		C3D_SetViewport(0, 0, 240 * g_frame.topScale, 800);
	else
		C3D_SetViewport(0, 0, 240 * g_frame.topScale, 400);

	/* Re-bind shader state for the restored top target. */
	C3D_BindProgram(&g_shader.shaderProgram);
	{
		C3D_AttrInfo *ai = C3D_GetAttrInfo();
		AttrInfo_Init(ai);
		AttrInfo_AddLoader(ai, 0, GPU_FLOAT, 3);
		AttrInfo_AddLoader(ai, 1, GPU_FLOAT, 4);
		AttrInfo_AddLoader(ai, 2, GPU_FLOAT, 2);
	}
	C3D_DepthTest(true, GPU_LESS, s_colorMask);
	C3D_CullFace(GPU_CULL_FRONT_CCW);
	C3D_DepthMap(true, 1.0f, 1.0f);
}

void c3d_transfer_eye(unsigned int eye)
{
	if (eye == GFX_LEFT)
	{
		/* Left eye finished. Switch the memo from record to lookup:
		 * the right eye reuses recorded ranges with its own live
		 * uniforms and draw order. */
		if (g_frame.memoMode == SMEMO_RECORD)
			g_frame.memoMode = SMEMO_LOOKUP;

		/* Switch to right eye target. Both eyes are the same size — 240×400, or
		 * 480×400 with 2x antialiasing, since the supersample is per eye and not a
		 * third mode — and C3D_FrameDrawOn gives the newly bound target its own
		 * whole-target viewport, so the doubled width needs nothing here. */
		C3D_RenderTargetClear(g_frame.targetRight, C3D_CLEAR_ALL, 0x000000FF, 0xFFFFFF);
		C3D_FrameDrawOn(g_frame.targetRight);
		g_frame.targetCurrent = g_frame.targetRight;

		/* Re-initialize GPU state for the new render target */
		C3D_BindProgram(&g_shader.shaderProgram);
		{
			C3D_AttrInfo *ai = C3D_GetAttrInfo();
			AttrInfo_Init(ai);
			AttrInfo_AddLoader(ai, 0, GPU_FLOAT, 3);
			AttrInfo_AddLoader(ai, 1, GPU_FLOAT, 4);
			AttrInfo_AddLoader(ai, 2, GPU_FLOAT, 2);
		}
		C3D_DepthTest(true, GPU_LESS, s_colorMask);
		C3D_CullFace(GPU_CULL_FRONT_CCW);
		C3D_DepthMap(true, 1.0f, 1.0f);

		/* No trigger needed: the memo is keyed per batch, so every
		 * right-eye draw looks its own range up (hit = resubmit,
		 * miss = convert live). No draw is ever skipped, so inset,
		 * HUD and post-stereo draws are unaffected by construction.
		 * Default (flag off): g_frame.memoMode stays OFF, both eyes run
		 * fully, exactly as before. */
	}
	if (eye == GFX_RIGHT)
	{
		/* Right eye done. Disarm the memo; post-stereo rendering
		 * (missile camera, rear view, HUD overlays) draws normally. */
		g_frame.memoMode = SMEMO_OFF;
	}
	g_frame.stereoFrame = true;
}

/* Gamma table for texture loading */
u_int8_t gamma_table[256];
