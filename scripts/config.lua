-- vim:set sw=4 ts=4:
--
-- Copyright (C) 2009  Daniel Aquino
--
-- Redistribution and use in source and binary forms, with or without
-- modification, are permitted provided that the following conditions
-- are met:
-- 
-- 1. Redistributions of source code must retain the above copyright
--    notice, this list of conditions and the following disclaimer.
-- 2. Redistributions in binary form must reproduce the above copyright
--    notice, this list of conditions and the following disclaimer in the
--    documentation and/or other materials provided with the distribution.
-- 3. The name of the author may not be used to endorse or promote
--    products derived from this software without specific prior written
--    permission.
-- 
-- THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
-- IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
-- WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
-- ARE DISCLAIMED. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT,
-- INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
-- (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
-- SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
-- HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
-- STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING
-- IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
-- POSSIBILITY OF SUCH DAMAGE.

-- On the 3DS the game folder is the read-only romfs, so the settings the
-- player changes live on the SD card: the 3DS build registers
-- user_file_path (the copy to read: the SD card's, else the romfs file)
-- and user_file_write (replaces the SD card copy whole, through a
-- temporary file). The file in configs/ is then the default the SD card
-- copy is laid over. On PC neither exists and the file in configs/ is
-- read and written in place.

function config_path(name)
	return "configs/"..name..".txt"
end

-- Runs the config file at path with cfg as its globals. False if it is
-- missing or does not load and run (a damaged copy).
local function run_config_file(path, cfg)
	local chunk = loadfile(path)
	return chunk ~= nil and pcall(setfenv(chunk, cfg))
end

function config_load(name)
	local cfg = {}
	local path = config_path(name)
	touch_file(path)
	setfenv(load_file(path), cfg)()
	if user_file_path then
		-- 3DS: the SD card copy over the default; a damaged one is ignored
		local card_path = user_file_path(path)
		local card = {}
		if card_path ~= path and run_config_file(card_path, card) then
			for key, value in pairs(card) do
				cfg[key] = value
			end
		end
	end
	for key, value in pairs(cfg) do
		config[key] = value
	end
end

-- True for a number with no Lua literal: NaN or an infinity (tostring
-- gives nan, -nan, inf or -inf, which do not load back).
local function not_finite(value)
	return type(value) == "number" and (value ~= value or value == math.huge or value == -math.huge)
end

-- The config table as a config file: one "key = value" line per entry,
-- in key order. A number that is not finite is left out, so the next load
-- takes its default instead of failing.
local function config_text()
	local lines = {}
	for key, value in table.pairsByKeys(config) do
		if type(value) == "string" then
			lines[#lines + 1] = ("%s = %q\r\n"):format(key, value)
		elseif not not_finite(value) then
			lines[#lines + 1] = key.." = "..tostring(value).."\r\n"
		end
	end
	return table.concat(lines)
end

function config_save(name)
	local path = config_path(name)
	if user_file_write then
		user_file_write(path, config_text())
		return
	end
	local f = io.open(path, 'wb')
	if not f then return end
	f:write(config_text())
	f:close()
end

