/* userfiles_3ds.cpp -- the player's files on the SD card
 *
 * The rules (which files are the player's, where they go) are in
 * userfiles_3ds.h; this file applies them:
 *
 * - platform_user_file_path (util/platform.h) is the file layer's hook:
 *   every helper in data/file.cpp passes its path through it, so the pilot
 *   files that title.cpp and config.cpp open, list and delete by their
 *   game paths are found on, and written to, the SD card.
 * - platform_user_file_create / _commit write one safely: to a temporary
 *   file next to it, which replaces the file only once all of it is
 *   written and flushed, so a write cut short (the console switched off, a
 *   full card) leaves the previous file. write_config uses them, and so
 *   does config.lua through user_file_write.
 * - platform_lua_register gives config.lua user_file_path (the copy of a
 *   player file to read) and user_file_write.
 *
 * Replacing a file (user_file_put_in_place, userfiles_3ds.h): the old NAME
 * is renamed NAME.bak, NAME.tmp is renamed NAME, then NAME.bak is deleted.
 * No rename goes over an existing file, so this does not use libctru
 * 2.7.0's own replace (archive_rename deletes an existing target and then
 * renames, leaving a moment with no copy at all). Switched off between the
 * two renames, the next start reads NAME.bak, the previous copy; reads
 * never take NAME.tmp.
 */
#include <3ds.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <dirent.h>
#include <errno.h>

#include "util/platform.h"
#include "util/util.h"
#include "scripting/lua_api.h"
#include "platform_3ds/userfiles_3ds.h"

namespace {

/* Room for USER_FILE_ROOT, a converted game path (convert_path keeps up
 * to 499 characters) and USER_FILE_TEMP_SUFFIX or USER_FILE_BACKUP_SUFFIX. */
constexpr size_t USER_PATH_SIZE = 600;

bool card_exists( const char *path )
{
	struct stat st;
	return stat( path, &st ) == 0;
}

/* The folders make_card_folder has made or found (one instance,
 * g_made_folders): every save asks for the same few (sdmc:/3ds,
 * sdmc:/3ds/forsaken and the player file's folder), so after the first
 * time no mkdir is needed. A folder deleted while the game runs is not
 * made again until a restart. */
class MadeFolders {
	public:
	bool known( const char *path ) const
	{
		for( int i = 0; i < count; i++ )
			if( !strcmp( names[ i ], path ) )
				return true;
		return false;
	}
	void add( const char *path )
	{
		size_t n = strlen( path );
		if( count < MAX && n < sizeof( names[ 0 ] ) )
			memcpy( names[ count++ ], path, n + 1 );
	}

	private:
	static constexpr int MAX = 8;
	char names[ MAX ][ 64 ] = {};
	int count = 0;
};

MadeFolders g_made_folders;

void make_card_folder( const char *path )
{
	if( g_made_folders.known( path ) )
		return;
	if( mkdir( path, 0777 ) == 0 || errno == EEXIST )	/* an existing folder is fine */
		g_made_folders.add( path );
}

bool card_rename( const char *from, const char *to )
{
	return rename( from, to ) == 0;
}

bool card_remove( const char *path )
{
	return remove( path ) == 0;
}

const UserFileOps CARD_OPS = { card_exists, make_card_folder, card_rename, card_remove };

/* The path platform_user_file_path hands back (one instance,
 * g_user_paths). Like convert_path's buffer, it is valid until the next
 * call. */
class UserPaths {
	public:
	char *resolve( char *path, bool writing )
	{
		return user_file_resolve( path, writing, card, sizeof( card ), CARD_OPS );
	}

	private:
	char card[ USER_PATH_SIZE ] = {};
};

UserPaths g_user_paths;

/* target = the SD card path of player file path (a game path, converted
 * here), temp = the file a new copy is written to, backup = the old copy's
 * name while the new one replaces it. False when path is not a player file
 * or the paths do not fit. */
bool write_paths( const char *path, char *target, char *temp, char *backup )
{
	const char *game_path = convert_path( path );

	return user_file_is_player_file( game_path )
		&& user_file_card_path( target, USER_PATH_SIZE, game_path )
		&& user_file_temp_path( temp, USER_PATH_SIZE, target )
		&& user_file_backup_path( backup, USER_PATH_SIZE, target );
}

/* user_file_path( path ): the copy of player file path to read, the SD
 * card's if it has one, else path (the romfs default). */
int lua_user_file_path( lua_State *L )
{
	const char *path = luaL_checkstring( L, 1 );
	lua_pushstring( L, platform_user_file_path( convert_path( path ), false ) );
	return 1;
}

/* user_file_write( path, text ): replace player file path on the SD card
 * with text; true if it was written. */
int lua_user_file_write( lua_State *L )
{
	const char *path = luaL_checkstring( L, 1 );
	size_t length;
	const char *text = luaL_checklstring( L, 2, &length );
	FILE *fp = platform_user_file_create( path );
	bool written = false;

	if( fp )
	{
		/* a short write sets the stream's error flag, which commit checks */
		fwrite( text, 1, length, fp );
		written = platform_user_file_commit( fp, path );
	}
	lua_pushboolean( L, written );
	return 1;
}

} // namespace

/* Before a search of a folder of player files (find_file: the pilot
 * list), finish every save there that was cut short, so its file is found.
 * pattern is the search's SD card path. The backups are collected first
 * and renamed after the folder is read (at most MAX_RECOVER in one search;
 * more is far beyond what cut-short saves leave). */
void recover_folder( const char *pattern )
{
	constexpr int MAX_RECOVER = 16;
	constexpr size_t SUFFIX = sizeof( USER_FILE_BACKUP_SUFFIX ) - 1;
	char folder[ USER_PATH_SIZE ];
	static char found[ MAX_RECOVER ][ USER_PATH_SIZE ];
	int count = 0;
	const char *slash = strrchr( pattern, '/' );
	DIR *dir;
	struct dirent *entry;

	if( !slash || (size_t)( slash - pattern ) >= sizeof( folder ) )
		return;
	memcpy( folder, pattern, slash - pattern );
	folder[ slash - pattern ] = 0;
	dir = opendir( folder );
	if( !dir )
		return;
	while( count < MAX_RECOVER && ( entry = readdir( dir ) ) != nullptr )
	{
		size_t n = strlen( entry->d_name );
		if( n > SUFFIX && !strcmp( entry->d_name + n - SUFFIX, USER_FILE_BACKUP_SUFFIX )
			&& snprintf( found[ count ], USER_PATH_SIZE, "%s/%.*s", folder, (int)( n - SUFFIX ), entry->d_name ) < (int) USER_PATH_SIZE )
			count++;
	}
	closedir( dir );
	for( int i = 0; i < count; i++ )
		user_file_recover( found[ i ], CARD_OPS );
}

char *platform_user_file_path( char *path, bool writing )
{
	char *resolved = g_user_paths.resolve( path, writing );

	if( writing && resolved != path && strchr( resolved, '*' ) )
		recover_folder( resolved );
	return resolved;
}

bool platform_user_file_delete( char *path )
{
	char card[ USER_PATH_SIZE ];

	if( !user_file_is_player_file( path ) || !user_file_card_path( card, sizeof( card ), path ) )
		return unlink( path ) == 0;
	return user_file_delete( card, CARD_OPS );
}

FILE *platform_user_file_create( const char *path )
{
	char target[ USER_PATH_SIZE ], temp[ USER_PATH_SIZE ], backup[ USER_PATH_SIZE ];

	if( !write_paths( path, target, temp, backup ) )
		return nullptr;
	user_file_make_folders( target, CARD_OPS );
	return fopen( temp, "w" );
}

bool platform_user_file_commit( FILE *fp, const char *path )
{
	char target[ USER_PATH_SIZE ], temp[ USER_PATH_SIZE ], backup[ USER_PATH_SIZE ];
	bool written;

	/* everything on the card (fsync is FSFILE_Flush) before it replaces
	 * the old copy */
	written = fflush( fp ) == 0 && fsync( fileno( fp ) ) == 0 && !ferror( fp );
	written = fclose( fp ) == 0 && written;
	if( !write_paths( path, target, temp, backup ) )
		return false;
	return user_file_put_in_place( written, temp, target, backup, CARD_OPS );
}

void platform_lua_register( struct lua_State *L )
{
	lua_register( L, "user_file_path", lua_user_file_path );
	lua_register( L, "user_file_write", lua_user_file_write );
}
