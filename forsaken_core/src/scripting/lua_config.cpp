/* vim:set sw=4 ts=4:
 *
 * Copyright (C) 2009  Pim Goossens
 *
 * Modified by Daniel Aquino (aka methods) for ProjectX
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. The name of the author may not be used to endorse or promote
 *    products derived from this software without specific prior written
 *    permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
 * WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT,
 * INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
 * (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
 * STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING
 * IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#include "game/main.h"
#include "util/util.h"
#include "scripting/lua_common.h"

int config_save( void )
{
	int err = 0;
	lua_settop(L1, 0);
	lua_getglobal(L1, "config_save");    /* [bottom] config_save [top] */
#ifdef DEBUG_ON
	lua_pushstring(L1, "debug");
#else
	lua_pushstring(L1, "main");
#endif
	/* one result: the Lua config_save says whether the file was written */
	err = lua_pcall(L1, 1, 1, 0);
	if (err)
	{
		Msg("config save failed: %s\n", lua_tostring(L1, -1));
		lua_pop(L1, 1);		/* the error message */
		return err;
	}
	err = lua_toboolean(L1, -1) ? 0 : 1;
	lua_pop(L1, 1);			/* the result, so the stack is as it was */
	if (err)
		/* the file was not written (the SD card write failed): the caller
		 * has to know, or it acts as if the settings are on the card */
		Msg("config save: the file was not written\n");
	return err;
}

int config_get_bool(const char *opt, int _default)
{
	int i;
	lua_getglobal(L1, "config");
	lua_getfield(L1, -1, opt);
	if(lua_isnil(L1, -1))
	{
		lua_pop(L1, 2);
		return _default;
	}
	i = lua_toboolean(L1, -1);
	lua_pop(L1, 2);
	return i;
}

int config_get_int(const char *opt, int _default)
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
	else if (lua_isnumber(L1, -1))
		i = (int) lua_tointeger(L1, -1);
	else
		i = _default;	// another type (a damaged config file): the default
	lua_pop(L1, 2);
	return i;
}

float config_get_float(const char *opt, float _default)
{
	float f;
	lua_getglobal(L1, "config");
	lua_getfield(L1, -1, opt);
	if(lua_isnil(L1, -1))
	{
		lua_pop(L1, 2);
		return _default;
	}
	if (lua_isnumber(L1, -1))
		f = (float) lua_tonumber(L1, -1);
	else
		f = _default;	// another type (a damaged config file): the default
	lua_pop(L1, 2);
	return f;
}

void config_get_strncpy(char* dest, size_t size, const char *opt, const char * _default)
{
	const char * str;
	lua_getglobal(L1, "config");
	lua_getfield(L1, -1, opt);
	str = lua_tostring(L1, -1);	// nullptr unless a string or a number
	if(!str)
		str = _default;	// missing, or another type (a damaged config file)
	copy_string( dest, size, str );
	lua_pop(L1, 2);
}

void config_set_int(const char *opt, int i)
{
	lua_getglobal(L1, "config");
	lua_pushinteger(L1, i);
	lua_setfield(L1, -2, opt);
	lua_pop(L1, 1);
}

void config_set_float(const char *opt, float f)
{
	lua_getglobal(L1, "config");
	lua_pushnumber(L1, f);
	lua_setfield(L1, -2, opt);
	lua_pop(L1, 1);
}

void config_set_bool(const char *opt, int i)
{
	lua_getglobal(L1, "config");
	lua_pushboolean(L1, i);
	lua_setfield(L1, -2, opt);
	lua_pop(L1, 1);
}

void config_set_str(const char *opt, const char * str)
{
	lua_getglobal(L1, "config");
	lua_pushstring(L1, str);
	lua_setfield(L1, -2, opt);
	lua_pop(L1, 1);
}

