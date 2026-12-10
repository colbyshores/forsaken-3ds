#pragma once

/* automap_3ds.h -- the live 3D level map on the 3DS bottom screen
 *
 * automap_3ds.cpp owns the map of the level being played and everything
 * local about it: the companion (.amap, amap_format.h) loaded at level load
 * (checked in linear memory, drawn from VRAM), the orbit camera (yaw,
 * pitch, zoom) pivoting on the local bike, the touch controls and the
 * compact status / title text. It hands the renderer one AutomapFrame per
 * frame; the GPU pass is c3d_automap_draw (rendering/c3d/14_automap.inc),
 * which draws, then restores every piece of GPU state it touched before
 * the bottom screen's 2D text draws.
 *
 * Core calls the module through the util/platform.h __3DS__ section (level
 * load / release hooks, the per-frame update, the bottom-panel choice);
 * input_3ds.cpp feeds it the touch screen; render_c3d.cpp frees its GPU
 * data at the level-cache completion boundary (c3d_release_level_cache).
 *
 * Bottom screen layout, logical 320 x 240 (y down), map mode:
 *   0..19     header: the loaded level's name
 *   20..187   the map (scissored)
 *   188..207  status: shield, hull, primary and secondary with ammo,
 *             lives (single player) or this player's / team's score
 *   208..239  toolbar: HUD, CENTER, -, +, and CHAT while a network game
 *             is running (see automap_chat_slot_available)
 * HUD mode keeps the original panel and adds a MAP tab (bottom centre,
 * between the shield / hull readout and the weapon list).
 */

#include <3ds.h>

#include "automap/amap_format.h"

constexpr int AUTOMAP_W = 320;
constexpr int AUTOMAP_H = 240;
constexpr int AUTOMAP_MAP_TOP = 20;
constexpr int AUTOMAP_MAP_BOTTOM = 188;		/* exclusive */
constexpr int AUTOMAP_STATUS_TOP = 188;
constexpr int AUTOMAP_TOOLBAR_TOP = 208;
constexpr int AUTOMAP_MAX_BUTTONS = 6;
constexpr int AUTOMAP_MAX_PARTS = 256;			/* view culling covers this many */

/* One toolbar / tab button, logical pixels, [x0, x1) x [y0, y1). */
struct AutomapButton {
	int16_t	x0, y0, x1, y1;
	bool	pressed;
};

/* What c3d_automap_draw draws this frame. Rows map a vertex v (the
 * quantised position, or a marker / button vertex) as dot(row, (v, 1)). */
struct AutomapFrame {
	const amap::Map	*map;			/* nullptr: buttons only */
	float			map_rows[ 3 ][ 4 ];	/* -> logical x, logical y, depth / fade span */
	float			clip_row[ 4 ];	/* -> depth / clip span: |value| > 1 is clipped */
	/* View culling of the fills: the parts in (batch, first index) order
	 * and a bit per group that can reach the map rectangle within the
	 * depth range. fill_order nullptr: draw every batch whole. */
	const u16		*fill_order;
	int				num_fill_order;
	u32				visible[ ( amap::MAX_GROUPS + 31 ) / 32 ];
	int				lod;			/* amap::LOD_* */
	int				current_group;	/* brightened room, -1: none */
	bool			marker;			/* draw the bike marker */
	bool			marker_stale;	/* last known position: dimmed */
	float			marker_rows[ 2 ][ 4 ];	/* marker space -> logical x, y */
	int				num_buttons;
	AutomapButton	buttons[ AUTOMAP_MAX_BUTTONS ];
};

/* Renderer (14_automap.inc): draw one frame of the map on the bottom
 * target. Called between c3d_hud_begin_bottom and the bottom 2D pass. */
void c3d_automap_draw( const AutomapFrame &frame );

/* Renderer: true once per frame after the bottom pass began (the second
 * stereo eye must not queue bottom text again). */
bool c3d_hud_bottom_done( void );

/* Renderer: linear memory to read the companion into, or nullptr when
 * taking it would leave less than the renderer's linear reserve free;
 * the checked companion's VRAM copy (or nullptr: keep the linear one);
 * and freeing either. */
void *c3d_automap_alloc( size_t bytes );
void *c3d_automap_to_vram( const void *src, size_t bytes );
void c3d_automap_free( void *mem );

/* Module -> renderer boundary: the map's GPU data, which only
 * c3d_release_level_cache may free (after the GPU has finished with it). */
bool automap_holds_gpu_data( void );
void automap_free_gpu_data( void );

/* input_3ds.cpp: one frame of HID state. blocked: another overlay owns
 * the stylus this frame (the controls remap menu, the text editor); the
 * map drops any touch it holds and ignores the stylus until it is
 * lifted. A game menu does not block it: the menu takes the buttons and
 * the top screen, and the map stays usable behind a paused game. */
void automap_handle_touch( u32 kDown, u32 kHeld, const touchPosition &touch, bool blocked );

/* The chat slot of the toolbar (seam for the live chat editor,
 * feature/mp-chat): the CHAT button is shown only while
 * automap_chat_slot_available() is true, and lifting the stylus on it calls
 * automap_chat_slot_open(). On this branch the first returns false. */
bool automap_chat_slot_available( void );
void automap_chat_slot_open( void );
