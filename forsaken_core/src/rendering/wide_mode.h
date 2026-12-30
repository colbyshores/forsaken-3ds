/*
 * wide_mode.h — when the 3DS top screen should be in 800px (wide) mode, and
 * whether a frame is stereoscopic, as pure arithmetic (issue #8).
 *
 * No engine includes and no platform calls, so the same two decisions can be
 * driven from the console (platform_update_top_screen in platform_3ds/
 * main_3ds.cpp) and checked on a host (tests/test_wide_mode.cpp) without a
 * console.
 *
 * Wide mode and stereoscopic 3D are mutually exclusive on the panel: the 800px
 * mode uses the same display-transfer path the second eye uses, so a frame is
 * wide or stereo, never both. The player's "800px Mode" switch therefore only
 * takes effect with the 3D slider physically down, and raising the slider gives
 * stereo back. That makes the 3D slider the mode selector, which is what the
 * hardware suggests: the slider is a control the player is already used to
 * pulling, and it is the one thing that says "I want the 3D picture now".
 *
 * The two thresholds are deliberately different, and the gap between them is
 * the point. The slider is an analogue potentiometer: a value read near a single
 * threshold jitters across it between frames, and every crossing rebuilds the
 * top-screen render targets. Entering wide at slider <= WIDE_ENTER_SLIDER and
 * leaving it at slider >= WIDE_EXIT_SLIDER means a value parked strictly inside
 * the gap keeps whatever mode it is already in, so the targets are rebuilt on a
 * real change of mind and not on contact noise. Both ends are inclusive, which
 * is what makes the band the OPEN interval between the two thresholds: the two
 * thresholds themselves each belong to the mode they name.
 *
 * Straight-line arithmetic only: no loops, no float comparison used as a loop
 * condition, no double (AGENTS.md 3b).
 */

#ifndef RENDERING_WIDE_MODE_H
#define RENDERING_WIDE_MODE_H

/* Slider at or below this starts wide mode (the slider is effectively down). */
constexpr float WIDE_ENTER_SLIDER = 0.02F;

/* Slider at or above this ends wide mode. Strictly between the two thresholds
   the current state is kept — that gap is the hysteresis band, and it is open at
   both ends: a slider sitting exactly on WIDE_EXIT_SLIDER has left wide mode. */
constexpr float WIDE_EXIT_SLIDER = 0.05F;

/* The wide-mode decision for one frame.

   currently_wide is the state the top screen is in, not the state that was last
   asked for, so a switch the hardware refused does not latch.

   Disabled or unsupported always gives false, immediately and whatever the
   slider says: an Old 2DS cannot do wide mode, and a player who turns the
   option off must get the old behaviour back at once.

   Otherwise the hysteresis band decides, and both of its ends are inclusive:
   from not-wide, wide starts at or below WIDE_ENTER_SLIDER (the slider resting
   at zero is the common case); from wide, it ends at or above WIDE_EXIT_SLIDER,
   i.e. wide holds only while the slider stays strictly below WIDE_EXIT_SLIDER.
   A slider parked strictly inside the band therefore changes nothing, and one
   sitting exactly on either threshold takes the mode that threshold names. */
inline bool wide_mode_next( bool currently_wide, bool enabled, bool supported, float slider )
{
	if ( !enabled || !supported )
		return false;

	if ( currently_wide )
		return slider < WIDE_EXIT_SLIDER;

	return slider <= WIDE_ENTER_SLIDER;
}

/* Whether a frame renders two eyes.

   Never in wide mode — the two modes share the panel path. Otherwise stereo
   needs the slider up AND a non-zero depth: depth 0 is the player's "flat"
   choice, and stereo with a zero separation would cost the second eye pass for
   nothing (see rendering/stereo_style.h). */
inline bool wide_mode_stereo( bool wide_active, float slider, int stereo_depth )
{
	if ( wide_active )
		return false;

	return slider > 0.0F && stereo_depth > 0;
}

#endif /* RENDERING_WIDE_MODE_H */
