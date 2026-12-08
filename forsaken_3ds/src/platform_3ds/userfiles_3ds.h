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
 * A player file is saved whole, never rewritten in place: the new copy
 * goes to NAME.tmp, the old NAME becomes NAME.bak, NAME.tmp becomes NAME
 * and NAME.bak is deleted (user_file_put_in_place). Whenever NAME is
 * missing, NAME.bak holds the last complete copy: a read of NAME, and a
 * search of its folder, first rename NAME.bak back to NAME
 * (user_file_recover), else read NAME.bak; with neither, the romfs
 * default. Nothing reads NAME.tmp. Deleting a player file deletes its
 * NAME.bak and NAME.tmp too (user_file_delete).
 *
 * The rules here touch no file system (the caller passes the checks, the
 * folder creation, renames and deletes in UserFileOps), so the host tests
 * run them: tests/test_userfiles.cpp. Paths are relative game paths as
 * convert_path leaves them: lower case, '/' between folders.
 */

#include <stddef.h>
#include <string.h>

constexpr char USER_FILE_ROOT[] = "sdmc:/3ds/forsaken/";

/* Appended to a player file's SD path for the copy being written, and
 * for the previous copy while the new one replaces it. */
constexpr char USER_FILE_TEMP_SUFFIX[] = ".tmp";
constexpr char USER_FILE_BACKUP_SUFFIX[] = ".bak";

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

/* dst (size bytes) = the name the old copy of card_path has while a new
 * one replaces it. */
inline bool user_file_backup_path( char *dst, size_t size, const char *card_path )
{
	return user_file_join( dst, size, card_path, USER_FILE_BACKUP_SUFFIX );
}

/* What the rules need from the file system. */
struct UserFileOps {
	bool (*exists)( const char *path );			/* a file or folder is there */
	void (*make_folder)( const char *path );	/* create; an existing one is fine */
	bool (*rename)( const char *from, const char *to );	/* true if renamed */
	bool (*remove)( const char *path );			/* true if deleted */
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

/* Finishes a save that was cut short between its two renames: when the
 * file at card_path is missing and its NAME.bak is there, renames the
 * backup back. True if the file is there now. */
inline bool user_file_recover( const char *card_path, const UserFileOps &ops )
{
	char backup[ 600 ];

	if( ops.exists( card_path ) )
		return true;
	if( !user_file_backup_path( backup, sizeof( backup ), card_path ) || !ops.exists( backup ) )
		return false;
	return ops.rename( backup, card_path );
}

/* Deletes the player file at card_path with its NAME.bak and NAME.tmp.
 * True if the file or its backup was there and is gone. */
inline bool user_file_delete( const char *card_path, const UserFileOps &ops )
{
	char other[ 600 ];
	bool deleted = ops.remove( card_path );

	if( user_file_backup_path( other, sizeof( other ), card_path ) && ops.remove( other ) )
		deleted = true;
	if( user_file_temp_path( other, sizeof( other ), card_path ) )
		ops.remove( other );
	return deleted;
}

/* The path to open for path (a relative game path) in buf (size bytes).
 * Not a player file, or its SD path does not fit: path itself. Writing
 * (or listing a folder of player files): the SD path, its folders
 * created. Reading: the SD copy, after renaming back a backup left when a
 * save was cut short (user_file_recover); else the backup itself, if it
 * would not rename; else path, the romfs default. */
inline char *user_file_resolve( char *path, bool writing, char *buf, size_t size, const UserFileOps &ops )
{
	size_t n;

	if( !user_file_is_player_file( path ) || !user_file_card_path( buf, size, path ) )
		return path;
	if( writing )
	{
		user_file_make_folders( buf, ops );
		return buf;
	}
	if( user_file_recover( buf, ops ) )
		return buf;
	n = strlen( buf );
	if( n + sizeof( USER_FILE_BACKUP_SUFFIX ) <= size )
	{
		memcpy( buf + n, USER_FILE_BACKUP_SUFFIX, sizeof( USER_FILE_BACKUP_SUFFIX ) );
		if( ops.exists( buf ) )
			return buf;
	}
	return path;
}

/* Puts the new copy in temp in place of target, keeping the old copy as
 * backup until the new one is there: target is never missing unless backup
 * holds the last complete copy. No rename goes over an existing file, so
 * it does not depend on how the file system treats one. True if target is
 * now the new copy (a backup that could not be deleted is left for the
 * next save to delete; reads take target first). On false, target is the
 * old copy or missing; if it is missing, backup is the old copy or there
 * never was one, and temp still holds the new copy. */
inline bool user_file_replace( const char *temp, const char *target, const char *backup, const UserFileOps &ops )
{
	bool moved = false;

	if( ops.exists( target ) )
	{
		ops.remove( backup );		/* left by an earlier save that was cut short */
		if( !ops.rename( target, backup ) )
			return false;			/* nothing has moved */
		moved = true;
	}
	if( !ops.rename( temp, target ) )
	{
		if( moved )
			ops.rename( backup, target );	/* the old copy back, if it will go */
		return false;
	}
	ops.remove( backup );			/* a stale one too, when target was missing */
	return true;
}

/* After a new copy of target was written to temp (written: every write,
 * the flush and the close succeeded): put it in place with
 * user_file_replace. A temp that was not written whole is deleted; one
 * that was is deleted after a failed replace only if target is there, so
 * the new copy is never deleted while target is missing. True if target is
 * the new copy. */
inline bool user_file_put_in_place( bool written, const char *temp, const char *target, const char *backup, const UserFileOps &ops )
{
	if( written && user_file_replace( temp, target, backup, ops ) )
		return true;
	if( !written || ops.exists( target ) )
		ops.remove( temp );
	return false;
}
