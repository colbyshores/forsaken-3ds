/*
 * stereo_style.h — the "Deep" / "Classic" stereoscopic 3D styles and the 3D
 * depth setting, as pure arithmetic (issue #6).
 *
 * No engine includes and no platform calls: the same numbers are used by the
 * 3DS slider drives (game/oct2.cpp for gameplay, ui/title.cpp for the
 * front-end) and by the host test (tests/test_stereo_style.cpp), so the style
 * maths can be checked without a console.
 *
 * Semantics follow colbyshores/n2o-remastered (n2o_core/src/game/view.c:
 * DEEP_GLASS 2.0, DEEP_PARALLAX 0.64; n2o_core/src/app.c: depth/5 -> a
 * parallax factor) and the owner's Turok port (port/fast3d/gfx_citro3d.cpp:
 * "3d style classic", "3d depth max", with the title and cutscenes always
 * classic). This engine drives stereo with an off-axis frustum shift instead
 * of a clip-space shear (stereo_adjust in game/oct2.cpp), so the styles are
 * expressed through the two numbers that path already takes:
 *
 *   eye separation  — how far apart the two cameras are, and
 *   focal distance  — the depth the screen surface sits at (the zero plane).
 *
 * Forsaken's shipped look at the 3D slider all the way up is eye sep 30 with
 * focal 750 (config StereoFocalDist). That is Deep at depth 10, so Deep keeps
 * today's picture exactly. Classic puts the zero plane at half that distance
 * and pulls the separation to 23.4375, which makes the far disparity
 * (sep/focal) 1.5625x Deep's: (23.4375/375)/(30/750). Only what is nearer
 * than the zero plane stands in front of the screen, so Classic keeps more of the
 * world behind it, deeper than Deep does, and what still stands out does so by
 * less. The front-end always uses it.
 *
 * The depth setting scales the separation only. The focal distance is
 * untouched, so the zero plane stays where the style put it and lowering depth
 * slides the picture flat towards the screen surface without moving it. Depth
 * 0 means flat: the callers must render mono, not stereo with a zero
 * separation.
 */

#ifndef RENDERING_STEREO_STYLE_H
#define RENDERING_STEREO_STYLE_H

/* The 3D depth setting is a whole-number row in the 3DS Visual Settings menu,
   0 (flat) through 10 (full, the shipped look). */
constexpr int STEREO_DEPTH_MIN     = 0;
constexpr int STEREO_DEPTH_MAX     = 10;
constexpr int STEREO_DEPTH_DEFAULT = 10;

/* Deep is the default style, so an install with no keys written yet keeps the
   picture it had before this setting existed. */
constexpr bool STEREO_DEEP_DEFAULT = true;

/* Eye separation, in world units, with the 3D slider all the way up and the
   depth at full. Deep's 30 is the value the engine has always used. */
constexpr float STEREO_DEEP_EYE_SEP     = 30.0F;
constexpr float STEREO_CLASSIC_EYE_SEP  = 23.4375F;

/* Classic's zero plane sits at half the base focal distance. */
constexpr float STEREO_CLASSIC_FOCAL_SCALE = 0.5F;

/* The depth setting as a legal menu value: outside the range, the nearer end. */
inline int stereo_depth_clamp( int depth )
{
	if ( depth < STEREO_DEPTH_MIN )
		return STEREO_DEPTH_MIN;
	if ( depth > STEREO_DEPTH_MAX )
		return STEREO_DEPTH_MAX;
	return depth;
}

/* The depth setting as the fraction of full separation it asks for. */
inline float stereo_depth_factor( int depth )
{
	return (float)stereo_depth_clamp( depth ) / (float)STEREO_DEPTH_MAX;
}

/* The word the menu shows for a style. */
inline const char *stereo_style_name( bool classic )
{
	return classic ? "classic" : "deep";
}

/* The eye separation for one frame: the style's full separation, scaled by the
   depth setting, scaled by the 3D slider. A slider at or below zero (the
   slider is physically down, or the platform call failed) means mono, and so
   does depth 0; both give 0 so the caller can test for it in one comparison.
   Straight-line arithmetic — no loop, no libm, no double. */
inline float stereo_style_eye_sep( float slider, int depth, bool classic )
{
	const float style_sep = classic ? STEREO_CLASSIC_EYE_SEP : STEREO_DEEP_EYE_SEP;

	if ( slider <= 0.0F )
		return 0.0F;

	return slider * style_sep * stereo_depth_factor( depth );
}

/* The focal distance a style actually uses, from the configured base
   (render_info.stereo_focal_dist, config StereoFocalDist). The base stays in
   the config and in render_info — SetGamePrefs writes that field back out, so
   every caller derives the effective value here instead of overwriting it. */
inline float stereo_style_focal( float base_focal, bool classic )
{
	return base_focal * ( classic ? STEREO_CLASSIC_FOCAL_SCALE : 1.0F );
}

#endif /* RENDERING_STEREO_STYLE_H */
