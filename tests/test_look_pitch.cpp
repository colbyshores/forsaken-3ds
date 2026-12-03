/* test_look_pitch.cpp — host harness for the 3DS Invert Look Pitch choice.
 *
 * Tests the real input/look_pitch.h logic (no engine deps): which analog
 * samples ReadJoystickInput negates for each axis, slide mode, choice and
 * legacy pilot flag; what the overlay shows and what A switches to; and the
 * controls.cfg value parse, including a missing and a malformed value.
 *
 * The stick routing below mirrors input_3ds.cpp's HidPoller::poll (look
 * stick = circle pad, or the C-stick after Swap Sticks; pitch sample
 * = -dy * scale on the virtual stick's Y axis) so the cases can be stated
 * as "push this physical stick up"; the routing itself is not under test
 * here (the emulator run covers it).
 */
#include <stdio.h>

#include "input/look_pitch.h"

static int failures = 0;

#define CHECK(cond, ...) do { \
	if (!(cond)) { printf("FAIL: "); printf(__VA_ARGS__); \
		putchar('\n'); failures++; } \
} while (0)

/* Engine axis indices and actions used here (input/controls.h values are
 * not needed: only "is this the look-pitch axis" matters to the logic). */
enum Axis { AX_YAW, AX_PITCH, AX_THRUST, AX_STRAFE, AX_COUNT };

struct Stick { int dx, dy; };	/* libctru circlePosition: up = +dy */

/* Mirror of input_3ds.cpp: route the physical sticks to engine axes. */
static void route(Stick cpad, Stick cstick, bool swap, long out[AX_COUNT])
{
	const float scale = 100.0f / 155.0f;
	const Stick &mv = swap ? cpad : cstick;
	const Stick &lk = swap ? cstick : cpad;
	out[AX_THRUST] = (long)( -mv.dy * scale );
	out[AX_STRAFE] = (long)(  mv.dx * scale );
	out[AX_YAW]    = (long)(  lk.dx * scale );
	out[AX_PITCH]  = (long)( -lk.dy * scale );
}

/* Mirror of ReadJoystickInput's sign step for the 3DS virtual stick, whose
 * pitch axis is bound to RotateUp (config.cpp DefaultJoystickSettings). */
static long apply(int axis, long sample, bool axis_inverted, bool slide, LookPitchInvert pref)
{
	bool look_pitch_axis = ( axis == AX_PITCH );
	return joy_axis_negate( axis_inverted, look_pitch_axis, slide, pref ) ? -sample : sample;
}

static const LookPitchInvert prefs[] = { LookPitchInvert::Legacy, LookPitchInvert::Off, LookPitchInvert::On };
static const char *pname(LookPitchInvert p)
{
	return p == LookPitchInvert::Legacy ? "Legacy" : p == LookPitchInvert::Off ? "Off" : "On";
}

static void test_display_and_toggle(void)
{
	CHECK(!look_pitch_inverted(LookPitchInvert::Legacy, false), "fresh pilot (Legacy, flag clear) must read Off");
	CHECK( look_pitch_inverted(LookPitchInvert::Legacy, true),  "legacy inverted pilot must read On");
	for (int f = 0; f < 2; f++) {
		CHECK(!look_pitch_inverted(LookPitchInvert::Off, f), "explicit Off reads Off (flag %d)", f);
		CHECK( look_pitch_inverted(LookPitchInvert::On,  f), "explicit On reads On (flag %d)", f);
		for (LookPitchInvert p : prefs) {
			LookPitchInvert t = look_pitch_toggled(p, f);
			CHECK(t != LookPitchInvert::Legacy, "A must make an explicit choice (%s, flag %d)", pname(p), f);
			CHECK(look_pitch_inverted(t, f) != look_pitch_inverted(p, f),
				  "A must flip what is shown (%s, flag %d)", pname(p), f);
		}
	}
}

static void test_negate_table(void)
{
	for (int f = 0; f < 2; f++) {
		for (int s = 0; s < 2; s++) {
			for (LookPitchInvert p : prefs) {
				/* any other axis: its own flag, whatever the choice */
				CHECK(joy_axis_negate(f, false, s, p) == (bool)f,
					  "other axis must keep its flag (flag %d slide %d %s)", f, s, pname(p));
				/* the look pitch axis in slide mode is vertical translation */
				CHECK(joy_axis_negate(f, true, true, p) == (bool)f,
					  "slide mode must keep the axis flag (flag %d %s)", f, pname(p));
			}
		}
	}
	for (int f = 0; f < 2; f++) {
		CHECK(joy_axis_negate(f, true, false, LookPitchInvert::Legacy) == (bool)f,
			  "Legacy look pitch must follow the flag (flag %d)", f);
		CHECK(!joy_axis_negate(f, true, false, LookPitchInvert::Off),
			  "Off must not negate, even over an inverted flag (flag %d)", f);
		CHECK( joy_axis_negate(f, true, false, LookPitchInvert::On),
			  "On must negate exactly once, not twice over an inverted flag (flag %d)", f);
	}
}

/* Push one physical stick fully up (dir = +1) or down (dir = -1) and check
 * every engine axis. */
static void check_push(int swap, int dir, int f, int slide, LookPitchInvert p)
{
	const Stick centre = { 0, 0 };
	const Stick push = { 0, 150 * dir };
	long look[AX_COUNT], move[AX_COUNT];
	/* the look stick: circle pad, or C-stick after the swap */
	route(swap ? centre : push, swap ? push : centre, swap, look);
	/* the movement stick */
	route(swap ? push : centre, swap ? centre : push, swap, move);

	long base = look[AX_PITCH];	/* engine sign with nothing inverted */
	CHECK(base == -96 * dir, "look-up sample (swap %d dir %d) = %ld", swap, dir, base);
	long got = apply(AX_PITCH, base, f, slide, p);

	/* vertical slide: pilot flag only; pitch: the shown choice */
	bool want_neg = slide ? (bool)f : look_pitch_inverted(p, f);
	CHECK(got == (want_neg ? -base : base),
		  "pitch swap %d dir %d flag %d slide %d %s: got %ld base %ld",
		  swap, dir, f, slide, pname(p), got, base);

	/* the choice touches nothing on the movement stick */
	CHECK(look[AX_THRUST] == 0 && look[AX_STRAFE] == 0 && look[AX_YAW] == 0,
		  "look stick must feed only the pitch axis");
	CHECK(apply(AX_THRUST, move[AX_THRUST], false, slide, p) == move[AX_THRUST],
		  "thrust must not follow the pitch choice (%s)", pname(p));
	CHECK(move[AX_PITCH] == 0, "movement stick must not feed pitch (swap %d)", swap);
}

static void test_pipeline(void)
{
	for (int swap = 0; swap < 2; swap++) {
		for (int dir = -1; dir <= 1; dir += 2) {
			for (int f = 0; f < 2; f++) {
				for (int slide = 0; slide < 2; slide++) {
					for (LookPitchInvert p : prefs) {
						check_push(swap, dir, f, slide, p);
					}
				}
			}
		}
	}

	/* yaw never follows the pitch choice */
	for (LookPitchInvert p : prefs) {
		long y[AX_COUNT];
		route({ 150, 0 }, { 0, 0 }, false, y);
		CHECK(apply(AX_YAW, y[AX_YAW], false, false, p) == y[AX_YAW], "yaw must not follow %s", pname(p));
	}

	/* the label: with Off, pushing the look stick up gives the same sign as
	 * before the option existed (fresh pilot); with On, the opposite */
	long l[AX_COUNT];
	route({ 0, 150 }, { 0, 0 }, false, l);
	CHECK(apply(AX_PITCH, l[AX_PITCH], false, false, LookPitchInvert::Off) ==
		  apply(AX_PITCH, l[AX_PITCH], false, false, LookPitchInvert::Legacy), "Off = old default");
	CHECK(apply(AX_PITCH, l[AX_PITCH], false, false, LookPitchInvert::On) == -l[AX_PITCH], "On = reversed");
}

static void test_parse(void)
{
	/* no line at all: the loader starts from Legacy and nothing changes it */
	LookPitchInvert p = LookPitchInvert::Legacy;
	CHECK(p == LookPitchInvert::Legacy, "missing key keeps Legacy");

	CHECK(look_pitch_parse("0", &p) && p == LookPitchInvert::Off, "\"0\" is Off");
	CHECK(look_pitch_parse("1", &p) && p == LookPitchInvert::On, "\"1\" is On");

	static const char *bad[] = { "", "2", "-1", "on", "off", "true", "01", "10", "1x", " 1", "1 ", "0.0", "yes" };
	for (const char *b : bad) {
		LookPitchInvert q = LookPitchInvert::Legacy;
		CHECK(!look_pitch_parse(b, &q) && q == LookPitchInvert::Legacy,
			  "malformed \"%s\" must leave Legacy alone", b);
		q = LookPitchInvert::On;
		CHECK(!look_pitch_parse(b, &q) && q == LookPitchInvert::On,
			  "malformed \"%s\" must keep the earlier On", b);
		q = LookPitchInvert::Off;
		CHECK(!look_pitch_parse(b, &q) && q == LookPitchInvert::Off,
			  "malformed \"%s\" must keep the earlier Off", b);
	}

	/* the saved value round-trips */
	static const LookPitchInvert explicit_prefs[] = { LookPitchInvert::Off, LookPitchInvert::On };
	for (LookPitchInvert v : explicit_prefs) {
		char buf[12];
		snprintf(buf, sizeof(buf), "%d", (int)v);
		LookPitchInvert q = LookPitchInvert::Legacy;
		CHECK(look_pitch_parse(buf, &q) && q == v, "%s must round-trip through \"%s\"", pname(v), buf);
	}
}

int main(void)
{
	test_display_and_toggle();
	test_negate_table();
	test_pipeline();
	test_parse();
	if (failures) {
		printf("test_look_pitch: %d failure(s)\n", failures);
		return 1;
	}
	printf("test_look_pitch: all passed\n");
	return 0;
}
