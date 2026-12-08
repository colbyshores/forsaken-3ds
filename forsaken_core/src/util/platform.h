#pragma once

/* platform.h -- SDL timing names and the 3DS services core code calls
 *
 * On PC this only includes <SDL.h>. On 3DS it includes <3ds.h>, maps
 * SDL_GetTicks / SDL_Delay onto platform_get_ticks / platform_delay
 * (main_3ds.cpp: milliseconds from the ARM11 system tick, svcSleepThread),
 * and declares the 3DS services that core code calls directly: the 3D
 * slider (main_3ds.cpp), the button-remap overlay (controls_3ds.cpp) and
 * the system keyboard for menu text fields (keyboard_3ds.cpp).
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
#include <stdio.h>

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
