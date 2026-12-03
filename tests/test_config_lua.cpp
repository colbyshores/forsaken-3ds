/* test_config_lua.cpp - host tests for scripts/config.lua (the Lua main
 * config, configs/main.txt) under the host's Lua 5.1, the library the PC
 * build links. The cases are in test_config_lua.lua.
 *
 * PC (no user_file_* functions): config_load and config_save must behave
 * as the previous config.lua did (config_lua_before.lua): the same table
 * from the same file, the same bytes written, the same error from a
 * damaged file.
 * 3DS (user_file_path / user_file_write stubbed as the 3DS build's are,
 * with card/ standing in for the SD card): the SD copy is read when there
 * is one, laid over the romfs copy (configs/, the default); a damaged SD
 * copy (cut short, a syntax error, an error while it runs) is ignored
 * whole, leaving the default; and a save goes to the SD copy with the same
 * text the PC build writes.
 *
 * Runs in a fresh folder under /tmp; touch_file is the C function the game
 * registers, reimplemented here. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <limits.h>

extern "C" {
#include <lua.h>
#include <lualib.h>
#include <lauxlib.h>
}

/* the game's touch_file: create the file if it is missing */
static int lua_touch_file( lua_State *L )
{
	const char *path = luaL_checkstring( L, 1 );
	if( access( path, F_OK ) != 0 )
	{
		FILE *f = fopen( path, "w" );
		if( f )
			fclose( f );
	}
	return 0;
}

/* Runs the Lua file folder/name, leaving its one result on the stack. */
static bool run( lua_State *L, const char *folder, const char *name )
{
	char path[ PATH_MAX + 64 ];

	snprintf( path, sizeof( path ), "%s/%s", folder, name );
	if( luaL_loadfile( L, path ) || lua_pcall( L, 0, 1, 0 ) )
	{
		printf( "FAIL: %s: %s\n", path, lua_tostring( L, -1 ) );
		return false;
	}
	return true;
}

int main( void )
{
	static const char *const scripts_used[] = { "extensions.lua", "helpers.lua", "config.lua" };
	char scripts[ PATH_MAX ], tests[ PATH_MAX ], dir[] = "/tmp/test_config_lua.XXXXXX";
	char command[ 64 ];
	int failures;

	if( !realpath( "../scripts", scripts ) || !realpath( ".", tests ) || !mkdtemp( dir ) || chdir( dir ) != 0 )
	{
		printf( "test_config_lua: setup failed\n" );
		return 1;
	}

	lua_State *L = luaL_newstate();
	luaL_openlibs( L );
	lua_register( L, "touch_file", lua_touch_file );
	for( const char *name : scripts_used )
		if( !run( L, scripts, name ) )
			return 1;
	if( !run( L, tests, "config_lua_before.lua" ) || !run( L, tests, "test_config_lua.lua" ) )
		return 1;
	failures = (int) lua_tointeger( L, -1 );
	lua_close( L );

	snprintf( command, sizeof( command ), "rm -rf '%s'", dir );
	if( system( command ) != 0 )
		printf( "test_config_lua: could not remove %s\n", dir );

	if( failures )
	{
		printf( "test_config_lua: %d FAILED\n", failures );
		return 1;
	}
	printf( "test_config_lua: all passed\n" );
	return 0;
}
