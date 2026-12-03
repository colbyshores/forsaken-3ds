/* vim:set sw=4 ts=4:
 *
 * Copyright (C) 2010  Daniel Aquino
 * Copyright (C) 2010  Pim Goossens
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


#pragma once

/* lua_common.h -- the process-wide Lua state: startup, scripts, shutdown
 *
 * lua_init (main.cpp, at startup) creates the single state L1, opens the
 * standard libraries, registers the C functions touch_file, debug and alert
 * (and on the 3DS user_file_path and user_file_write, platform_lua_register
 * in util/platform.h), runs scripts/init.lua and calls its init(debug), with
 * debug true in DEBUG_ON builds. init.lua builds the global `config` table
 * and loads configs/main.txt (configs/debug.txt with DEBUG_ON) into it, from
 * the SD card on the 3DS when it has a copy (scripts/config.lua);
 * lua_config.h reads and writes that table. An error from init() is also written to
 * Logs/lua_init_error.txt. lua_shutdown closes L1 at exit and does not reset
 * it to NULL.
 *
 * lua_dofile runs scripts/<name>, logs any error with DebugPrintf and returns
 * 1 on failure. ASSERT(x) returns x from the enclosing function when x is
 * non-zero; it is not the C assert.
 */

#include <stdio.h>
#include <string.h>

#include "scripting/lua_api.h"

#include "scripting/lua_config.h"
#include "util/util.h"
#include "data/file.h"

#define ASSERT(x) \
		{ \
				int _err = x; \
				if (_err) return _err; \
		}


extern lua_State *L1;

int lua_dofile(lua_State *L, const char *name);
int lua_init(void);
void lua_shutdown(void);
