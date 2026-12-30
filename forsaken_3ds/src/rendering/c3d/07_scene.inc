/* ============================================================================
 * 07_scene.inc -- part of render_c3d.cpp (SINGLE TRANSLATION UNIT).
 *
 * Render init / cleanup / flip, scene begin / end and GPU state
 * management.
 *
 * Not a standalone header: no include guard and no includes of its own. It is
 * #included in a fixed order from render_c3d.cpp, which says why.
 * ========================================================================== */

/*===================================================================
	Render init / cleanup / flip
===================================================================*/

static void detect_caps(void)
{
	caps.anisotropic = 0.0f;
}

bool render_init(render_info_t *info)
{
	detect_caps();
	build_gamma_table(1.0);
	/* C3D_Init already called by c3d_context_init() stub */
	if (!c3d_renderer_init())
		return false;

	/* Wipe the VRAM framebuffers via the GPU before any engine code
	 * can render.  gfxInit(..., true) hands us framebuffers backed by
	 * VRAM which comes up holding whatever was last written to those
	 * addresses — GPU debris, the previous .3dsx's render target,
	 * uninitialised noise.  The engine's title-screen load takes
	 * ~2 seconds during which the top framebuffer would otherwise
	 * display garbage, and the bottom screen would stay garbage until
	 * the gameplay HUD first drew over it.
	 *
	 * CPU memset is unsafe at this stage — the VRAM mapping is not
	 * fully writable from CPU before the first GPU frame, so naive
	 * memset crashes with a data abort on FAR=0x1f300000.
	 *
	 * The GPU-side pattern: C3D_RenderTargetClear queues a clear
	 * command, but the clear only actually executes once the target
	 * is bound via C3D_FrameDrawOn inside a frame, and the cleared
	 * pixels only reach the visible buffer after C3D_FrameEnd
	 * triggers display transfer.  Bind every target each frame and
	 * run a few frame cycles to catch both halves of the
	 * double-buffer pair on top + bottom. */
	{
		int i;
		for (i = 0; i < 3; i++)
		{
			C3D_FrameBegin(C3D_FRAME_SYNCDRAW);

			/* The top target(s) in force. Normally the eye pair; after a
			 * render_mode_select that happened while wide mode was on, the single
			 * wide one (c3d_set_top_mode, 05_shader.inc) — at either size, 240 or
			 * 480 across depending on the AA setting, which is why this clears the
			 * live target rather than a geometry it assumes. Clearing a null target
			 * would be a crash, so this asks rather than assuming. */
			C3D_RenderTargetClear(top_target(), C3D_CLEAR_ALL, 0x000000FF, 0xFFFFFF);
			C3D_FrameDrawOn(top_target());

			if (g_frame.targetRight)
			{
				C3D_RenderTargetClear(g_frame.targetRight, C3D_CLEAR_ALL, 0x000000FF, 0xFFFFFF);
				C3D_FrameDrawOn(g_frame.targetRight);
			}

			C3D_RenderTargetClear(g_frame.targetBottom, C3D_CLEAR_ALL, 0x000000FF, 0xFFFFFF);
			C3D_FrameDrawOn(g_frame.targetBottom);

			C3D_FrameEnd(0);
		}
	}

	info->ok_to_render = true;
	return true;
}

void render_cleanup(render_info_t *info)
{
	/* Cleanup handled by c3d_context_exit() stub */
	info->ok_to_render = false;
}

bool render_mode_select(render_info_t *info)
{
	render_cleanup(info);
	if (!platform_init_video())
		return false;
	return render_init(info);
}

bool render_reset(render_info_t *info)
{
	(void)info;
	return false;
}

void render_set_filter(bool red, bool green, bool blue)
{
	/* No-op on citro3d — software anaglyph removed.
	 * Hardware stereo uses separate render targets instead of color masking.
	 * Function retained because shared code in oct2.cpp calls it. */
	(void)red; (void)green; (void)blue;
}

bool render_flip(render_info_t *info)
{
	/* platform_render_present calls our c3d_present which calls
	 * C3D_FrameEnd if a frame is active */
	platform_render_present(info);
	return true;
}

const char *render_error_description(int e)
{
	(void)e;
	return nullptr;
}

/*===================================================================
	Scene begin / end
===================================================================*/


bool FSBeginScene(void)
{
	static int s_first_begin_scene = 1;
	if (s_first_begin_scene) {
		s_first_begin_scene = 0;
	}
	/* Single-pass stereo vertex memo (STEREO_REPLAY): the left eye
	 * records converted ranges keyed by stable batch identity; the
	 * right eye reuses them with its own live uniforms and draw
	 * order. The old whole-list replay (replay_display_list +
	 * draw-skipping) is gone: it dropped inset/HUD draws on one eye
	 * and broke on per-eye culling differences. Here no draw is ever
	 * skipped — only the vertex-conversion memcpy, on memo hits. */
	smemo_begin_frame();
	/* Gated on 3DS stereo: mono frames must not pay the record cost. */
	/* A frame is hardware stereo only while the slider is up
	 * (stereo_enabled, refreshed every frame) and the technique is 3DS
	 * stereo. stereo_mode alone is the saved technique choice: it stays
	 * STEREO_MODE_3DS after the slider goes down, which used to keep the
	 * mono persistent cache off for good.
	 *
	 * This gate no longer lags a transition by a frame. It used to: the slider was
	 * read further down the render path, after FSBeginScene had already chosen the
	 * memo mode from the previous frame's stereo state. platform_update_top_screen
	 * (platform_3ds/main_3ds.cpp) now runs BEFORE FSBeginScene in both
	 * DisplayTitle and MainGameRender, so stereo_enabled here is this frame's
	 * decision and the panel is already in the mode it describes — wide mode
	 * included, which leaves it false. Both caches are correct in either kind of
	 * frame, only the cost differs. */
	const bool stereo_frame = render_info.stereo_enabled &&
		render_info.stereo_mode == STEREO_MODE_3DS;
	g_frame.memoMode = stereo_frame ? SMEMO_RECORD : SMEMO_OFF;
	g_frame.memoSuspended = false;
	/* Slider gate: mono only (see g_persist.active comment). */
	g_persist.active = !stereo_frame;
	g_scratch.scratchUsed = 0;
	if (!g_frame.inFrame)
	{
		/* The frame opens on whichever top-screen target is live: the single wide
		 * one in 800px mode, the left eye otherwise — 240 across, or 480 with 2x
		 * antialiasing. C3D_FrameDrawOn gives it the whole-target viewport whatever
		 * its size, which is what the wide and AA viewport mapping in 08_viewport.inc
		 * expects to start from: the supersample is the same NDC spread over twice the
		 * samples across, so nothing here has to know the scale to open the frame
		 * correctly.
		 *
		 * Wide mode is mono by construction (platform_update_top_screen leaves
		 * stereo_enabled false), so the stereo_frame gate above is already false
		 * and neither the memo nor the eye transfer runs in a wide frame. */
		C3D_RenderTarget *top = top_target();
		if (!top)
			return false;		/* no top target: nothing sane can be drawn this frame */

		C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
		C3D_RenderTargetClear(top, C3D_CLEAR_ALL, 0x000000FF, 0xFFFFFF);
		C3D_FrameDrawOn(top);
		g_frame.targetCurrent = top;
		C3D_BindProgram(&g_shader.shaderProgram);

		/* Initialize GPU state for the frame — without this, the first
		 * draw call operates on uninitialized GPU registers */
		{
			C3D_AttrInfo *ai = C3D_GetAttrInfo();
			AttrInfo_Init(ai);
			AttrInfo_AddLoader(ai, 0, GPU_FLOAT, 3);  /* v0: pos */
			AttrInfo_AddLoader(ai, 1, GPU_FLOAT, 4);  /* v1: color */
			AttrInfo_AddLoader(ai, 2, GPU_FLOAT, 2);  /* v2: texcoord */
		}
		{
			C3D_TexEnv *env = C3D_GetTexEnv(0);
			C3D_TexEnvInit(env);
			C3D_TexEnvSrc(env, C3D_Both, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
			C3D_TexEnvFunc(env, C3D_Both, GPU_REPLACE);
		}
		C3D_DepthTest(true, GPU_LESS, s_colorMask);
		C3D_CullFace(GPU_CULL_FRONT_CCW);
		C3D_DepthMap(true, 1.0f, 1.0f);

		/* Reset TexEnv cache — force first draw to set up GPU state */
		g_texenv.lastBoundTexture = nullptr;
		g_texenv.lastTexEnvTextured = false;
		g_texenv.lastTexEnvMode = TEXENV_MODE_NONE;
		g_texenv.lastMatClass = -1;
		g_texenv.lastPhaseBucket = -1;

		/* Initialize modelView uniform (register 4) to identity, so
		 * draws before the first upload_matrices (which writes
		 * world_matrix there) see no model transform. */
		/* Write identity to modelView uniform (register 4) via GPUCMD */
		{
			float id[16] = {
				1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1
			};
			GPUCMD_AddWrite(GPUREG_VSH_FLOATUNIFORM_CONFIG, 0x80000000 | UNIFORM_MODELVIEW);
			GPUCMD_AddWrites(GPUREG_VSH_FLOATUNIFORM_DATA, (u32*)id, 16);
		}

#if defined(GPU_LIGHTING)
		c3d_clear_xlights();
#endif

		g_frame.inFrame = true;
		g_frame.pendingClearTarget = nullptr;
	}
	return true;
}

bool FSEndScene(void) { return true; }

/*===================================================================
	GPU state management
===================================================================*/

void reset_trans(void)
{
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD,
		GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
	_additive_blend_active = false;
}

void reset_zbuff(void)
{
	C3D_DepthTest(true, GPU_LESS, s_colorMask);
}

void disable_zbuff_write(void)
{
	/* Write color only (no depth), respecting anaglyph channel mask */
	GPU_WRITEMASK mask = (GPU_WRITEMASK)(s_colorMask & ~GPU_WRITE_DEPTH);
	C3D_DepthTest(true, GPU_LESS, mask);
}

void disable_zbuff(void)
{
	GPU_WRITEMASK mask = (GPU_WRITEMASK)(s_colorMask & ~GPU_WRITE_DEPTH);
	C3D_DepthTest(false, GPU_ALWAYS, mask);
}

void cull_none(void)
{
	C3D_CullFace(GPU_CULL_NONE);
}

void reset_cull(void)
{
	/* Default: cull back faces. Game's CW-front = PICA200's CCW-back.
	 * So cull PICA200's front (= game's back). */
	C3D_CullFace(GPU_CULL_FRONT_CCW);
}

void set_normal_states(void)
{
	reset_zbuff();
	reset_trans();
	_additive_blend_active = false;
}

void set_alpha_states(void)
{
	disable_zbuff_write();
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD,
		GPU_SRC_ALPHA, GPU_ONE, GPU_SRC_ALPHA, GPU_ONE);
	_additive_blend_active = true;
}

void set_whiteout_state(void)
{
	disable_zbuff_write();
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD,
		GPU_SRC_ALPHA, GPU_ONE, GPU_SRC_ALPHA, GPU_ONE);
}
