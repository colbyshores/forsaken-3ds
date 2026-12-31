# Host unit tests for the Forsaken 3DS tree (Linux/gcc, no console needed).
#
#   make            — build + run all host tests
#   make test_secwalk — the SecBull used-chain bound regression test
#
# test_secwalk links the REAL ailib.cpp against stubbed data-layer deps and
# proves AI_GetNearestMINETarget terminates on a corrupt/empty Prev chain
# (BSS-zero state: FirstSecBullUsed == 0 with all Prev == 0). Pre-fix this
# hangs (observe with `timeout 5`); post-fix all three cases exit 0.
#
# Engine sources are C++ (C-with-classes), so every test builds with g++
# against the .cpp sources.

CC      := gcc
CXX     := g++
CORE    := ../forsaken_core/src
PLAT3DS := ../forsaken_3ds/src
INCLUDE := -I$(CORE) $(shell pkg-config --cflags sdl2)
CXXFLAGS := -g -Wall -Wextra $(INCLUDE) -std=gnu++17 -fno-exceptions -fno-rtti

all: test_secwalk test_checkhitenemy test_stereomemo test_modules test_quat test_sphere test_new3d test_sincos test_clipmath test_look_pitch test_gyro_aim test_stereo_style test_wide_mode test_text_entry test_net_wire test_net_transport test_net_check test_score_snapshot test_automap_gen test_amap_format test_nodeflags test_nodeathclamp test_enemytxt test_enemytxt_original test_sound_cache test_triggers test_triggers_remaster test_defend test_updater_policy test_pause test_userfiles test_config_lua test_lua_config test_save_check

# test_nodeflags and test_nodeathclamp link a whole engine file (node.cpp,
# enemies.cpp + compobjects.cpp) for one or two functions that need nothing
# else. Each function and object goes in its own section and the link drops
# every section the test does not reach, so only what the tested functions
# use has to resolve (and must: a missing symbol still fails the link).
# They build with EDITION_REMASTER, where the code under test lives.
REMASTER_CXX  := -ffunction-sections -fdata-sections
REMASTER_LINK := -Wl,--gc-sections

test_secwalk: test_secwalk.cpp $(CORE)/ai/ailib.cpp
	$(CXX) $(CXXFLAGS) -o $@ test_secwalk.cpp $(CORE)/ai/ailib.cpp -lm
	./test_secwalk

test_checkhitenemy: test_checkhitenemy.cpp $(CORE)/game/checkenemy.cpp $(CORE)/math/sphere.cpp
	$(CXX) $(CXXFLAGS) -DCHE_PREFILTER -o $@ test_checkhitenemy.cpp $(CORE)/game/checkenemy.cpp $(CORE)/math/sphere.cpp -lm
	./test_checkhitenemy

test_stereomemo: test_stereomemo.c $(CORE)/rendering/stereomemo.cpp
	$(CXX) $(CXXFLAGS) -o $@ test_stereomemo.c $(CORE)/rendering/stereomemo.cpp
	./test_stereomemo

test_modules: test_modules.cpp $(CORE)/audio/dsp_adpcm.cpp $(CORE)/util/hunk_alloc.cpp
	$(CXX) $(CXXFLAGS) -o $@ test_modules.cpp $(CORE)/audio/dsp_adpcm.cpp $(CORE)/util/hunk_alloc.cpp
	./test_modules

test_save_check: test_save_check.cpp $(CORE)/data/save_check.h
	$(CXX) $(CXXFLAGS) -o $@ test_save_check.cpp
	./test_save_check

test_quat: test_quat.cpp $(CORE)/math/quat.cpp $(CORE)/math/new3d.cpp
	$(CXX) $(CXXFLAGS) -o $@ test_quat.cpp $(CORE)/math/quat.cpp $(CORE)/math/new3d.cpp -lm
	./test_quat

test_sphere: test_sphere.cpp $(CORE)/math/sphere.cpp $(CORE)/math/new3d.cpp
	$(CXX) $(CXXFLAGS) -o $@ test_sphere.cpp $(CORE)/math/sphere.cpp $(CORE)/math/new3d.cpp -lm
	./test_sphere

test_new3d: test_new3d.cpp $(CORE)/math/new3d.cpp
	$(CXX) $(CXXFLAGS) -o $@ test_new3d.cpp $(CORE)/math/new3d.cpp -lm
	./test_new3d

test_sincos: test_sincos.cpp $(CORE)/math/new3d.cpp
	$(CXX) $(CXXFLAGS) -o $@ test_sincos.cpp $(CORE)/math/new3d.cpp -lm
	./test_sincos

test_clipmath: test_clipmath.cpp $(CORE)/world/clipmath.h
	$(CXX) $(CXXFLAGS) -o $@ test_clipmath.cpp -lm
	./test_clipmath

test_look_pitch: test_look_pitch.cpp $(CORE)/input/look_pitch.h
	$(CXX) $(CXXFLAGS) -o $@ test_look_pitch.cpp
	./test_look_pitch

# The 3DS gyro aiming math (input/gyro_aim.h): rest learning, the noise floor,
# the accelerometer's gravity projection, the measured axis signs and the Gyro
# Speed -> engine axis scale.
test_gyro_aim: test_gyro_aim.cpp $(CORE)/input/gyro_aim.h $(CORE)/math/quat.cpp $(CORE)/math/new3d.cpp
	$(CXX) $(CXXFLAGS) -o $@ test_gyro_aim.cpp $(CORE)/math/quat.cpp $(CORE)/math/new3d.cpp -lm
	./test_gyro_aim

# The Deep / Classic stereoscopic styles and the 3D depth setting
# (rendering/stereo_style.h): the depth clamp and its factor, how depth and the
# 3D slider scale eye separation, the effective focal distance per style, and
# the classic/deep far-disparity ratio the styles are specified by.
test_stereo_style: test_stereo_style.cpp $(CORE)/rendering/stereo_style.h
	$(CXX) $(CXXFLAGS) -o $@ test_stereo_style.cpp -lm
	./test_stereo_style

# The 800px wide-mode policy (rendering/wide_mode.h): the 3D-slider thresholds
# that start and stop wide mode, the hysteresis band between them, and the
# wide/stereo mutual exclusion.
test_wide_mode: test_wide_mode.cpp $(CORE)/rendering/wide_mode.h
	$(CXX) $(CXXFLAGS) -o $@ test_wide_mode.cpp
	./test_wide_mode

# The 3DS text editor's draft and key layout (pure code, no libctru) and the
# core's text-entry session predicate.
test_text_entry: test_text_entry.cpp $(PLAT3DS)/platform_3ds/text_editor_model.cpp $(PLAT3DS)/platform_3ds/text_editor_model.h $(CORE)/ui/text_entry.h
	$(CXX) $(CXXFLAGS) -I$(PLAT3DS) -o $@ test_text_entry.cpp $(PLAT3DS)/platform_3ds/text_editor_model.cpp
	./test_text_entry

# test_net_wire: the multiplayer wire format. Byte fixtures (encode and
# decode) on the host, then the layout manifest of every wire record -- the
# transport's channel-0 records and the game messages -- from the host
# compiler and from the 3DS compiler with the 3DS flags, each diffed against
# the desktop golden (net_wire_manifest.golden, captured at f267f915; the
# records added since, the capability record and MSG_SCORESNAPSHOT, appended
# by the commit that added them, every earlier line unchanged). The 3DS
# numbers come out of a compiled object: objcopy extracts its .netwire
# section, net_wire_manifest --values prints it. Without devkitARM only the
# host half runs. ARM_FLAGS mirrors Makefile.3ds's ARCH and code flags.
DEVKITPRO ?= /opt/devkitpro
DEVKITARM ?= $(DEVKITPRO)/devkitARM
ARM_CXX := $(DEVKITARM)/bin/arm-none-eabi-g++
ARM_OBJCOPY := $(DEVKITARM)/bin/arm-none-eabi-objcopy
ARM_FLAGS := -march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft -O2 \
	-ffunction-sections -fdata-sections -fno-math-errno -D__3DS__ \
	-DLUA_USE_APICHECK -DGPU_LIGHTING -DEDITION_REMASTER \
	-std=gnu++17 -fno-exceptions -fno-rtti -fno-threadsafe-statics \
	-I$(CORE) -I../forsaken_3ds/src -I$(DEVKITPRO)/portlibs/3ds/include -I$(DEVKITPRO)/libctru/include
NET_WIRE_DEPS := net_wire_layout.def net_wire_values.h net_wire_values.cpp net_wire_manifest.golden \
	$(CORE)/net/networking.h $(CORE)/net/p2p_wire.h

test_net_wire: test_net_wire.cpp net_wire_manifest.cpp $(NET_WIRE_DEPS)
	$(CXX) $(CXXFLAGS) -o $@ test_net_wire.cpp
	./test_net_wire
	$(CXX) $(CXXFLAGS) -o net_wire_manifest net_wire_manifest.cpp net_wire_values.cpp
	./net_wire_manifest > net_wire_manifest.host.txt
	diff -u net_wire_manifest.golden net_wire_manifest.host.txt
	@echo "test_net_wire: host layout matches the desktop golden"
ifneq ($(wildcard $(ARM_CXX)),)
	$(ARM_CXX) $(ARM_FLAGS) -c -o net_wire_values.arm.o net_wire_values.cpp
	$(ARM_OBJCOPY) -O binary -j .netwire net_wire_values.arm.o net_wire_values.arm.bin
	./net_wire_manifest --values net_wire_values.arm.bin > net_wire_manifest.arm.txt
	diff -u net_wire_manifest.golden net_wire_manifest.arm.txt
	@echo "test_net_wire: 3DS (devkitARM) layout matches the desktop golden"
else
	@echo "test_net_wire: devkitARM not found at $(DEVKITARM); 3DS layout NOT checked"
endif

# test_net_transport: the real ENet backend (net_enet_2.cpp, system libenet)
# in several processes on loopback -- a 3-way mesh with data on channels 1
# and 2, host migration, bind failure and retry, cleanup from inside an
# event. Transport only; no game.
test_net_transport: test_net_transport.cpp $(CORE)/net/net_enet_2.cpp $(CORE)/net/net_enet_2.h $(CORE)/net/net.h $(CORE)/net/p2p_wire.h
	$(CXX) $(CXXFLAGS) $(shell pkg-config --cflags libenet) -DNET_ENET_2 -o $@ test_net_transport.cpp $(CORE)/net/net_enet_2.cpp $(shell pkg-config --libs libenet)
	./test_net_transport

# test_net_check: MsgCheckFields, the range check on every received game
# message's body (net/msg_check.cpp) -- one row per field and boundary.
test_net_check: test_net_check.cpp $(CORE)/net/msg_check.cpp $(CORE)/net/msg_check.h $(CORE)/net/networking.h $(CORE)/net/score_snapshot.cpp
	$(CXX) $(CXXFLAGS) -o $@ test_net_check.cpp $(CORE)/net/msg_check.cpp $(CORE)/net/score_snapshot.cpp -lm
	./test_net_check

# test_score_snapshot: the late-join score snapshot (net/score_snapshot.cpp):
# the host's tables in pieces and back, values past a byte, every killer row,
# pieces out of order, a new snapshot id starting over.
test_score_snapshot: test_score_snapshot.cpp $(CORE)/net/score_snapshot.cpp $(CORE)/net/score_snapshot.h $(CORE)/net/networking.h
	$(CXX) $(CXXFLAGS) -o $@ test_score_snapshot.cpp $(CORE)/net/score_snapshot.cpp -lm
	./test_score_snapshot

# The automap companion generator (Python, synthetic fixtures; no game data).
test_automap_gen:
	python3 ../tools/assets/test_automap_gen.py

# The 3DS companion reader (platform-independent) against companions the
# generator writes for its fixtures.
PLAT3DS := ../forsaken_3ds/src
test_amap_format: test_amap_format.cpp $(PLAT3DS)/automap/amap_format.cpp ../tools/assets/automap_gen.py ../tools/assets/test_automap_gen.py
	python3 ../tools/assets/test_automap_gen.py --write-fixtures amap_fixtures
	$(CXX) $(CXXFLAGS) -I$(PLAT3DS) -o $@ test_amap_format.cpp $(PLAT3DS)/automap/amap_format.cpp -lm
	./test_amap_format amap_fixtures

test_nodeflags: test_nodeflags.cpp $(CORE)/world/node.cpp
	$(CXX) $(CXXFLAGS) $(REMASTER_CXX) -DEDITION_REMASTER -o $@ test_nodeflags.cpp $(CORE)/world/node.cpp -lm $(REMASTER_LINK)
	./test_nodeflags

test_nodeathclamp: test_nodeathclamp.cpp $(CORE)/game/enemies.cpp $(CORE)/game/compobjects.cpp
	$(CXX) $(CXXFLAGS) $(REMASTER_CXX) -Wno-missing-field-initializers -DEDITION_REMASTER -o $@ test_nodeathclamp.cpp $(CORE)/game/enemies.cpp $(CORE)/game/compobjects.cpp -lm $(REMASTER_LINK)
	./test_nodeathclamp

# ReadEnemyTxtFile on the shipped enemies.txt (the 1998 CD's file, byte for
# byte), in both editions: every block reaches its own type, and the values
# match Forsaken Remastered's definitions.
ENEMYTXT := ../assets/engine_runtime_1998/txt/enemies.txt
test_enemytxt: test_enemytxt.cpp $(CORE)/game/enemies.cpp $(CORE)/game/compobjects.cpp $(ENEMYTXT)
	$(CXX) $(CXXFLAGS) $(REMASTER_CXX) -Wno-missing-field-initializers -DEDITION_REMASTER -o $@ test_enemytxt.cpp $(CORE)/game/enemies.cpp $(CORE)/game/compobjects.cpp -lm $(REMASTER_LINK)
	./test_enemytxt $(ENEMYTXT)

test_enemytxt_original: test_enemytxt.cpp $(CORE)/game/enemies.cpp $(CORE)/game/compobjects.cpp $(ENEMYTXT)
	$(CXX) $(CXXFLAGS) $(REMASTER_CXX) -Wno-missing-field-initializers -o $@ test_enemytxt.cpp $(CORE)/game/enemies.cpp $(CORE)/game/compobjects.cpp -lm $(REMASTER_LINK)
	./test_enemytxt_original $(ENEMYTXT)

test_sound_cache: test_sound_cache.cpp $(PLAT3DS)/audio/sound_cache.h
	$(CXX) $(CXXFLAGS) -I$(PLAT3DS) -o $@ test_sound_cache.cpp
	./test_sound_cache

test_triggers: test_triggers.cpp $(CORE)/game/triggers.cpp
	$(CXX) $(CXXFLAGS) -o $@ test_triggers.cpp $(CORE)/game/triggers.cpp
	./test_triggers

# the same test against the Remaster build of triggers.cpp (node events 25/26)
test_triggers_remaster: test_triggers.cpp $(CORE)/game/triggers.cpp
	$(CXX) $(CXXFLAGS) -DEDITION_REMASTER -o $@ test_triggers.cpp $(CORE)/game/triggers.cpp
	./test_triggers_remaster

# The Remaster defend target (genstation's cores) against the real
# bgobjects.cpp: damage, the failure boundary, removal, saved games.
test_defend: test_defend.cpp $(CORE)/game/bgobjects.cpp $(CORE)/math/new3d.cpp
	$(CXX) $(CXXFLAGS) $(REMASTER_CXX) -Wno-missing-field-initializers -DEDITION_REMASTER -fsanitize=address,undefined -fno-sanitize-recover=all -o $@ test_defend.cpp $(CORE)/game/bgobjects.cpp $(CORE)/math/new3d.cpp -lm $(REMASTER_LINK)
	./test_defend

# The self-updater's offer policy and archive.org parsing, from the
# 3ds-updater submodule (skipped when the submodule is not checked out).
UPDATER_TESTS := ../forsaken_3ds/third_party/3ds-updater/tests
test_updater_policy:
	@if [ -f $(UPDATER_TESTS)/Makefile ]; then $(MAKE) -C $(UPDATER_TESTS); \
	else echo "test_updater_policy: 3ds-updater submodule not checked out, skipped"; fi

# the real game-step gate (game/gamestep.h) and level countdown on a fake clock
test_pause: test_pause.cpp $(CORE)/game/gamestep.h $(CORE)/rendering/screenpolys.cpp $(CORE)/util/timer.cpp $(CORE)/math/new3d.cpp
	$(CXX) $(CXXFLAGS) -o $@ test_pause.cpp $(CORE)/rendering/screenpolys.cpp $(CORE)/util/timer.cpp $(CORE)/math/new3d.cpp -lm
	./test_pause

# The 3DS player-file rules: a header of the 3DS platform layer with no
# libctru in it.
test_userfiles: test_userfiles.cpp ../forsaken_3ds/src/platform_3ds/userfiles_3ds.h
	$(CXX) $(CXXFLAGS) -I../forsaken_3ds/src -o $@ test_userfiles.cpp
	./test_userfiles

# scripts/config.lua under the host's Lua 5.1 (the PC build's library);
# the cases are in test_config_lua.lua.
test_config_lua: test_config_lua.cpp test_config_lua.lua config_lua_before.lua ../scripts/config.lua ../scripts/helpers.lua ../scripts/extensions.lua
	$(CXX) $(CXXFLAGS) $(shell pkg-config --cflags lua5.1) -o $@ test_config_lua.cpp $(shell pkg-config --libs lua5.1)
	./test_config_lua

# The typed getters of the Lua config (lua_config.cpp) under the host's
# Lua 5.1: a wrong-typed value gives the default, everything else is read
# as before.
test_lua_config: test_lua_config.cpp $(CORE)/scripting/lua_config.cpp
	$(CXX) $(CXXFLAGS) $(shell pkg-config --cflags lua5.1) -o $@ test_lua_config.cpp $(CORE)/scripting/lua_config.cpp $(shell pkg-config --libs lua5.1)
	./test_lua_config

clean:
	rm -f test_secwalk test_checkhitenemy test_stereomemo test_modules test_quat test_sphere test_new3d test_sincos test_clipmath test_look_pitch test_gyro_aim test_stereo_style test_wide_mode test_text_entry test_net_wire test_net_transport test_net_check test_score_snapshot test_automap_gen test_amap_format test_nodeflags test_nodeathclamp test_sound_cache test_triggers test_triggers_remaster test_defend test_pause test_userfiles test_config_lua test_lua_config test_save_check
	rm -f net_wire_manifest net_wire_manifest.host.txt net_wire_manifest.arm.txt net_wire_values.arm.o net_wire_values.arm.bin
	rm -rf amap_fixtures

.PHONY: test_updater_policy all clean test_secwalk test_checkhitenemy test_stereomemo test_modules test_quat test_sphere test_new3d test_sincos test_clipmath test_look_pitch test_gyro_aim test_stereo_style test_wide_mode test_text_entry test_net_wire test_net_transport test_net_check test_score_snapshot test_automap_gen test_amap_format test_nodeflags test_nodeathclamp test_sound_cache test_triggers test_triggers_remaster test_defend test_pause test_userfiles test_config_lua test_lua_config test_save_check
