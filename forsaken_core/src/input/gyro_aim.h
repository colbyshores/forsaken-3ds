#pragma once

/* gyro_aim.h -- the 3DS gyroscope, turned into a turn of the view
 *
 * Pure logic: no engine types and no libctru, so it is host-testable
 * (tests/test_gyro_aim.cpp). input_3ds.cpp owns the sensors and feeds this
 * one poll at a time — the angular rate in degrees a second, the accelerometer
 * in whatever unit HID reports it, and the time since the last poll. The
 * controls overlay (controls_3ds.cpp) owns the two settings the overlay calls
 * Gyro Aiming and Gyro Speed (1..10, GYRO_DEFAULT_GYRO_SPEED).
 *
 * The HID module's axes, the same for both sensors, in the order they lie in
 * its memory: [0] to the left along the D-pad, [1] out of the screen, [2] up
 * along the D-pad; turns by the right-hand rule. (libctru's angularRate names
 * its three fields x, z, y, so the caller feeds { r.x, r.z, r.y }.) Measured
 * on consoles: a turn to the right reads negative on [1] and [2] and a tilt up
 * reads negative on [0], which is why both answers negate.
 *
 * A console lying still does not read zero, and how far off it reads differs a
 * lot: a New 3DS about a degree a second, an Old 3DS 3.7 on its tilt axis
 * (measured 2026-12-30). rest[] holds that offset. gyro_learn_offset learns it,
 * whatever its size, as the mean of a while that was steady enough. What is
 * left (that mean was a little off, the sensor has warmed up) is followed over
 * GYRO_SETTLE seconds while the reading is within GYRO_STILL of rest[]. The
 * follow alone would never reach an offset beyond GYRO_STILL, and the view
 * would turn by itself for good.
 * GYRO_NOISE then swallows what is left of the wobble: an answer is exactly 0
 * until the turn is past it, and past it the answer is what is left over.
 *
 * The console's sideways turn is a yaw about the world vertical however far
 * back the player leans; the accelerometer says how much of that vertical is
 * the screen's own axis ([1]) and how much the D-pad's ([2]).
 *
 * Both answers are RATES, degrees a second, not an accumulated turn: the
 * engine's look actions take "how hard", so gyro_look_from_rate turns a rate
 * into a fraction of the ship's full turn rate and ReadJoystickInput
 * (input/controls.cpp) adds it to the look stick's amount, after the stick's
 * sensitivity and fine curve. It does not go through the stick's whole-number
 * +-100 axis: rounding there dropped slow turns, and the fine curve squared
 * what was left. dt only drives the rest learning; a long dt (a suspend, a level load)
 * is clamped so it can jump neither the rest reading nor the view.
 *
 * Menu suppression belongs to the caller: this header always answers, and
 * input_3ds.cpp spends the answer only while no menu owns the view.
 */

#include <math.h>

constexpr float GYRO_STILL  = 2.5F;	/* degrees a second round the rest reading: the console lies still */
constexpr float GYRO_NOISE  = 1.0F;	/* under this it is no turn */
constexpr float GYRO_SETTLE = 20.0F;	/* seconds over which the rest reading is followed: slow enough to leave slow aiming alone */
constexpr float GYRO_SETTLE_UNLEARNED = 2.0F;	/* the same before an offset is learned: in the hands this follow is all there is */

/* What counts as a steady while, for an offset of any size (gyro_learn_offset): all three axes keep
 * within this many degrees a second, highest to lowest, for this many seconds. */
constexpr float GYRO_LAID_DOWN      = 1.0F;	/* while aiming: steadier than a hand can hold or turn a console */
constexpr float GYRO_LAID_DOWN_SECS = 2.0F;
constexpr float GYRO_HELD           = 5.0F;	/* while a menu is up, where nobody aims: held in the hands */
constexpr float GYRO_HELD_SECS      = 1.0F;
constexpr float GYRO_AGREE          = 1.0F;	/* two whiles agree when their means are this near on every axis */
constexpr int   GYRO_AGREE_FIRST    = 2;	/* held in the hands: whiles running that must agree to learn an offset */
constexpr int   GYRO_AGREE_CHANGE   = 10;	/* and to change one already learned */
constexpr float GYRO_OFFSET_MAX     = 8.0F;	/* further off than this is taken for a turn, not for an offset */

/* The overlay's Gyro Speed: 1 is the slowest, 10 the fastest. */
constexpr int GYRO_SPEED_MIN = 1;
constexpr int GYRO_SPEED_MAX = 10;
constexpr int GYRO_DEFAULT_GYRO_SPEED = 5;

/* The console turn rate that reaches the ship's full turn rate at the default
 * speed 5 -- about the fastest comfortable turn of a console held at arm's
 * length. A higher Gyro Speed gets there with a SMALLER turn, so the full scale
 * is inversely proportional to the speed: speed 10 needs half the turn (75 dps,
 * twice as responsive) and speed 1 needs five times it (750 dps, five times
 * finer). Below the full scale the answer is proportional to the turn. */
constexpr float GYRO_FULL_SCALE_DPS = 150.0F;

struct GyroAimState {
	float rest[3] = { 0.0F, 0.0F, 0.0F };	/* what the sensor reads at rest; 0 until learned */

	/* the steady while so far (gyro_learn_offset); secs 0 = none has begun */
	float low[3]  = { 0.0F, 0.0F, 0.0F };
	float high[3] = { 0.0F, 0.0F, 0.0F };
	float sum[3]  = { 0.0F, 0.0F, 0.0F };
	float secs    = 0.0F;
	int   polls   = 0;

	float first[3] = { 0.0F, 0.0F, 0.0F };	/* mean of the first while of the running agreement */
	int   agree   = 0;						/* whiles running that agreed with it, itself included */
	bool  learned = false;
};

/* What is left of a rate once the noise floor has had its share. */
inline float gyro_past_noise( float dps )
{
	if ( dps > GYRO_NOISE )  return dps - GYRO_NOISE;
	if ( dps < -GYRO_NOISE ) return dps + GYRO_NOISE;
	return 0.0F;
}

/* Whether one axis reads still: within GYRO_STILL of the rest reading. */
inline bool gyro_is_still( float v )
{
	return fabsf( v ) <= GYRO_STILL;
}

/* Learns a rest offset of any size, from a while in which the reading hardly
 * changed. How little it may change depends on `aiming`. In a menu nobody aims,
 * so a console held in the hands will do -- but it may be on its way up or down
 * as the menu closes, and a slow swing is as steady as rest. So several whiles
 * running have to agree, and more of them to change what is learned already: the
 * offset stays the same, a swing ends. In play only a console that has been laid
 * down is steady enough: a hand trembles by more than GYRO_LAID_DOWN however
 * slowly it turns, so slow aiming is never taken for the offset. */
inline void gyro_learn_offset( GyroAimState *g, const float rate_dps[3], float dt, bool aiming )
{
	const float band = aiming ? GYRO_LAID_DOWN : GYRO_HELD;
	const float secs = aiming ? GYRO_LAID_DOWN_SECS : GYRO_HELD_SECS;
	const int   need = aiming ? 1 : g->learned ? GYRO_AGREE_CHANGE : GYRO_AGREE_FIRST;
	bool steady = true;
	bool offset = true;

	if ( dt > 0.1F )	/* a suspend or a long load: nobody saw what the console did */
		g->secs = 0.0F;

	for ( int i = 0; i < 3; i++ ) {
		const float r = rate_dps[i];
		if ( g->secs <= 0.0F || r < g->low[i] )  g->low[i]  = r;
		if ( g->secs <= 0.0F || r > g->high[i] ) g->high[i] = r;
		if ( g->high[i] - g->low[i] > band )     steady = false;
		if ( fabsf( r ) > GYRO_OFFSET_MAX )      offset = false;
	}

	if ( !offset ) {
		g->secs = 0.0F;
		return;
	}

	if ( !steady || g->secs <= 0.0F ) {	/* the while begins with this reading */
		for ( int i = 0; i < 3; i++ )
			g->low[i] = g->high[i] = g->sum[i] = rate_dps[i];
		g->polls = 1;
		g->secs  = dt > 0.1F ? 0.1F : dt;
		return;
	}

	for ( int i = 0; i < 3; i++ )
		g->sum[i] += rate_dps[i];
	g->polls++;
	g->secs += dt;

	if ( g->secs >= secs ) {
		const float share = 1.0F / (float)g->polls;
		bool same = g->agree > 0;
		for ( int i = 0; i < 3; i++ ) {
			const float mean = g->sum[i] * share;
			if ( fabsf( mean - g->first[i] ) > GYRO_AGREE ) same = false;
		}
		if ( !same )	/* every while is held to the first one, so a swing that builds up slowly does not agree */
			for ( int i = 0; i < 3; i++ )
				g->first[i] = g->sum[i] * share;
		g->agree = same ? g->agree + 1 : 1;
		if ( g->agree >= need ) {
			for ( int i = 0; i < 3; i++ )
				g->rest[i] = g->sum[i] * share;
			g->learned = true;
		}
		g->secs = 0.0F;
	}
}

/* One poll. `rate_dps` in degrees a second in the HID memory order ([0] left
 * along the D-pad, [1] out of the screen, [2] up along the D-pad), `accel` in
 * any unit (only its direction is used), `dt` in seconds, `aiming` whether the
 * answer steers (false in a menu; see gyro_learn_offset). *yaw_right_dps and
 * *pitch_up_dps: how fast the view turns, degrees a second, positive to the
 * right and up. */
inline void gyro_aim_rates( GyroAimState *g, const float rate_dps[3], const float accel[3], float dt,
							bool aiming, float *yaw_right_dps, float *pitch_up_dps )
{
	const float settle = dt > 0.1F ? 0.1F : dt;	/* a suspend or a long load is no turn */

	gyro_learn_offset( g, rate_dps, dt, aiming );

	const float v0 = rate_dps[0] - g->rest[0];
	const float v1 = rate_dps[1] - g->rest[1];
	const float v2 = rate_dps[2] - g->rest[2];
	float n = fabsf( accel[1] );
	float u = fabsf( accel[2] );
	float len = n * n + u * u;

	*yaw_right_dps = 0.0F;
	*pitch_up_dps  = 0.0F;

	/* Only a still console teaches the rest reading, and only slowly: a turn
	 * must not be learned as rest. */
	if ( gyro_is_still( v0 ) && gyro_is_still( v1 ) && gyro_is_still( v2 ) ) {
		const float follow = settle * ( 1.0F / ( g->learned ? GYRO_SETTLE : GYRO_SETTLE_UNLEARNED ) );
		g->rest[0] += v0 * follow;
		g->rest[1] += v1 * follow;
		g->rest[2] += v2 * follow;
	}

	/* How much of the world vertical each sideways axis carries. With no
	 * accelerometer (it failed to enable, or the console reports none) split
	 * it evenly, as if the console were held 45 degrees back: the view still
	 * turns, just not exactly round the world vertical at either end of the
	 * lean. */
	if ( len > 0.0F ) {
		len = 1.0F / sqrtf( len );
		n *= len;
		u *= len;
	} else {
		n = 0.7071F;
		u = 0.7071F;
	}

	*yaw_right_dps = -gyro_past_noise( v1 * n + v2 * u );
	*pitch_up_dps  = -gyro_past_noise( v0 );
}

/* The overlay's Gyro Speed, kept inside its row's range (a damaged setting
 * included, so the row and the input poll can never disagree). */
constexpr int gyro_speed_clamp( int speed )
{
	if ( speed < GYRO_SPEED_MIN ) return GYRO_SPEED_MIN;
	if ( speed > GYRO_SPEED_MAX ) return GYRO_SPEED_MAX;
	return speed;
}

/* The turn rate, degrees a second, that reaches the full turn at `speed`.
 * Inversely proportional to the speed: a faster setting needs a smaller turn
 * to reach the full turn (speed 5 = 150 dps, speed 10 = 75 dps, speed 1 =
 * 750 dps), so a higher speed is a faster, more responsive view. */
inline float gyro_full_scale_dps( int speed )
{
	return GYRO_FULL_SCALE_DPS * ( (float)GYRO_DEFAULT_GYRO_SPEED / (float)gyro_speed_clamp( speed ) );
}

/* The pitch rate as the engine's look-pitch axis counts it. That axis is
 * NEGATIVE to look up: input_3ds.cpp feeds it -dy of the look stick, and
 * SHIPACTION_RotateUp adds it to Angle.x, where a positive angle is nose down.
 * Yaw needs no such step, both are positive to the right. */
constexpr float gyro_engine_pitch( float pitch_up_dps )
{
	return -pitch_up_dps;
}

/* One poll's rate -> a fraction of the ship's full turn rate, -1..1. A turn
 * past the noise floor always answers, however slow. */
inline float gyro_look_from_rate( float dps, int speed )
{
	const float look = dps / gyro_full_scale_dps( speed );
	if ( look >  1.0F ) return  1.0F;
	if ( look < -1.0F ) return -1.0F;
	return look;
}

/* One axis's amount for DoShipAction: the stick's own response (sensitivity,
 * then the optional fine curve, which squares it) plus the gyro's share. */
inline float gyro_plus_stick( float stick, float sensitivity, bool fine, float gyro )
{
	float amount = stick * sensitivity;
	if ( fine )
		amount *= fabsf( amount );
	return amount + gyro;
}
