/* input_3ds.cpp -- input.h for the 3DS: HID buttons and sticks
 *
 * The 3DS presents as one joystick. handle_events runs once per frame: it
 * reads HID and routes the analog sticks to fixed engine axes — the circle
 * pad drives movement (thrust on the MoveForward axis, strafe on the
 * SlideLeft axis) and the C-stick drives look (yaw on RotateLeft, pitch on
 * RotateUp), each scaled to the engine's +-100 range and gated by the axis
 * deadzone; Swap Sticks exchanges the two sticks' roles. It drives joystick
 * button slots 0-15 from the user-rebindable
 * bindings in controls_3ds.cpp (slot = controls_action_t); reports the D-pad
 * as POV hat 0; and fakes SDL key codes (RETURN, ESCAPE, arrows) for the
 * menus in input_buffer and _3ds_key_state (A is RETURN and B is ESCAPE only
 * while a menu is up; no button is RETURN in flight, where RETURN would open
 * the chat menu). config.cpp maps those slots and
 * the hat to ship actions. The default bindings are A/B fire, X/Y thrust,
 * L/R strafe, and on New 3DS SELECT rear view, ZL nitro, ZR drop mine. The
 * Old 3DS has no ZL/ZR, so there SELECT is nitro (needed to finish SP level
 * 3) and rear view and drop mine start unbound.
 *
 * The first poll checks APT_CheckNew3DS once and loads the bindings
 * (controls_3ds_init). While the remap overlay or the game-rendered text
 * editor (keyboard_3ds.cpp; the Chat touch target opens it) is open it takes
 * all input and the engine sees none; buttons still held when the editor
 * closes stay hidden from the engine until released. START+SELECT requests quit on New 3DS only (on
 * Old 3DS SELECT is held for nitro). old_input / new_input are swapped by
 * ReadInput, not here. The touch screen goes to the bottom-screen map
 * (automap_handle_touch), which takes nothing else.
 *
 * Gyro aiming (the Gyro Aiming / Gyro Speed settings) turns the look axes from
 * the console's own turn: gyro_update() runs once per poll, owns the gyroscope
 * and accelerometer (enabled only while the option is on, so they stay off for
 * battery otherwise), learns the console's rest reading and turns the turn rate
 * into a look-axis contribution (input/gyro_aim.h) that the stick block adds to
 * the look stick. A menu (title/pause) or the overlays own the view and must not
 * steer, so the gyro axis is zeroed while one is up (the rest reading still
 * learns so it is warm on close). See gyro_update for the sensor lifecycle and
 * axis signs.
 */

#ifdef __3DS__

#include <3ds.h>
#include <string.h>
#include "game/main.h"
#include "ui/title.h"
#include "input/input.h"
#include "input/gyro_aim.h"		/* the 3DS gyroscope -> look axes (see gyro_update) */
#include "util/util.h"
#include "platform_3ds/controls_3ds.h"
#include "platform_3ds/keyboard_3ds.h"
#include "platform_3ds/chat_button_3ds.h"
#include "automap/automap_3ds.h"

/* ---- globals expected by the engine ---- */

int Num_Joysticks = 1; /* pretend we have one joystick (the circle pad) */

namespace {

/* The per-frame HID poll (one instance, g_hid): whether this is a New 3DS,
 * cached at the first poll (APT_CheckNew3DS is cheap but not free, no
 * point hitting it every frame), and whether that first poll, which also
 * loads the bindings, has run. Written once by the first handle_events,
 * read by every later one. */
class HidPoller {
	public:
	bool poll();
	/* The Y button's edge, for the title's update prompt (platform.h).
	 * Recomputed on every poll instead of accumulated: Y is MOVE_BACK in
	 * flight, and a press there must not linger until the next visit to the
	 * title. */
	bool y_edge = false;

	private:
	void suppress_all();
	/* Gyro aiming: sensor lifecycle, rest learning and this poll's look-axis
	 * contribution. Called once per poll before the overlays can early-return. */
	void gyro_update();

	bool s_is_n3ds = false;
	bool s_n3ds_checked = false;
	/* Buttons (and the touch) held when the text editor closed: the game
	 * does not see them until they are released, so the press that sent or
	 * cancelled, or a fire button held while typing, does not act on the
	 * match. */
	u32 release_mask = 0;

	/* Gyro aiming (settings Gyro Aiming / Gyro Speed, input/gyro_aim.h).
	 * gyro_state learns the console's rest reading; gyro_inv_coeff is the
	 * reciprocal of the raw->dps coefficient (0 until read — the coefficient is
	 * raw units per degree a second, measured ~14.375, so rate_dps = raw *
	 * gyro_inv_coeff). gyro_sensor is the lifecycle: 0 off/not enabled, 1 on,
	 * -1 this console has none (stays -1 until the option is turned off).
	 * gyro_accel_on tracks whether the accelerometer came up with the gyro (a
	 * bonus for the gravity projection; gyro_aim_rates still aims without it).
	 * gyro_tick is the last poll's system tick. gyro_yaw_axis / gyro_pitch_axis
	 * are this poll's look-axis contribution, added to the look stick in poll()
	 * and zeroed while a menu owns the view. */
	GyroAimState gyro_state;
	float gyro_inv_coeff = 0.0F;
	int gyro_sensor = 0;
	bool gyro_accel_on = false;
	u64 gyro_tick = 0;
	long gyro_yaw_axis = 0;
	long gyro_pitch_axis = 0;
};

} // namespace

JOYSTICKINFO JoystickInfo[MAX_JOYSTICKS];


/* old_input, new_input, mouse_state, mouse_states, input_buffer*,
   joy_axis_state, joy_button_state, joy_hat_state are declared extern
   in input.h and defined in controls.cpp. We do NOT redefine them here. */

/* ---- keyboard state array ---- */

/* Forsaken reads a key_state array indexed by SDLK_* values.
   On 3DS we don't have a keyboard, but the engine still references it.
   handle_events clears it each frame and sets RETURN, ESCAPE and SPACE
   from buttons.
   This is extern'd in input.h as _3ds_key_state for SDL compat. */

u_int8_t _3ds_key_state[SDLK_LAST];

/* ---- init / cleanup ---- */

void input_grab(bool grab)
{
}

bool joysticks_init(void)
{
	int i;

	memset(JoystickInfo,    0, sizeof(JoystickInfo));
	memset(joy_axis_state,  0, sizeof(joy_axis_state));
	memset(joy_button_state,0, sizeof(joy_button_state));
	memset(joy_hat_state,   0, sizeof(joy_hat_state));
	memset(_3ds_key_state, 0, sizeof(_3ds_key_state));

	Num_Joysticks = 1;

	JoystickInfo[0].assigned  = false; /* let DefaultJoystickSettings bind buttons */
	JoystickInfo[0].connected = true;
	static char name[] = "3DS Controls";	/* Name is a writable, owned string on PC */
	JoystickInfo[0].Name      = name;
	JoystickInfo[0].NumButtons = 16;  /* 0-9 core + 10-13 weapon-switch + 14-15 slide (see controls_3ds.h / config.cpp) */
	JoystickInfo[0].NumPOVs   = 1;
	JoystickInfo[0].NumAxis   = 4; /* circle pad X/Y + C-stick X/Y */

	/* name the axes */
	for (i = 0; i < JoystickInfo[0].NumAxis; i++)
	{
		JoystickInfo[0].Axis[i].exists = true;
		JoystickInfo[0].Axis[i].action = SHIPACTION_Nothing;
		JoystickInfo[0].Axis[i].inverted = false;
		JoystickInfo[0].Axis[i].deadzone = 30;
		JoystickInfo[0].Axis[i].fine = false;
	}

	DebugPrintf("joysticks_init: 3DS HID initialized\n");
	return true;
}

bool joysticks_cleanup(void)
{
	return true;
}

/* ---- buffered input ---- */

int input_buffer_find(int code)
{
	int i;
	for (i = 0; i < input_buffer_count; i++)
		if (input_buffer[i] == code)
			return 1;  /* found — truthy; return index would make index 0 falsy */
	return 0;  /* not found — falsy */
}

void input_buffer_reset(void)
{
	input_buffer_count = 0;
}

/* ---- mouse stub (no mouse on 3DS) ---- */

mouse_state_t* read_mouse(void)
{
	memset(&mouse_states[new_input], 0, sizeof(mouse_state_t));
	return &mouse_states[new_input];
}

/* ---- main event handler called every frame ---- */

/* Scale factor: circle pad raw range is roughly -155..+155.
 * The engine expects axis values in the range ±100 (NOT ±32767).
 * The SDL path divides SDL's ±32768 by 327.67 to get ±100.
 * We do the same: map ±155 to ±100. */
constexpr auto CPAD_SCALE = (100.0f / 155.0f);

bool HidPoller::poll()
{
	circlePosition cpad;
	circlePosition cstick;
	u_int32_t kDown, kHeld;
	int deadzone;

	/* A menu text field asked for the system keyboard: it opens here, before
	 * this pass draws anything. Afterwards scan twice, so the press that
	 * closed it is not also a new press for the game. */
	if (keyboard_3ds_service())
		hidScanInput();

	/* pump HID */
	hidScanInput();

	kDown = hidKeysDown();
	kHeld = hidKeysHeld();
	touchPosition touch;
	hidTouchRead(&touch);

	release_mask &= kHeld;
	kDown &= ~release_mask;
	kHeld &= ~release_mask;

	if (!s_n3ds_checked)
	{
		APT_CheckNew3DS(&s_is_n3ds);
		s_n3ds_checked = true;
		/* First-poll initialisation of the user-rebindable controls.
		 * Loads defaults (platform-aware via is_n3ds) then overlays
		 * any saved customisations from sdmc:/3ds/forsaken/controls.cfg. */
		controls_3ds_init(s_is_n3ds);
	}

	/* Gyro aiming: sensor lifecycle, rest learning and this poll's look-axis
	 * contribution (gyro_yaw_axis / gyro_pitch_axis). Runs every poll here —
	 * after hidScanInput latched the sensors and after the first-poll
	 * controls_3ds_init loaded the settings, but before the overlays can
	 * early-return — so the reading stays warm and the sensors follow the Gyro
	 * Aiming setting promptly even while a menu is up. The axis it produces is
	 * spent in the stick block below and is zeroed while a menu owns the view. */
	gyro_update();

	/* Controls menu input — runs first so menu can intercept B,
		 * D-pad, A, etc. before the engine's own handlers see them.
		 * Returns true if menu consumed input, in which case we still
		 * fall through to update axis/button state but the menu will
		 * have already absorbed the relevant kDown bits. */
	{
		if (controls_3ds_handle_input(kDown, kHeld)) {
			/* Menu open — fully suppress input propagation:
			 *   joy_*: gameplay axes/buttons
			 *   _3ds_key_state[]: SDL-shaped keyboard state the
			 *     engine's menu reads (without clearing here, the
			 *     pause menu sees stale RETURN/ESCAPE from prior
			 *     frames and re-fires "3DS Controls" → menu beeps
			 *     and selection resets every frame).
			 *   input_buffer[]: edge-triggered key events queue,
			 *     same problem — must be drained too. */
			suppress_all();
			/* The overlay owns the stylus too: the map drops any touch. */
			automap_handle_touch(kDown, kHeld, touch, true);
			return true;
		}
	}

	/* The game-rendered text editor (keyboard_3ds.cpp) owns all input
	 * while it is open, the stylus included (the map drops any touch). Its
	 * gameplay entry point is the map toolbar's CHAT button while the map
	 * panel shows (automap_3ds.cpp), else the Chat touch target on the HUD
	 * panel (chat_button_3ds.cpp). The game sees none of the pass that
	 * closes the editor, nor the buttons still held then until they are
	 * released. */
	if (keyboard_3ds_poll(kDown, kHeld, touch) ||
		(!automap_panel_active() && chat_button_poll(kDown, kHeld, touch))) {
		if (!platform_text_editor_is_open())
			release_mask = kHeld;
		suppress_all();
		automap_handle_touch(kDown, kHeld, touch, true);
		return true;
	}

	/* Bottom-screen map: orbit / zoom / buttons on the touch screen. It
	 * consumes only the stylus; buttons and sticks below still fly the
	 * bike. A game menu owns the buttons while it is up, but not the
	 * stylus: the menu draws on the top screen and is driven by buttons,
	 * so the map behind it stays usable while the game is paused. The
	 * overlays that do need the stylus (the controls menu, the text
	 * editor) took it above and never reach here. */
	automap_handle_touch(kDown, kHeld, touch, false);

	/* check for quit (Start + Select together) — N3DS only.
		 * On OG 3DS, SELECT is the nitro button so this chord would
		 * fire any time the player paused while nitroing. The player
		 * can quit via HOME on OG. */
	if (s_is_n3ds && (kHeld & KEY_START) && (kHeld & KEY_SELECT))
	{
		/* Only SIGNAL quit here — running CleanUpAndPostQuit in the middle
		 * of the input-poll call crashes on return, because ReadInput and
		 * the game loop continue to use render/sound/lua resources that
		 * the teardown just freed. Main loop sees QuitRequested on its
		 * next iteration and cleanup runs cleanly post-loop. */
		QuitRequested = true;
		return true;
	}

	/* Do NOT swap old_input/new_input here — ReadInput() in controls.cpp
	 * handles the swap.  The SDL input path (input_sdl.cpp) also does not
	 * swap here.  Double-swapping breaks button release detection: the
	 * old_input buffer is never written by joystick_poll, so
	 * JOYSTICK_BUTTON_RELEASED always returns false and AnyKeyReleased()
	 * never fires — preventing respawn after death. */

	/* clear current state */
	memset(joy_button_state[0], 0, sizeof(joy_button_state[0]));
	memset(joy_hat_state[0],    0, sizeof(joy_hat_state[0]));
	input_buffer_reset();

	/* ---- analog sticks ---- */
	/* irrstScanInput latches the C-stick / Circle Pad Pro sample for this
	 * frame; hidCstickRead (a macro for irrstCstickRead) returns the last
	 * latched value, so without this call the read is always zero. */
	irrstScanInput();
	hidCircleRead(&cpad);
	hidCstickRead(&cstick);

	/* By default the C-stick (next to the face buttons) drives movement and
	 * the circle pad drives look; Swap Sticks exchanges the two. The engine
	 * axes are fixed in config.cpp:
	 *   AXIS_XAxis  -> RotateLeft  (yaw)     AXIS_ZAxis  -> MoveForward
	 *   AXIS_YAxis  -> RotateUp    (pitch)   AXIS_RxAxis -> SlideLeft (strafe)
	 * Signs match the digital buttons in control_ship(): stick up = forward,
	 * stick right = strafe right, stick right = look right, stick up = look
	 * up. Values are scaled to the engine's +-100 range and gated by the
	 * axis deadzone (the engine applies no deadzone of its own). */
	{
		int swap = controls_3ds_swap_sticks();
		const circlePosition *mv = swap ? &cpad   : &cstick; /* movement stick */
		const circlePosition *lk = swap ? &cstick : &cpad;   /* look stick     */
		deadzone = JoystickInfo[0].Axis[0].deadzone;

		long fwd    = (long)( -mv->dy * CPAD_SCALE);  /* up -> forward      */
		long strafe = (long)(  mv->dx * CPAD_SCALE);  /* right -> strafe right */
		long yaw    = (long)(  lk->dx * CPAD_SCALE);  /* right -> look right   */
		long pitch  = (long)( -lk->dy * CPAD_SCALE);  /* up -> look up         */

		/* Gyro aiming adds to the look axes. The stick deadzone gates the STICK
		 * only — a look stick inside the deadzone contributes nothing, but the
		 * gyro keeps its own fine aim (its noise/rest floor is in
		 * gyro_aim_rates; a second gate here would swallow slow aim with it).
		 * The gyro axis (already zeroed in a menu by gyro_update) is added to
		 * the gated stick and the sum clamped to the engine's +-100. Both are in
		 * the engine's own signs, yaw positive to the right and pitch negative to
		 * look up (gyro_engine_pitch), so they add as they are.
		 * AXIS_YAxis then goes through ReadJoystickInput's Invert Look Pitch
		 * exactly as the stick's own pitch does — no extra inversion for the
		 * gyro, so the option inverts stick and gyro together. */
		long stick_yaw   = (abs(yaw)   > deadzone) ? yaw   : 0;
		long stick_pitch = (abs(pitch) > deadzone) ? pitch : 0;
		long total_yaw   = gyro_axis_clamp(stick_yaw   + gyro_yaw_axis);
		long total_pitch = gyro_axis_clamp(stick_pitch + gyro_pitch_axis);

		memset(joy_axis_state[0], 0, sizeof(joy_axis_state[0]));
		if (abs(fwd)    > deadzone) joy_axis_state[0][AXIS_ZAxis]  = fwd;
		if (abs(strafe) > deadzone) joy_axis_state[0][AXIS_RxAxis] = strafe;
		if (total_yaw   != 0) joy_axis_state[0][AXIS_XAxis]  = total_yaw;
		if (total_pitch != 0) joy_axis_state[0][AXIS_YAxis]  = total_pitch;
	}

	/* ---- buttons ---- */
	/* Drive joystick button slots from the user-rebindable bindings.
	 * Action enum index is the joy-button slot (see controls_3ds.h). */
	for (int act = 0; act < CTRL_NUM_ACTIONS; act++) {
		u32 mask = controls_3ds_button((controls_action_t)act);
		joy_button_state[0][act] = (mask && (kHeld & mask)) ? true : false;
	}



	/* ---- D-pad as POV hat ---- */
	if (kHeld & KEY_DUP)    joy_hat_state[0][0][JOY_HAT_UP]    = 1;
	if (kHeld & KEY_DRIGHT) joy_hat_state[0][0][JOY_HAT_RIGHT] = 1;
	if (kHeld & KEY_DDOWN)  joy_hat_state[0][0][JOY_HAT_DOWN]  = 1;
	if (kHeld & KEY_DLEFT)  joy_hat_state[0][0][JOY_HAT_LEFT]  = 1;

	/* ---- inject key presses into input buffer for menu nav ---- */
	/* B only injects ESCAPE when a menu is open (go back / close).
	 * During gameplay B is fire secondary (joy button 1). */
	{
		int menu_open = _3ds_is_menu_open();
		/* The update prompt's key (platform.h): Y is the title's "press Y to
		 * update" key and nothing else. It is read as an edge here, not as
		 * a key event, so it stays out of the menu's letter search, the key
		 * rebind and the text fields. Recomputed every pass (Y is
		 * MOVE_BACK in flight, so a press there must not linger). */
		y_edge = (kDown & KEY_Y) != 0;
		/* A confirms a menu item. In gameplay A must NOT drive RETURN: the
		 * engine binds send_msg to RETURN, so an ungated A opened the chat
		 * keyboard mid-match instead of strafing. Mirror the B/ESCAPE gate
		 * below — A is a menu key only while a menu is up. */
		if ((kDown & KEY_A) && menu_open)
			input_buffer[input_buffer_count++] = SDLK_RETURN;
		if ((kDown & KEY_B) && menu_open)
			input_buffer[input_buffer_count++] = SDLK_ESCAPE;
		if (kDown & KEY_DUP)
			input_buffer[input_buffer_count++] = SDLK_UP;
		if (kDown & KEY_DDOWN)
			input_buffer[input_buffer_count++] = SDLK_DOWN;
		if (kDown & KEY_DLEFT)
			input_buffer[input_buffer_count++] = SDLK_LEFT;
		if (kDown & KEY_DRIGHT)
			input_buffer[input_buffer_count++] = SDLK_RIGHT;
		/* Only inject ESCAPE from Start when Select is NOT held (N3DS only)
		 * — Select+Start is a common combo that crashes if the menu opens
		 * during rear view. On OG 3DS, SELECT is nitro so the player holds
		 * it constantly; the gate would block all pauses mid-flight. */
		if ((kDown & KEY_START) && (!s_is_n3ds || !(kHeld & KEY_SELECT)))
			input_buffer[input_buffer_count++] = SDLK_ESCAPE;

		/* populate key_state for any code that reads it.
		 * D-pad is NOT mapped here — the default keyboard config maps arrow keys
		 * to camera movement, which would override the D-pad POV hat weapon
		 * selection.  D-pad menu navigation uses input_buffer (kDown events above). */
		memset(_3ds_key_state, 0, sizeof(_3ds_key_state));
		/* Only A drives RETURN, and only while a menu is up. send_msg is
		 * bound to RETURN, so any button driving it in flight opens the chat
		 * menu: SELECT once did, which broke holding SELECT for nitro (Old
		 * 3DS) or its assigned action (New 3DS). SELECT now does only the
		 * action bound to it; chat opens from its touch target. */
		if ((kHeld & KEY_A) && menu_open)
			_3ds_key_state[SDLK_RETURN] = 1;
		if ((kHeld & KEY_B) && menu_open)
			_3ds_key_state[SDLK_ESCAPE] = 1;
	}
	if ((kHeld & KEY_START) && !(kHeld & KEY_SELECT))
		_3ds_key_state[SDLK_ESCAPE] = 1;
	if (kHeld & KEY_X)      _3ds_key_state[SDLK_SPACE]  = 1;

	return true;
}

/* No input reaches the game this pass: clear the gameplay axes, buttons and
 * hat, the SDL-shaped key state the menus read (stale RETURN/ESCAPE would
 * re-fire a menu item every frame) and the edge-triggered key queue. */
void HidPoller::suppress_all()
{
	memset(joy_button_state[0], 0, sizeof(joy_button_state[0]));
	memset(joy_axis_state[0],   0, sizeof(joy_axis_state[0]));
	memset(joy_hat_state[0],    0, sizeof(joy_hat_state[0]));
	memset(_3ds_key_state,      0, sizeof(_3ds_key_state));
	input_buffer_reset();
	y_edge = false;
}

/* Gyro aiming (settings Gyro Aiming / Gyro Speed, input/gyro_aim.h): the
 * console's own turn turns the look axes. The answer is a RATE (degrees a
 * second) that the stick block in poll() adds to the look stick, so the engine
 * applies its axis sensitivity, fine curve and framelag on top exactly as for
 * the circle pad.
 *
 * The sensors run only while the option is on (battery): off->on enables the
 * gyroscope (and the accelerometer as a bonus for the gravity projection) and
 * reads its raw->dps coefficient; a console with none, or a failed enable, is
 * marked unavailable (-1) and stays quiet until the option is turned off, then
 * retries. on->off puts both back to sleep and forgets the learned rest.
 *
 * Axis mapping and signs (see gyro_aim.h): the gyro's HID memory order is
 * libctru's x, z, y; a turn to the right reads negative on the out-of-screen
 * and up-along-the-D-pad axes and a tilt up reads negative on the third, so
 * gyro_aim_rates negates both answers: positive to the right and up. The look
 * stick's yaw is positive to the right too, but its pitch is negative to look up,
 * so the pitch goes through gyro_engine_pitch. The accelerometer is read
 * in its own x, y, z order and only its direction is used. Rest learning and
 * the noise floor are inside gyro_aim_rates; a menu must not steer, so the axis
 * output is zeroed while one is up (the rest reading still learns so it is warm
 * when the menu closes). hidGyroRead/hidAccelRead return what hidScanInput
 * latched earlier this pass. */
void HidPoller::gyro_update()
{
	const u64 now = svcGetSystemTick();
	const float dt = (float)(u32)((now - gyro_tick) >> 10) * (1024.0F / (float)SYSCLOCK_ARM11);
	gyro_tick = now;

	gyro_yaw_axis = 0;
	gyro_pitch_axis = 0;

	if (!controls_3ds_gyro_aim()) {
		/* Off: sleep the sensors and reset the state to 0 so a later toggle
		 * retries from scratch (an unavailable console, -1, also clears here so
		 * turning the option off and on again re-probes it). */
		if (gyro_sensor > 0) {
			HIDUSER_DisableGyroscope();
			if (gyro_accel_on) HIDUSER_DisableAccelerometer();
			gyro_accel_on = false;
		}
		gyro_sensor = 0;
		gyro_state = GyroAimState();
		return;
	}

	if (gyro_sensor == 0) {
		/* off -> on. Assume unavailable until proven otherwise. */
		gyro_sensor = -1;
		if (R_FAILED(HIDUSER_EnableGyroscope())) return;
		/* The accelerometer only sharpens the gravity projection; gyro_aim_rates
		 * still aims without it (zero-accel fallback), so a failure here is not
		 * fatal to gyro aiming. */
		gyro_accel_on = R_SUCCEEDED(HIDUSER_EnableAccelerometer());
		float coeff = 0.0F;
		if (R_FAILED(HIDUSER_GetGyroscopeRawToDpsCoefficient(&coeff)) || !(coeff > 0.0F)) {
			HIDUSER_DisableGyroscope();
			if (gyro_accel_on) HIDUSER_DisableAccelerometer();
			gyro_accel_on = false;
			return;	/* stays -1: no usable gyroscope on this console */
		}
		gyro_inv_coeff = 1.0F / coeff;	/* coeff is raw units per degree a second */
		gyro_state = GyroAimState();
		gyro_tick = svcGetSystemTick();
		gyro_sensor = 1;
		return;		/* the first reading comes with the next poll */
	}
	if (gyro_sensor < 0) return;	/* unavailable until the option is turned off */

	angularRate r;
	accelVector a;
	hidGyroRead(&r);
	hidAccelRead(&a);
	/* Gyro in HID memory order (libctru x, z, y); accelerometer in its own
	 * x, y, z order (only its direction is used). */
	const float rate_dps[3] = { (float)r.x * gyro_inv_coeff, (float)r.z * gyro_inv_coeff, (float)r.y * gyro_inv_coeff };
	const float accel[3]    = { (float)a.x, (float)a.y, (float)a.z };
	float yaw_dps = 0.0F;
	float pitch_dps = 0.0F;
	gyro_aim_rates(&gyro_state, rate_dps, accel, dt, &yaw_dps, &pitch_dps);

	/* A menu owns the view: rest learning above still ran, but the console must
	 * not steer a menu. Out of a menu the rate becomes the engine axis at the
	 * overlay's Gyro Speed. */
	if (!_3ds_is_menu_open()) {
		gyro_yaw_axis   = gyro_axis_from_rate(yaw_dps,   controls_3ds_gyro_speed());
		gyro_pitch_axis = gyro_axis_from_rate(gyro_engine_pitch(pitch_dps), controls_3ds_gyro_speed());
	}
}

namespace { HidPoller g_hid; }

bool handle_events(void) { return g_hid.poll(); }

/* The Y button's edge for the title's update prompt (platform.h). It is a
 * side channel, never a key event: a Y in the menu input stream would be a
 * letter search, a key rebind, or text typed into a field. */
bool platform_update_key_pressed(void)
{
	return g_hid.y_edge;
}

#endif /* __3DS__ */
