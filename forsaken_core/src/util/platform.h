#pragma once

/* platform.h -- SDL timing names and the 3DS services core code calls
 *
 * On PC this only includes <SDL.h>. On 3DS it includes <3ds.h>, maps
 * SDL_GetTicks / SDL_Delay onto platform_get_ticks / platform_delay
 * (main_3ds.cpp: milliseconds from the ARM11 system tick, svcSleepThread),
 * and declares the 3DS services that core code calls directly: the 3D
 * slider (main_3ds.cpp), the button-remap overlay (controls_3ds.cpp), the
 * system keyboard for menu text fields (keyboard_3ds.cpp) and the socket
 * service under the network backend (net_3ds.cpp).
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

#define SDL_GetTicks()     platform_get_ticks()
#define SDL_Delay(ms)      platform_delay(ms)

#else

#include <SDL.h>

#endif /* __3DS__ */
