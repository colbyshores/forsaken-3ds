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
 */


#ifdef __3DS__

#include <3ds.h>
#include "input/look_pitch.h"

extern u_int32_t platform_get_ticks(void);
extern void platform_delay(u_int32_t ms);

/* 3DS platform services used by the game (main_3ds.cpp, controls_3ds.cpp, stubs_3ds.cpp). */
float platform_get_3d_slider(void);		/* 0..1, 0 = mono */
void controls_3ds_remap_menu(void);		/* open the button-remap overlay */
bool controls_3ds_menu_is_open(void);
void controls_3ds_render_overlay(void);	/* draw the remap overlay (bottom screen) */
LookPitchInvert controls_3ds_look_pitch_invert(void);	/* the overlay's Invert Look Pitch choice */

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

#define SDL_GetTicks()     platform_get_ticks()
#define SDL_Delay(ms)      platform_delay(ms)

#else

#include <SDL.h>

#endif /* __3DS__ */
