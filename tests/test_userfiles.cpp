/* test_userfiles.cpp - host tests for the 3DS player-file rules
 * (forsaken_3ds/src/platform_3ds/userfiles_3ds.h): which game paths are
 * the player's files, the SD card path each one gets, the folders made
 * before a write, and the read fallback to the romfs default.
 *
 * The file system is a stub: exists() answers from a list of SD card
 * paths, make_folder() records what it was asked to create. */
#include <stdio.h>
#include <string.h>

#include "platform_3ds/userfiles_3ds.h"

static int failures = 0;
#define CHECK(cond, ...) do { \
	if (!(cond)) { printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); failures++; } \
} while (0)

/* ---- stub file system ---- */

static const char *card_files[ 8 ];
static int num_card_files;
static char made[ 16 ][ 128 ];
static int num_made;

static bool stub_exists( const char *path )
{
	for( int i = 0; i < num_card_files; i++ )
		if( !strcmp( card_files[ i ], path ) )
			return true;
	return false;
}

static void stub_make_folder( const char *path )
{
	if( num_made < 16 )
		snprintf( made[ num_made++ ], sizeof( made[ 0 ] ), "%s", path );
}

static const UserFileOps STUB_OPS = { stub_exists, stub_make_folder };

static void reset( void )
{
	num_card_files = 0;
	num_made = 0;
}

/* ---- tests ---- */

static void test_classify( void )
{
	/* the player's files */
	CHECK( user_file_is_player_file( "configs/main.txt" ), "configs/main.txt" );
	CHECK( user_file_is_player_file( "pilots/bob.txt" ), "pilots/bob.txt" );
	CHECK( user_file_is_player_file( "pilots/*.txt" ), "pilot search pattern" );
	CHECK( user_file_is_player_file( "pilots/bob.txt.tmp" ), "temporary copy" );
	CHECK( user_file_is_player_file( "logs/lua_init_error.txt" ), "logs/" );
	CHECK( user_file_is_player_file( "player.txt" ), "default pilot at the game root" );
	/* dots inside a pilot name ("J.R.", "bob.", "a..b") are not a ".." folder */
	CHECK( user_file_is_player_file( "pilots/j.r..txt" ), "pilot J.R." );
	CHECK( user_file_is_player_file( "pilots/bob..txt" ), "pilot bob." );
	CHECK( user_file_is_player_file( "pilots/a..b.txt" ), "pilot a..b" );
	CHECK( user_file_is_player_file( "pilots/dr..txt.tmp" ), "temporary copy of pilot Dr." );
	CHECK( user_file_is_player_file( "pilots/....txt" ), "pilot ..." );
	CHECK( user_file_is_player_file( "dr..txt" ), "a root file whose name ends in a dot" );

	/* the game data and everything else */
	CHECK( !user_file_is_player_file( "data/levels/vol2/vol2.mxv" ), "level data" );
	CHECK( !user_file_is_player_file( "data/levels/levels.dat" ), "levels list" );
	CHECK( !user_file_is_player_file( "scripts/init.lua" ), "scripts" );
	CHECK( !user_file_is_player_file( "pilots" ), "a folder name on its own" );
	CHECK( !user_file_is_player_file( "configs" ), "a folder name on its own" );
	CHECK( !user_file_is_player_file( "" ), "empty" );
	CHECK( !user_file_is_player_file( "romfs:/configs/main.txt" ), "absolute romfs path" );
	CHECK( !user_file_is_player_file( "sdmc:/3ds/forsaken/pilots/bob.txt" ), "absolute SD path" );
	CHECK( !user_file_is_player_file( "sdmc:/3ds/forsaken/savegame/save01.sav" ), "save games" );
	CHECK( !user_file_is_player_file( "/configs/main.txt" ), "rooted path" );
	CHECK( !user_file_is_player_file( "pilots/../../x.txt" ), "climbs out with .." );
	CHECK( !user_file_is_player_file( "pilots/../x.txt" ), "climbs out of pilots/" );
	CHECK( !user_file_is_player_file( "configs/sub/../../x.txt" ), "climbs out from a subfolder" );
	CHECK( !user_file_is_player_file( "pilots/.." ), "ends in a .. folder" );
	CHECK( !user_file_is_player_file( "../x.txt" ), "starts with a .. folder" );
	CHECK( !user_file_is_player_file( ".." ), ".. on its own" );
	CHECK( !user_file_is_player_file( "configsx/main.txt" ), "folder name must match whole" );
	CHECK( !user_file_is_player_file( "pilotsx.txt/a" ), "not under a player folder" );
}

static void test_climbs( void )
{
	CHECK( user_file_climbs( ".." ), ".." );
	CHECK( user_file_climbs( "../a" ), "../a" );
	CHECK( user_file_climbs( "a/.." ), "a/.." );
	CHECK( user_file_climbs( "a/../b" ), "a/../b" );
	CHECK( user_file_climbs( "a/b.../../c" ), "a .. folder after a name with dots" );
	CHECK( !user_file_climbs( "a..b" ), "a..b" );
	CHECK( !user_file_climbs( "a/b..txt" ), "b..txt" );
	CHECK( !user_file_climbs( "a/..b" ), "..b" );
	CHECK( !user_file_climbs( "a/b../c" ), "b.. folder" );
	CHECK( !user_file_climbs( "a/.../c" ), "... folder" );
	CHECK( !user_file_climbs( "" ), "empty" );
}

static void test_paths( void )
{
	char buf[ 64 ];

	CHECK( user_file_card_path( buf, sizeof( buf ), "pilots/bob.txt" ), "card path fits" );
	CHECK( !strcmp( buf, "sdmc:/3ds/forsaken/pilots/bob.txt" ), "card path: %s", buf );

	CHECK( user_file_temp_path( buf, sizeof( buf ), "sdmc:/3ds/forsaken/player.txt" ), "temp path fits" );
	CHECK( !strcmp( buf, "sdmc:/3ds/forsaken/player.txt.tmp" ), "temp path: %s", buf );

	/* exactly full: 19 + 11 + NUL = 31 */
	char small[ 31 ];
	CHECK( user_file_card_path( small, sizeof( small ), "configs/a.b" ), "exact fit" );
	CHECK( !strcmp( small, "sdmc:/3ds/forsaken/configs/a.b" ), "exact fit: %s", small );
	CHECK( !user_file_card_path( small, sizeof( small ), "configs/ab.c" ), "one byte too long" );
	CHECK( small[ 0 ] == 0, "too long leaves dst empty" );
	CHECK( !user_file_join( small, 0, "a", "b" ), "zero-size buffer" );
}

static void test_folders( void )
{
	reset();
	user_file_make_folders( "sdmc:/3ds/forsaken/pilots/bob.txt", STUB_OPS );
	CHECK( num_made == 3, "three folders, got %d", num_made );
	CHECK( !strcmp( made[ 0 ], "sdmc:/3ds" ), "outermost first: %s", made[ 0 ] );
	CHECK( !strcmp( made[ 1 ], "sdmc:/3ds/forsaken" ), "then: %s", made[ 1 ] );
	CHECK( !strcmp( made[ 2 ], "sdmc:/3ds/forsaken/pilots" ), "own folder last: %s", made[ 2 ] );

	reset();
	user_file_make_folders( "sdmc:/3ds/forsaken/player.txt", STUB_OPS );
	CHECK( num_made == 2, "root file: two folders, got %d", num_made );
	CHECK( !strcmp( made[ 1 ], "sdmc:/3ds/forsaken" ), "root file folder: %s", made[ 1 ] );
}

static void test_resolve( void )
{
	char buf[ 64 ];
	char path[ 64 ];
	char *got;

	/* game data: untouched, nothing made, no SD lookup */
	reset();
	snprintf( path, sizeof( path ), "data/levels/vol2/vol2.mxv" );
	CHECK( user_file_resolve( path, false, buf, sizeof( buf ), STUB_OPS ) == path, "data read" );
	CHECK( user_file_resolve( path, true, buf, sizeof( buf ), STUB_OPS ) == path, "data write" );
	CHECK( num_made == 0, "no folders for data" );

	/* read with no SD copy: the romfs default */
	reset();
	snprintf( path, sizeof( path ), "configs/main.txt" );
	got = user_file_resolve( path, false, buf, sizeof( buf ), STUB_OPS );
	CHECK( got == path, "read falls back to the romfs copy: %s", got );
	CHECK( num_made == 0, "a read makes no folders" );

	/* read with an SD copy: the SD copy */
	reset();
	card_files[ num_card_files++ ] = "sdmc:/3ds/forsaken/configs/main.txt";
	got = user_file_resolve( path, false, buf, sizeof( buf ), STUB_OPS );
	CHECK( got == buf && !strcmp( got, "sdmc:/3ds/forsaken/configs/main.txt" ), "read prefers SD: %s", got );

	/* write: the SD path, its folders made, whether or not it exists */
	reset();
	snprintf( path, sizeof( path ), "pilots/bob.txt" );
	got = user_file_resolve( path, true, buf, sizeof( buf ), STUB_OPS );
	CHECK( got == buf && !strcmp( got, "sdmc:/3ds/forsaken/pilots/bob.txt" ), "write goes to SD: %s", got );
	CHECK( num_made == 3 && !strcmp( made[ 2 ], "sdmc:/3ds/forsaken/pilots" ), "write makes the folders" );

	/* a search pattern resolves like a write (the copies are on the SD card) */
	reset();
	snprintf( path, sizeof( path ), "pilots/*.txt" );
	got = user_file_resolve( path, true, buf, sizeof( buf ), STUB_OPS );
	CHECK( !strcmp( got, "sdmc:/3ds/forsaken/pilots/*.txt" ), "search on SD: %s", got );

	/* an SD path that does not fit: the path itself (a write then fails
	 * in the read-only romfs, as before) */
	reset();
	char tiny[ 20 ];
	snprintf( path, sizeof( path ), "pilots/bob.txt" );
	CHECK( user_file_resolve( path, true, tiny, sizeof( tiny ), STUB_OPS ) == path, "no room: path itself" );
	CHECK( num_made == 0, "no room: no folders" );
}

int main( void )
{
	test_climbs();
	test_classify();
	test_paths();
	test_folders();
	test_resolve();
	if( failures )
	{
		printf( "test_userfiles: %d FAILED\n", failures );
		return 1;
	}
	printf( "test_userfiles: all passed\n" );
	return 0;
}
