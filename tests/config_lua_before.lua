-- config_lua_before.lua - config_load and config_save as scripts/config.lua
-- had them before the 3DS SD card change (commit f267f915), renamed
-- old_config_load / old_config_save. test_config_lua.lua checks that on
-- PC the current functions behave the same.

function old_config_load(name)
	local cfg = {}
	local path = config_path(name)
	touch_file(path)
	setfenv(load_file(path), cfg)()
	for key, value in pairs(cfg) do
		config[key] = value
	end
end

function old_config_save(name)
	local f = io.open(config_path(name), 'wb')
	if not f then return end
	for key, value in table.pairsByKeys(config) do
		if type(value) == "string" then
			f:write(("%s = %q\r\n"):format(key, value))
		else
			f:write(key.." = "..tostring(value).."\r\n")
		end
	end
	f:close()
end
