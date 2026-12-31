/* ============================================================================
 * 14_automap.inc -- part of render_c3d.cpp (SINGLE TRANSLATION UNIT).
 *
 * The bottom-screen level map pass (c3d_automap_draw): its own two-program
 * shader (shaders/automap.v.pica, automap.g.pica), the order of the map's
 * draws, and the restore of every piece of GPU state it touches.
 *
 * Not a standalone header: no include guard and no includes of its own. It is
 * #included in a fixed order from render_c3d.cpp, which says why.
 * ========================================================================== */

/*===================================================================
	Bottom-screen level map

	automap_3ds.cpp decides what to show (AutomapFrame); this draws it on
	the bottom target, once per frame, between c3d_hud_begin_bottom (which
	cleared the target to black) and the bottom screen's 2D text pass:

	  1. fills: the surfaces of the groups that can reach the map
		 rectangle (automap_3ds.cpp culls each group's box against it and
		 the depth range), translucent (alpha blended, no depth test or
		 write, both faces), contiguous parts in one draw, groups bottom-up
		 as the generator ordered them; then the bike's room again, a
		 little brighter
	  2. edges: major outlines and doorframes, then dimmer minor contours,
		 as screen-space ribbons expanded by the geometry shader, one draw
		 each per batch, the counts of the current level of detail
	  3. the bike marker: dark disc, outline, body, dorsal fin
	  (1-3 scissored to the map rectangle, logical y 20..187; below the FAR
	  level of detail the projection's z clips everything outside the
	  frame's depth range around the bike, so layers far above or below it
	  cost no fill rate)
	  4. toolbar / tab button boxes, unscissored; their labels are 2D text
		 drawn after this returns.

	Both programs share the vertex shader (a GPU_SHORT x4 vertex: position
	and height-palette coordinate); the geometry shader turns each edge's
	index pair into a quad. The map's vertex uniforms live in c64.., which
	the game shader never uses, and its geometry uniforms in the geometry
	register file, so nothing of the game's uniform state changes. What
	does change -- program, attribute layout and buffers, depth test and
	write mask, culling, blending, alpha test, TexEnv (and the renderer's
	TexEnv cache), scissor -- is put back by automap_restore_state before
	the bottom 2D pass, to exactly what c3d_hud_begin_bottom left. The one
	exception is the fragment-light binding: the map unbinds it and it
	stays unbound, which nothing untextured reads; the TexEnv cache is
	reset, so the next object draw (TexEnvState::configure_object) binds
	it again and the next textured draw reconfigures.
===================================================================*/

namespace {

/* automap.v.pica uniform registers */
constexpr int AMAP_U_MVP = 64;
constexpr int AMAP_U_DEPTH = 68;
constexpr int AMAP_U_PAL0 = 69;
constexpr int AMAP_U_PAL01 = 70;
constexpr int AMAP_U_PAL12 = 71;
constexpr int AMAP_U_PARAMS = 72;
constexpr int AMAP_U_CONSTS = 73;
/* automap.g.pica uniform registers */
constexpr int AMAP_G_SCREEN = 0;
constexpr int AMAP_G_WIDTH = 1;
constexpr int AMAP_G_CONSTS = 2;
constexpr u8 AMAP_GSH_STRIDE = 4;		/* 2 outputs x 2 vertices per edge */

/* Height palette (burnt orange -> amber -> green) and the pass constants. */
constexpr float AMAP_PAL[ 3 ][ 3 ] = {
	{ 0xE6 / 255.0F, 0x6B / 255.0F, 0x32 / 255.0F },
	{ 0xE6 / 255.0F, 0xBC / 255.0F, 0x50 / 255.0F },
	{ 0x59 / 255.0F, 0xCB / 255.0F, 0x76 / 255.0F },
};
constexpr float AMAP_FILL_ALPHA = 0.16F;
constexpr float AMAP_ROOM_ALPHA = 0.12F;	/* the bike's room, drawn again */
constexpr float AMAP_FILL_MIN_FADE = 0.25F;
constexpr float AMAP_MAJOR_BRIGHT = 1.3F;
constexpr float AMAP_MINOR_ALPHA = 0.5F;
constexpr float AMAP_EDGE_MIN_FADE = 0.2F;
constexpr float AMAP_MAJOR_HALF_WIDTH = 0.65F;	/* pixels: 1.3 px lines */
constexpr float AMAP_MINOR_HALF_WIDTH = 0.5F;
constexpr float AMAP_PALETTE_SCALE = 2.0F / 255.0F;	/* colour byte -> [0, 2] */
/* the portrait bottom target: pixels per clip unit along clip x / y */
constexpr float AMAP_CLIP_PX_X = 120.0F;
constexpr float AMAP_CLIP_PX_Y = 160.0F;
constexpr float AMAP_CLIP_PX_X_INV = 1.0F / AMAP_CLIP_PX_X;
constexpr float AMAP_CLIP_PX_Y_INV = 1.0F / AMAP_CLIP_PX_Y;

/* Logical map rectangle (rows 20..187 of 320 x 240), as a scissor box in
 * the 240 x 320 portrait target, the way FSSetViewPort maps sub-rects. */
constexpr u32 AMAP_SCISSOR_X0 = 240 - 188;
constexpr u32 AMAP_SCISSOR_X1 = 240 - 20;
constexpr u32 AMAP_SCISSOR_Y0 = 0;
constexpr u32 AMAP_SCISSOR_Y1 = 320;

/* The bike marker in marker units (one logical pixel along the bike's
 * right / up / forward axes): an arrow 12 pixels nose to tail in the
 * bike's wing plane, notched at the tail, and a dorsal fin, so pitch,
 * roll and pointing at the viewer stay readable. Behind it a dark disc,
 * in screen axes (x, y pixels), keeps it visible over bright outlines. */
const int16_t AMAP_MARKER_VERTS[] = {
	/* arrow: nose, left wing, notch, right wing */
	0, 0, 7, 0,   -5, 0, -5, 0,   0, 0, -2, 0,   5, 0, -5, 0,
	/* fin: front foot, top, rear foot */
	0, 0, 3, 0,   0, 4, -4, 0,   0, 0, -4, 0,
	/* disc: centre and eight rim points (screen pixels) */
	0, 0, 0, 0,
	10, 0, 0, 0,   7, 7, 0, 0,   0, 10, 0, 0,   -7, 7, 0, 0,
	-10, 0, 0, 0,  -7, -7, 0, 0, 0, -10, 0, 0,  7, -7, 0, 0,
};
const u16 AMAP_MARKER_IDX[] = {
	0, 1, 2, 0, 2, 3,			/* arrow */
	4, 5, 6,					/* fin */
	7, 8, 9, 7, 9, 10, 7, 10, 11, 7, 11, 12,	/* disc */
	7, 12, 13, 7, 13, 14, 7, 14, 15, 7, 15, 8,
};
constexpr int AMAP_MARKER_ARROW_FIRST = 0;
constexpr int AMAP_MARKER_FIN_FIRST = 6;
constexpr int AMAP_MARKER_DISC_FIRST = 9;
constexpr float AMAP_MARKER_OUTLINE = 1.5F;

constexpr int AMAP_BUTTON_VERTS = 4 * 5;	/* box + four 1-pixel frame bars */
constexpr int AMAP_BUTTON_INDICES = 6 * 5;

/* The map pass's GPU objects (one instance, g_amapgpu): the two shader
 * programs, the marker mesh and the per-frame button boxes in linear
 * memory, created on first use; a failure there leaves the map undrawn
 * for the rest of the run (the 2D text still draws). Used by
 * c3d_automap_draw only. */
class AutomapGpu {
	public:
	bool init();
	void draw( const AutomapFrame &f );

	private:
	void bind_vertices( const void *verts );
	void set_rows( const float rows[][ 4 ], int n_rows, const float *clip = nullptr );
	void set_colour( float r, float g, float b, float alpha, float bright, float min_fade );
	void set_palette( float alpha, float bright, float min_fade );
	void draw_marker( const AutomapFrame &f );
	void draw_buttons( const AutomapFrame &f );

	DVLB_s			*dvlb = nullptr;
	shaderProgram_s	fill = {};
	shaderProgram_s	edge = {};
	int16_t			*marker = nullptr;		/* AMAP_MARKER_NVERTS short4 */
	u16				*marker_idx = nullptr;	/* AMAP_MARKER_IDX */
	int16_t			*buttons = nullptr;		/* AUTOMAP_MAX_BUTTONS boxes */
	u16				*button_idx = nullptr;
	bool			ready = false;
	bool			failed = false;
};

AutomapGpu g_amapgpu;

bool AutomapGpu::init()
{
	if( ready || failed )
		return ready;
	failed = true;
	dvlb = DVLB_ParseFile( (u32 *)automap_shbin, automap_shbin_len );
	if( !dvlb || dvlb->numDVLE < 2 )
		return false;
	shaderProgramInit( &fill );
	shaderProgramInit( &edge );
	if( shaderProgramSetVsh( &fill, &dvlb->DVLE[ 0 ] ) < 0 ||
		shaderProgramSetVsh( &edge, &dvlb->DVLE[ 0 ] ) < 0 ||
		shaderProgramSetGsh( &edge, &dvlb->DVLE[ 1 ], AMAP_GSH_STRIDE ) < 0 )
		return false;

	size_t mbytes = sizeof( AMAP_MARKER_VERTS );
	size_t ibytes = ( sizeof( AMAP_MARKER_IDX ) + 3 ) & ~(size_t)3;
	size_t bbytes = AUTOMAP_MAX_BUTTONS * AMAP_BUTTON_VERTS * 4 * sizeof( int16_t );
	size_t bibytes = AUTOMAP_MAX_BUTTONS * AMAP_BUTTON_INDICES * sizeof( u16 );
	marker = (int16_t *)linearAlloc( mbytes + ibytes + bbytes + bibytes );
	if( !marker )
		return false;
	marker_idx = (u16 *)( (u8 *)marker + mbytes );
	buttons = (int16_t *)( (u8 *)marker_idx + ibytes );
	button_idx = (u16 *)( (u8 *)buttons + bbytes );
	memcpy( marker, AMAP_MARKER_VERTS, mbytes );
	memcpy( marker_idx, AMAP_MARKER_IDX, sizeof( AMAP_MARKER_IDX ) );
	for( int b = 0; b < AUTOMAP_MAX_BUTTONS; b++ )
	{
		for( int q = 0; q < 5; q++ )
		{
			u16 *ix = button_idx + b * AMAP_BUTTON_INDICES + q * 6;
			u16 v = (u16)( b * AMAP_BUTTON_VERTS + q * 4 );
			ix[ 0 ] = v; ix[ 1 ] = v + 1; ix[ 2 ] = v + 2;
			ix[ 3 ] = v; ix[ 4 ] = v + 2; ix[ 5 ] = v + 3;
		}
	}
	GSPGPU_FlushDataCache( marker, mbytes + ibytes + bbytes + bibytes );
	ready = true;
	failed = false;
	return true;
}

void AutomapGpu::bind_vertices( const void *verts )
{
	C3D_BufInfo *bi = C3D_GetBufInfo();
	BufInfo_Init( bi );
	BufInfo_Add( bi, verts, 4 * sizeof( int16_t ), 1, 0x0 );
}

/* Projection: logical-pixel rows (x, y) through the bottom target's tilted
 * orthographic projection (the 2D path's Mtx_OrthoTilt), z = 0. A third
 * row, if given, is the depth fade row. A clip row replaces clip-space z
 * with -0.5 - 0.5 * value, so the GPU clips everything whose value lies
 * outside [-1, 1] (the clip volume's z is [-1, 0]). */
void AutomapGpu::set_rows( const float rows[][ 4 ], int n_rows, const float *clip )
{
	C3D_Mtx ortho, local, mvp;
	Mtx_OrthoTilt( &ortho, 0.0f, (float)AUTOMAP_W, (float)AUTOMAP_H, 0.0f, -1.0f, 1.0f, true );
	Mtx_Zeros( &local );
	for( int r = 0; r < 2; r++ )
	{
		local.r[ r ].x = rows[ r ][ 0 ];
		local.r[ r ].y = rows[ r ][ 1 ];
		local.r[ r ].z = rows[ r ][ 2 ];
		local.r[ r ].w = rows[ r ][ 3 ];
	}
	local.r[ 3 ].w = 1.0f;
	Mtx_Multiply( &mvp, &ortho, &local );
	if( clip )
	{
		mvp.r[ 2 ].x = -0.5f * clip[ 0 ];
		mvp.r[ 2 ].y = -0.5f * clip[ 1 ];
		mvp.r[ 2 ].z = -0.5f * clip[ 2 ];
		mvp.r[ 2 ].w = -0.5f - 0.5f * clip[ 3 ];
	}
	C3D_FVUnifMtx4x4( GPU_VERTEX_SHADER, AMAP_U_MVP, &mvp );
	if( n_rows > 2 )
		C3D_FVUnifSet( GPU_VERTEX_SHADER, AMAP_U_DEPTH, rows[ 2 ][ 0 ], rows[ 2 ][ 1 ], rows[ 2 ][ 2 ], rows[ 2 ][ 3 ] );
	else
		C3D_FVUnifSet( GPU_VERTEX_SHADER, AMAP_U_DEPTH, 0.0f, 0.0f, 0.0f, 0.0f );
}

void AutomapGpu::set_colour( float r, float g, float b, float alpha, float bright, float min_fade )
{
	C3D_FVUnifSet( GPU_VERTEX_SHADER, AMAP_U_PAL0, r, g, b, 1.0f );
	C3D_FVUnifSet( GPU_VERTEX_SHADER, AMAP_U_PAL01, 0.0f, 0.0f, 0.0f, 0.0f );
	C3D_FVUnifSet( GPU_VERTEX_SHADER, AMAP_U_PAL12, 0.0f, 0.0f, 0.0f, 0.0f );
	C3D_FVUnifSet( GPU_VERTEX_SHADER, AMAP_U_PARAMS, alpha, bright, min_fade, AMAP_PALETTE_SCALE );
}

void AutomapGpu::set_palette( float alpha, float bright, float min_fade )
{
	const float ( &p )[ 3 ][ 3 ] = AMAP_PAL;
	C3D_FVUnifSet( GPU_VERTEX_SHADER, AMAP_U_PAL0, p[ 0 ][ 0 ], p[ 0 ][ 1 ], p[ 0 ][ 2 ], 1.0f );
	C3D_FVUnifSet( GPU_VERTEX_SHADER, AMAP_U_PAL01, p[ 1 ][ 0 ] - p[ 0 ][ 0 ], p[ 1 ][ 1 ] - p[ 0 ][ 1 ], p[ 1 ][ 2 ] - p[ 0 ][ 2 ], 0.0f );
	C3D_FVUnifSet( GPU_VERTEX_SHADER, AMAP_U_PAL12, p[ 2 ][ 0 ] - p[ 1 ][ 0 ], p[ 2 ][ 1 ] - p[ 1 ][ 1 ], p[ 2 ][ 2 ] - p[ 1 ][ 2 ], 0.0f );
	C3D_FVUnifSet( GPU_VERTEX_SHADER, AMAP_U_PARAMS, alpha, bright, min_fade, AMAP_PALETTE_SCALE );
}

void AutomapGpu::draw_marker( const AutomapFrame &f )
{
	bind_vertices( marker );
	float rows[ 2 ][ 4 ];
	/* dark disc in screen axes */
	rows[ 0 ][ 0 ] = 1.0f; rows[ 0 ][ 1 ] = 0.0f; rows[ 0 ][ 2 ] = 0.0f; rows[ 0 ][ 3 ] = f.marker_rows[ 0 ][ 3 ];
	rows[ 1 ][ 0 ] = 0.0f; rows[ 1 ][ 1 ] = 1.0f; rows[ 1 ][ 2 ] = 0.0f; rows[ 1 ][ 3 ] = f.marker_rows[ 1 ][ 3 ];
	set_rows( rows, 2 );
	set_colour( 0.0f, 0.0f, 0.0f, 0.7f, 1.0f, 1.0f );
	C3D_DrawElements( GPU_TRIANGLES, 24, C3D_UNSIGNED_SHORT, marker_idx + AMAP_MARKER_DISC_FIRST );
	/* outline: the arrow and fin, larger, near black */
	for( int r = 0; r < 2; r++ )
	{
		for( int k = 0; k < 3; k++ )
			rows[ r ][ k ] = f.marker_rows[ r ][ k ] * AMAP_MARKER_OUTLINE;
		rows[ r ][ 3 ] = f.marker_rows[ r ][ 3 ];
	}
	set_rows( rows, 2 );
	set_colour( 0.0f, 0.08f, 0.0f, 1.0f, 1.0f, 1.0f );
	C3D_DrawElements( GPU_TRIANGLES, 9, C3D_UNSIGNED_SHORT, marker_idx + AMAP_MARKER_ARROW_FIRST );
	/* body and fin */
	set_rows( f.marker_rows, 2 );
	if( f.marker_stale )
		set_colour( 0.5f, 0.6f, 0.5f, 1.0f, 1.0f, 1.0f );
	else
		set_colour( 0.3f, 1.0f, 0.35f, 1.0f, 1.0f, 1.0f );
	C3D_DrawElements( GPU_TRIANGLES, 6, C3D_UNSIGNED_SHORT, marker_idx + AMAP_MARKER_ARROW_FIRST );
	set_colour( 0.85f, 1.0f, 0.85f, 1.0f, 1.0f, 1.0f );
	C3D_DrawElements( GPU_TRIANGLES, 3, C3D_UNSIGNED_SHORT, marker_idx + AMAP_MARKER_FIN_FIRST );
}

void AutomapGpu::draw_buttons( const AutomapFrame &f )
{
	int n = f.num_buttons;
	if( n <= 0 )
		return;
	for( int b = 0; b < n; b++ )
	{
		const AutomapButton &bt = f.buttons[ b ];
		int16_t *v = buttons + b * AMAP_BUTTON_VERTS * 4;
		const int16_t x0i = bt.x0 + 1, x1i = bt.x1 - 1, y0i = bt.y0 + 1, y1i = bt.y1 - 1;
		const int16_t boxes[ 5 ][ 4 ] = {
			{ bt.x0, bt.y0, bt.x1, bt.y1 },		/* fill */
			{ bt.x0, bt.y0, bt.x1, y0i },		/* frame */
			{ bt.x0, y1i, bt.x1, bt.y1 },
			{ bt.x0, bt.y0, x0i, bt.y1 },
			{ x1i, bt.y0, bt.x1, bt.y1 },
		};
		for( int q = 0; q < 5; q++ )
		{
			int16_t *w = v + q * 16;
			const int16_t *bx = boxes[ q ];
			w[ 0 ] = bx[ 0 ]; w[ 1 ] = bx[ 1 ]; w[ 2 ] = 0; w[ 3 ] = 0;
			w[ 4 ] = bx[ 2 ]; w[ 5 ] = bx[ 1 ]; w[ 6 ] = 0; w[ 7 ] = 0;
			w[ 8 ] = bx[ 2 ]; w[ 9 ] = bx[ 3 ]; w[ 10 ] = 0; w[ 11 ] = 0;
			w[ 12 ] = bx[ 0 ]; w[ 13 ] = bx[ 3 ]; w[ 14 ] = 0; w[ 15 ] = 0;
		}
	}
	/* No flush here: C3D_FrameEnd flushes the whole linear heap before the
	 * GPU runs this frame's commands, as it does for the vertex scratch. */
	bind_vertices( buttons );
	const float rows[ 2 ][ 4 ] = { { 1.0f, 0.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f, 0.0f } };
	set_rows( rows, 2 );
	for( int b = 0; b < n; b++ )
	{
		if( f.buttons[ b ].pressed )
			set_colour( 0.16f, 0.42f, 0.2f, 1.0f, 1.0f, 1.0f );
		else
			set_colour( 0.09f, 0.1f, 0.12f, 1.0f, 1.0f, 1.0f );
		C3D_DrawElements( GPU_TRIANGLES, 6, C3D_UNSIGNED_SHORT, button_idx + b * AMAP_BUTTON_INDICES );
	}
	set_colour( 0.42f, 0.44f, 0.5f, 1.0f, 1.0f, 1.0f );
	for( int b = 0; b < n; b++ )
		C3D_DrawElements( GPU_TRIANGLES, 24, C3D_UNSIGNED_SHORT, button_idx + b * AMAP_BUTTON_INDICES + 6 );
}

void AutomapGpu::draw( const AutomapFrame &f )
{
	const amap::Map *m = f.map;

	/* state for every map draw */
	C3D_LightEnvBind( nullptr );
	C3D_TexEnv *env = C3D_GetTexEnv( 0 );
	C3D_TexEnvInit( env );
	C3D_TexEnvSrc( env, C3D_Both, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR );
	C3D_TexEnvFunc( env, C3D_Both, GPU_REPLACE );
	C3D_TexEnvInit( C3D_GetTexEnv( 1 ) );
	C3D_TexEnvInit( C3D_GetTexEnv( 2 ) );
	C3D_DepthTest( false, GPU_ALWAYS, GPU_WRITE_COLOR );
	C3D_CullFace( GPU_CULL_NONE );
	C3D_AlphaTest( false, GPU_ALWAYS, 0 );
	C3D_AlphaBlend( GPU_BLEND_ADD, GPU_BLEND_ADD,
		GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA );

	C3D_BindProgram( &fill );
	{
		C3D_AttrInfo *ai = C3D_GetAttrInfo();
		AttrInfo_Init( ai );
		AttrInfo_AddLoader( ai, 0, GPU_SHORT, 4 );
	}
	C3D_FVUnifSet( GPU_VERTEX_SHADER, AMAP_U_CONSTS, 0.0f, 1.0f, 0.0f, 0.0f );

	if( m )
	{
		int lod = f.lod;
		if( lod < 0 || lod >= amap::NUM_LODS )
			lod = amap::LOD_MEDIUM;
		C3D_SetScissor( GPU_SCISSOR_NORMAL, AMAP_SCISSOR_X0, AMAP_SCISSOR_Y0, AMAP_SCISSOR_X1, AMAP_SCISSOR_Y1 );
		set_rows( f.map_rows, 3, f.clip_row );

		/* 1. fills: the visible groups' parts, contiguous ones as one draw */
		set_palette( AMAP_FILL_ALPHA, 1.0f, AMAP_FILL_MIN_FADE );
		if( f.fill_order )
		{
			int run_batch = -1;
			u32 run_first = 0, run_count = 0;
			for( int i = 0; i <= f.num_fill_order; i++ )
			{
				const amap::Part *pt = nullptr;
				if( i < f.num_fill_order )
				{
					pt = &m->parts[ f.fill_order[ i ] ];
					if( !( f.visible[ pt->group >> 5 ] & ( 1u << ( pt->group & 31 ) ) ) || pt->fill_count == 0 )
						continue;
					if( run_count && pt->batch == run_batch && pt->fill_first == run_first + run_count )
					{
						run_count += pt->fill_count;
						continue;
					}
				}
				if( run_count )
				{
					const amap::Batch &bt = m->batches[ run_batch ];
					bind_vertices( m->data + bt.vertex_offset );
					C3D_DrawElements( GPU_TRIANGLES, run_count, C3D_UNSIGNED_SHORT, m->data + bt.fill_offset + run_first * 2 );
				}
				run_count = 0;
				if( pt )
				{
					run_batch = pt->batch;
					run_first = pt->fill_first;
					run_count = pt->fill_count;
				}
			}
		}
		else
		{
			for( int b = 0; b < m->num_batches; b++ )
			{
				const amap::Batch &bt = m->batches[ b ];
				if( bt.fill_count == 0 )
					continue;
				bind_vertices( m->data + bt.vertex_offset );
				C3D_DrawElements( GPU_TRIANGLES, bt.fill_count, C3D_UNSIGNED_SHORT, m->data + bt.fill_offset );
			}
		}
		if( f.current_group >= 0 && f.current_group < m->num_groups )
		{
			const amap::Group &g = m->groups[ f.current_group ];
			set_palette( AMAP_ROOM_ALPHA, 1.15f, 1.0f );
			for( int p = 0; p < g.num_parts; p++ )
			{
				const amap::Part &pt = m->parts[ g.first_part + p ];
				const amap::Batch &bt = m->batches[ pt.batch ];
				if( pt.fill_count == 0 )
					continue;
				bind_vertices( m->data + bt.vertex_offset );
				C3D_DrawElements( GPU_TRIANGLES, pt.fill_count, C3D_UNSIGNED_SHORT,
					m->data + bt.fill_offset + pt.fill_first * 2 );
			}
		}

		/* 2. edges */
		C3D_BindProgram( &edge );
		C3D_FVUnifSet( GPU_GEOMETRY_SHADER, AMAP_G_SCREEN, AMAP_CLIP_PX_X, AMAP_CLIP_PX_Y, AMAP_CLIP_PX_X_INV, AMAP_CLIP_PX_Y_INV );
		C3D_FVUnifSet( GPU_GEOMETRY_SHADER, AMAP_G_CONSTS, 0.0f, 1.0f, 0.0f, 0.0f );
		C3D_FVUnifSet( GPU_VERTEX_SHADER, AMAP_U_CONSTS, 0.0f, 1.0f, 0.0f, 0.0f );
		set_rows( f.map_rows, 3, f.clip_row );
		C3D_FVUnifSet( GPU_GEOMETRY_SHADER, AMAP_G_WIDTH, AMAP_MAJOR_HALF_WIDTH, 1.0e-6f, 0.0f, 0.0f );
		set_palette( 1.0f, AMAP_MAJOR_BRIGHT, AMAP_EDGE_MIN_FADE );
		for( int b = 0; b < m->num_batches; b++ )
		{
			const amap::Batch &bt = m->batches[ b ];
			if( bt.major[ lod ] == 0 )
				continue;
			bind_vertices( m->data + bt.vertex_offset );
			C3D_DrawElements( GPU_GEOMETRY_PRIM, bt.major[ lod ], C3D_UNSIGNED_SHORT, m->data + bt.edge_offset );
		}
		C3D_FVUnifSet( GPU_GEOMETRY_SHADER, AMAP_G_WIDTH, AMAP_MINOR_HALF_WIDTH, 1.0e-6f, 0.0f, 0.0f );
		set_palette( AMAP_MINOR_ALPHA, 1.0f, AMAP_EDGE_MIN_FADE );
		for( int b = 0; b < m->num_batches; b++ )
		{
			const amap::Batch &bt = m->batches[ b ];
			if( bt.minor[ lod ] == 0 )
				continue;
			bind_vertices( m->data + bt.vertex_offset );
			C3D_DrawElements( GPU_GEOMETRY_PRIM, bt.minor[ lod ], C3D_UNSIGNED_SHORT,
				m->data + bt.edge_offset + bt.minor_first * 2 );
		}

		/* 3. the bike */
		C3D_BindProgram( &fill );
		C3D_FVUnifSet( GPU_VERTEX_SHADER, AMAP_U_CONSTS, 0.0f, 1.0f, 0.0f, 0.0f );
		if( f.marker )
			draw_marker( f );
		C3D_SetScissor( GPU_SCISSOR_DISABLE, 0, 0, 0, 0 );
	}

	/* 4. buttons */
	draw_buttons( f );
}

/* Put back what c3d_hud_begin_bottom set up for the bottom 2D pass, and
 * reset the renderer's TexEnv cache to the untextured state drawn here. */
void automap_restore_state( void )
{
	C3D_SetScissor( GPU_SCISSOR_DISABLE, 0, 0, 0, 0 );
	C3D_BindProgram( &g_shader.shaderProgram );
	{
		C3D_AttrInfo *ai = C3D_GetAttrInfo();
		AttrInfo_Init( ai );
		AttrInfo_AddLoader( ai, 0, GPU_FLOAT, 3 );
		AttrInfo_AddLoader( ai, 1, GPU_FLOAT, 4 );
		AttrInfo_AddLoader( ai, 2, GPU_FLOAT, 2 );
	}
	bind_vertex_buffer( g_scratch.scratch );
	C3D_DepthTest( true, GPU_LESS, s_colorMask );
	C3D_CullFace( GPU_CULL_FRONT_CCW );
	C3D_AlphaTest( false, GPU_ALWAYS, 0 );
	if( _additive_blend_active )
		C3D_AlphaBlend( GPU_BLEND_ADD, GPU_BLEND_ADD,
			GPU_SRC_ALPHA, GPU_ONE, GPU_SRC_ALPHA, GPU_ONE );
	else
		C3D_AlphaBlend( GPU_BLEND_ADD, GPU_BLEND_ADD,
			GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO );
	configure_texenv_none();
	g_texenv.lastTexEnvMode = TEXENV_MODE_NONE;
	g_texenv.lastTexEnvTextured = false;
	g_texenv.lastBoundTexture = nullptr;
}

} // namespace

void c3d_automap_draw( const AutomapFrame &frame )
{
	if( !g_frame.inFrame || g_frame.targetCurrent != g_frame.targetBottom )
		return;
	if( frame.map == nullptr && frame.num_buttons == 0 )
		return;
	if( !g_amapgpu.init() )
		return;
	g_amapgpu.draw( frame );
	automap_restore_state();
}

/* Linear memory to read and check a level's map companion in. The map is
 * optional, like the wall cache (02_level_cache.inc), so it gets the same
 * rule: refused unless PERSIST_LINEAR_RESERVE stays free afterwards, for
 * what the level loads later (water, sound buffers) and for the wall cache
 * itself. The caller then plays the level without a map. */
void *c3d_automap_alloc( size_t bytes )
{
	if( linearSpaceFree() < bytes + PERSIST_LINEAR_RESERVE )
		return nullptr;
	return linearAlloc( bytes );
}

/* Move the checked companion (bytes, a multiple of 16) to VRAM, where the
 * map then draws from. Besides the render targets and framebuffers nothing
 * uses VRAM, while linear memory is what the retained level-wall buffers
 * grow into until PERSIST_LINEAR_RESERVE is reached: a companion kept in
 * linear memory left them that much less room for the whole level, map
 * shown or not, and more walls were converted again every frame. The CPU
 * must not write VRAM, so the copy is a GPU transfer, made outside any
 * frame and waited for (C3D_SyncTextureCopy), so the caller can free the
 * linear copy at once. Returns the VRAM copy, or nullptr (no room, or
 * called inside a frame) to keep drawing from the linear one. */
void *c3d_automap_to_vram( const void *src, size_t bytes )
{
	if( g_frame.inFrame || ( bytes & 15 ) != 0 || bytes == 0 )
		return nullptr;
	/* The reserve first (05_shader.inc): anywhere else, the companion can keep
	 * the largest top target from fitting. */
	const bool reserved = g_frame.amapVram && !g_frame.amapVramUsed && bytes <= AMAP_VRAM_RESERVE;
	void *dst = reserved ? g_frame.amapVram : vramAlloc( bytes );
	if( reserved )
		g_frame.amapVramUsed = true;
	if( !dst )
		return nullptr;
	GSPGPU_FlushDataCache( src, (u32)bytes );
	/* one contiguous run: gap 0, any non-zero line width (in 16 bytes) */
	u32 line = ( bytes >> 4 ) > 0xFFFFu ? 0xFFFFu : (u32)( bytes >> 4 );
	C3D_SyncTextureCopy( (u32 *)src, GX_BUFFER_DIM( line, 0 ), (u32 *)dst, GX_BUFFER_DIM( line, 0 ),
		(u32)bytes, GX_TRANSFER_RAW_COPY( 1 ) );
	return dst;
}

/* Free the companion from whichever memory holds it. */
void c3d_automap_free( void *mem )
{
	uintptr_t a = (uintptr_t)mem;
	if( mem && mem == g_frame.amapVram )
		g_frame.amapVramUsed = false;
	else if( a >= OS_VRAM_VADDR && a < OS_VRAM_VADDR + OS_VRAM_SIZE )
		vramFree( mem );
	else if( mem )
		linearFree( mem );
}
