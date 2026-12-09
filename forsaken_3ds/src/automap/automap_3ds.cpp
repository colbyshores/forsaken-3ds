/* automap_3ds.cpp -- the live 3D level map on the 3DS bottom screen
 *
 * See automap_3ds.h for the screen layout and the module boundaries.
 *
 * Level lifetime. PreMload hands over the level file's bytes
 * (automap_level_source): their length and FNV-1a digest are the identity
 * the companion must have been built from. After Mload succeeds,
 * automap_level_loaded reads data/levels/<short>/<short>.amap once into
 * linear memory and validates all of it (amap::parse); the map is optional,
 * so that read happens only if the renderer's reserve
 * (PERSIST_LINEAR_RESERVE) stays free. The checked bytes then move to VRAM
 * (c3d_automap_to_vram), so the level's retained wall buffers keep all the
 * linear memory they had without a map; with no room in VRAM the map draws
 * from the linear copy. Any failure -- missing file, short read, no room, a
 * companion of another level file -- leaves the map unavailable: the
 * bottom screen shows the original HUD with a NO MAP tab and the match goes
 * on. The GPU data is freed only by c3d_release_level_cache
 * (ReleaseMloadheader), after the GPU has finished every queued draw, and
 * at most once (automap_free_gpu_data clears the pointer); loading a new
 * level releases a map still held first.
 *
 * Map or HUD. The bottom screen starts as the HUD with its MAP tab, and the
 * map is not drawn until the player asks for it. MAP and HUD store the choice
 * as ShowMap in the main settings (configs/main.txt, on the SD card), which
 * each level load reads.
 *
 * View. Everything here is local to the console: orbit yaw / pitch, zoom
 * (world units per logical pixel), the touch owner, and whether the bottom
 * screen shows the map or the HUD. A different level resets the orbit and
 * zoom to that level's defaults; respawn, map/HUD switches and reloading
 * the same level keep them. automap_frame_update runs once per rendered
 * gameplay frame, outside the stereo eye passes: it snapshots the local
 * bike (Ships[WhoIAm]: position, group, FinalMat) when it is valid (a local
 * ship in NORMAL_MODE in a group of this level) and otherwise keeps the
 * last valid snapshot, drawn dimmed as the last known position. The camera
 * is orthographic, pivoting on the bike in three dimensions with a fixed
 * world-up frame (Y up, the engine's left-handed axes), so the bike stays
 * in the centre through shafts and portals while orbit and zoom stay where
 * the player put them. The marker uses the bike's own forward / up / right.
 *
 * Detail. The level of detail follows the zoom against the thresholds the
 * generator stored (in an orthographic view every room's projected size
 * changes together), with LOD_HYSTERESIS either side of each threshold.
 * The far limit of the zoom fits every room's bounds as seen from the
 * bike's current position; pressing - past it pins the zoom to that fit.
 * Below the FAR level only geometry within CLIP_SPAN depth-fade spans of
 * the bike is drawn (a conservative depth range, clipped on the GPU).
 *
 * Touch. One owner per contact, decided on stylus-down: a toolbar button
 * first, then the map. A map contact becomes a drag after DRAG_DEADZONE
 * pixels and stays one wherever it moves (ending over a button does not
 * press it); the horizontal delta turns yaw (wrapping), the vertical delta
 * pitch (clamped to PITCH_LIMIT). + and - act on stylus-down and repeat
 * while held on the button, after REPEAT_DELAY_MS then every REPEAT_MS of
 * elapsed time; HUD, MAP, CENTER and CHAT act when the stylus is lifted on
 * the button it went down on. A frame where
 * another overlay owns input (controls remap menu, a game menu), or where
 * no gameplay frame was drawn since the last poll, drops the contact; the
 * stylus must then be lifted before the map takes a touch again. Buttons,
 * sticks and every other input keep going to the game.
 */

#ifdef __3DS__

#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include "game/main.h"
#include "game/oct2.h"
#include "game/ships.h"
#include "net/networking.h"
#include "data/file.h"
#include "math/new3d.h"
#include "rendering/render.h"
#include "rendering/text.h"
#include "scripting/lua_config.h"
#include "ui/title.h"
#include "util/platform.h"
#include "util/util.h"
#include "automap/automap_3ds.h"

namespace {

constexpr float DEFAULT_YAW = 35.0F;
constexpr float DEFAULT_PITCH = 30.0F;
constexpr float PITCH_LIMIT = 80.0F;
constexpr float DEG_PER_PIXEL = 0.6F;
constexpr int DRAG_DEADZONE = 4;			/* pixels before a map contact drags */
constexpr float ZOOM_STEP = 1.2F;
constexpr float UPP_CLOSEST = 1.5F;			/* a doorway (~300 units) fills the map */
constexpr float UPP_DEFAULT_MIN = 6.0F;
constexpr float UPP_DEFAULT_MAX = 12.0F;
constexpr float LOD_HYSTERESIS = 1.12F;
constexpr float FADE_SPAN = 2.0F;			/* map half-heights of view depth to fade over */
constexpr float CLIP_SPAN = 1.25F;			/* fade spans of view depth drawn at all (not FAR) */
constexpr u64 REPEAT_DELAY_MS = 400;
constexpr u64 REPEAT_MS = 110;
constexpr long MAX_AMAP_BYTES = 4 * 1024 * 1024;
/* The setting holding the player's choice of map or HUD on the bottom screen. */
constexpr char SHOW_MAP_KEY[] = "ShowMap";

constexpr float MAP_CX = AUTOMAP_W * 0.5F;
constexpr float MAP_CY = ( AUTOMAP_MAP_TOP + AUTOMAP_MAP_BOTTOM ) * 0.5F;
constexpr float MAP_HALF_W = AUTOMAP_W * 0.5F - 4.0F;
constexpr float MAP_HALF_H = ( AUTOMAP_MAP_BOTTOM - AUTOMAP_MAP_TOP ) * 0.5F - 4.0F;
/* The cull keeps groups this far (logical pixels) outside the scissored map
 * rectangle and the depth range: its float arithmetic differs from the
 * GPU's by up to about 0.002 px on real levels, so a group exactly on an
 * edge must not depend on rounding. */
constexpr float CULL_MARGIN_PX = 1.0F;

constexpr int TEXT_W = 8;					/* Print4x5Text glyph advance */
constexpr int TITLE_MAX = 38;

enum class Button : u_int8_t { None, Hud, Center, ZoomOut, ZoomIn, Chat, Map };
enum class Owner : u_int8_t { Idle, MapPending, MapDrag, Button, Ignore };

struct ButtonDef {
	Button		id;
	int16_t		x0, y0, x1, y1;
	const char	*label;
};

/* Toolbar (map mode) and the HUD-mode tab. Hit boxes are the drawn boxes,
 * all at least 32 pixels tall. */
const ButtonDef TOOLBAR[] = {
	{ Button::Hud,     2,   208, 66,  240, "HUD" },
	{ Button::Center,  70,  208, 150, 240, "CENTER" },
	{ Button::ZoomOut, 154, 208, 204, 240, "-" },
	{ Button::ZoomIn,  208, 208, 258, 240, "+" },
	{ Button::Chat,    262, 208, 318, 240, "CHAT" },
};
/* Over the full HUD: bottom centre, between the shield / hull readout and
 * the weapon list, clear of every panel item. */
const ButtonDef HUD_TAB = { Button::Map, 124, 206, 196, 240, "MAP" };

float wrap_degrees( float d )
{
	/* @vfp-exempt T2 — bounded normalisation: one drag frame moves yaw by at most a few hundred degrees. measured n/a. Verified 2026-12-02. */
	while( d >= 360.0F ) d -= 360.0F;
	/* @vfp-exempt T2 — bounded normalisation (see above). measured n/a. Verified 2026-12-02. */
	while( d < 0.0F ) d += 360.0F;
	return d;
}

float clampf( float v, float lo, float hi )
{
	return v < lo ? lo : ( v > hi ? hi : v );
}

float maxf( float a, float b )
{
	return a > b ? a : b;
}

/* The map module's state (one instance, g_automap): the loaded level's
 * companion and title, the pending level-file identity, the view (mode,
 * orbit, zoom, detail level), the local-bike snapshot and the touch owner.
 * Used by every automap_* entry point below. */
class Automap {
	public:
	void note_source( const char *buf, long size );
	void load( int level );
	bool holds_gpu() const { return file != nullptr; }
	void free_gpu();
	void frame_update();
	bool panel_active() const;
	bool hud_tab_visible() const;
	void touch( u32 kDown, u32 kHeld, const touchPosition &t, bool blocked );
	void draw_panel();
	void draw_hud_tab();
	void draw_bottom();

	private:
	void reset_view();
	void read_title( int level );
	float fit_upp() const;
	void cull( AutomapFrame &fr, const float r[ 3 ], const float u[ 3 ], const float f[ 3 ], bool depth_limited ) const;
	void update_lod();
	void press( Button b );
	void choose( bool show );
	static const ButtonDef *button_def( Button b );
	void zoom( float factor );
	bool button_visible( Button b ) const;
	void basis( float r[ 3 ], float u[ 3 ], float f[ 3 ] ) const;

	unsigned char *file = nullptr;		/* the companion, linear memory */
	amap::Map map;
	bool available = false;
	char title[ TITLE_MAX + 1 ] = "";
	char loaded_short[ MAX_SHORT_LEVEL_NAME ] = "";
	bool source_known = false;
	u_int32_t source_length = 0;
	u_int32_t source_digest = 0;
	float default_upp = 8.0F;
	u16 fill_order[ AUTOMAP_MAX_PARTS ] = {};	/* parts by (batch, first fill index) */
	int num_fill_order = 0;
	/* each group's bounds in world units: centre xyz, half extent xyz */
	float box[ amap::MAX_GROUPS ][ 6 ] = {};

	bool map_mode = false;			/* off until the player turns it on */
	float yaw = DEFAULT_YAW;
	float pitch = DEFAULT_PITCH;
	float upp = 8.0F;
	bool zoom_fit = false;
	int lod = amap::LOD_MEDIUM;

	bool have_ship = false;
	bool ship_stale = true;
	float ship_pos[ 3 ] = { 0.0F, 0.0F, 0.0F };
	int ship_group = -1;
	float ship_right[ 3 ] = { 1.0F, 0.0F, 0.0F };
	float ship_up[ 3 ] = { 0.0F, 1.0F, 0.0F };
	float ship_fwd[ 3 ] = { 0.0F, 0.0F, 1.0F };

	u32 frames = 0;					/* gameplay frames rendered */
	u32 frames_seen = 0;			/* value at the last input poll */
	Owner owner = Owner::Idle;
	Button held = Button::None;
	int touch_x0 = 0, touch_y0 = 0;
	int touch_x = 0, touch_y = 0;
	u64 repeat_at = 0;
};

Automap g_automap;

void Automap::note_source( const char *buf, long size )
{
	source_known = buf && size > 0;
	source_length = source_known ? (u_int32_t)size : 0;
	source_digest = source_known ? amap::fnv1a( buf, (size_t)size, amap::FNV_START ) : 0;
}

void Automap::free_gpu()
{
	if( !file )
		return;
	amap::release( map );
	c3d_automap_free( file );
	file = nullptr;
	available = false;
}

void Automap::reset_view()
{
	yaw = DEFAULT_YAW;
	pitch = DEFAULT_PITCH;
	upp = default_upp;
	zoom_fit = false;
	lod = amap::LOD_MEDIUM;
	update_lod();
}

void Automap::read_title( int level )
{
	/* First line of the loaded level's .mis (what LoadLevelText shows for
	 * the highlighted menu entry, which may be another level), else its
	 * short name; upper case, CR / LF stripped, cut to the header. */
	char line[ 128 ] = "";
	FILE *f = file_open( MissionTextNames[ level ], "r" );
	if( f )
	{
		if( !fgets( line, sizeof( line ), f ) )
			line[ 0 ] = 0;
		fclose( f );
	}
	char *e = strpbrk( line, "\r\n" );
	if( e )
		*e = 0;
	const char *src = line[ 0 ] ? line : ShortLevelNames[ level ];
	size_t n = 0;
	for( ; src[ n ] && n < TITLE_MAX; n++ )
		title[ n ] = (char)toupper( (unsigned char)src[ n ] );
	title[ n ] = 0;
}

void Automap::load( int level )
{
	map_mode = config_get_bool( SHOW_MAP_KEY, false ) != 0;
	/* A map still held belongs to an earlier level: release it through the
	 * level-cache boundary, which waits for the GPU first. */
	if( file )
		c3d_release_level_cache();
	free_gpu();
	if( level < 0 || level >= MAXLEVELS )
		return;
	read_title( level );

	bool new_level = strcmp( loaded_short, ShortLevelNames[ level ] ) != 0;
	copy_string( loaded_short, sizeof( loaded_short ), ShortLevelNames[ level ] );

	char path[ 160 ];
	snprintf( path, sizeof( path ), "data\\levels\\%s\\%s.amap", ShortLevelNames[ level ], ShortLevelNames[ level ] );
	long size = Get_File_Size( path );
	if( size <= 0 || size > MAX_AMAP_BYTES )
	{
		DebugPrintf( "automap: no companion for %s\n", ShortLevelNames[ level ] );
		return;
	}
	/* Optional data: only if the renderer's linear reserve stays free.
	 * Padded to 16 bytes for the transfer to VRAM. */
	size_t padded = ( (size_t)size + 15 ) & ~(size_t)15;
	file = (unsigned char *)c3d_automap_alloc( padded );
	if( !file )
	{
		DebugPrintf( "automap: %s: no room for %ld bytes in linear memory\n", ShortLevelNames[ level ], size );
		return;
	}
	memset( file + size, 0, padded - (size_t)size );
	if( Read_File( path, (char *)file, size ) != size )
	{
		DebugPrintf( "automap: short read of %s\n", path );
		linearFree( file );
		file = nullptr;
		return;
	}
	amap::Status st = amap::parse( file, (size_t)size, source_known, source_length, source_digest, map );
	if( st != amap::Status::Ok )
	{
		DebugPrintf( "automap: %s rejected: %s\n", path, amap::status_text( st ) );
		linearFree( file );
		file = nullptr;
		return;
	}
	/* The GPU reads the vertex and index data straight from the companion:
	 * from VRAM when there is room there, else from this linear copy. */
	unsigned char *vram = (unsigned char *)c3d_automap_to_vram( file, padded );
	if( vram )
	{
		linearFree( file );
		file = vram;
		map.data = vram;
	}
	else
		GSPGPU_FlushDataCache( file, (u32)size );
	available = true;

	/* Group bounds in world units, once, for the per-frame culling and
	 * the zoom fit. */
	for( int g = 0; g < map.num_groups; g++ )
	{
		const amap::Group &gr = map.groups[ g ];
		for( int k = 0; k < 3; k++ )
		{
			box[ g ][ k ] = map.origin[ k ] + ( gr.min[ k ] + gr.max[ k ] ) * 0.5F * map.scale;
			box[ g ][ 3 + k ] = ( gr.max[ k ] - gr.min[ k ] ) * 0.5F * map.scale;
		}
	}

	/* The parts in the order their fills lie in the batches, for drawing
	 * the visible ones as contiguous runs (insertion sort; a level has
	 * about one part per group). More parts than that: no culling. */
	num_fill_order = 0;
	if( map.num_parts <= AUTOMAP_MAX_PARTS )
	{
		for( int i = 0; i < map.num_parts; i++ )
		{
			const amap::Part &p = map.parts[ i ];
			int j = num_fill_order;
			while( j > 0 )
			{
				const amap::Part &q = map.parts[ fill_order[ j - 1 ] ];
				if( q.batch < p.batch || ( q.batch == p.batch && q.fill_first <= p.fill_first ) )
					break;
				fill_order[ j ] = fill_order[ j - 1 ];
				j--;
			}
			fill_order[ j ] = (u16)i;
			num_fill_order++;
		}
	}

	/* Default zoom: a few rooms across, from the level's own scale (the
	 * generator's FAR threshold is a quarter of the whole-level fit). */
	default_upp = clampf( map.lod_upp_far * 0.6F, UPP_DEFAULT_MIN, UPP_DEFAULT_MAX );
	if( new_level )
		reset_view();
	have_ship = false;
	ship_stale = true;
}

/* Map camera basis in world space (Y up, left-handed like the engine):
 * right, up and forward (into the screen). Pitch > 0 looks down. */
void Automap::basis( float r[ 3 ], float u[ 3 ], float f[ 3 ] ) const
{
	float y = yaw * ( PI / 180.0F );
	float p = pitch * ( PI / 180.0F );
	float sy = fast_sinf( y ), cy = fast_cosf( y );
	float sp = fast_sinf( p ), cp = fast_cosf( p );
	f[ 0 ] = sy * cp;
	f[ 1 ] = -sp;
	f[ 2 ] = cy * cp;
	r[ 0 ] = cy;
	r[ 1 ] = 0.0F;
	r[ 2 ] = -sy;
	/* u = f x r */
	u[ 0 ] = f[ 1 ] * r[ 2 ] - f[ 2 ] * r[ 1 ];
	u[ 1 ] = f[ 2 ] * r[ 0 ] - f[ 0 ] * r[ 2 ];
	u[ 2 ] = f[ 0 ] * r[ 1 ] - f[ 1 ] * r[ 0 ];
}

/* Units per pixel at which every room's bounds, seen from the bike, fit
 * the map rectangle. */
float Automap::fit_upp() const
{
	float r[ 3 ], u[ 3 ], f[ 3 ];
	basis( r, u, f );
	float ext_x = 1.0F, ext_y = 1.0F;
	for( int g = 0; g < map.num_groups; g++ )
	{
		if( !( map.groups[ g ].flags & amap::GROUP_HAS_GEOMETRY ) )
			continue;
		/* projected half extents of a box: |c.a| + sum |h_k a_k|, c the
		 * centre relative to the bike (r has no y component) */
		const float *b = box[ g ];
		float cx = b[ 0 ] - ship_pos[ 0 ], cy = b[ 1 ] - ship_pos[ 1 ], cz = b[ 2 ] - ship_pos[ 2 ];
		float px = fabsf( cx * r[ 0 ] + cz * r[ 2 ] ) + fabsf( b[ 3 ] * r[ 0 ] ) + fabsf( b[ 5 ] * r[ 2 ] );
		float py = fabsf( cx * u[ 0 ] + cy * u[ 1 ] + cz * u[ 2 ] ) +
			fabsf( b[ 3 ] * u[ 0 ] ) + fabsf( b[ 4 ] * u[ 1 ] ) + fabsf( b[ 5 ] * u[ 2 ] );
		ext_x = maxf( ext_x, px );
		ext_y = maxf( ext_y, py );
	}
	return maxf( ext_x / MAP_HALF_W, ext_y / MAP_HALF_H );
}

/* Which groups can reach the map rectangle: each group's box, projected
 * (centre plus the box's half extents along each screen axis), against
 * the rectangle and, below the FAR level, the clipped depth range. Per
 * frame the screen axes are scaled to pixels and the bike's position is
 * projected once, and each test rejects as soon as it can, so the loop
 * keeps few values live (VFP register pressure; r has no y component). */
void Automap::cull( AutomapFrame &fr, const float r[ 3 ], const float u[ 3 ], const float f[ 3 ], bool depth_limited ) const
{
	float inv = 1.0F / upp;
	float rx = r[ 0 ] * inv, rz = r[ 2 ] * inv;
	float ux = u[ 0 ] * inv, uy = u[ 1 ] * inv, uz = u[ 2 ] * inv;
	float sr = ship_pos[ 0 ] * rx + ship_pos[ 2 ] * rz;
	float su = ship_pos[ 0 ] * ux + ship_pos[ 1 ] * uy + ship_pos[ 2 ] * uz;
	float sf = ship_pos[ 0 ] * f[ 0 ] + ship_pos[ 1 ] * f[ 1 ] + ship_pos[ 2 ] * f[ 2 ];
	float depth_max = ( CLIP_SPAN * FADE_SPAN * MAP_HALF_H + CULL_MARGIN_PX ) * upp;
	for( int g = 0; g < map.num_groups; g++ )
	{
		const float *b = box[ g ];
		float sx = b[ 0 ] * rx + b[ 2 ] * rz - sr;
		float ex = fabsf( b[ 3 ] * rx ) + fabsf( b[ 5 ] * rz );
		if( fabsf( sx ) > MAP_HALF_W + 4.0F + CULL_MARGIN_PX + ex )
			continue;
		float sy = b[ 0 ] * ux + b[ 1 ] * uy + b[ 2 ] * uz - su;
		float ey = fabsf( b[ 3 ] * ux ) + fabsf( b[ 4 ] * uy ) + fabsf( b[ 5 ] * uz );
		if( fabsf( sy ) > MAP_HALF_H + 4.0F + CULL_MARGIN_PX + ey )
			continue;
		if( depth_limited )
		{
			float d = b[ 0 ] * f[ 0 ] + b[ 1 ] * f[ 1 ] + b[ 2 ] * f[ 2 ] - sf;
			float ez = fabsf( b[ 3 ] * f[ 0 ] ) + fabsf( b[ 4 ] * f[ 1 ] ) + fabsf( b[ 5 ] * f[ 2 ] );
			if( fabsf( d ) > depth_max + ez )
				continue;
		}
		fr.visible[ g >> 5 ] |= 1u << ( g & 31 );
	}
}

void Automap::update_lod()
{
	if( !available )
		return;
	float med = map.lod_upp_medium;
	float far = map.lod_upp_far;
	if( lod != amap::LOD_FAR && upp >= far * LOD_HYSTERESIS )
		lod = amap::LOD_FAR;
	else if( lod == amap::LOD_CLOSE && upp >= med * LOD_HYSTERESIS )
		lod = amap::LOD_MEDIUM;
	else if( lod != amap::LOD_CLOSE && upp < med / LOD_HYSTERESIS )
		lod = amap::LOD_CLOSE;
	else if( lod == amap::LOD_FAR && upp < far / LOD_HYSTERESIS )
		lod = amap::LOD_MEDIUM;
}

void Automap::zoom( float factor )
{
	float fit = maxf( fit_upp(), default_upp );
	float next = upp * factor;
	if( next >= fit )
	{
		upp = fit;
		zoom_fit = true;
	}
	else
	{
		upp = maxf( next, UPP_CLOSEST );
		zoom_fit = false;
	}
	update_lod();
}

void Automap::frame_update()
{
	frames++;
	if( !available )
		return;
	/* The local bike, if this console has a valid one in this level. */
	bool valid = WhoIAm < MAX_PLAYERS && !SwitchedToWatchMode;
	if( valid )
	{
		const OBJECT &o = Ships[ WhoIAm ].Object;
		valid = o.Mode == NORMAL_MODE && o.Group < map.num_groups &&
			fabsf( o.Pos.x ) < 1.0e6F && fabsf( o.Pos.y ) < 1.0e6F && fabsf( o.Pos.z ) < 1.0e6F;
		if( valid )
		{
			const MATRIX &m = o.FinalMat;
			ship_pos[ 0 ] = o.Pos.x;
			ship_pos[ 1 ] = o.Pos.y;
			ship_pos[ 2 ] = o.Pos.z;
			ship_group = o.Group;
			/* columns of FinalMat's 3x3 (ApplyMatrix): ship x, y, z axes */
			ship_right[ 0 ] = m._11; ship_right[ 1 ] = m._21; ship_right[ 2 ] = m._31;
			ship_up[ 0 ] = m._12;    ship_up[ 1 ] = m._22;    ship_up[ 2 ] = m._32;
			ship_fwd[ 0 ] = m._13;   ship_fwd[ 1 ] = m._23;   ship_fwd[ 2 ] = m._33;
			have_ship = true;
		}
	}
	ship_stale = !valid;
	if( !have_ship )
	{
		/* No local bike yet: centre on the level until one is valid. */
		for( int k = 0; k < 3; k++ )
			ship_pos[ k ] = map.origin[ k ];
		ship_group = -1;
	}
	if( zoom_fit )
		upp = maxf( fit_upp(), default_upp );

	/* + / - held: repeat on elapsed time while the stylus stays on the
	 * button (sliding off pauses the repeat, sliding back resumes it) */
	if( owner == Owner::Button && ( held == Button::ZoomIn || held == Button::ZoomOut ) )
	{
		const ButtonDef *bd = button_def( held );
		u64 now = osGetTime();
		if( bd && touch_x >= bd->x0 && touch_x < bd->x1 && touch_y >= bd->y0 && touch_y < bd->y1 && now >= repeat_at )
		{
			zoom( held == Button::ZoomIn ? 1.0F / ZOOM_STEP : ZOOM_STEP );
			repeat_at = now + REPEAT_MS;
		}
	}
	update_lod();
}

bool Automap::panel_active() const
{
	if( !map_mode || !available || controls_3ds_menu_is_open() )
		return false;
	/* No local bike to follow, or the full panel has something to say. */
	if( WhoIAm >= MAX_PLAYERS || SwitchedToWatchMode )
		return false;
	BYTE mode = Ships[ WhoIAm ].Object.Mode;
	if( mode == LIMBO_MODE || mode == GAMEOVER_MODE )
		return false;
	if( HudOpts.ShowStatistics || HudOpts.ShowNetworkInfo )
		return false;
	return true;
}

/* The MAP tab over the full HUD: shown when the player chose the HUD or the
 * level has no map (then it reads NO MAP), not when the map hands the
 * screen to the full panel for a moment (death, watch mode, statistics). */
bool Automap::hud_tab_visible() const
{
	return !controls_3ds_menu_is_open() && ( !map_mode || !available );
}

bool Automap::button_visible( Button b ) const
{
	if( b == Button::Chat )
		return automap_chat_slot_available();
	return true;
}

/* Saved as the button is pressed, so the choice survives however the game is
 * closed. */
void Automap::choose( bool show )
{
	map_mode = show;
	config_set_bool( SHOW_MAP_KEY, show );
	config_save();
}

const ButtonDef *Automap::button_def( Button b )
{
	if( b == Button::Map )
		return &HUD_TAB;
	for( const ButtonDef &bd : TOOLBAR )
	{
		if( bd.id == b )
			return &bd;
	}
	return nullptr;
}

void Automap::press( Button b )
{
	switch( b )
	{
	case Button::Hud:
		choose( false );
		break;
	case Button::Map:
		if( available )
			choose( true );
		break;
	case Button::Center:
		yaw = DEFAULT_YAW;
		pitch = DEFAULT_PITCH;
		upp = default_upp;
		zoom_fit = false;
		update_lod();
		break;
	case Button::ZoomIn:
		zoom( 1.0F / ZOOM_STEP );
		repeat_at = osGetTime() + REPEAT_DELAY_MS;
		break;
	case Button::ZoomOut:
		zoom( ZOOM_STEP );
		repeat_at = osGetTime() + REPEAT_DELAY_MS;
		break;
	case Button::Chat:
		automap_chat_slot_open();
		break;
	case Button::None:
		break;
	}
}

void Automap::touch( u32 kDown, u32 kHeld, const touchPosition &t, bool blocked )
{
	/* Touch belongs to the map only while gameplay frames are being drawn. */
	bool live = frames != frames_seen;
	frames_seen = frames;
	bool down = ( kHeld & KEY_TOUCH ) != 0;

	if( blocked || !live )
	{
		owner = down ? Owner::Ignore : Owner::Idle;
		held = Button::None;
		return;
	}
	if( !down )
	{
		/* Lift: HUD, MAP, CENTER and CHAT act here, if the stylus is
		 * still on the button it went down on (sliding off cancels). */
		if( owner == Owner::Button && held != Button::ZoomIn && held != Button::ZoomOut )
		{
			const ButtonDef *bd = button_def( held );
			if( bd && touch_x >= bd->x0 && touch_x < bd->x1 && touch_y >= bd->y0 && touch_y < bd->y1 )
				press( held );
		}
		owner = Owner::Idle;
		held = Button::None;
		return;
	}
	int x = t.px, y = t.py;
	if( owner == Owner::Ignore )
		return;
	if( owner == Owner::Button && !( kDown & KEY_TOUCH ) )
	{
		touch_x = x;
		touch_y = y;
		return;
	}
	if( owner == Owner::Idle || ( kDown & KEY_TOUCH ) )
	{
		/* New contact: toolbar first, then the map. */
		owner = Owner::Ignore;
		held = Button::None;
		bool panel = panel_active();
		if( panel )
		{
			for( const ButtonDef &bd : TOOLBAR )
			{
				if( button_visible( bd.id ) && x >= bd.x0 && x < bd.x1 && y >= bd.y0 && y < bd.y1 )
				{
					owner = Owner::Button;
					held = bd.id;
					touch_x = x;
					touch_y = y;
					/* + and - act at once and then repeat while held */
					if( bd.id == Button::ZoomIn || bd.id == Button::ZoomOut )
						press( bd.id );
					return;
				}
			}
			if( y >= AUTOMAP_MAP_TOP && y < AUTOMAP_MAP_BOTTOM )
			{
				owner = Owner::MapPending;
				touch_x0 = touch_x = x;
				touch_y0 = touch_y = y;
			}
		}
		else if( hud_tab_visible() && x >= HUD_TAB.x0 && x < HUD_TAB.x1 && y >= HUD_TAB.y0 && y < HUD_TAB.y1 )
		{
			owner = Owner::Button;
			held = Button::Map;
			touch_x = x;
			touch_y = y;
		}
		return;
	}
	if( owner == Owner::MapPending )
	{
		int dx = x - touch_x0, dy = y - touch_y0;
		if( dx * dx + dy * dy < DRAG_DEADZONE * DRAG_DEADZONE )
			return;
		owner = Owner::MapDrag;
	}
	if( owner == Owner::MapDrag )
	{
		yaw = wrap_degrees( yaw + ( x - touch_x ) * DEG_PER_PIXEL );
		pitch = clampf( pitch + ( y - touch_y ) * DEG_PER_PIXEL, -PITCH_LIMIT, PITCH_LIMIT );
		touch_x = x;
		touch_y = y;
		if( zoom_fit )
			upp = maxf( fit_upp(), default_upp );
	}
}

void Automap::draw_panel()
{
	/* Header: the loaded level's name, centred; the frame counter at the
	 * left when the name leaves room for it. */
	int n = (int)strlen( title );
	int tx = ( AUTOMAP_W - n * TEXT_W ) / 2;
	Print4x5Text( title, tx < 0 ? 0 : tx, 6, WHITE );
	if( tx >= 7 * TEXT_W )
	{
		char fps[ 16 ];
		snprintf( fps, sizeof( fps ), "FPS:%d", forsaken_get_fps() );
		Print4x5Text( fps, 2, 6, DARKGRAY );
	}
	if( ship_stale && have_ship )
		CenterPrint4x5Text( "LAST KNOWN POSITION", AUTOMAP_MAP_BOTTOM - 12, GRAY );
	for( const ButtonDef &bd : TOOLBAR )
	{
		if( !button_visible( bd.id ) )
			continue;
		int w = (int)strlen( bd.label ) * TEXT_W;
		Print4x5Text( bd.label, ( bd.x0 + bd.x1 - w ) / 2, bd.y0 + 12, held == bd.id && owner == Owner::Button ? GREEN : WHITE );
	}
}

void Automap::draw_hud_tab()
{
	if( !hud_tab_visible() )
		return;
	const char *label = available ? HUD_TAB.label : "NO MAP";
	int w = (int)strlen( label ) * TEXT_W;
	int x = available ? ( HUD_TAB.x0 + HUD_TAB.x1 - w ) / 2 : HUD_TAB.x0 + 2;
	Print4x5Text( label, x, HUD_TAB.y0 + 12, available ? WHITE : DARKGRAY );
}

void Automap::draw_bottom()
{
	/* The remap overlay and the chat editor own the bottom screen while
	 * they are open: no map and no MAP tab under them. */
	if( controls_3ds_menu_is_open() || platform_text_editor_is_open() )
		return;
	AutomapFrame fr = {};
	fr.map = nullptr;
	fr.current_group = -1;
	if( panel_active() )
	{
		float r[ 3 ], u[ 3 ], f[ 3 ];
		basis( r, u, f );
		float s = map.scale;
		float inv = 1.0F / upp;
		float span_inv = 1.0F / ( FADE_SPAN * MAP_HALF_H * upp );
		/* Depth range: at close and medium zoom only the layers within
		 * CLIP_SPAN fade spans of the bike reach the rasteriser (the rest
		 * would be faded to the minimum, under many translucent layers,
		 * and cost fill rate); the whole-level view clips nothing. */
		float clip_inv = lod == amap::LOD_FAR ? 0.0F : span_inv / CLIP_SPAN;
		float o[ 3 ];
		for( int k = 0; k < 3; k++ )
			o[ k ] = map.origin[ k ] - ship_pos[ k ];
		/* sx = cx + dot(W - S, r) / upp, sy = cy - dot(W - S, u) / upp,
		 * W = origin + q * scale */
		for( int k = 0; k < 3; k++ )
		{
			fr.map_rows[ 0 ][ k ] = r[ k ] * s * inv;
			fr.map_rows[ 1 ][ k ] = -u[ k ] * s * inv;
			fr.map_rows[ 2 ][ k ] = f[ k ] * s * span_inv;
		}
		fr.map_rows[ 0 ][ 3 ] = MAP_CX + ( o[ 0 ] * r[ 0 ] + o[ 1 ] * r[ 1 ] + o[ 2 ] * r[ 2 ] ) * inv;
		fr.map_rows[ 1 ][ 3 ] = MAP_CY - ( o[ 0 ] * u[ 0 ] + o[ 1 ] * u[ 1 ] + o[ 2 ] * u[ 2 ] ) * inv;
		fr.map_rows[ 2 ][ 3 ] = ( o[ 0 ] * f[ 0 ] + o[ 1 ] * f[ 1 ] + o[ 2 ] * f[ 2 ] ) * span_inv;
		for( int k = 0; k < 3; k++ )
			fr.clip_row[ k ] = f[ k ] * s * clip_inv;
		fr.clip_row[ 3 ] = ( o[ 0 ] * f[ 0 ] + o[ 1 ] * f[ 1 ] + o[ 2 ] * f[ 2 ] ) * clip_inv;
		fr.map = &map;
		fr.lod = lod;
		fr.current_group = ship_stale ? -1 : ship_group;
		/* Marker: marker units are pixels along the bike's own axes. */
		fr.marker = have_ship;
		fr.marker_stale = ship_stale;
		const float *axes[ 3 ] = { ship_right, ship_up, ship_fwd };
		for( int k = 0; k < 3; k++ )
		{
			fr.marker_rows[ 0 ][ k ] = axes[ k ][ 0 ] * r[ 0 ] + axes[ k ][ 1 ] * r[ 1 ] + axes[ k ][ 2 ] * r[ 2 ];
			fr.marker_rows[ 1 ][ k ] = -( axes[ k ][ 0 ] * u[ 0 ] + axes[ k ][ 1 ] * u[ 1 ] + axes[ k ][ 2 ] * u[ 2 ] );
		}
		fr.marker_rows[ 0 ][ 3 ] = MAP_CX;
		fr.marker_rows[ 1 ][ 3 ] = MAP_CY;
		/* Last, so that only the culling loop's own values are live in it. */
		if( num_fill_order == map.num_parts && num_fill_order > 0 )
		{
			fr.fill_order = fill_order;
			fr.num_fill_order = num_fill_order;
			cull( fr, r, u, f, lod != amap::LOD_FAR );
		}
		for( const ButtonDef &bd : TOOLBAR )
		{
			if( !button_visible( bd.id ) || fr.num_buttons >= AUTOMAP_MAX_BUTTONS )
				continue;
			AutomapButton &b = fr.buttons[ fr.num_buttons++ ];
			b.x0 = bd.x0; b.y0 = bd.y0; b.x1 = bd.x1; b.y1 = bd.y1;
			b.pressed = owner == Owner::Button && held == bd.id;
		}
	}
	else if( hud_tab_visible() )
	{
		AutomapButton &b = fr.buttons[ fr.num_buttons++ ];
		b.x0 = HUD_TAB.x0; b.y0 = HUD_TAB.y0; b.x1 = HUD_TAB.x1; b.y1 = HUD_TAB.y1;
		b.pressed = owner == Owner::Button && held == Button::Map;
	}
	c3d_automap_draw( fr );
}

} // namespace

/* ---- core seams (util/platform.h) ---- */

void automap_level_source( const char *buf, long size ) { g_automap.note_source( buf, size ); }
void automap_level_loaded( int level ) { g_automap.load( level ); }
void automap_frame_update( void ) { g_automap.frame_update(); }
bool automap_panel_active( void ) { return g_automap.panel_active(); }
bool automap_panel_text_due( void ) { return !c3d_hud_bottom_done(); }
void automap_draw_panel( void ) { g_automap.draw_panel(); }
void automap_draw_hud_tab( void ) { g_automap.draw_hud_tab(); }
void automap_draw_bottom( void ) { g_automap.draw_bottom(); }

/* ---- platform seams (automap_3ds.h) ---- */

bool automap_holds_gpu_data( void ) { return g_automap.holds_gpu(); }
void automap_free_gpu_data( void ) { g_automap.free_gpu(); }
void automap_handle_touch( u32 kDown, u32 kHeld, const touchPosition &touch, bool blocked )
{
	g_automap.touch( kDown, kHeld, touch, blocked );
}

/* Chat slot: the live chat editor owns the network text entry
 * (ui/title.cpp ChatEntryAvailable / OpenChatEntry). Available while a
 * network session is live, which shows the CHAT button at the right end
 * of the toolbar; open, called when the stylus is lifted on that button,
 * starts the game-rendered editor. */
bool automap_chat_slot_available( void ) { return ChatEntryAvailable(); }
void automap_chat_slot_open( void ) { OpenChatEntry(); }

#endif /* __3DS__ */
