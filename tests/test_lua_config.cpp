/* test_lua_config.cpp - host tests for the typed config getters
 * (forsaken_core/src/scripting/lua_config.cpp), linked as the real object
 * against the host's Lua 5.1.
 *
 * The getters before this change are kept below (old_config_get_*, from
 * commit f267f915). They read with luaL_check*, which raises a Lua error on
 * a value of the wrong type; outside a protected call (as in the game) that
 * ends in Lua's panic handler. For every getter and every kind of value the
 * test runs the old getter inside lua_pcall and checks the new one:
 *   - where the old getter returned, the new one returns the same;
 *   - where it raised an error, the new one returns the default.
 * The new getters run unprotected; a panic fails the test. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "scripting/lua_common.h"

lua_State *L1;

/* util.cpp and its dependencies are not linked: the two calls
 * lua_config.cpp makes, reimplemented. */
bool copy_string( char *dst, size_t size, const char *src )
{
	size_t n = strlen( src );
	bool fits = n < size;
	if( !fits )
		n = size - 1;
	memcpy( dst, src, n );
	dst[ n ] = 0;
	return fits;
}

int Msg( const char *fmt, ... )
{
	(void) fmt;
	return 1;
}

static int failures = 0;
#define CHECK(cond, ...) do { \
	if (!(cond)) { printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); failures++; } \
} while (0)

/* ---- the getters before this change (f267f915), verbatim ---- */

static int old_config_get_int(const char *opt, int _default)
{
	int i;
	lua_getglobal(L1, "config");
	lua_getfield(L1, -1, opt);
	if(lua_isnil(L1, -1))
	{
		lua_pop(L1, 2);
		return _default;
	}
	if (lua_isboolean(L1, -1))
		i = lua_toboolean(L1, -1);
	else
		i = luaL_checkint(L1, -1);
	lua_pop(L1, 2);
	return i;
}

static float old_config_get_float(const char *opt, float _default)
{
	float f;
	lua_getglobal(L1, "config");
	lua_getfield(L1, -1, opt);
	if(lua_isnil(L1, -1))
	{
		lua_pop(L1, 2);
		return _default;
	}
	f = (float) luaL_checknumber(L1, -1);
	lua_pop(L1, 2);
	return f;
}

static void old_config_get_strncpy(char* dest, size_t size, const char *opt, const char * _default)
{
	const char * str;
	lua_getglobal(L1, "config");
	lua_getfield(L1, -1, opt);
	if(lua_isnil(L1, -1))
		str = _default;
	else
		str = luaL_checkstring(L1, -1);
	copy_string( dest, size, str );
	lua_pop(L1, 2);
}

/* ---- running an old getter in a protected call ---- */

constexpr int DEFAULT_INT = -77;
constexpr float DEFAULT_FLOAT = -7.5F;
constexpr const char *DEFAULT_STR = "default";

/* Results of the old getters, filled inside the protected call. */
static int old_int;
static float old_float;
static char old_str[ 16 ];

static int call_old_int( lua_State * ) { old_int = old_config_get_int( "key", DEFAULT_INT ); return 0; }
static int call_old_float( lua_State * ) { old_float = old_config_get_float( "key", DEFAULT_FLOAT ); return 0; }
static int call_old_str( lua_State * ) { old_config_get_strncpy( old_str, sizeof( old_str ), "key", DEFAULT_STR ); return 0; }

/* True if the old getter returned; false if it raised an error. */
static bool run_old( lua_CFunction f )
{
	int top = lua_gettop( L1 );
	bool ok = lua_cpcall( L1, f, nullptr ) == 0;
	lua_settop( L1, top );
	return ok;
}

static int panic( lua_State *L )
{
	printf( "FAIL: Lua panic outside a protected call: %s\n", lua_tostring( L, -1 ) );
	printf( "test_lua_config: FAILED\n" );
	exit( 1 );
}

/* Sets config.key to the value the Lua expression gives (nil: removed). */
static void set_key( const char *expression )
{
	char chunk[ 128 ];
	snprintf( chunk, sizeof( chunk ), "config.key = %s", expression );
	if( luaL_dostring( L1, chunk ) )
	{
		printf( "FAIL: %s: %s\n", chunk, lua_tostring( L1, -1 ) );
		failures++;
		lua_pop( L1, 1 );
	}
}

static bool same_float( float a, float b )
{
	return a == b || ( isnan( a ) && isnan( b ) );
}

int main( void )
{
	/* every kind of value a config file can hold, and a few it cannot */
	static const char *const values[] = {
		"nil", "true", "false", "0", "7", "-3", "3.9", "-3.9", "1e9", "1/0", "0/0",
		"'12'", "' 8 '", "'3.5'", "'0x10'", "'loud'", "''", "{}", "{ 1 }", "print",
	};
	int old_errors = 0, new_defaults = 0;
	int stack_top;

	L1 = luaL_newstate();
	luaL_openlibs( L1 );
	lua_atpanic( L1, panic );
	lua_newtable( L1 );
	lua_setglobal( L1, "config" );
	stack_top = lua_gettop( L1 );

	for( const char *value : values )
	{
		set_key( value );

		/* int */
		int new_int = config_get_int( "key", DEFAULT_INT );
		if( run_old( call_old_int ) )
			CHECK( new_int == old_int, "int %s: new %d, old %d", value, new_int, old_int );
		else
		{
			old_errors++;
			new_defaults += new_int == DEFAULT_INT;
			CHECK( new_int == DEFAULT_INT, "int %s: old raised an error, new gave %d, not the default", value, new_int );
		}

		/* float */
		float new_float = config_get_float( "key", DEFAULT_FLOAT );
		if( run_old( call_old_float ) )
			CHECK( same_float( new_float, old_float ), "float %s: new %g, old %g", value, new_float, old_float );
		else
		{
			old_errors++;
			new_defaults += new_float == DEFAULT_FLOAT;
			CHECK( new_float == DEFAULT_FLOAT, "float %s: old raised an error, new gave %g, not the default", value, new_float );
		}

		/* string */
		char new_str[ 16 ];
		config_get_strncpy( new_str, sizeof( new_str ), "key", DEFAULT_STR );
		if( run_old( call_old_str ) )
			CHECK( !strcmp( new_str, old_str ), "string %s: new '%s', old '%s'", value, new_str, old_str );
		else
		{
			old_errors++;
			new_defaults += !strcmp( new_str, DEFAULT_STR );
			CHECK( !strcmp( new_str, DEFAULT_STR ), "string %s: old raised an error, new gave '%s', not the default", value, new_str );
		}

		CHECK( lua_gettop( L1 ) == stack_top, "%s: the getters left the stack at %d, not %d", value, lua_gettop( L1 ), stack_top );
	}

	/* the case found in the emulator: SfxVolume = "loud" */
	set_key( "'loud'" );
	CHECK( config_get_int( "key", 10 ) == 10, "a word where a volume belongs gives the default" );

	/* the wrong types do occur in the table above, and only those changed */
	CHECK( old_errors > 0 && old_errors == new_defaults, "old errors %d, new defaults %d", old_errors, new_defaults );

	/* config_save passes on what the Lua config_save says: 0 only when the
	 * file was written. The Lua side is scripts/config.lua (covered by
	 * test_config_lua); here it is stubbed to give each answer. */
	static const struct { const char *body; int want; } saves[] = {
		{ "return true", 0 },			/* the file was written */
		{ "return false", 1 },			/* the write failed */
		{ "", 1 },					/* says nothing: not a written file */
		{ "error('disk gone')", -1 },	/* a Lua error: non-zero */
	};
	for( const auto &s : saves )
	{
		char chunk[ 128 ];
		snprintf( chunk, sizeof( chunk ), "config_save = function(name) %s end", s.body );
		if( luaL_dostring( L1, chunk ) )
		{
			printf( "FAIL: %s: %s\n", chunk, lua_tostring( L1, -1 ) );
			failures++;
			lua_pop( L1, 1 );
			continue;
		}
		int got = config_save();
		CHECK( s.want < 0 ? got != 0 : got == s.want, "config_save %s: got %d, want %d",
			s.body[0] ? s.body : "(no return)", got, s.want );
		CHECK( lua_gettop( L1 ) == stack_top, "config_save %s: left the stack at %d, not %d",
			s.body[0] ? s.body : "(no return)", lua_gettop( L1 ), stack_top );
	}

	lua_close( L1 );
	if( failures )
	{
		printf( "test_lua_config: %d FAILED\n", failures );
		return 1;
	}
	printf( "test_lua_config: all passed (%d wrong-typed reads now give the default)\n", old_errors );
	return 0;
}
