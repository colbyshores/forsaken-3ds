/* test_userfiles.cpp - host tests for the 3DS player-file rules
 * (forsaken_3ds/src/platform_3ds/userfiles_3ds.h): which game paths are
 * the player's files, the SD card path each one gets, the folders made
 * before a write, the read fallback (the file, its .bak, the romfs
 * default), and putting a new copy in place through NAME.tmp and NAME.bak.
 *
 * The file system is a stub held in memory: files with a short content,
 * a rename that fails over an existing file (the strictest a file system
 * can be), and two kinds of trouble: the power cut after a given number of
 * renames and deletes (nothing after it happens), and single renames that
 * fail. make_folder records what it was asked to create. */
#include <stdio.h>
#include <string.h>

#include "platform_3ds/userfiles_3ds.h"

static int failures = 0;
#define CHECK(cond, ...) do { \
	if (!(cond)) { printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); failures++; } \
} while (0)

/* ---- stub file system ---- */

struct StubFile {
	char name[ 96 ];
	char content[ 16 ];
};

static StubFile files[ 16 ];
static int num_files;
static char made[ 16 ][ 128 ];
static int num_made;
static int changes_left;	/* renames and deletes before the power is cut; -1: never */
static unsigned failing_renames;	/* bit n: the n-th rename fails */
static int renames;

static int find_file( const char *name )
{
	for( int i = 0; i < num_files; i++ )
		if( !strcmp( files[ i ].name, name ) )
			return i;
	return -1;
}

static void add_file( const char *name, const char *content )
{
	snprintf( files[ num_files ].name, sizeof( files[ 0 ].name ), "%s", name );
	snprintf( files[ num_files ].content, sizeof( files[ 0 ].content ), "%s", content );
	num_files++;
}

/* The content of name, or nullptr if there is no such file. */
static const char *content( const char *name )
{
	int i = find_file( name );
	return i < 0 ? nullptr : files[ i ].content;
}

/* True if the file name exists and holds value. */
static bool holds( const char *name, const char *value )
{
	const char *c = content( name );
	return c && !strcmp( c, value );
}

/* False once the power is cut; counts this change otherwise. */
static bool power_on( void )
{
	if( changes_left == 0 )
		return false;
	if( changes_left > 0 )
		changes_left--;
	return true;
}

static bool stub_exists( const char *path )
{
	return find_file( path ) >= 0;
}

static void stub_make_folder( const char *path )
{
	if( num_made < 16 )
		snprintf( made[ num_made++ ], sizeof( made[ 0 ] ), "%s", path );
}

static bool stub_rename( const char *from, const char *to )
{
	int i = find_file( from );
	bool fails = ( failing_renames >> renames++ ) & 1;

	if( !power_on() || fails || i < 0 || find_file( to ) >= 0 )
		return false;
	snprintf( files[ i ].name, sizeof( files[ 0 ].name ), "%s", to );
	return true;
}

static bool stub_remove( const char *path )
{
	int i = find_file( path );

	if( i < 0 || !power_on() )
		return false;
	files[ i ] = files[ --num_files ];
	return true;
}

static const UserFileOps STUB_OPS = { stub_exists, stub_make_folder, stub_rename, stub_remove };

static void reset( void )
{
	num_files = 0;
	num_made = 0;
	changes_left = -1;
	failing_renames = 0;
	renames = 0;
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
	add_file( "sdmc:/3ds/forsaken/configs/main.txt", "sd" );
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

/* ---- the .bak read fallback and putting a new copy in place ---- */

static const char TARGET[] = "sdmc:/3ds/forsaken/pilots/bob.txt";
static const char TEMP[] = "sdmc:/3ds/forsaken/pilots/bob.txt.tmp";
static const char BACKUP[] = "sdmc:/3ds/forsaken/pilots/bob.txt.bak";

/* The content a read of pilots/bob.txt finds (user_file_resolve), or
 * "romfs" when it falls back to the game folder. */
static const char *read_bob( void )
{
	char path[ 64 ], buf[ 96 ];
	char *got;

	snprintf( path, sizeof( path ), "pilots/bob.txt" );
	got = user_file_resolve( path, false, buf, sizeof( buf ), STUB_OPS );
	return got == path ? "romfs" : content( got );
}

static void test_backup_read( void )
{
	char path[ 64 ], tiny[ 37 ];

	reset();
	CHECK( !strcmp( read_bob(), "romfs" ), "no copy: the romfs" );

	/* a save cut short between its renames left only NAME.bak: the read
	 * renames it back and reads it */
	add_file( BACKUP, "old" );
	CHECK( !strcmp( read_bob(), "old" ), "only NAME.bak: its content" );
	CHECK( holds( TARGET, "old" ) && !content( BACKUP ), "only NAME.bak: renamed back to NAME" );

	/* NAME and a stale NAME.bak: NAME, the backup left alone */
	add_file( BACKUP, "older" );
	CHECK( !strcmp( read_bob(), "old" ) && holds( BACKUP, "older" ), "NAME and NAME.bak: NAME" );

	/* the backup will not rename: it is read where it is */
	reset();
	add_file( BACKUP, "old" );
	failing_renames = 1;
	CHECK( !strcmp( read_bob(), "old" ) && !content( TARGET ), "NAME.bak that will not rename: read in place" );

	reset();
	add_file( TEMP, "new" );
	CHECK( !strcmp( read_bob(), "romfs" ), "NAME.tmp is never read" );

	/* room in buf for the card path but not for ".bak": the backup is
	 * still renamed back; if it will not rename, the romfs path */
	reset();
	add_file( BACKUP, "old" );
	snprintf( path, sizeof( path ), "pilots/bob.txt" );
	CHECK( user_file_resolve( path, false, tiny, sizeof( tiny ), STUB_OPS ) == tiny && holds( TARGET, "old" ),
		"no room for .bak: renamed back all the same" );
	reset();
	add_file( BACKUP, "old" );
	failing_renames = 1;
	CHECK( user_file_resolve( path, false, tiny, sizeof( tiny ), STUB_OPS ) == path, "no room for .bak, no rename: path itself" );
}

static void test_recover_and_delete( void )
{
	reset();
	add_file( BACKUP, "old" );
	CHECK( user_file_recover( TARGET, STUB_OPS ) && holds( TARGET, "old" ) && num_files == 1, "recover: NAME.bak back to NAME" );
	CHECK( user_file_recover( TARGET, STUB_OPS ) && num_files == 1, "recover with NAME there: nothing to do" );
	reset();
	CHECK( !user_file_recover( TARGET, STUB_OPS ), "recover with neither: false" );

	/* delete takes NAME.bak and NAME.tmp with it */
	reset();
	add_file( TARGET, "new" );
	add_file( BACKUP, "old" );
	add_file( TEMP, "newer" );
	CHECK( user_file_delete( TARGET, STUB_OPS ) && num_files == 0, "delete: all three gone" );
	reset();
	add_file( BACKUP, "old" );
	CHECK( user_file_delete( TARGET, STUB_OPS ) && num_files == 0, "delete with only NAME.bak: true, gone" );
	reset();
	add_file( TEMP, "new" );
	CHECK( !user_file_delete( TARGET, STUB_OPS ) && num_files == 0, "delete with only NAME.tmp: false, the temp gone" );
	reset();
	add_file( "sdmc:/3ds/forsaken/pilots/ann.txt", "ann" );
	CHECK( !user_file_delete( TARGET, STUB_OPS ) && num_files == 1, "delete leaves other pilots" );
}

/* One save of "new" over the files given (nullptr: absent). */
static bool save( const char *target, const char *backup, bool written )
{
	if( target )
		add_file( TARGET, target );
	if( backup )
		add_file( BACKUP, backup );
	add_file( TEMP, written ? "new" : "partial" );
	return user_file_put_in_place( written, TEMP, TARGET, BACKUP, STUB_OPS );
}

static void test_replace( void )
{
	reset();
	CHECK( save( "old", nullptr, true ), "replace: true" );
	CHECK( holds( TARGET, "new" ) && !content( BACKUP ) && !content( TEMP ), "replace: only the new copy left" );

	reset();
	CHECK( save( nullptr, nullptr, true ), "first save: true" );
	CHECK( holds( TARGET, "new" ) && num_files == 1, "first save: only the new copy" );

	reset();
	CHECK( save( "old", "older", true ), "stale backup: true" );
	CHECK( holds( TARGET, "new" ) && num_files == 1, "stale backup: deleted" );

	reset();
	CHECK( save( nullptr, "old", true ), "only a backup: true" );
	CHECK( holds( TARGET, "new" ) && num_files == 1, "only a backup: deleted once the new copy is in place" );

	/* a copy that was not written whole is never put in place */
	reset();
	CHECK( !save( "old", nullptr, false ), "not written: false" );
	CHECK( holds( TARGET, "old" ) && num_files == 1, "not written: the old file, the partial copy deleted" );
	reset();
	CHECK( !save( nullptr, nullptr, false ), "not written, no file: false" );
	CHECK( num_files == 0, "not written, no file: the partial copy deleted" );
}

/* With the power cut after every possible number of changes, a read
 * always finds a whole copy, old or new; the new copy, once written, is
 * never deleted while NAME is missing. */
static void test_power_cut( void )
{
	static const char *const targets[] = { "old", nullptr };
	static const char *const backups[] = { nullptr, "older" };

	for( const char *target : targets )
	{
		for( const char *backup : backups )
		{
			for( int cut = 0; cut <= 4; cut++ )
			{
				reset();
				if( target )
					add_file( TARGET, target );
				if( backup )
					add_file( BACKUP, backup );
				add_file( TEMP, "new" );
				changes_left = cut;
				bool done = user_file_put_in_place( true, TEMP, TARGET, BACKUP, STUB_OPS );
				const char *got = read_bob();
				const char *before = target ? target : backup ? backup : "romfs";
				CHECK( !strcmp( got, "new" ) || !strcmp( got, before ),
					"cut after %d (target %s, backup %s): read '%s'", cut, target ? target : "-", backup ? backup : "-", got );
				CHECK( !done || ( !strcmp( got, "new" ) && holds( TARGET, "new" ) ),
					"cut after %d: true only with the new copy in place", cut );
				CHECK( done || cut < 4, "no cut (after %d changes): true", cut );
				CHECK( content( TARGET ) || content( TEMP ),
					"cut after %d: NAME missing and the new copy deleted", cut );
			}
		}
	}
}

/* Renames that fail (a full card, a busy file) leave a whole copy too. */
static void test_rename_failures( void )
{
	/* NAME -> NAME.bak fails: nothing moves, the new copy is deleted */
	reset();
	failing_renames = 1;
	CHECK( !save( "old", nullptr, true ), "first rename fails: false" );
	CHECK( !strcmp( read_bob(), "old" ) && !content( TEMP ), "first rename fails: the old file, no temp" );

	/* NAME.tmp -> NAME fails: the old copy goes back */
	reset();
	failing_renames = 2;
	CHECK( !save( "old", nullptr, true ), "second rename fails: false" );
	CHECK( holds( TARGET, "old" ) && !content( BACKUP ) && !content( TEMP ), "second rename fails: the old file back" );

	/* and the old copy will not go back either: NAME.bak is read, the
	 * new copy is kept */
	reset();
	failing_renames = 2 | 4;
	CHECK( !save( "old", nullptr, true ), "second and third renames fail: false" );
	CHECK( !content( TARGET ) && !strcmp( read_bob(), "old" ) && holds( TEMP, "new" ),
		"second and third renames fail: the backup is read, the new copy kept" );

	/* the next save then puts a newer copy in place and clears both */
	failing_renames = 0;
	renames = 0;
	stub_remove( TEMP );	/* create truncates the temporary file */
	add_file( TEMP, "newer" );
	CHECK( user_file_put_in_place( true, TEMP, TARGET, BACKUP, STUB_OPS ), "next save: true" );
	CHECK( holds( TARGET, "newer" ) && num_files == 1, "next save: only the newer copy left" );

	/* the first save of a file whose rename fails keeps the new copy */
	reset();
	failing_renames = 1;
	CHECK( !save( nullptr, nullptr, true ), "first save, rename fails: false" );
	CHECK( !strcmp( read_bob(), "romfs" ) && holds( TEMP, "new" ), "first save, rename fails: the new copy kept" );
}

int main( void )
{
	test_climbs();
	test_classify();
	test_paths();
	test_folders();
	test_resolve();
	test_backup_read();
	test_recover_and_delete();
	test_replace();
	test_power_cut();
	test_rename_failures();
	if( failures )
	{
		printf( "test_userfiles: %d FAILED\n", failures );
		return 1;
	}
	printf( "test_userfiles: all passed\n" );
	return 0;
}
