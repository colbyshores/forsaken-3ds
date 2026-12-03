#pragma once

/* userfiles_3ds.h -- where the player's files live on the 3DS
 *
 * The game folder on the 3DS is the romfs, which is read-only. The files
 * the player changes are kept on the SD card under USER_FILE_ROOT, with
 * the same layout as in the game folder:
 *   configs/     the Lua settings (configs/main.txt, scripts/config.lua)
 *   pilots/      one file per pilot (pilots/NAME.txt, config.cpp)
 *   logs/        the debug log and lua_init_error.txt
 *   a file at the game root: player.txt, the pilot file used before the
 *                player has named a pilot (DEFAULT_CONFIG_FILE, title.cpp)
 * A copy in the romfs (configs/main.txt) is the default: the file layer
 * reads it while the SD card has none, and config.lua lays the SD card
 * copy over it. userfiles_3ds.cpp applies these rules to the file layer
 * (platform_user_file_path, util/platform.h) and to config.lua.
 *
 * The rules here touch no file system (the caller passes the checks and
 * the folder creation in UserFileOps), so the host tests run them:
 * tests/test_userfiles.cpp. Paths are relative game paths as convert_path
 * leaves them: lower case, '/' between folders.
 */

#include <stddef.h>
#include <string.h>

constexpr char USER_FILE_ROOT[] = "sdmc:/3ds/forsaken/";

/* Appended to a player file's SD path for the copy being written. */
constexpr char USER_FILE_TEMP_SUFFIX[] = ".tmp";

/* True when path has a ".." folder (a ".." between slashes or at either
 * end), which would climb out of its folder. Dots inside a name do not
 * count: the pilot "Dr." is the file pilots/dr..txt. */
inline bool user_file_climbs( const char *path )
{
	for( const char *p = path; ( p = strstr( p, ".." ) ) != nullptr; p++ )
		if( ( p == path || p[ -1 ] == '/' ) && ( p[ 2 ] == '/' || p[ 2 ] == 0 ) )
			return true;
	return false;
}

/* True when path names a player file (see above). An absolute path
 * (romfs:/, sdmc:/, /...), a path that climbs out with a ".." folder, a
 * folder name on its own ("pilots") and the game data are not. */
inline bool user_file_is_player_file( const char *path )
{
	static const char *const folders[] = { "configs/", "pilots/", "logs/" };

	if( path[ 0 ] == 0 || path[ 0 ] == '/' || strchr( path, ':' ) || user_file_climbs( path ) )
		return false;
	for( const char *folder : folders )
		if( !strncmp( path, folder, strlen( folder ) ) )
			return true;
	/* a file at the game root: a name with an extension and no folder */
	return !strchr( path, '/' ) && strchr( path, '.' );
}

/* dst (size bytes) = prefix followed by path. False, with dst empty, when
 * it does not fit. */
inline bool user_file_join( char *dst, size_t size, const char *prefix, const char *path )
{
	size_t a = strlen( prefix ), b = strlen( path );

	if( size == 0 )
		return false;
	if( a + b + 1 > size )
	{
		dst[ 0 ] = 0;
		return false;
	}
	memcpy( dst, prefix, a );
	memcpy( dst + a, path, b + 1 );
	return true;
}

/* dst (size bytes) = the SD card path of player file path. */
inline bool user_file_card_path( char *dst, size_t size, const char *path )
{
	return user_file_join( dst, size, USER_FILE_ROOT, path );
}

/* dst (size bytes) = the temporary file a new copy of card_path is
 * written to before it replaces card_path. */
inline bool user_file_temp_path( char *dst, size_t size, const char *card_path )
{
	return user_file_join( dst, size, card_path, USER_FILE_TEMP_SUFFIX );
}

/* What the rules need from the file system. */
struct UserFileOps {
	bool (*exists)( const char *path );			/* a file or folder is there */
	void (*make_folder)( const char *path );	/* create; an existing one is fine */
};

/* Calls make_folder on each folder that leads to the file at card_path,
 * outermost first: "sdmc:/3ds", "sdmc:/3ds/forsaken", then the player
 * file's own folders. The device root ("sdmc:/") is not one. */
inline void user_file_make_folders( const char *card_path, const UserFileOps &ops )
{
	char folder[ 600 ];
	const char *start = strstr( card_path, ":/" );
	const char *slash;

	start = start ? start + 2 : card_path;
	for( slash = strchr( start, '/' ); slash; slash = strchr( slash + 1, '/' ) )
	{
		size_t n = (size_t)( slash - card_path );
		if( n == 0 || n >= sizeof( folder ) )
			continue;
		memcpy( folder, card_path, n );
		folder[ n ] = 0;
		ops.make_folder( folder );
	}
}

/* The path to open for path (a relative game path) in buf (size bytes).
 * Not a player file, or its SD path does not fit: path itself. Writing
 * (or deleting, or listing a folder of player files): the SD path, its
 * folders created. Reading: the SD copy if there is one, else path, the
 * romfs default. */
inline char *user_file_resolve( char *path, bool writing, char *buf, size_t size, const UserFileOps &ops )
{
	if( !user_file_is_player_file( path ) || !user_file_card_path( buf, size, path ) )
		return path;
	if( writing )
	{
		user_file_make_folders( buf, ops );
		return buf;
	}
	return ops.exists( buf ) ? buf : path;
}
