/* ============================================================================
 * 05_shader.inc -- part of render_c3d.cpp (SINGLE TRANSLATION UNIT).
 *
 * The gamma table shared with the texture loader, and shader / render
 * target / ProcTex / fragment-light init and cleanup.
 *
 * Not a standalone header: no include guard and no includes of its own. It is
 * #included in a fixed order from render_c3d.cpp, which says why.
 * ========================================================================== */

/*===================================================================
	Gamma table (shared with texture loader)
===================================================================*/

/* @vfp-exempt R6 — one-shot gamma table build at init, not a per-frame path;
   pow output IS the table. measured n/a. Verified 2026-10-25. */
void build_gamma_table(double gamma)
{
	int i;
	double k;
	if (gamma <= 0.0) gamma = 1.0;
	k = 255.0 / pow(255.0, 1.0 / gamma);
	for (i = 0; i < 256; i++)
	{
		gamma_table[i] = (u_int8_t)(k * (pow((double)i, 1.0 / gamma)));
		if (gamma_table[i] > 255)
			gamma_table[i] = 255;
		if (gamma_table[i] < 1)
			gamma_table[i] = 1;
	}
}

/*===================================================================
	Render target geometry, 2x antialiasing and the top-screen mode switch
	(issue #8)
===================================================================*/

/* The panel's two top-screen geometries, in PICA portrait units. The top screen
 * is physically 240 wide; its long edge is 400 columns normally and 800 in wide
 * mode, where a logical pixel is two physical rows (libctru: "pixels are not
 * square, since scanlines are half as tall as they normally are"). The engine
 * always renders the logical 400x240 (5:3) picture; FSSetViewPort
 * (08_viewport.inc) is what maps it onto whichever geometry is live.
 *
 * gfxInit always allocates 800 rows per top framebuffer, so the wide target is
 * free at the framebuffer level, and one 240x800 target is exactly as big as the
 * two 240x400 eye targets it replaces — colour and depth together are ~1.5 MB
 * either way. That is why the switch frees before it allocates: VRAM does not
 * have room for both, and a leftover effect image behind the old targets can be
 * enough to make the new one fail.
 *
 * 2x ANTIALIASING doubles the OTHER axis, and it is a size, not a third mode. The
 * PICA200 has no MSAA, so AA here is supersampling: the live top target is made
 * twice as wide along the portrait short axis — (240*2, 400) per eye, or
 * (240*2, 800) wide — and the display transfer that brings a finished frame to the
 * panel box-averages each pair of samples into one pixel (GX_TRANSFER_SCALE_X).
 * The CPU does nothing for it and the projection does not change: the same NDC
 * rasterizes over twice the samples, which IS the antialiasing. Only the short
 * axis is doubled, never both: SCALE_XY quadruples fill and takes half of VRAM,
 * which on an Old 3DS costs real milliseconds for edges nobody can see at panel
 * size. VRAM: ~1.5 MB per eye at 2x (colour and depth each 480x400), so the pair
 * is ~3.0 MB against the ~1.5 MB it replaces. */
constexpr int TOP_PICA_W         = 240;
constexpr int TOP_LONG_EDGE      = 400;
constexpr int TOP_LONG_EDGE_WIDE = 800;

/* The display transfer a top-screen target is bound with: no flip, RGBA8 out of
 * the GPU into the RGB8 framebuffer, and for scale 2 the box-downscale across the
 * target's width that turns the supersample into the panel picture. scale 1 is
 * exactly the 1:1 transfer this backend has always used, so a run with AA off — or
 * with AA on and no VRAM to afford it — presents frames unchanged. */
static u32 target_transfer_flags(int scale)
{
	return GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) |
		GX_TRANSFER_RAW_COPY(0) |
		GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) |
		GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) |
		GX_TRANSFER_SCALING(scale > 1 ? GX_TRANSFER_SCALE_X : GX_TRANSFER_SCALE_NO);
}

/* The bottom screen's transfer: always 1:1. The bottom is the HUD and the map,
 * laid out for the 4x5 font at its native size; supersampling it would only soften
 * the text, and the AA option is a top-screen one. */
constexpr u32 TARGET_TRANSFER_FLAGS =
	GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) |
	GX_TRANSFER_RAW_COPY(0) |
	GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) |
	GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) |
	GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO);

constexpr GPU_COLORBUF TARGET_COLOR_FMT  = GPU_RB_RGBA8;
constexpr GPU_DEPTHBUF TARGET_DEPTH_FMT  = GPU_RB_DEPTH24_STENCIL8;

/* A rebuild that could not make ANY top target: the top screen has nothing to draw
 * into, and c3d_set_top_mode retries every frame until it does. That retry is
 * silent — a log line is an SD write (AGENTS.md P5) and this would be one per frame
 * — so the first failure of a spell says so and the rest wait. Cleared by whichever
 * make succeeds, because a live target means the spell is over. */
static void top_targets_failed(const char *what)
{
	if (g_frame.topFailureLogged)
		return;
	g_frame.topFailureLogged = true;
	DebugPrintf("c3d_set_top_mode: %s FAILED; the top screen has no target, retrying every frame\n", what);
}

/* The left/right eye pair at AA scale `scale`: 240*scale x 400 each, bound to the
 * panel with the matching transfer (SCALE_X at 2x, plain 1:1 at 1x). On failure
 * anything already made is freed and both pointers are null, so a caller never sees
 * half a stereo pair, and topScale keeps the size actually in force. */
static bool make_eye_targets(int scale)
{
	const u32 flags = target_transfer_flags(scale);

	g_frame.targetLeft = C3D_RenderTargetCreate(TOP_PICA_W * scale, TOP_LONG_EDGE, TARGET_COLOR_FMT,
		C3D_DEPTHTYPE(TARGET_DEPTH_FMT));
	if (!g_frame.targetLeft)
		return false;
	C3D_RenderTargetSetOutput(g_frame.targetLeft, GFX_TOP, GFX_LEFT, flags);

	g_frame.targetRight = C3D_RenderTargetCreate(TOP_PICA_W * scale, TOP_LONG_EDGE, TARGET_COLOR_FMT,
		C3D_DEPTHTYPE(TARGET_DEPTH_FMT));
	if (!g_frame.targetRight) {
		C3D_RenderTargetDelete(g_frame.targetLeft);
		g_frame.targetLeft = nullptr;
		return false;
	}
	C3D_RenderTargetSetOutput(g_frame.targetRight, GFX_TOP, GFX_RIGHT, flags);

	g_frame.wideActive = false;
	g_frame.topScale = scale;
	g_frame.topFailureLogged = false;
	return true;
}

/* The single target wide mode draws into at AA scale `scale`: 240*scale x 800. The
 * AA pair is the same doubling as for the eye pair, and the same SCALE_X transfer
 * averages it: in wide mode a panel pixel is already two scanlines tall, and the
 * transfer only ever averages across the width. */
static bool make_wide_target(int scale)
{
	g_frame.targetWide = C3D_RenderTargetCreate(TOP_PICA_W * scale, TOP_LONG_EDGE_WIDE, TARGET_COLOR_FMT,
		C3D_DEPTHTYPE(TARGET_DEPTH_FMT));
	if (!g_frame.targetWide)
		return false;
	C3D_RenderTargetSetOutput(g_frame.targetWide, GFX_TOP, GFX_LEFT, target_transfer_flags(scale));

	g_frame.wideActive = true;
	g_frame.topScale = scale;
	g_frame.topFailureLogged = false;
	return true;
}

/* Free whichever top-screen targets are live.

   Only ever called between frames, after the GPU queue has drained, so nothing
   can still be drawing into them. citro3d and this backend both keep pointers to
   the target that was last bound and to a clear queued outside a frame, so those
   go null here too: a stale one is a use-after-free on the next frame. */
static void free_top_targets(void)
{
	g_frame.targetCurrent = nullptr;
	g_frame.targetSaved   = nullptr;
	g_frame.pendingClearTarget = nullptr;

	if (g_frame.targetLeft) {
		C3D_RenderTargetDelete(g_frame.targetLeft);
		g_frame.targetLeft = nullptr;
	}
	if (g_frame.targetRight) {
		C3D_RenderTargetDelete(g_frame.targetRight);
		g_frame.targetRight = nullptr;
	}
	if (g_frame.targetWide) {
		C3D_RenderTargetDelete(g_frame.targetWide);
		g_frame.targetWide = nullptr;
	}
	g_frame.wideActive = false;
	/* Nothing is live, so nothing is supersampled: the size goes back to the plain
	 * 240-wide geometry every caller assumes when there is no target at all, and a
	 * make that follows sets it for real. */
	g_frame.topScale = 1;
}

/* The top-screen target a frame draws into: the wide target in wide mode, the
 * left eye otherwise (the right eye is switched in mid-frame by
 * c3d_transfer_eye, 04_hud_screen.inc). */
static C3D_RenderTarget *top_target(void)
{
	return g_frame.wideActive ? g_frame.targetWide : g_frame.targetLeft;
}

/* Put the top screen in the mode asked for — the 400x240-per-eye pair or the 800px
 * wide mode — at the antialiasing scale asked for, with the render targets that go
 * with both. Called by platform_update_top_screen before FSBeginScene, never from
 * inside a frame.

   Idempotent: asking for the mode AND the AA setting already in force does nothing
   at all, so the per-frame call in the frame loop costs nothing and the caller
   cannot make the targets churn by asking repeatedly. The AA half of that test is
   what makes a 2x the VRAM could not afford a settled answer instead of a rebuild
   on every frame: topWantsAA remembers the request, topScale reports the size that
   actually got made.

   Returns the wide state actually in force. A wide switch the GPU refused (no VRAM
   for the wide colour buffer) leaves the 400x240 pair in place and reports false
   rather than a panel in wide mode with no target behind it, which would show
   nothing at all. A size the VRAM could not hold falls back to 1x for the same mode
   — the game runs, without the smoothing — and only a mode that cannot be fed at
   either size is refused.

   Ordering rules, both of them learned the hard way elsewhere:
   - the display mode is read when a finished frame is swapped in, so the queue
     is drained and a blank waited for before anything changes;
   - the wide target exists before gfxSetWide(true), and gfxSetWide(false)
     happens before the 400-column targets are made and before anything re-enables
     stereo — libctru keeps stereo and wide in one mode byte, so the last of the
     two calls is the state the panel gets. */
bool c3d_set_top_mode(bool wide, bool aa)
{
	const int scale = aa ? 2 : 1;

	/* The fast path needs a live target too: a rebuild that made nothing at all
	 * left the top screen with nothing to draw into, and that is retried every
	 * frame until it succeeds. */
	if (wide == g_frame.wideActive && aa == g_frame.topWantsAA && top_target())
		return g_frame.wideActive;

	if (g_frame.inFrame) {
		/* Deleting a target the open frame is drawing into is a use-after-free.
		 * Every caller runs before FSBeginScene; if that ever changes, keeping
		 * the current mode is the wrong-but-safe answer, and it is loud. */
		DebugPrintf("c3d_set_top_mode(wide=%d aa=%d) refused: a frame is open\n",
			(int)wide, (int)aa);
		return g_frame.wideActive;
	}

	C3D_FrameSync();
	gspWaitForVBlank();

	/* Remember the request before trying it, so a size VRAM refused is not asked
	 * for again on the next frame. topScale keeps the size that is in force. */
	g_frame.topWantsAA = aa;

	if (wide) {
		gfxSet3D(false);		/* wide and stereo are mutually exclusive on the panel */
		free_top_targets();		/* ~1.5 MB (3 MB at 2x) back before it is asked for */

		if (make_wide_target(scale) || make_wide_target(1)) {
			gfxSetWide(true);
			if (gfxIsWide())
				return true;

			/* The console said no (an Old 2DS that got past the model query, an
			 * emulator that does not model the mode). Do not draw a 400-column
			 * picture into a panel expecting 800. */
			DebugPrintf("c3d_set_top_mode: gfxIsWide() still false after gfxSetWide(true); reverting\n");
			gfxSetWide(false);
			free_top_targets();
		} else {
			DebugPrintf("c3d_set_top_mode: no room for the wide target at %dx800 or 240x800; staying at 400x240\n",
				TOP_PICA_W * scale);
		}

		/* Wide is off, so the eye pair has to come back — at the requested AA size
		 * if VRAM has room for it, at 1x if not. */
		if (make_eye_targets(scale) || make_eye_targets(1))
			return false;
		top_targets_failed("the 400x240 recovery");
		return false;
	}

	gfxSetWide(false);
	free_top_targets();

	if (make_eye_targets(scale) || make_eye_targets(1))
		return false;

	/* The pair the game has always used would not fit, which means the heap is in
	 * worse shape than the wide target did; put the wide mode back rather than
	 * leave the top screen with no target at all. */
	DebugPrintf("c3d_set_top_mode: the 400x240 targets failed; putting wide mode back\n");
	gfxSetWide(true);
	if (make_wide_target(scale) || make_wide_target(1))
		return true;
	gfxSetWide(false);
	top_targets_failed("the wide recovery");
	return false;
}

/*===================================================================
	Shader init / cleanup
===================================================================*/

bool c3d_renderer_init(void)
{
	/* Idempotent: subsequent calls (engine triggers render_mode_select on
	 * stereo toggles, mode changes, fullscreen flips, etc.) would otherwise
	 * leak ~5MB of linear memory each time — shader DVLB, 4MB scratch, three
	 * render targets — because render_cleanup is a no-op. After ~5 calls
	 * linear heap is exhausted and FSCreateIndexBuffer starts returning NULL.
	 * Diagnosed via 246 "render targets created" lines in forsaken_c3d.log
	 * paired with 10+ "FSCreateIndexBuffer: linearAlloc FAILED" entries near
	 * EOF, immediately preceding GPUCMD_AddInternal's full-buffer svcBreak. */
	if (g_shader.shaderReady) {
		return true;
	}
	g_shader.shaderDVLB = DVLB_ParseFile((u32*)render_c3d_shbin, render_c3d_shbin_len);
	if (!g_shader.shaderDVLB)
	{
		return false;
	}

	shaderProgramInit(&g_shader.shaderProgram);
	if (shaderProgramSetVsh(&g_shader.shaderProgram, &g_shader.shaderDVLB->DVLE[0]) < 0) {
		return false;
	}

	/* Allocate scratch buffer for vertex conversion */
	g_scratch.scratch = (gpu_vertex_t*)linearAlloc(GPU_SCRATCH_SIZE);
	if (!g_scratch.scratch) {
		return false;
	}
	g_scratch.scratchMax = GPU_SCRATCH_SIZE / sizeof(gpu_vertex_t);
	g_scratch.scratchUsed = 0;

	/* Create render targets and link to display output.
	 * Both left and right eye targets are created unconditionally —
	 * the right target is only drawn to when stereo is active. Both start at scale
	 * 1: the config is read after platform_init_video, so nothing here knows yet
	 * whether the player wants 2x AA, and topWantsAA starts at the matching "off".
	 * The first platform_update_top_screen of the first frame sees the difference
	 * and rebuilds the pair at 480x400 if AA is on. Wide mode starts off too
	 * (platform_init_video), so the eye pair is the live top target here and
	 * c3d_set_top_mode swaps it later if the player turns 800px Mode on. */
	{
		if (!make_eye_targets(1)) {
			return false;
		}

		/* Bottom screen (320×240, mono). Stored in GPU as 240×320 portrait
		 * like the top. Used for gameplay HUD text so the stereo 3D image
		 * above isn't cluttered. It is never swapped: wide mode is a top-screen
		 * mode, so the bottom target outlives every top-screen switch. */
		g_frame.targetBottom = C3D_RenderTargetCreate(TOP_PICA_W, 320, TARGET_COLOR_FMT,
			C3D_DEPTHTYPE(TARGET_DEPTH_FMT));
		if (!g_frame.targetBottom) {
			return false;
		}
		C3D_RenderTargetSetOutput(g_frame.targetBottom, GFX_BOTTOM, GFX_LEFT, TARGET_TRANSFER_FLAGS);
	}

	/* Depth map scale 1.0, offset 1.0 (the values the earlier PICA200 GL shim used). */
	C3D_DepthMap(true, 1.0f, 1.0f);

	/* GPU-lighting uniform register IDs are hardcoded to match the
	 * declaration order in shaders/render_c3d.v.pica. libctru's
	 * shaderInstanceGetUniformLocation / DVLE_GetUniformRegister return
	 * -1 for fvec uniforms beyond projection/modelView even though they
	 * appear in the binary's symbol table — works around that. */
	g_shader.loc_ambient     = UNIFORM_AMBIENT;
	g_shader.loc_light_count = UNIFORM_LIGHT_COUNT;
	g_shader.loc_lights      = UNIFORM_LIGHTS;

	if (!g_texenv.procTexReady)
	{
		/* Shared LUTs — noise smoothstep + RGB map. Both are linear
		 * identity ramps; per-class character comes from the noise
		 * coefficients and the color palette LUT, not these. Bound
		 * once at init; PICA200 keeps them globally until rebound. */
		{
			float ramp[129];
			int i;
			for (i = 0; i <= 128; i++)
				ramp[i] = (float)i / 128.0f;
			ProcTexLut_FromArray(&g_texenv.wallProcNoise, ramp);
			C3D_ProcTexLutBind(GPU_LUT_NOISE, &g_texenv.wallProcNoise);
			ProcTexLut_FromArray(&g_texenv.wallProcMap, ramp);
			C3D_ProcTexLutBind(GPU_LUT_RGBMAP, &g_texenv.wallProcMap);
		}

		/* Per-class noise coefs + color LUT. Color LUT uses 2 stops:
		 * dark stop at the low-noise end, light stop at the high-noise
		 * end. Both straddle grey 0.5 so ADD_SIGNED contributes signed
		 * symmetric per-pixel modulation. */

		/* The diffuse texture stays the dominant signal; ProcTex is a
		 * faint per-class accent that gives each material kind a hint
		 * of unique surface character. All three classes use the same
		 * narrow tonal band centred slightly below grey 0.5 so the
		 * ADD_SIGNED contribution biases toward a subtle darkening
		 * (reads as grime / wear, not as wash-out). Class differences
		 * are driven by noise frequency (pattern scale) and palette
		 * tint, both kept gentle. Magnitudes:
		 *   palette 0x70..0x82 = 0.439..0.510 → ADD_SIGNED: -6%..+1%
		 *   palette 0x70..0x8C = 0.439..0.549 → ADD_SIGNED: -6%..+5%
		 * (Ranges asymmetric on purpose — slightly more dark stops
		 * than bright, leaning the look toward "lived-in".) */

		/* All three classes use GPU_PT_RGB combiner — looks up the
		 * color LUT independently on U and V noise channels rather
		 * than via the radial sqrt(U²+V²) metric, which previously
		 * produced visible elliptical / oval blob artifacts at low
		 * frequency. RGB combiner gives uniform per-pixel speckle.
		 * Frequencies bumped to 8-12 cycles per UV face so noise is
		 * fine grain, not big blobs. NoiseCoefs phase is rewritten
		 * per draw with the texture's hash so two walls of the same
		 * material class get distinct pattern positions.
		 *
		 * Palettes still narrow (ADD_SIGNED contribution ~+/-5%) and
		 * biased slightly below grey 0.5 so noise reads as wear/
		 * grime, not wash-out. Diffuse stays the dominant signal. */

		/* "Lived in" wear pass. Palettes widened from ±~5% to ±~12%
		 * around grey 0.5 — symmetric so the ProcTex contributes equal
		 * darkening (scuffs / dirt) and brightening (highlights / wear
		 * polish) rather than only darkening (which read as fog).
		 * Frequencies bumped 30% so features are finer and more
		 * defined. Amplitudes bumped ~30% so the modulation actually
		 * registers visually rather than fading into a wash. */

		/* 4-stop stepped palettes break up the bilinear color blend
		 * that produces splotches with 2-stop ramps. The output as
		 * noise sweeps 0→1 oscillates dark→mid→light→mid instead of
		 * smoothly fading dark→light, which reads as small bumps and
		 * wear features rather than large flat blobs. Each stop stays
		 * within ±6% of grey 0.5 (ADD_SIGNED) so contribution is
		 * subtle and symmetric. */

		/* MAT_METAL — fine paint-grain + brushed sheen. */
		C3D_ProcTexInit(&g_texenv.wallProcTex[MAT_METAL], 0, 2);
		C3D_ProcTexClamp(&g_texenv.wallProcTex[MAT_METAL],
						 GPU_PT_REPEAT, GPU_PT_REPEAT);
		C3D_ProcTexNoiseCoefs(&g_texenv.wallProcTex[MAT_METAL],
							  C3D_ProcTex_UV, 0.25f, 16.0f, 0.0f);
		C3D_ProcTexCombiner(&g_texenv.wallProcTex[MAT_METAL], false,
							GPU_PT_ADD, GPU_PT_ADD);
		C3D_ProcTexFilter(&g_texenv.wallProcTex[MAT_METAL], GPU_PT_LINEAR);
		C3D_ProcTexNoiseEnable(&g_texenv.wallProcTex[MAT_METAL], true);
		{
			u32 colors[4] = {
				0xFF727272u,  /*  -7% */
				0xFF909090u,  /*  +6% */
				0xFF787878u,  /*  -3% */
				0xFF8C8C8Cu,  /*  +5% */
			};
			ProcTexColorLut_Write(&g_texenv.wallProcColor[MAT_METAL],
								  colors, 0, 4);
		}

		/* MAT_ROCK — pitted, cool/warm wear pattern. */
		C3D_ProcTexInit(&g_texenv.wallProcTex[MAT_ROCK], 0, 2);
		C3D_ProcTexClamp(&g_texenv.wallProcTex[MAT_ROCK],
						 GPU_PT_REPEAT, GPU_PT_REPEAT);
		C3D_ProcTexNoiseCoefs(&g_texenv.wallProcTex[MAT_ROCK],
							  C3D_ProcTex_UV, 0.31f, 13.0f, 0.0f);
		C3D_ProcTexCombiner(&g_texenv.wallProcTex[MAT_ROCK], false,
							GPU_PT_ADD, GPU_PT_ADD);
		C3D_ProcTexFilter(&g_texenv.wallProcTex[MAT_ROCK], GPU_PT_LINEAR);
		C3D_ProcTexNoiseEnable(&g_texenv.wallProcTex[MAT_ROCK], true);
		{
			u32 colors[4] = {
				0xFF70757Cu,  /* cool dark */
				0xFF938D86u,  /* warm light */
				0xFF767A80u,  /* cool mid */
				0xFF8E8783u,  /* warm mid-light */
			};
			ProcTexColorLut_Write(&g_texenv.wallProcColor[MAT_ROCK],
								  colors, 0, 4);
		}

		/* MAT_ORGANIC — soft, faint green tint. */
		C3D_ProcTexInit(&g_texenv.wallProcTex[MAT_ORGANIC], 0, 2);
		C3D_ProcTexClamp(&g_texenv.wallProcTex[MAT_ORGANIC],
						 GPU_PT_REPEAT, GPU_PT_REPEAT);
		C3D_ProcTexNoiseCoefs(&g_texenv.wallProcTex[MAT_ORGANIC],
							  C3D_ProcTex_UV, 0.27f, 14.0f, 0.0f);
		C3D_ProcTexCombiner(&g_texenv.wallProcTex[MAT_ORGANIC], false,
							GPU_PT_ADD, GPU_PT_ADD);
		C3D_ProcTexFilter(&g_texenv.wallProcTex[MAT_ORGANIC], GPU_PT_LINEAR);
		C3D_ProcTexNoiseEnable(&g_texenv.wallProcTex[MAT_ORGANIC], true);
		{
			u32 colors[4] = {
				0xFF72766Eu,
				0xFF90948Cu,
				0xFF787C76u,
				0xFF8C9088u,
			};
			ProcTexColorLut_Write(&g_texenv.wallProcColor[MAT_ORGANIC],
								  colors, 0, 4);
		}

		g_texenv.procTexReady = true;
	}

	if (!g_texenv.objLightReady)
	{
		C3D_LightEnvInit(&g_texenv.objLightEnv);

		/* Phong-30 LUT — tight specular highlight so the shine reads
		 * as a moving spot rather than a broad glow. */
		LightLut_Phong(&g_texenv.objLightLut, 30.0f);
		C3D_LightEnvLut(&g_texenv.objLightEnv, GPU_LUT_D0, GPU_LUTINPUT_LN,
						false, &g_texenv.objLightLut);

		/* Material — strong specular, modest diffuse. We don't sample
		 * FRAGMENT_PRIMARY_COLOR (diffuse stays in the legacy TEX0 ×
		 * PRIMARY path), only FRAGMENT_SECONDARY_COLOR (specular). */
		{
			static const C3D_Material s_objMaterial = {
				{ 0.0f, 0.0f, 0.0f },  /* ambient — unused */
				{ 0.0f, 0.0f, 0.0f },  /* diffuse — unused */
				{ 0.6f, 0.6f, 0.6f },  /* specular0 — moving shine */
				{ 0.0f, 0.0f, 0.0f },  /* specular1 */
				{ 0.0f, 0.0f, 0.0f },  /* emission */
			};
			C3D_LightEnvMaterial(&g_texenv.objLightEnv, &s_objMaterial);
		}

		C3D_LightInit(&g_texenv.objLight, &g_texenv.objLightEnv);
		C3D_LightColor(&g_texenv.objLight, 1.0f, 1.0f, 1.0f);

		/* Positional light far up + forward — same convention as the
		 * earlier wall light. Distance falloff is dot-based via the
		 * LUT, not range-based, so absolute coords don't matter much. */
		{
			C3D_FVec pos = FVec4_New(500.0f, 500.0f, 200.0f, 1.0f);
			C3D_LightPosition(&g_texenv.objLight, &pos);
		}

		g_texenv.objLightReady = true;
	}

	g_shader.shaderReady = true;
	return true;
}

void c3d_renderer_cleanup(void)
{
	/* The targets go before the shader and before C3D_Fini (c3d_context_exit
	 * calls this first): citro3d's target list is context state, and freeing it
	 * after C3D_Fini would be freeing into a torn-down allocator. Whatever the
	 * last mode was, this frees whichever top pair is live plus the bottom
	 * target, and nulls every pointer that could name one — including the ones
	 * the frame state and a queued clear still hold.
	 *
	 * The GPU has to be finished with them first. C3D_FrameEnd(0) flushes the last
	 * frame but does not wait for it, so the draws and the display transfer that
	 * read a target's colour buffer can still be queued when the app exits, and
	 * C3D_RenderTargetDelete hands that linear memory straight back to the
	 * allocator. Issue #8 made this worth fixing rather than merely untidy: the
	 * wide target is a single 240x800 colour+depth image, ~1.5 MB that the next
	 * allocation can be handed over while the panel is still reading it.
	 *
	 * An open frame is closed first — FrameSync on a frame that was never ended
	 * would wait on work that has not been submitted yet.
	 *
	 * The two waits are not guarded alike, deliberately:
	 * - C3D_FrameSync() waits for OUR command queue to drain. It needs nothing
	 *   from the LCD and nothing from the HOME menu, so it runs unconditionally;
	 *   c3d_set_top_mode already calls it, unguarded, on every mode switch.
	 * - gspWaitForVBlank() needs VBlank events, which stop being ours once the app
	 *   is closing. c3d_release_level_cache (04_hud_screen.inc) records the
	 *   measured incident: waiting for the GPU after HOME -> Close Software hung
	 *   teardown with the music still playing, because the HOME menu holds the GPU
	 *   by then. That path skips the wait for the same reason, and so does this. */
	if (g_frame.inFrame)
	{
		C3D_FrameEnd(0);
		g_frame.inFrame = false;
	}
	C3D_FrameSync();
	if (!aptShouldClose())
		gspWaitForVBlank();

	free_top_targets();

	if (g_frame.targetBottom)
	{
		C3D_RenderTargetDelete(g_frame.targetBottom);
		g_frame.targetBottom = nullptr;
	}

	if (g_shader.shaderReady)
	{
		shaderProgramFree(&g_shader.shaderProgram);
		g_shader.shaderReady = false;
	}
	if (g_shader.shaderDVLB)
	{
		DVLB_Free(g_shader.shaderDVLB);
		g_shader.shaderDVLB = nullptr;
	}
}
