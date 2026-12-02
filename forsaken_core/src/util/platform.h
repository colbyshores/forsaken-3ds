#pragma once

/* platform.h -- SDL timing names and the 3DS services core code calls
 *
 * On PC this only includes <SDL.h>. On 3DS it includes <3ds.h>, maps
 * SDL_GetTicks / SDL_Delay onto platform_get_ticks / platform_delay
 * (main_3ds.cpp: milliseconds from the ARM11 system tick, svcSleepThread),
 * and declares the 3DS services that core code calls directly: the 3D
 * slider (main_3ds.cpp), the button-remap overlay (controls_3ds.cpp), the
 * system keyboard for menu text fields (keyboard_3ds.cpp) and the
 * bottom-screen level map (automap/automap_3ds.cpp).
 * Those declarations exist only under __3DS__, so callers in core must be
 * guarded the same way.
 */


#ifdef __3DS__

#include <3ds.h>

extern u_int32_t platform_get_ticks(void);
extern void platform_delay(u_int32_t ms);

/* 3DS platform services used by the game (main_3ds.cpp, controls_3ds.cpp, stubs_3ds.cpp). */
float platform_get_3d_slider(void);		/* 0..1, 0 = mono */
void controls_3ds_remap_menu(void);		/* open the button-remap overlay */
bool controls_3ds_menu_is_open(void);
void controls_3ds_render_overlay(void);	/* draw the remap overlay (bottom screen) */

/* System keyboard for a menu text field. begin() asks for it with the
 * field's text, length limit and whether it becomes a file name; it opens at
 * the start of the next main-loop pass, outside any frame. result() is true
 * once, after it closes: the typed text, accepted = false if cancelled. */
void platform_text_input_begin(const char *initial, int max_len, bool file_name);
bool platform_text_input_result(char *out, size_t out_size, bool *accepted);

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
