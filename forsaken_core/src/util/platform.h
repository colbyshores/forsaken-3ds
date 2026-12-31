#pragma once

/* platform.h -- SDL timing names and the 3DS services core code calls
 *
 * On PC this only includes <SDL.h>. On 3DS it includes <3ds.h>, maps
 * SDL_GetTicks / SDL_Delay onto platform_get_ticks / platform_delay
 * (main_3ds.cpp: milliseconds from the ARM11 system tick, svcSleepThread),
 * and declares the 3DS services that core code calls directly: the 3D
 * slider (main_3ds.cpp), the button-remap overlay and its Invert Look Pitch
 * choice (controls_3ds.cpp), text entry for menu text fields (keyboard_3ds.cpp:
 * the system keyboard, or the game-rendered editor of text_editor_3ds.cpp
 * during a network session), the gameplay Chat touch target
 * (chat_button_3ds.cpp), the socket service under the network backend
 * (net_3ds.cpp) and the bottom-screen level map (automap/automap_3ds.cpp).
 * Those declarations exist only under __3DS__, so callers in core must be
 * guarded the same way.
 *
 * The player's files (userfiles_3ds.cpp, userfiles_3ds.h) are the one
 * exception: their calls are made on both platforms, and on PC they are
 * macros that keep the plain file calls, because there the game folder is
 * writable and the files are used where they are. On 3DS the game folder
 * is the read-only romfs, so configs/, pilots/, logs/ and the default
 * pilot file at the game root live on the SD card under
 * sdmc:/3ds/forsaken/, and a romfs copy is the default:
 * - platform_user_file_path( path, writing ): the path to open for a game
 *   path as convert_path leaves it (data/file.cpp passes every path
 *   through it). Not a player file: path itself. Writing or listing: the
 *   SD path, its folders created (listing first renames back the NAME.bak
 *   of saves cut short). Reading: the SD copy if there is one (renaming
 *   back its NAME.bak if it is missing), else path. Valid until the next
 *   call.
 * - platform_user_file_delete( path ) deletes the file at path (after
 *   convert_path); a player file goes with its NAME.bak and NAME.tmp.
 *   True if it was deleted.
 * - platform_user_file_create( path ) opens a new copy of player file path
 *   for writing (nullptr if it cannot); platform_user_file_commit( fp,
 *   path ) closes it and, if all of it was written, puts it in place of the
 *   file, keeping the old copy as NAME.bak until it is (a read takes
 *   NAME.bak while NAME is missing), so a write cut short leaves the old
 *   copy. True if the new copy is in place; on PC, where the file is
 *   written in place, always true.
 * - platform_lua_register( L ) gives config.lua user_file_path and
 *   user_file_write (on PC there are none: config.lua uses configs/).
 */


#ifdef __3DS__

#include <3ds.h>
#include "input/look_pitch.h"
#include <stdio.h>

extern u_int32_t platform_get_ticks(void);
extern void platform_delay(u_int32_t ms);

/* 3DS platform services used by the game (main_3ds.cpp, controls_3ds.cpp, stubs_3ds.cpp). */
float platform_get_3d_slider(void);		/* 0..1, 0 = mono */

/* The 800px (wide) top-screen mode of issue #8, and the one place that decides
 * what the top screen shows each frame.
 *
 * platform_wide_mode_supported() is the hardware answer: every 3DS model except
 * the Old 2DS can drive the top panel at 800 columns, and libctru's gfxSetWide
 * says the same. The CFGU model query is done once and cached; if the service or
 * the query fails the answer is false, so a console we cannot identify is
 * treated as one that cannot do it and the menu row is hidden.
 *
 * platform_update_top_screen(force_classic) is the whole frame decision and
 * must be called before FSBeginScene, which reads the stereo state it sets and
 * binds the target it chose. It reads the 3D slider, the player's 800px Mode,
 * 3D style, 3D depth and 2x AA, applies the wide-mode hysteresis of
 * rendering/wide_mode.h, and drives gfxSet3D / gfxSetWide and the top-screen
 * render targets through c3d_set_top_mode (render_c3d.cpp). It is the only
 * caller of those display-mode calls: the title and the game used to each set
 * stereo for themselves and fight over the panel. force_classic is true for the
 * front-end, which is always Classic (issue #6), and false for gameplay, which
 * uses the player's own style. */
bool platform_wide_mode_supported(void);
void platform_update_top_screen(bool force_classic);

/* Issue #9 Old 2DS single-panel guard: true on the original wedge Old 2DS
 * (CFG_MODEL_2DS), where the top and bottom screens are one rigid LCD panel with
 * one shared backlight, and also true when the CFGU model query fails/is
 * unknown (keep the display lit). False on clamshell 3DS units and the New 2DS
 * XL, which have separate panels/backlights.
 *
 * AUDIT: no bottom-backlight-off / battery-saver / dim-bottom path exists in
 * this tree today (the bottom screen is always drawn). Any future path MUST
 * test this helper and MUST NOT call GSPLCD_PowerOffBacklight(GSPLCD_SCREEN_BOTTOM)
 * when it returns true — that would blank the entire display on an Old 2DS. When
 * lighting is needed on such a console, use GSPLCD_PowerOnBacklight through the
 * transient gspLcdInit()/gspLcdExit() idiom and log the intentional keep-lit
 * reason distinctly. */
bool platform_single_panel_backlight(void);
void controls_3ds_remap_menu(void);		/* open the button-remap overlay */
bool controls_3ds_menu_is_open(void);
void controls_3ds_render_overlay(void);	/* draw the remap overlay (bottom screen) */
float platform_gyro_look(int axis);		/* the gyro's share of a virtual-stick axis, -1..1; 0 for all but the look axes */
LookPitchInvert controls_3ds_look_pitch_invert(void);	/* the overlay's Invert Look Pitch choice */

/* The Y button, as a one-shot edge, for the title's update prompt (the line
 * at the bottom of the top screen says to press Y, and Y opens the update
 * menu). It is a side channel and NOT a key event on purpose: the menu input
 * stream would treat a Y keycode as a letter search (ProcessSelect's
 * CursorSearch), a key rebind, or text typed into a field. The edge is
 * recomputed every poll (Y is MOVE_BACK in flight, so a press there must not
 * linger) and cleared while an overlay owns the input. */
bool platform_update_key_pressed(void);

/* Text entry for a menu text field (keyboard_3ds.cpp). begin() asks for it
 * with the field's label, text, length limit and whether it becomes a file
 * name, and returns the request's ticket (never 0; a new begin replaces the last
 * request). Outside a network session the system keyboard opens at the start
 * of the next main-loop pass, outside any frame; in one (ui/text_entry.h) the
 * game-rendered editor opens instead and the game keeps running. result() is
 * true once for that ticket, after the player sends or cancels: the typed
 * text, accepted = false if cancelled. Each main-loop pass the request is
 * dropped without a result once MenuTextInputWanted (ui/title.h) says its
 * field has gone. */
u_int32_t platform_text_input_begin(const char *label, const char *initial, int max_len, bool file_name);
bool platform_text_input_result(u_int32_t ticket, char *out, size_t out_size, bool *accepted);

/* The game-rendered text editor on the bottom screen (keyboard_3ds.cpp,
 * drawn by text_editor_3ds.cpp). draw() queues its screen polys; call it with bottom-screen routing on
 * (ScrPolySetRouteBottom). bottom_wanted() is true while the editor is open
 * and for the frames after it closes that a screen nothing else draws on
 * (the title / lobby) needs to clear it. */
bool platform_text_editor_is_open(void);
void platform_text_editor_draw(void);
bool platform_text_editor_bottom_wanted(void);

/* The live Chat touch target on the gameplay bottom screen (chat_button_3ds.cpp). */
void platform_chat_button_draw(void);

/* Socket service for the network backend (net_3ds.cpp). acquire() starts it
 * on first use, with its buffer; release() stops it, then frees the buffer;
 * both are safe to repeat. local_ipv4() writes the console's LAN address
 * (false when Wi-Fi gives none). */
bool platform_net_acquire(void);
void platform_net_release(void);
bool platform_net_local_ipv4(char *out, size_t out_size);
/* Unpredictable bytes from the system's generator (the ssl:C service, which
 * both CIA profiles list); false when it cannot give them. The service starts
 * on first use and stops with platform_net_release. net_3ds.cpp. */
bool platform_random_bytes(void *out, size_t size);

/* Wall-clock milliseconds (osGetTime), which keep counting while the
 * application is suspended by HOME or sleep; the system tick behind
 * platform_get_ticks is not meant for that. main_3ds.cpp. */
u64 platform_wall_ms(void);

/* Bottom-screen level map (automap_3ds.cpp). The level hooks run outside
 * the frame loop: automap_level_source from PreMload with the .mxv bytes
 * (the identity its companion must match), automap_level_loaded after Mload
 * succeeded. Once per rendered gameplay frame, before the eye passes,
 * automap_frame_update follows the local bike. automap_panel_active says
 * whether the bottom screen shows the map (true) or the full HUD panel;
 * automap_panel_text_due is true in the first eye pass of a frame only, when
 * the bottom text must be queued; automap_draw_panel queues the map's title,
 * toolbar labels and frame counter, automap_draw_hud_tab the MAP tab over
 * the full HUD; automap_draw_bottom draws the map inside the bottom pass. */
void automap_level_source( const char *buf, long size );
void automap_level_loaded( int level );
void automap_frame_update( void );
bool automap_panel_active( void );
bool automap_panel_text_due( void );
void automap_draw_panel( void );
void automap_draw_hud_tab( void );
void automap_draw_bottom( void );

/* The player's files on the SD card (see above; userfiles_3ds.cpp). */
struct lua_State;
char *platform_user_file_path( char *path, bool writing );
bool platform_user_file_delete( char *path );
FILE *platform_user_file_create( const char *path );
bool platform_user_file_commit( FILE *fp, const char *path );
void platform_lua_register( struct lua_State *L );

#define SDL_GetTicks()     platform_get_ticks()
#define SDL_Delay(ms)      platform_delay(ms)

#else

#include <SDL.h>

/* PC: the player's files are used in place (see above). */
#define platform_user_file_path( path, writing )	( path )
#define platform_user_file_delete( path )			( unlink( path ) == 0 )
#define platform_user_file_create( path )			file_open( path, "w" )
#define platform_user_file_commit( fp, path )		( (void) fclose( fp ), true )
#define platform_lua_register( L )					( (void) 0 )

#endif /* __3DS__ */
