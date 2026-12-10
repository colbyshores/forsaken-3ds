-- test_config_lua.lua - the cases test_config_lua.cpp runs (see there).
-- Runs in an empty folder; returns the number of failed checks.

local failures = 0
local function check(cond, what)
	if not cond then
		print("FAIL: "..what)
		failures = failures + 1
	end
end

local function write(path, text)
	local f = assert(io.open(path, "wb"))
	f:write(text)
	f:close()
end

local function read(path)
	local f = io.open(path, "rb")
	if not f then return nil end
	local text = f:read("*a")
	f:close()
	return text
end

local function exists(path)
	local f = io.open(path, "rb")
	if f then f:close() return true end
	return false
end

local function count(t)
	local n = 0
	for _ in pairs(t) do n = n + 1 end
	return n
end

local DEFAULT = "-- default\nstereo_test_slider = -1\n"
local SAVED = 'Gamma = 70\r\nInvert3D = true\r\nPlayerName = "Bob \\"B\\""\r\nSfxVolume = 12\r\nWallDetail = false\r\n'

os.execute("mkdir -p configs card/configs")

-- ---- PC: no user_file_* functions ----
user_file_path = nil
user_file_write = nil

-- load: same table as the old code
write("configs/main.txt", SAVED)
config = {}
config_load("main")
local new = config
config = {}
old_config_load("main")
local old = config
check(count(new) == 5 and count(new) == count(old), "PC load: same number of keys")
for k, v in pairs(old) do
	check(new[k] == v, "PC load: "..k.." same as before")
end
check(new.PlayerName == 'Bob "B"' and new.Invert3D == true and new.Gamma == 70, "PC load: values")

-- save: the same bytes as the old code
config = { Gamma = 70, Invert3D = true, PlayerName = 'Bob "B"', SfxVolume = 12,
	WallDetail = false, MaxMessageTime = 5.5, HostAddress = "", TrackerPort = 47624 }
local saved = config_save("main")
check(saved == true, "PC save: true when the file was written")
local new_bytes = read("configs/main.txt")
old_config_save("main")
local old_bytes = read("configs/main.txt")
check(new_bytes == old_bytes, "PC save: same bytes as before")
check(not exists("card/configs/main.txt"), "PC save: nothing on the card")

-- a file that cannot be opened says so (the folder does not exist)
check(config_save("no/such/dir/main") == false, "PC save: false when the file cannot be opened")

-- numbers with no Lua literal (NaN, infinities) are left out of the file,
-- which then loads back; the old save wrote them and its file did not load
config = { Gamma = 70, StereoEyeSep = 0/0, StereoFocalDist = 1/0, MaxMessageTime = -1/0,
	StereoMode = -(0/0), PlayerName = "x" }
config_save("main")
local text = read("configs/main.txt")
check(text == 'Gamma = 70\r\nPlayerName = "x"\r\n', "PC save: non-finite numbers left out: "..text:gsub("\r\n", "|"))
config = {}
check(pcall(config_load, "main") and config.Gamma == 70 and config.StereoEyeSep == nil,
	"PC load: the file without them loads")
config = { Gamma = 70, MaxMessageTime = -1/0 }
old_config_save("main")
config = {}
check(not pcall(old_config_load, "main"), "the old save of -inf gave a file that does not load")

-- tables, functions and keys that are not Lua names are left out too
config = { Gamma = 70, Pickups = { 1, 2 }, Hook = print, ["bad key"] = 1, PlayerName = "x" }
config_save("main")
text = read("configs/main.txt")
check(text == 'Gamma = 70\r\nPlayerName = "x"\r\n', "PC save: tables, functions, bad keys left out: "..text:gsub("\r\n", "|"))
config = {}
check(pcall(config_load, "main") and config.Gamma == 70, "PC load: the file without them loads")

-- a missing file is created empty, as before
os.remove("configs/main.txt")
config = {}
config_load("main")
check(exists("configs/main.txt") and count(config) == 0, "PC load: missing file created empty")

-- a damaged file is still an error on PC, as before
write("configs/main.txt", 'Gamma = 70\r\nPlayerName = "Bo')
config = {}
local ok_new = pcall(config_load, "main")
local ok_old = pcall(old_config_load, "main")
check(not ok_new and not ok_old, "PC load: a damaged file raises an error, as before")

-- ---- 3DS: stubs of the 3DS build's functions; card/ is the SD card ----
local writes = 0
user_file_path = function(path)
	if exists("card/"..path) then return "card/"..path end
	return path
end
user_file_write = function(path, text)
	writes = writes + 1
	write("card/"..path, text)
	return true
end

-- first start: no SD copy, the romfs default
write("configs/main.txt", DEFAULT)
os.remove("card/configs/main.txt")
config = {}
config_load("main")
check(config.stereo_test_slider == -1 and count(config) == 1, "3DS load: no SD copy reads the romfs default")

-- the SD copy, when there is one, over the default
write("card/configs/main.txt", SAVED .. "stereo_test_slider = 0.5\r\n")
config = {}
config_load("main")
check(config.Gamma == 70 and config.PlayerName == 'Bob "B"' and count(config) == 6,
	"3DS load: the SD copy's settings")
check(config.stereo_test_slider == 0.5, "3DS load: the SD copy wins over the default")
write("card/configs/main.txt", SAVED)
config = {}
config_load("main")
check(config.Gamma == 70 and config.stereo_test_slider == -1,
	"3DS load: a setting the SD copy lacks keeps the default")

-- damaged SD copies fall back to the default, with nothing from the damaged one
local damaged = {
	["cut short in a string"] = 'Gamma = 70\r\nPlayerName = "Bo',
	["cut short after ="] = 'Gamma = 70\r\nSfxVolume = ',
	["cut short in a key"] = 'Gamma = 70\r\nSfxVol',
	["garbage bytes"] = 'Gamma = 70\r\n\1\2\3\255\254 = = ]]',
	["error while it runs"] = 'Gamma = 70\r\nSfxVolume = nil + 1\r\n',
}
for what, text in pairs(damaged) do
	write("card/configs/main.txt", text)
	config = {}
	local ok = pcall(config_load, "main")
	check(ok, "3DS load: "..what..": no error")
	check(config.stereo_test_slider == -1 and config.Gamma == nil,
		"3DS load: "..what..": the default and nothing from the damaged copy")
end

-- a copy cut short at a line end is a valid file: the keys it has
write("card/configs/main.txt", 'Gamma = 70\r\n')
config = {}
config_load("main")
check(config.Gamma == 70 and config.stereo_test_slider == -1, "3DS load: a copy ending at a line end loads")

-- save: through user_file_write, the same text the PC build writes
config = { Gamma = 70, Invert3D = true, PlayerName = 'Bob "B"', SfxVolume = 12,
	WallDetail = false, MaxMessageTime = 5.5, HostAddress = "", TrackerPort = 47624 }
writes = 0
write("configs/main.txt", DEFAULT)
config_save("main")
check(writes == 1, "3DS save: one user_file_write")
check(read("card/configs/main.txt") == old_bytes, "3DS save: same text as the PC file")
check(read("configs/main.txt") == DEFAULT, "3DS save: the romfs copy is not written")

-- and it loads back
config = {}
config_load("main")
check(config.Invert3D == true and config.WallDetail == false and config.MaxMessageTime == 5.5,
	"3DS: saved settings load back")

-- a card write that fails says so and leaves the card copy as it was
local card_before = read("card/configs/main.txt")
local real_write = user_file_write
user_file_write = function(path, text) return false end
config = { Gamma = 99 }
check(config_save("main") == false, "3DS save: false when the card write fails")
check(read("card/configs/main.txt") == card_before, "3DS save: a failed write leaves the card copy alone")
user_file_write = real_write

return failures
