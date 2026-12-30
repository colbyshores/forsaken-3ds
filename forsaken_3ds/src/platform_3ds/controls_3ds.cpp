/*===================================================================
	controls_3ds.cpp — bindings + persistence + rebind UI.
	See controls_3ds.h for API contract.
===================================================================*/

#ifdef __3DS__

#include <3ds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "platform_3ds/controls_3ds.h"
#include "input/input.h"
#include "input/gyro_aim.h"		/* Gyro Speed's range and default */
#include "ui/title.h"
#include "rendering/text.h"
#include "data/config.h"
#include "scripting/lua_config.h"

/* The file the bindings were kept in before they joined the main settings;
 * read once to carry them over, then set aside as controls.cfg.old. */
#define CFG_PATH "sdmc:/3ds/forsaken/controls.cfg"

/* The bindings in the main settings (configs/main.txt, on the SD card): an
 * action's key is its name behind KEY_PREFIX, its value a button name. */
constexpr char KEY_PREFIX[] = "Ctl3ds_";
constexpr char KEY_SAVED[]  = "Ctl3dsSaved";			/* set once the bindings are in the settings */
constexpr char KEY_SWAP[]   = "Ctl3dsSwapSticks";
constexpr char KEY_INVERT[] = "Ctl3dsInvertLookPitch";	/* "0" or "1"; absent = the pilot's own flag */
constexpr char KEY_GYRO_AIM[]   = "Ctl3dsGyroAim";		/* "0" or "1"; gyro aiming on/off */
constexpr char KEY_GYRO_SPEED[] = "Ctl3dsGyroSpeed";		/* 1..10; how hard a turn of the console pushes the look axes */

namespace {

/* Catalog of buttons the user can bind, in the order shown by the
 * rebind menu. Each entry pairs a stable name (used in the cfg
 * file) with the libctru KEY_* mask. */
struct button_entry_t { const char *name; u32 mask; };
const button_entry_t k_buttons[] = {
	{ "A",       KEY_A      },
	{ "B",       KEY_B      },
	{ "X",       KEY_X      },
	{ "Y",       KEY_Y      },
	{ "L",       KEY_L      },
	{ "R",       KEY_R      },
	{ "ZL",      KEY_ZL     },
	{ "ZR",      KEY_ZR     },
	{ "START",   KEY_START  },
	{ "SELECT",  KEY_SELECT },
	{ "DUP",     KEY_DUP    },
	{ "DDOWN",   KEY_DDOWN  },
	{ "DLEFT",   KEY_DLEFT  },
	{ "DRIGHT",  KEY_DRIGHT },
};
constexpr size_t NUM_BUTTONS = sizeof(k_buttons) / sizeof(k_buttons[0]);

const char *button_name(u32 mask)
{
	if (mask == 0) return "(none)";
	for (size_t i = 0; i < NUM_BUTTONS; i++)
		if (k_buttons[i].mask == mask) return k_buttons[i].name;
	return "(unknown)";
}

u32 button_mask_from_name(const char *name)
{
	for (size_t i = 0; i < NUM_BUTTONS; i++)
		if (strcasecmp(k_buttons[i].name, name) == 0)
			return k_buttons[i].mask;
	return 0;
}

/* Stable text keys for each action. Used as the LHS of every line
 * in the settings (behind KEY_PREFIX) and in an old controls.cfg. Order MUST
 * match controls_action_t. */
const char * const k_action_names[CTRL_NUM_ACTIONS] = {
	"fire_primary",
	"fire_secondary",
	"move_forward",
	"move_backward",
	"strafe_left",
	"strafe_right",
	"headlights",
	"rear_view",
	"nitro",
	"drop_mine",
	"next_primary",
	"prev_primary",
	"next_secondary",
	"prev_secondary",
	"slide_up",
	"slide_down",
};

/* Human-readable labels used by the rebind menu. */
const char * const k_action_labels[CTRL_NUM_ACTIONS] = {
	"Fire Primary",
	"Fire Secondary",
	"Thrust Forward",
	"Thrust Back",
	"Strafe Left",
	"Strafe Right",
	"Headlights",
	"Rear View",
	"Nitro / Turbo",
	"Drop Mine",
	"Next Weapon",
	"Prev Weapon",
	"Next Special",
	"Prev Special",
	"Slide Up",
	"Slide Down",
};

/* The bindings in use (one instance, g_buttons), loaded from and saved to
 * the main settings, and the platform whose defaults "Reset to Default"
 * restores. */
class ButtonMap {
	public:
	void init(bool is_n3ds);
	bool save() const;
	void reset_defaults() { apply_defaults(defaults_is_n3ds); }

	u32  button(int action) const { return controls.button[action]; }
	void bind(int action, u32 mask) { controls.button[action] = mask; }
	const controls_3ds_t &get() const { return controls; }
	void set(const controls_3ds_t &c) { controls = c; }
	controls_3ds_t &edit() { return controls; }   /* stick, gyro and sensitivity rows */

	private:
	void apply_defaults(bool is_n3ds);
	void parse_line(char *line);
	void load_settings();
	static void action_key(int action, char *key, size_t n);

	controls_3ds_t controls = {};
	bool defaults_is_n3ds = false;	/* platform captured at init */
};

void ButtonMap::apply_defaults(bool is_n3ds)
{
	/* Clear every slot first so the weapon-switch (10-13), slide (14-15)
	 * and optional Headlights (6) rows default to unbound. */
	memset(controls.button, 0, sizeof(controls.button));

	controls.button[CTRL_FIRE_PRIMARY]   = KEY_A;
	controls.button[CTRL_FIRE_SECONDARY] = KEY_B;
	controls.button[CTRL_MOVE_FORWARD]   = KEY_X;
	controls.button[CTRL_MOVE_BACK]      = KEY_Y;
	controls.button[CTRL_STRAFE_LEFT]    = KEY_L;
	controls.button[CTRL_STRAFE_RIGHT]   = KEY_R;
	/* Headlights (slot 6) unbound by default — START always opens the
	 * pause menu via the engine's own ESCAPE path, independent of any
	 * joystick binding, so this slot is a free optional bind. */
	if (is_n3ds) {
		controls.button[CTRL_REAR_VIEW]  = KEY_SELECT;
		controls.button[CTRL_NITRO]      = KEY_ZL;
		controls.button[CTRL_DROP_MINE]  = KEY_ZR;
	} else {
		/* OG 3DS: no ZL/ZR. Sacrifice rear view; SELECT becomes nitro
		 * (mandatory for SP level 3 progression). Drop mine unbound. */
		controls.button[CTRL_REAR_VIEW]  = 0;
		controls.button[CTRL_NITRO]      = KEY_SELECT;
		controls.button[CTRL_DROP_MINE]  = 0;
	}
	/* Weapon-switch (Next/Prev Primary+Special) and Slide Up/Down are
	 * unbound by default: the D-pad already drives them through the POV
	 * hat (config.cpp binds POV left/right = prev/next primary, up/down =
	 * slide down/up). These rows let the player additionally map them to
	 * face buttons. */

	/* Sticks are not swapped by default: C-stick moves, circle pad looks. */
	controls.swap_sticks = 0;
	/* Gyro aiming is off until asked for: it needs the console in the hands,
	 * and the sensors stay off until it is. Speed 5 is the middle of the row. */
	controls.gyro_aim = 0;
	controls.gyro_speed = GYRO_DEFAULT_GYRO_SPEED;
	/* Reset to Default shows Invert Look Pitch Off; init() replaces this
	 * with Legacy until the file makes a choice. */
	controls.invert_look_pitch = LookPitchInvert::Off;
}

void ButtonMap::parse_line(char *line)
{
	char *eq;
	char *key, *val;
	size_t i;

	/* Trim trailing CR/LF/whitespace. */
	for (size_t n = strlen(line); n > 0 && (line[n-1] == '\r' || line[n-1] == '\n' || line[n-1] == ' ' || line[n-1] == '\t'); n--)
		line[n-1] = '\0';

	/* Skip comments / empty. */
	if (line[0] == '#' || line[0] == '\0') return;

	eq = strchr(line, '=');
	if (!eq) return;
	*eq = '\0';
	key = line;
	val = eq + 1;
	/* Trim leading space on val. */
	while (*val == ' ' || *val == '\t') val++;

	for (i = 0; i < CTRL_NUM_ACTIONS; i++) {
		if (strcasecmp(key, k_action_names[i]) == 0) {
			controls.button[i] = button_mask_from_name(val);
			return;
		}
	}
	if      (strcasecmp(key, "swap_sticks") == 0) controls.swap_sticks = atoi(val) ? 1 : 0;
	/* A malformed value leaves the earlier choice (else Legacy) in place. */
	else if (strcasecmp(key, "invert_look_pitch") == 0) look_pitch_parse(val, &controls.invert_look_pitch);
	else if (strcasecmp(key, "gyro_aim") == 0) controls.gyro_aim = atoi(val) ? 1 : 0;
	else if (strcasecmp(key, "gyro_speed") == 0) controls.gyro_speed = gyro_speed_clamp(atoi(val));
}

void ButtonMap::action_key(int action, char *key, size_t n)
{
	snprintf(key, n, "%s%s", KEY_PREFIX, k_action_names[action]);
}

void ButtonMap::load_settings()
{
	char key[48];
	char val[32];

	for (int i = 0; i < CTRL_NUM_ACTIONS; i++) {
		action_key(i, key, sizeof(key));
		config_get_strncpy(val, sizeof(val), key, "");
		if (val[0]) controls.button[i] = button_mask_from_name(val);
	}
	/* read as int: a damaged "0" must not become true (Lua booleans are truthy). */
	controls.swap_sticks = config_get_int(KEY_SWAP, 0) ? 1 : 0;
	config_get_strncpy(val, sizeof(val), KEY_INVERT, "");
	/* A malformed value leaves Legacy in place. */
	if (val[0]) look_pitch_parse(val, &controls.invert_look_pitch);
	/* read as int: a damaged "0" must not become true (Lua booleans are truthy). */
	controls.gyro_aim = config_get_int(KEY_GYRO_AIM, 0) ? 1 : 0;
	/* Clamped on the way in, so a damaged value cannot put the poll and the
	 * row out of step (gyro_speed_clamp also maps a missing key's default). */
	controls.gyro_speed = gyro_speed_clamp(config_get_int(KEY_GYRO_SPEED, GYRO_DEFAULT_GYRO_SPEED));
}

void ButtonMap::init(bool is_n3ds)
{
	FILE *f;
	char line[128];

	defaults_is_n3ds = is_n3ds;
	apply_defaults(is_n3ds);
	/* No invert_look_pitch setting (none saved yet) keeps the pilot's own
	 * look-pitch direction. */
	controls.invert_look_pitch = LookPitchInvert::Legacy;

	/* read as int: a damaged "0" must not count as saved. */
	if (config_get_int(KEY_SAVED, 0) == 1) {
		load_settings();
		return;
	}

	/* Not in the settings yet: carry over what controls.cfg held, if the
	 * file exists, and set it aside once the settings have it. */
	f = fopen(CFG_PATH, "r");
	if (!f) return;  /* nothing saved → defaults persist */
	while (fgets(line, sizeof(line), f))
		parse_line(line);
	fclose(f);
	if (save()) {
		remove(CFG_PATH ".old");
		rename(CFG_PATH, CFG_PATH ".old");
	}
}

/* Returns false if the settings file could not be written. */
bool ButtonMap::save() const
{
	char key[48];
	char val[8];
	/* what every key this save touches held before: a write that failed has
	 * to leave the table as it was, so a later save of something else
	 * cannot write settings that never reached the card (and a later
	 * init() reads the settings that are really on the card, retrying the
	 * migration from controls.cfg instead of skipping it). */
	char was_button[CTRL_NUM_ACTIONS][32];
	char was_invert[32];
	config_get_strncpy(was_invert, sizeof(was_invert), KEY_INVERT, "");
	const bool was_saved = config_get_int(KEY_SAVED, 0) == 1;
	const int was_swap = config_get_int(KEY_SWAP, 0);
	const bool was_gyro_aim = config_get_int(KEY_GYRO_AIM, 0) != 0;
	const int was_gyro_speed = config_get_int(KEY_GYRO_SPEED, GYRO_DEFAULT_GYRO_SPEED);

	for (int i = 0; i < CTRL_NUM_ACTIONS; i++) {
		action_key(i, key, sizeof(key));
		config_get_strncpy(was_button[i], sizeof(was_button[i]), key, "");
		config_set_str(key, button_name(controls.button[i]));
	}
	config_set_bool(KEY_SWAP, controls.swap_sticks != 0);
	config_set_bool(KEY_GYRO_AIM, controls.gyro_aim != 0);
	config_set_int(KEY_GYRO_SPEED, gyro_speed_clamp(controls.gyro_speed));
	/* Only a choice the player made: Legacy stays unwritten, so the look
	 * pitch keeps following the pilot's flag. */
	if (controls.invert_look_pitch != LookPitchInvert::Legacy) {
		snprintf(val, sizeof(val), "%d", (int)controls.invert_look_pitch);
		config_set_str(KEY_INVERT, val);
	}
	config_set_bool(KEY_SAVED, true);
	if (config_save() != 0) {
		/* the file was not written: put every key back, so nothing acts on
		 * settings that are not on the card */
		for (int i = 0; i < CTRL_NUM_ACTIONS; i++) {
			action_key(i, key, sizeof(key));
			config_set_str(key, was_button[i]);
		}
		config_set_bool(KEY_SWAP, was_swap != 0);
		config_set_bool(KEY_GYRO_AIM, was_gyro_aim);
		config_set_int(KEY_GYRO_SPEED, was_gyro_speed);
		if (controls.invert_look_pitch != LookPitchInvert::Legacy)
			config_set_str(KEY_INVERT, was_invert);
		config_set_bool(KEY_SAVED, was_saved);
		return false;
	}
	return true;
}

ButtonMap g_buttons;

/*===================================================================
	Hooked menu — replaces the old modal loop.

	State machine lives in two functions called from the engine:
	  controls_3ds_render_overlay() runs per-frame from the bottom-
		screen draw block (oct2.cpp), emits text via Print4x5Text.
	  controls_3ds_handle_input() runs at the top of handle_events,
		consumes navigation/rebind input. Returns true to suppress
		normal input propagation while menu is up.
	No modal loop, no consoleInit, no DisplayTransfer dance.
===================================================================*/

/* Non-action rows below the 16 bindings. DPAD LEFT/RIGHT adjusts the
 * value rows; A toggles the on/off rows. The menu scrolls (see RemapMenu)
 * because the bottom screen can't show every row at once.
 *
 * ROW_AIM_ASSIST adjusts Config.aim_assist_strength (0.00..1.00, 0.05
 * steps); Save & Exit persists it via write_config. ROW_SWAP toggles Swap
 * Sticks (circle pad <-> C-stick roles). ROW_INVERT_PITCH toggles Invert
 * Look Pitch (LEFT = Off, RIGHT = On). ROW_GYRO_AIM toggles Gyro Aiming
 * (LEFT = Off, RIGHT = On; A toggles) and ROW_GYRO_SPEED steps Gyro Speed
 * 1..10 (clamped at both ends, shown as < 5>). The stick and gyro rows
 * persist to the main settings. */
constexpr int ROW_AIM_ASSIST   = CTRL_NUM_ACTIONS + 0;
constexpr int ROW_SWAP         = CTRL_NUM_ACTIONS + 1;
constexpr int ROW_INVERT_PITCH = CTRL_NUM_ACTIONS + 2;
constexpr int ROW_GYRO_AIM     = CTRL_NUM_ACTIONS + 3;
constexpr int ROW_GYRO_SPEED   = CTRL_NUM_ACTIONS + 4;
constexpr int ROW_RESET        = CTRL_NUM_ACTIONS + 5;
constexpr int ROW_SAVE         = CTRL_NUM_ACTIONS + 6;
constexpr int ROW_CANCEL       = CTRL_NUM_ACTIONS + 7;
constexpr int MENU_ROWS        = CTRL_NUM_ACTIONS + 8;

/* The aim-assist row reads/writes the USERCONFIG value the engine uses at
 * runtime; write_config persists it to the main config file
 * (configs/main.txt). */
constexpr float AIM_ASSIST_STEP = 0.05F;
constexpr float AIM_ASSIST_MIN = 0.00F;
constexpr float AIM_ASSIST_MAX = 1.00F;

float aim_assist_current(void)
{
	return player_config ? player_config->aim_assist_strength : 0.0F;
}

void aim_assist_adjust(float delta)
{
	if (!player_config) return;
	float v = player_config->aim_assist_strength + delta;
	if (v < AIM_ASSIST_MIN) v = AIM_ASSIST_MIN;
	if (v > AIM_ASSIST_MAX) v = AIM_ASSIST_MAX;
	player_config->aim_assist_strength = v;
}

/* The pilot's own inverted flag on the look pitch axis (the 3DS virtual
 * stick's Y axis): what the look pitch follows while the choice is Legacy. */
bool look_pitch_legacy_inverted(void)
{
	return JoystickInfo[0].Axis[AXIS_YAxis].inverted;
}

/* Whether the look pitch is inverted, as the Invert Look Pitch row shows it. */
bool look_pitch_shown_inverted(const controls_3ds_t &c)
{
	return look_pitch_inverted(c.invert_look_pitch, look_pitch_legacy_inverted());
}

/* The rebind menu's state (one instance, g_menu). open() snapshots the
 * bindings, the stick and gyro options and aim assist so Cancel / B can
 * restore them (the gyro fields ride along in the controls_3ds_t copy). */
class RemapMenu {
	public:
	void open();
	bool is_open() const { return menu_open; }
	void render() const;
	bool handle_input(u32 kDown);

	private:
	void save_and_close();
	void cancel_and_close();
	void clamp_scroll();

	bool menu_open = false;
	int  selected = 0;
	int  scroll = 0;        /* first visible row (menu scrolls to fit) */
	bool rebinding = false;
	bool save_failed = false;  /* the last Save & Exit could not write */
	controls_3ds_t backup = {};
	float aim_assist_backup = 0.0F;
};

/* Rows that fit on the 240px bottom screen below the 3-line header. */
constexpr int MENU_VISIBLE = 20;

/* Label column width: the longest label, "Invert Look Pitch". */
constexpr int LABEL_W = 17;

const char *on_off(int v) { return v ? "ON" : "OFF"; }

/* Build the "label value" text for one menu row (no selection marker). */
void format_row(int row, char *buf, size_t n)
{
	const controls_3ds_t &c = g_buttons.get();
	if (row < CTRL_NUM_ACTIONS) {
		snprintf(buf, n, "%-*s %s", LABEL_W, k_action_labels[row], button_name(g_buttons.button(row)));
		return;
	}
	switch (row) {
	case ROW_AIM_ASSIST:
		snprintf(buf, n, "%-*s <%3d%%>", LABEL_W, "Aim Assist", (int)(aim_assist_current() * 100.0F + 0.5F));
		break;
	case ROW_SWAP:
		snprintf(buf, n, "%-*s %s", LABEL_W, "Swap Sticks", on_off(c.swap_sticks));
		break;
	case ROW_INVERT_PITCH:
		snprintf(buf, n, "%-*s %s", LABEL_W, "Invert Look Pitch", on_off(look_pitch_shown_inverted(c)));
		break;
	case ROW_GYRO_AIM:
		snprintf(buf, n, "%-*s %s", LABEL_W, "Gyro Aiming", on_off(c.gyro_aim));
		break;
	case ROW_GYRO_SPEED:
		snprintf(buf, n, "%-*s <%2d>", LABEL_W, "Gyro Speed", gyro_speed_clamp(c.gyro_speed));
		break;
	case ROW_RESET:  snprintf(buf, n, "[RESET TO DEFAULT]"); break;
	case ROW_SAVE:   snprintf(buf, n, "[SAVE & EXIT]");       break;
	case ROW_CANCEL: snprintf(buf, n, "[CANCEL]");            break;
	default:         buf[0] = '\0';                            break;
	}
}

/* DPAD LEFT/RIGHT on a value row. dir is -1 or +1. */
void adjust_row(int row, int dir)
{
	controls_3ds_t &c = g_buttons.edit();
	switch (row) {
	case ROW_AIM_ASSIST:  aim_assist_adjust(dir * AIM_ASSIST_STEP); break;
	case ROW_SWAP:        c.swap_sticks = dir > 0 ? 1 : 0; break;
	case ROW_INVERT_PITCH:
		c.invert_look_pitch = dir > 0 ? LookPitchInvert::On : LookPitchInvert::Off;
		break;
	case ROW_GYRO_AIM:
		c.gyro_aim = dir > 0 ? 1 : 0;
		break;
	case ROW_GYRO_SPEED:
		/* clamped, not wrapped: the ends are the ends, and the row shows the
		 * number it means (the Aim Assist row clamps the same way) */
		c.gyro_speed = gyro_speed_clamp(gyro_speed_clamp(c.gyro_speed) + dir);
		break;
	default: break;   /* action rows and the reset/save/cancel rows */
	}
}

void RemapMenu::clamp_scroll()
{
	if (MENU_ROWS <= MENU_VISIBLE) { scroll = 0; return; }
	if (selected < scroll) scroll = selected;
	if (selected >= scroll + MENU_VISIBLE) scroll = selected - MENU_VISIBLE + 1;
	if (scroll < 0) scroll = 0;
	if (scroll > MENU_ROWS - MENU_VISIBLE) scroll = MENU_ROWS - MENU_VISIBLE;
}

void RemapMenu::render() const
{
	if (!menu_open) return;

	const int FG = 7;        /* white */
	const int FG_HL = 4;     /* yellow-ish (for selected row) */
	int y = 6;

	Print4x5Text("FORSAKEN CONTROLS", 20, y, FG);
	y += 12;
	if (rebinding) {
		Print4x5Text("PRESS A BUTTON TO BIND", 20, y, FG_HL);
	} else if (save_failed) {
		Print4x5Text("COULD NOT WRITE SETTINGS", 20, y, FG_HL);
	} else {
		Print4x5Text("DPAD: SELECT  A: SET", 20, y, FG);
	}
	y += 14;

	/* Scrollable list: draw the visible window of rows. */
	for (int row = scroll; row < MENU_ROWS && row < scroll + MENU_VISIBLE; row++) {
		char body[64], line[72];
		format_row(row, body, sizeof(body));
		snprintf(line, sizeof(line), "%s %s", (row == selected) ? ">" : " ", body);
		Print4x5Text(line, 8, y, (row == selected) ? FG_HL : FG);
		y += 10;
	}
}

bool RemapMenu::handle_input(u32 kDown)
{
	if (!menu_open) return false;

	if (rebinding) {
		/* Wait for any single hardware button to commit the bind.
		 * START aborts (no change). Touchscreen would clear (when
		 * we add it) — for now plain hardware-button only. */
		if (kDown & KEY_START) {
			rebinding = false;
		} else {
			for (size_t i = 0; i < NUM_BUTTONS; i++) {
				if (kDown & k_buttons[i].mask) {
					g_buttons.bind(selected, k_buttons[i].mask);
					rebinding = false;
					break;
				}
			}
		}
		return true;
	}

	if (kDown & KEY_DUP) {
		selected = (selected - 1 + MENU_ROWS) % MENU_ROWS;
		clamp_scroll();
	} else if (kDown & KEY_DDOWN) {
		selected = (selected + 1) % MENU_ROWS;
		clamp_scroll();
	} else if (kDown & KEY_DLEFT) {
		adjust_row(selected, -1);
	} else if (kDown & KEY_DRIGHT) {
		adjust_row(selected, +1);
	} else if (kDown & KEY_A) {
		if (selected < CTRL_NUM_ACTIONS) {
			rebinding = true;
		} else if (selected == ROW_SWAP) {
			g_buttons.edit().swap_sticks ^= 1;
		} else if (selected == ROW_INVERT_PITCH) {
			/* Flip what the row shows, as an explicit choice (also
			 * from Legacy, where it shows the pilot's own flag). */
			controls_3ds_t &c = g_buttons.edit();
			c.invert_look_pitch = look_pitch_toggled(c.invert_look_pitch, look_pitch_legacy_inverted());
		} else if (selected == ROW_GYRO_AIM) {
			g_buttons.edit().gyro_aim ^= 1;
		} else if (selected == ROW_RESET) {
			/* Restore platform defaults; stay in the menu so the
			 * change is visible. Persists only on Save & Exit. */
			g_buttons.reset_defaults();
		} else if (selected == ROW_SAVE) {
			save_and_close();
		} else if (selected == ROW_CANCEL) {
			cancel_and_close();
		}
		/* A on a value row (Aim Assist, Gyro Speed) is a no-op — use LEFT/RIGHT. */
	} else if (kDown & KEY_START) {
		save_and_close();
	} else if (kDown & KEY_B) {
		cancel_and_close();
	}
	return true;
}

/* Save & Exit (row or START): write the bindings into the settings, and the
 * pilot's config. A settings file that could not be written keeps the menu
 * up and says so: the bindings would otherwise live only until the game
 * closes, and the player would have no way to know. */
void RemapMenu::save_and_close()
{
	if (!g_buttons.save()) {
		save_failed = true;
		return;
	}
	save_failed = false;
	if (player_config) write_config(player_config, biker_config);
	menu_open = false;
}

/* Cancel (row or B): put back what open() saved. */
void RemapMenu::cancel_and_close()
{
	g_buttons.set(backup);
	if (player_config) player_config->aim_assist_strength = aim_assist_backup;
	menu_open = false;
}

void RemapMenu::open()
{
	backup = g_buttons.get();
	aim_assist_backup = aim_assist_current();
	selected = 0;
	scroll = 0;
	rebinding = false;
	save_failed = false;
	menu_open = true;
}

RemapMenu g_menu;

} // namespace

/* ---- public API (controls_3ds.h) ---- */

void controls_3ds_init(bool is_n3ds) { g_buttons.init(is_n3ds); }
void controls_3ds_save(void) { g_buttons.save(); }
void controls_3ds_reset_defaults(void) { g_buttons.reset_defaults(); }

u32 controls_3ds_button(controls_action_t action)
{
	if ((unsigned)action >= CTRL_NUM_ACTIONS) return 0;
	return g_buttons.button(action);
}

int controls_3ds_swap_sticks(void)     { return g_buttons.get().swap_sticks; }
int controls_3ds_gyro_aim(void)        { return g_buttons.get().gyro_aim; }
int controls_3ds_gyro_speed(void)      { return gyro_speed_clamp(g_buttons.get().gyro_speed); }
LookPitchInvert controls_3ds_look_pitch_invert(void) { return g_buttons.get().invert_look_pitch; }

bool controls_3ds_menu_is_open(void) { return g_menu.is_open(); }
void controls_3ds_render_overlay(void) { g_menu.render(); }
void controls_3ds_remap_menu(void) { g_menu.open(); }

bool controls_3ds_handle_input(u32 kDown, u32 /*kHeld*/)
{
	return g_menu.handle_input(kDown);
}

#endif /* __3DS__ */
