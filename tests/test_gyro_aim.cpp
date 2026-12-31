/* test_gyro_aim.cpp — host harness for 3DS gyro aiming.
 *
 * Tests the real input/gyro_aim.h logic (no engine, no libctru): a console
 * lying still turns nothing even though its sensor reads about a degree a
 * second, and that reading is learned only while still, never from a turn;
 * the noise floor; the accelerometer's gravity projection, so a sideways turn
 * is a yaw about the world vertical however far back the console leans; the
 * measured axis signs; a long gap between two polls; and the Gyro Speed ->
 * engine axis scale the overlay's row drives.
 *
 * The rates fed here carry the signs measured on consoles (the header's
 * comment): a turn to the right is negative on the out-of-screen axis [1] and
 * the up-along-the-D-pad axis [2], a tilt up is negative on [0]. The lean
 * fixture below is the accelerometer's side of the same convention: gravity
 * points down in world space, so leaning the console back moves gravity from
 * axis [2] onto axis [1].
 */
#include <stdio.h>
#include <math.h>

#include "input/gyro_aim.h"
#include "math/quat.h"
#include "math/new3d.h"

/* quat.cpp's externs (oct2.cpp owns them in the game) */
VECTOR Forward = { 0.0F, 0.0F, 1.0F };
VECTOR SlideUp = { 0.0F, 1.0F, 0.0F };

static int failures = 0;

#define CHECK(cond, ...) do { \
	if (!(cond)) { printf("FAIL: "); printf(__VA_ARGS__); \
		putchar('\n'); failures++; } \
} while (0)

static const float k_deg_to_rad = 0.017453296F;
static const float k_dt = 1.0F / 30.0F;		/* the poll rate the cases assume */
static const float k_bias[3] = { 0.9F, -1.1F, 1.0F };	/* what a New 3DS reads at rest */

static GyroAimState g_state;
static float g_right = 0.0F;	/* degrees the view turned right */
static float g_up = 0.0F;		/* degrees the view pitched up */

/* Gravity for a console leaned back `lean` degrees from upright. */
static void accel_for_lean(float lean, float out[3])
{
	out[0] = 0.0F;
	out[1] = -512.0F * sinf(lean * k_deg_to_rad);
	out[2] = -512.0F * cosf(lean * k_deg_to_rad);
}

/* Gyro rates for a console turning right at `r` and up at `u` degrees a
 * second while leaned back `lean`, plus the sensor's rest bias. */
static void rate_for_turn(float lean, float r, float u, float out[3])
{
	const float s = sinf(lean * k_deg_to_rad);
	const float c = cosf(lean * k_deg_to_rad);
	out[0] = -u + k_bias[0];
	out[1] = -r * s + k_bias[1];
	out[2] = -r * c + k_bias[2];
}

/* `secs` of polls, 30 a second, accumulating the answers: the header returns
 * rates, the view turns rate * dt. */
static void run(float secs, float lean, float r, float u)
{
	float accel[3], rate[3];
	accel_for_lean(lean, accel);
	rate_for_turn(lean, r, u, rate);
	const int polls = (int)(secs * 30.0F + 0.5F);

	for (int i = 0; i < polls; i++) {
		float right, up;
		gyro_aim_rates(&g_state, rate, accel, k_dt, &right, &up);
		g_right += right * k_dt;
		g_up    += up    * k_dt;
	}
}

/* One poll from a fresh rest reading. */
static void one(const float rate[3], const float accel[3], float *right, float *up)
{
	GyroAimState s = {};
	gyro_aim_rates(&s, rate, accel, k_dt, right, up);
}

/* A console lying still, with the bias a real console reads. */
static void test_still_and_rest_learning(void)
{
	float accel[3], rate[3], right, up;

	g_state = GyroAimState();
	g_right = g_up = 0.0F;
	run(60.0F, 40.0F, 0.0F, 0.0F);
	CHECK(fabsf(g_right) < 0.3F && fabsf(g_up) < 0.3F,
		  "a minute at rest turns nothing, whatever the sensor reads (right %.3f up %.3f)", g_right, g_up);

	/* the rest reading learned the bias, so it is the bias and not the turn */
	for (int i = 0; i < 3; i++)
		CHECK(fabsf(g_state.rest[i] - k_bias[i]) < 0.05F,
			  "rest[%d] learned the bias (%.3f vs %.3f)", i, g_state.rest[i], k_bias[i]);

	/* and once learned, a still console answers exactly zero, not nearly */
	accel_for_lean(40.0F, accel);
	for (int i = 0; i < 3; i++) rate[i] = k_bias[i];
	gyro_aim_rates(&g_state, rate, accel, k_dt, &right, &up);
	CHECK(right == 0.0F && up == 0.0F,
		  "a settled, still console answers exactly zero (%.6f, %.6f)", right, up);

	/* rest learning is slow: one poll of a still console moves it a poll's
	 * share of GYRO_SETTLE, not the whole way */
	GyroAimState fresh = {};
	const float slow[3] = { 2.0F, 2.0F, 2.0F };
	accel_for_lean(0.0F, accel);
	gyro_aim_rates(&fresh, slow, accel, k_dt, &right, &up);
	CHECK(fabsf(fresh.rest[0] - 2.0F * (k_dt / GYRO_SETTLE)) < 1e-6F,
		  "rest follows at one rest-time constant per GYRO_SETTLE (%.6f)", fresh.rest[0]);
}

/* The noise floor: nothing under it, what is left over above it. */
static void test_noise_floor(void)
{
	const float upright[3] = { 0.0F, 0.0F, -512.0F };	/* upright: axis [2] carries the vertical */
	float rate[3] = { 0.0F, 0.0F, 0.0F };
	float right, up;

	rate[2] = -(GYRO_NOISE - 0.1F);
	one(rate, upright, &right, &up);
	CHECK(right == 0.0F, "a turn under the noise floor is no turn (%.3f)", right);

	rate[2] = -(GYRO_NOISE + 1.0F);
	one(rate, upright, &right, &up);
	CHECK(fabsf(right - 1.0F) < 1e-5F, "past the noise floor the answer is what is left over (%.3f)", right);

	rate[2] = GYRO_NOISE + 1.0F;
	one(rate, upright, &right, &up);
	CHECK(fabsf(right + 1.0F) < 1e-5F, "the same size the other way is the same size the other way (%.3f)", right);

	rate[2] = 0.0F;
	rate[0] = -(GYRO_NOISE + 1.0F);
	one(rate, upright, &right, &up);
	CHECK(fabsf(up - 1.0F) < 1e-5F, "pitch has the same floor (%.3f)", up);
}

/* The measured signs, stated as the header documents them. */
static void test_signs(void)
{
	const float face_up[3] = { 0.0F, -512.0F, 0.0F };	/* console flat: the screen's axis is vertical */
	const float upright[3] = { 0.0F, 0.0F, -512.0F };	/* console upright: the D-pad's axis is vertical */
	float rate[3] = { 0.0F, 0.0F, 0.0F };
	float right, up;

	/* the raw convention: a positive out-of-screen rate is a negative right */
	rate[1] = 50.0F;
	one(rate, face_up, &right, &up);
	CHECK(right < 0.0F, "a positive out-of-screen rate answers negative right (%.1f)", right);

	/* what a real right turn reads (negative on [1] and [2]) turns the view right */
	rate[1] = -50.0F;
	one(rate, face_up, &right, &up);
	CHECK(right > 0.0F, "a right turn, read as measured, turns the view right (%.1f)", right);

	rate[1] = 0.0F;
	rate[2] = -50.0F;
	one(rate, upright, &right, &up);
	CHECK(right > 0.0F, "a right turn about the upright vertical turns right (%.1f)", right);

	rate[2] = 50.0F;
	one(rate, upright, &right, &up);
	CHECK(right < 0.0F, "and a left turn turns left (%.1f)", right);

	rate[1] = 0.0F;
	rate[2] = 0.0F;
	rate[0] = -50.0F;		/* a tilt up reads negative on [0] */
	one(rate, upright, &right, &up);
	CHECK(up > 0.0F && right == 0.0F, "tilting the console up pitches the view up (%.1f, %.1f)", up, right);

	rate[0] = 50.0F;
	one(rate, upright, &right, &up);
	CHECK(up < 0.0F && right == 0.0F, "and down pitches it down (%.1f, %.1f)", up, right);
}

/* Where the ship looks after one step of the engine's look axes, uninverted:
 * DoShipAction adds the pitch axis to Angle.x and the yaw axis to Angle.y, and
 * ships.cpp turns the ship by MakeEuler of those angles. */
static VECTOR look_after(float yaw_axis, float pitch_axis)
{
	QUAT step, ident, turned;
	MATRIX mat;
	VECTOR ahead = { 0.0F, 0.0F, 1.0F }, out;

	ident.MakeEuler(0.0F, 0.0F, 0.0F);
	step.MakeEuler(pitch_axis * 0.1F, yaw_axis * 0.1F, 0.0F);
	ident.Multiply(&step, &turned);
	turned.ToMatrix(&mat);
	ApplyMatrix(&mat, &ahead, &out);
	return out;
}

/* The gyro and the look stick share the engine's axes, so the same intent must
 * reach them with the same sign, and that sign must turn the view that way. */
static void test_same_way_as_the_stick(void)
{
	const float upright[3] = { 0.0F, 0.0F, -512.0F };
	const float tilt_up[3] = { -60.0F, 0.0F, 0.0F };
	const float turn_right[3] = { 0.0F, 0.0F, -60.0F };
	const float stick_up = -100.0F;		/* input_3ds.cpp: pitch = -dy, and up is +dy */
	const float stick_right = 100.0F;	/* yaw = +dx */
	float right, up;

	CHECK(look_after(0.0F, stick_up).y > 0.01F, "the look stick pushed up looks up");
	CHECK(look_after(stick_right, 0.0F).x > 0.01F, "the look stick pushed right looks right");

	one(tilt_up, upright, &right, &up);
	const float pitch = (float)gyro_axis_from_rate(gyro_engine_pitch(up), GYRO_DEFAULT_GYRO_SPEED);
	CHECK(pitch * stick_up > 0.0F, "tilting up pushes the axis the way the stick's up does (%.1f)", pitch);
	CHECK(look_after(0.0F, pitch).y > 0.01F, "tilting the console up looks up (%.3f)", look_after(0.0F, pitch).y);

	one(turn_right, upright, &right, &up);
	const float yaw = (float)gyro_axis_from_rate(right, GYRO_DEFAULT_GYRO_SPEED);
	CHECK(yaw * stick_right > 0.0F, "turning right pushes the axis the way the stick's right does (%.1f)", yaw);
	CHECK(look_after(yaw, 0.0F).x > 0.01F, "turning the console right looks right (%.3f)", look_after(yaw, 0.0F).x);
}

/* A sideways turn is a yaw about the world vertical at any lean. */
static void test_gravity_projection(void)
{
	for (float lean = 0.0F; lean <= 90.0F; lean += 30.0F) {
		g_state = GyroAimState();
		run(20.0F, lean, 0.0F, 0.0F);		/* let the rest reading settle at this lean */
		g_right = g_up = 0.0F;
		run(1.0F, lean, 45.0F, 0.0F);
		CHECK(fabsf(g_right - 45.0F) < 2.0F && fabsf(g_up) < 0.1F,
			  "45 degrees right with the console leaned back %.0f: turned %.2f (pitch %.2f)", lean, g_right, g_up);
		run(1.0F, lean, -45.0F, 0.0F);
		CHECK(fabsf(g_right) < 0.1F,
			  "  and back to where it was, leaned back %.0f (%.2f)", lean, g_right);
	}

	g_state = GyroAimState();
	run(20.0F, 40.0F, 0.0F, 0.0F);
	g_right = g_up = 0.0F;
	run(0.5F, 40.0F, 0.0F, 60.0F);
	CHECK(fabsf(g_up - 30.0F) < 1.0F && fabsf(g_right) < 0.1F,
		  "tilting up for half a second: the view went up %.2f (yaw %.2f)", g_up, g_right);
	run(0.5F, 40.0F, 0.0F, -60.0F);
	CHECK(fabsf(g_up) < 0.1F, "  and back (%.2f)", g_up);
}

/* The answer is a rate: dt cannot scale it, and a long gap cannot jump. */
static void test_dt_clamp(void)
{
	const float upright[3] = { 0.0F, 0.0F, -512.0F };
	const float rate[3] = { 0.0F, 0.0F, -60.0F };
	GyroAimState quick = {}, gap = {};
	float r1, u1, r2, u2;

	gyro_aim_rates(&quick, rate, upright, k_dt, &r1, &u1);
	gyro_aim_rates(&gap,   rate, upright, 9.0F, &r2, &u2);
	CHECK(r1 == r2 && u1 == u2, "the answer is a rate, not a distance (%.3f vs %.3f)", r1, r2);
	CHECK(quick.rest[2] == 0.0F && gap.rest[2] == 0.0F,
		  "a turn is never learned as rest, whatever the gap (%.3f, %.3f)", quick.rest[2], gap.rest[2]);

	/* a long gap only matters to the rest reading, and dt is clamped there: a
	 * still console nine seconds after the last poll follows by the clamped
	 * share, not by nine seconds of drift */
	{
		const float drift[3] = { 0.0F, 0.0F, 2.0F };	/* still, but not yet learned */
		GyroAimState slow = {}, long_gap = {};
		gyro_aim_rates(&slow, drift, upright, k_dt, &r1, &u1);
		gyro_aim_rates(&long_gap, drift, upright, 9.0F, &r2, &u2);
		CHECK(fabsf(long_gap.rest[2]) <= GYRO_STILL * (0.1F / GYRO_SETTLE) + 1e-5F,
			  "a nine second gap cannot jump the rest reading past the clamped dt (%.3f)", long_gap.rest[2]);
		CHECK(fabsf(slow.rest[2]) < fabsf(long_gap.rest[2]),
			  "and a normal poll follows less (%.3f vs %.3f)", slow.rest[2], long_gap.rest[2]);
	}

	/* no accelerometer at all (it failed to enable): it still aims */
	{
		GyroAimState none = {};
		const float zero[3] = { 0.0F, 0.0F, 0.0F };
		float right, up;
		gyro_aim_rates(&none, rate, zero, 9.0F, &right, &up);
		CHECK(right > 0.0F, "no accelerometer, and it still aims (%.2f)", right);
	}
}

/* There and back is no turn, however many times. */
static void test_no_creep(void)
{
	g_state = GyroAimState();
	run(20.0F, 40.0F, 0.0F, 0.0F);
	g_right = 0.0F;
	for (int i = 0; i < 20; i++) {
		run(0.5F, 40.0F, 20.0F, 0.0F);
		run(0.5F, 40.0F, -20.0F, 0.0F);
	}
	CHECK(fabsf(g_right) < 1.0F, "twenty times there and back: no creep (%.3f)", g_right);

	g_right = 0.0F;
	run(8.0F, 40.0F, 60.0F, 0.0F);
	CHECK(fabsf(g_right - 472.0F) < 1.0F,
		  "eight seconds round and round: as fast at the end as at the start (%.2f of %.2f)", g_right, 472.0F);
}

/* The overlay's Gyro Speed and the axis it drives. */
static void test_speed_and_axis(void)
{
	CHECK(GYRO_SPEED_MIN == 1 && GYRO_SPEED_MAX == 10 && GYRO_DEFAULT_GYRO_SPEED == 5,
		  "the row's range and default are 1..10 default 5");

	CHECK(gyro_speed_clamp(GYRO_SPEED_MIN) == GYRO_SPEED_MIN, "speed 1 stays");
	CHECK(gyro_speed_clamp(GYRO_DEFAULT_GYRO_SPEED) == 5, "speed 5 stays");
	CHECK(gyro_speed_clamp(GYRO_SPEED_MAX) == GYRO_SPEED_MAX, "speed 10 stays");
	CHECK(gyro_speed_clamp(0) == GYRO_SPEED_MIN, "0 clamps up to 1");
	CHECK(gyro_speed_clamp(-7) == GYRO_SPEED_MIN, "a negative clamps up to 1");
	CHECK(gyro_speed_clamp(11) == GYRO_SPEED_MAX, "11 clamps down to 10");
	CHECK(gyro_speed_clamp(9999) == GYRO_SPEED_MAX, "a damaged setting clamps down to 10");

	CHECK(gyro_axis_from_rate(0.0F, GYRO_SPEED_MIN) == 0, "no turn, no axis (speed 1)");
	CHECK(gyro_axis_from_rate(0.0F, GYRO_DEFAULT_GYRO_SPEED) == 0, "no turn, no axis (speed 5)");
	CHECK(gyro_axis_from_rate(0.0F, GYRO_SPEED_MAX) == 0, "no turn, no axis (speed 10)");

	/* speed 5: a full-scale turn reaches the full axis (within the one unit of
	 * float slack a multiply and a divide leave) */
	for (int s = GYRO_SPEED_MIN; s <= GYRO_SPEED_MAX; s++) {
		const float full = gyro_full_scale_dps(s);
		const long top = gyro_axis_from_rate(full, s);
		const long bottom = gyro_axis_from_rate(-full, s);
		CHECK(top >= 99 && top <= 100, "speed %d: a full-scale turn reaches the axis (%ld)", s, top);
		CHECK(bottom >= -100 && bottom <= -99, "speed %d: and the other way (%ld)", s, bottom);
		/* half the turn is half the axis */
		CHECK(fabsf((float)gyro_axis_from_rate(full * 0.5F, s) - 50.0F) <= 1.0F,
			  "speed %d: half a turn is half the axis (%ld)", s, gyro_axis_from_rate(full * 0.5F, s));
		CHECK(fabsf((float)gyro_axis_from_rate(-full * 0.5F, s) + 50.0F) <= 1.0F,
			  "speed %d: the other half too (%ld)", s, gyro_axis_from_rate(-full * 0.5F, s));
		/* well past full scale it saturates, exactly and symmetrically */
		CHECK(gyro_axis_from_rate(4.0F * full, s) == 100, "speed %d: saturates at +100", s);
		CHECK(gyro_axis_from_rate(-4.0F * full, s) == -100, "speed %d: and at -100", s);
	}

	/* The full-scale rate is inversely proportional to the speed: 150 dps is
	 * the full axis at 5, HALF of it (75) at 10, and FIVE times it (750) at 1,
	 * so a higher speed reaches the full axis with a smaller turn (is faster). */
	CHECK(fabsf(gyro_full_scale_dps(GYRO_DEFAULT_GYRO_SPEED) - GYRO_FULL_SCALE_DPS) < 1e-4F,
		  "speed 5 is the full scale as documented (%.1f)", gyro_full_scale_dps(GYRO_DEFAULT_GYRO_SPEED));
	CHECK(fabsf(gyro_full_scale_dps(GYRO_SPEED_MAX) - GYRO_FULL_SCALE_DPS * 0.5F) < 1e-4F,
		  "speed 10 reaches full scale at half the turn (%.1f)", gyro_full_scale_dps(GYRO_SPEED_MAX));
	CHECK(fabsf(gyro_full_scale_dps(GYRO_SPEED_MIN) - GYRO_FULL_SCALE_DPS * 5.0F) < 1e-4F,
		  "speed 1 reaches full scale at five times the turn (%.1f)", gyro_full_scale_dps(GYRO_SPEED_MIN));
	/* a clamped speed is what the clamp says, not what was asked */
	CHECK(gyro_full_scale_dps(0) == gyro_full_scale_dps(GYRO_SPEED_MIN), "speed 0 asks for speed 1");
	CHECK(gyro_full_scale_dps(50) == gyro_full_scale_dps(GYRO_SPEED_MAX), "speed 50 asks for speed 10");

	/* At one fixed moderate rate the axis is proportional to the speed: twice
	 * the speed is twice the axis, a fifth of the speed is a fifth of the axis.
	 * 30 dps is well inside every speed's range (nothing saturates) and lands on
	 * exact whole units (4 / 20 / 40), so the (long) truncation cannot move it;
	 * one unit of slack is allowed anyway for float rounding. */
	{
		const long a1  = gyro_axis_from_rate(30.0F, GYRO_SPEED_MIN);
		const long a5  = gyro_axis_from_rate(30.0F, GYRO_DEFAULT_GYRO_SPEED);
		const long a10 = gyro_axis_from_rate(30.0F, GYRO_SPEED_MAX);
		CHECK(a5 == 20, "30 dps at speed 5 is a fifth of the full axis (%ld)", a5);
		CHECK((a10 - 2 * a5) <= 1 && (2 * a5 - a10) <= 1,
			  "twice the speed is twice the axis (30 dps: %ld vs 2*%ld)", a10, a5);
		CHECK((5 * a1 - a5) <= 1 && (a5 - 5 * a1) <= 1,
			  "a fifth of the speed is a fifth of the axis (30 dps: 5*%ld vs %ld)", a1, a5);
	}

	/* symmetric, in range and never slower at a higher speed */
	for (int s = GYRO_SPEED_MIN; s <= GYRO_SPEED_MAX; s++) {
		for (int dps = 0; dps <= 240; dps += 7) {
			const long pos = gyro_axis_from_rate((float)dps, s);
			const long neg = gyro_axis_from_rate(-(float)dps, s);
			CHECK(pos == -neg, "axis is symmetric (speed %d, %d dps: %ld / %ld)", s, dps, pos, neg);
			CHECK(pos >= 0 && pos <= 100, "axis stays inside the stick range (speed %d, %d dps: %ld)", s, dps, pos);
		}
	}
	/* a higher speed is never less responsive: at a fixed rate its axis is
	 * greater than or equal to a lower speed's (the axis grows with the speed) */
	for (int dps = 1; dps <= 240; dps += 11)
		for (int s = GYRO_SPEED_MIN; s < GYRO_SPEED_MAX; s++)
			CHECK(gyro_axis_from_rate((float)dps, s) <= gyro_axis_from_rate((float)dps, s + 1),
				  "a faster speed never turns less (%d dps, speed %d)", dps, s);
}

int main(void)
{
	trig_table_init();
	test_still_and_rest_learning();
	test_noise_floor();
	test_signs();
	test_same_way_as_the_stick();
	test_gravity_projection();
	test_dt_clamp();
	test_no_creep();
	test_speed_and_axis();
	if (failures) {
		printf("test_gyro_aim: %d failure(s)\n", failures);
		return 1;
	}
	printf("test_gyro_aim: all passed\n");
	return 0;
}
