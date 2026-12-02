#pragma once

/* look_pitch.h -- the 3DS "Invert Look Pitch" choice and where it applies
 *
 * Pure logic, no engine types, so it is host-testable
 * (tests/test_look_pitch.cpp). The 3DS controls overlay (controls_3ds.cpp)
 * owns the choice and saves it in controls.cfg as invert_look_pitch=0|1;
 * ReadJoystickInput (controls.cpp) asks joy_axis_negate whether to flip
 * each analog sample.
 *
 * The look stick's vertical sample reaches the engine on one axis,
 * AXIS_YAxis of the 3DS virtual stick, whichever physical stick is the look
 * stick (input_3ds.cpp; Swap Sticks only changes which stick feeds it).
 * Its action, SHIPACTION_RotateUp, pitches the ship, except in slide mode,
 * where DoShipAction spends the same axis on vertical translation. So the
 * choice replaces the axis's own inverted flag for that one axis outside
 * slide mode, and flips it once: never on top of the flag. Every other
 * axis, and this axis in slide mode, keeps the pilot's per-axis inverted
 * flag (title menu "configure joystick"), as before.
 *
 * Legacy is "no choice made": a controls.cfg written before the option
 * existed has no invert_look_pitch line, so the look pitch keeps following
 * the pilot's inverted flag and the overlay shows that effective direction
 * (a fresh pilot's flag is clear, so it reads Off). Off and On are
 * explicit and override the flag. PC has no such choice (always Legacy),
 * so mouse and joystick behaviour there is unchanged.
 */

#include <stdint.h>
#include <string.h>

enum class LookPitchInvert : int8_t {
	Legacy = -1,	/* no choice saved: follow the axis's inverted flag */
	Off = 0,
	On = 1,
};

/* Whether the look pitch is inverted, as the overlay shows it. */
constexpr bool look_pitch_inverted( LookPitchInvert pref, bool legacy_axis_inverted )
{
	return ( pref == LookPitchInvert::Legacy ) ? legacy_axis_inverted : ( pref == LookPitchInvert::On );
}

/* The explicit choice that shows the opposite of what is shown now (the
 * overlay's A on the row). */
constexpr LookPitchInvert look_pitch_toggled( LookPitchInvert pref, bool legacy_axis_inverted )
{
	return look_pitch_inverted( pref, legacy_axis_inverted ) ? LookPitchInvert::Off : LookPitchInvert::On;
}

/* Whether ReadJoystickInput negates an analog sample. axis_inverted is the
 * axis's own flag; look_pitch_axis is true only for the 3DS virtual stick's
 * AXIS_YAxis bound to SHIPACTION_RotateUp. */
constexpr bool joy_axis_negate( bool axis_inverted, bool look_pitch_axis, bool slide_mode, LookPitchInvert pref )
{
	if ( look_pitch_axis && !slide_mode && pref != LookPitchInvert::Legacy )
		return pref == LookPitchInvert::On;
	return axis_inverted;
}

/* Parse the value of an invert_look_pitch= line: exactly "0" is Off and
 * exactly "1" is On. Anything else is malformed: *pref is left as it was
 * (the earlier line's choice, else Legacy) and the result is false. */
inline bool look_pitch_parse( const char *val, LookPitchInvert *pref )
{
	if ( strcmp( val, "0" ) == 0 )
	{
		*pref = LookPitchInvert::Off;
		return true;
	}
	if ( strcmp( val, "1" ) == 0 )
	{
		*pref = LookPitchInvert::On;
		return true;
	}
	return false;
}
