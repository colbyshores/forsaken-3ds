/* test_stereo_style.cpp — host harness for the Deep / Classic 3D styles and
 * the 3D depth setting (issue #6).
 *
 * Tests rendering/stereo_style.h on its own: no engine state, no platform
 * calls. What matters here is that the two styles keep the relationship the
 * reference implementations have: Deep is Forsaken's shipped look (eye sep 30,
 * focal 750 at the slider's top and depth 10), Classic puts its zero plane at
 * half the focal distance with a separation that makes its far disparity
 * 1.5625x Deep's, and the depth setting scales the separation alone so the
 * zero plane does not move.
 *
 * The disparity figures are the ratio sep/focal, which is what stereo_adjust
 * turns into the off-axis frustum shift (offset = 0.5 * sep / focal).
 */
#include <stdio.h>
#include <string.h>
#include <math.h>

#include "rendering/stereo_style.h"

static int failures = 0;

#define CHECK(cond, ...) do { \
	if (!(cond)) { printf("FAIL: "); printf(__VA_ARGS__); \
		putchar('\n'); failures++; } \
} while (0)

/* float equality is exact where every operand is a binary fraction (30, 375,
 * 23.4375, 0.5, 1.5625) and a tolerance where a division by 750 is not. */
static int near_f( float got, float want, float tol )
{
	return fabsf( got - want ) <= tol;
}

static void test_depth_clamp( void )
{
	CHECK( stereo_depth_clamp( STEREO_DEPTH_DEFAULT ) == 10, "default depth is 10, got %d", stereo_depth_clamp( STEREO_DEPTH_DEFAULT ) );
	CHECK( STEREO_DEPTH_DEFAULT == STEREO_DEPTH_MAX, "the default depth is the top of the range" );

	CHECK( stereo_depth_clamp( 0 ) == 0, "0 clamps to 0" );
	CHECK( stereo_depth_clamp( 10 ) == 10, "10 clamps to 10" );
	CHECK( stereo_depth_clamp( -1 ) == STEREO_DEPTH_MIN, "below range -> %d, got %d", STEREO_DEPTH_MIN, stereo_depth_clamp( -1 ) );
	CHECK( stereo_depth_clamp( -1000 ) == STEREO_DEPTH_MIN, "far below range -> %d, got %d", STEREO_DEPTH_MIN, stereo_depth_clamp( -1000 ) );
	CHECK( stereo_depth_clamp( 11 ) == STEREO_DEPTH_MAX, "above range -> %d, got %d", STEREO_DEPTH_MAX, stereo_depth_clamp( 11 ) );
	CHECK( stereo_depth_clamp( 9999 ) == STEREO_DEPTH_MAX, "far above range -> %d, got %d", STEREO_DEPTH_MAX, stereo_depth_clamp( 9999 ) );

	/* Every legal value survives a clamp unchanged, so a config value that was
	 * written by the menu is never altered on the way back in. */
	for ( int d = STEREO_DEPTH_MIN; d <= STEREO_DEPTH_MAX; d++ )
		CHECK( stereo_depth_clamp( d ) == d, "roundtrip: %d -> %d", d, stereo_depth_clamp( d ) );
}

static void test_depth_factor( void )
{
	CHECK( near_f( stereo_depth_factor( 10 ), 1.0F, 1e-6F ), "full depth is factor 1, got %.6f", stereo_depth_factor( 10 ) );
	CHECK( near_f( stereo_depth_factor( 5 ), 0.5F, 1e-6F ), "half depth is factor 0.5, got %.6f", stereo_depth_factor( 5 ) );
	CHECK( near_f( stereo_depth_factor( 0 ), 0.0F, 0.0F ), "depth 0 is factor 0, got %.6f", stereo_depth_factor( 0 ) );
	CHECK( near_f( stereo_depth_factor( -5 ), 0.0F, 0.0F ), "clamped depth 0 is factor 0, got %.6f", stereo_depth_factor( -5 ) );
	CHECK( near_f( stereo_depth_factor( 50 ), 1.0F, 1e-6F ), "clamped full depth is factor 1, got %.6f", stereo_depth_factor( 50 ) );

	/* Linear in depth: each step is one tenth of full. */
	for ( int d = STEREO_DEPTH_MIN; d <= STEREO_DEPTH_MAX; d++ )
		CHECK( near_f( stereo_depth_factor( d ), (float)d / 10.0F, 1e-6F ), "factor(%d) = %d/10, got %.6f", d, d, stereo_depth_factor( d ) );
}

static void test_eye_sep_full_slider( void )
{
	/* The shipped look: Deep at the slider's top and depth 10 is exactly the
	 * eye separation the engine used before this setting existed. */
	CHECK( stereo_style_eye_sep( 1.0F, 10, false ) == STEREO_DEEP_EYE_SEP,
		"deep, slider 1, depth 10 = %.4f, got %.6f", STEREO_DEEP_EYE_SEP, stereo_style_eye_sep( 1.0F, 10, false ) );
	CHECK( stereo_style_eye_sep( 1.0F, 10, true ) == STEREO_CLASSIC_EYE_SEP,
		"classic, slider 1, depth 10 = %.4f, got %.6f", STEREO_CLASSIC_EYE_SEP, stereo_style_eye_sep( 1.0F, 10, true ) );
	CHECK( STEREO_DEEP_EYE_SEP == 30.0F, "deep eye sep is the shipped 30 units" );
	CHECK( STEREO_CLASSIC_EYE_SEP == 23.4375F, "classic eye sep is 23.4375 units" );
}

static void test_eye_sep_depth_scaling( void )
{
	const float deep = stereo_style_eye_sep( 1.0F, 10, false );
	const float classic = stereo_style_eye_sep( 1.0F, 10, true );

	/* Depth scales the separation linearly, in both styles. */
	CHECK( stereo_style_eye_sep( 1.0F, 5, false ) == deep * 0.5F, "deep depth 5 is half, got %.6f", stereo_style_eye_sep( 1.0F, 5, false ) );
	CHECK( stereo_style_eye_sep( 1.0F, 5, true ) == classic * 0.5F, "classic depth 5 is half, got %.6f", stereo_style_eye_sep( 1.0F, 5, true ) );
	CHECK( stereo_style_eye_sep( 1.0F, 0, false ) == 0.0F, "deep depth 0 is flat, got %.6f", stereo_style_eye_sep( 1.0F, 0, false ) );
	CHECK( stereo_style_eye_sep( 1.0F, 0, true ) == 0.0F, "classic depth 0 is flat, got %.6f", stereo_style_eye_sep( 1.0F, 0, true ) );

	for ( int d = STEREO_DEPTH_MIN; d <= STEREO_DEPTH_MAX; d++ ) {
		CHECK( near_f( stereo_style_eye_sep( 1.0F, d, false ), deep * (float)d / 10.0F, 1e-5F ),
			"deep scales linearly at depth %d: got %.6f want %.6f", d, stereo_style_eye_sep( 1.0F, d, false ), deep * (float)d / 10.0F );
		CHECK( near_f( stereo_style_eye_sep( 1.0F, d, true ), classic * (float)d / 10.0F, 1e-5F ),
			"classic scales linearly at depth %d: got %.6f want %.6f", d, stereo_style_eye_sep( 1.0F, d, true ), classic * (float)d / 10.0F );
	}

	/* Out-of-range depth is clamped, not wrapped or ignored. */
	CHECK( stereo_style_eye_sep( 1.0F, -3, false ) == 0.0F, "negative depth is flat, got %.6f", stereo_style_eye_sep( 1.0F, -3, false ) );
	CHECK( stereo_style_eye_sep( 1.0F, 40, false ) == deep, "over-range depth is full, got %.6f", stereo_style_eye_sep( 1.0F, 40, false ) );
}

static void test_eye_sep_slider( void )
{
	/* The 3D slider scales the separation the same way it always did, and a
	 * slider at zero means mono in either style. */
	CHECK( stereo_style_eye_sep( 0.0F, 10, false ) == 0.0F, "slider 0 -> deep flat, got %.6f", stereo_style_eye_sep( 0.0F, 10, false ) );
	CHECK( stereo_style_eye_sep( 0.0F, 10, true ) == 0.0F, "slider 0 -> classic flat, got %.6f", stereo_style_eye_sep( 0.0F, 10, true ) );
	CHECK( stereo_style_eye_sep( 0.0F, 0, true ) == 0.0F, "slider 0 and depth 0 -> flat, got %.6f", stereo_style_eye_sep( 0.0F, 0, true ) );
	CHECK( stereo_style_eye_sep( -1.0F, 10, false ) == 0.0F, "negative slider -> flat, got %.6f", stereo_style_eye_sep( -1.0F, 10, false ) );
	CHECK( stereo_style_eye_sep( -0.5F, 7, true ) == 0.0F, "negative slider at mid depth -> flat, got %.6f", stereo_style_eye_sep( -0.5F, 7, true ) );

	/* Half the slider is half the separation, in both styles. */
	CHECK( near_f( stereo_style_eye_sep( 0.5F, 10, false ), STEREO_DEEP_EYE_SEP * 0.5F, 1e-6F ),
		"half slider deep, got %.6f", stereo_style_eye_sep( 0.5F, 10, false ) );
	CHECK( near_f( stereo_style_eye_sep( 0.5F, 10, true ), STEREO_CLASSIC_EYE_SEP * 0.5F, 1e-6F ),
		"half slider classic, got %.6f", stereo_style_eye_sep( 0.5F, 10, true ) );

	/* Slider and depth are independent: half of each is a quarter of full. */
	CHECK( near_f( stereo_style_eye_sep( 0.5F, 5, false ), STEREO_DEEP_EYE_SEP * 0.25F, 1e-6F ),
		"half slider, half depth deep, got %.6f", stereo_style_eye_sep( 0.5F, 5, false ) );
}

static void test_effective_focal( void )
{
	const float base = 750.0F;	/* config StereoFocalDist's default */

	CHECK( stereo_style_focal( base, false ) == base, "deep focal is the base, got %.4f", stereo_style_focal( base, false ) );
	CHECK( stereo_style_focal( base, true ) == base * 0.5F, "classic focal is half the base, got %.4f", stereo_style_focal( base, true ) );
	CHECK( stereo_style_focal( base, true ) == 375.0F, "classic focal at the default base is 375, got %.4f", stereo_style_focal( base, true ) );

	/* The zero-plane relationship the styles are defined by, for any base:
	 * Classic converges at half the distance Deep does. */
	for ( int i = 1; i <= 8; i++ ) {
		const float b = (float)i * 250.0F;
		CHECK( stereo_style_focal( b, true ) == stereo_style_focal( b, false ) * 0.5F,
			"base %.0f: classic focal = deep focal / 2, got %.4f vs %.4f", b, stereo_style_focal( b, true ), stereo_style_focal( b, false ) );
	}

	/* A base of 0 stays 0 rather than becoming something else. */
	CHECK( stereo_style_focal( 0.0F, true ) == 0.0F, "zero base stays zero" );
}

static void test_far_disparity_ratio( void )
{
	const float base = 750.0F;
	const float sep_deep    = stereo_style_eye_sep( 1.0F, STEREO_DEPTH_DEFAULT, false );
	const float sep_classic = stereo_style_eye_sep( 1.0F, STEREO_DEPTH_DEFAULT, true );
	const float focal_deep    = stereo_style_focal( base, false );
	const float focal_classic = stereo_style_focal( base, true );

	const float disp_deep    = sep_deep / focal_deep;
	const float disp_classic = sep_classic / focal_classic;
	const float ratio        = disp_classic / disp_deep;

	/* The number the styles are specified by: Classic's far disparity is
	 * 1.5625x Deep's, i.e. 2 / 0.64 * ... as n2o's DEEP_GLASS over
	 * DEEP_PARALLAX works out (2 / 1.28). */
	CHECK( near_f( ratio, 1.5625F, 1e-5F ), "classic/deep far disparity = 1.5625, got %.8f", ratio );
	CHECK( near_f( disp_deep, 0.04F, 1e-6F ), "deep far disparity = 30/750 = 0.04, got %.8f", disp_deep );
	CHECK( disp_classic == 0.0625F, "classic far disparity = 23.4375/375 = 0.0625 exactly, got %.8f", disp_classic );

	/* The ratio is a property of the styles, not of the depth or the slider:
	 * scaling the separation scales both styles together. */
	for ( int d = 1; d <= STEREO_DEPTH_MAX; d++ ) {
		const float r = ( stereo_style_eye_sep( 1.0F, d, true ) / focal_classic )
		              / ( stereo_style_eye_sep( 1.0F, d, false ) / focal_deep );
		CHECK( near_f( r, 1.5625F, 1e-5F ), "ratio holds at depth %d, got %.8f", d, r );
	}
	for ( float s = 0.1F; s < 1.0F; s += 0.1F ) {
		const float r = ( stereo_style_eye_sep( s, STEREO_DEPTH_DEFAULT, true ) / focal_classic )
		              / ( stereo_style_eye_sep( s, STEREO_DEPTH_DEFAULT, false ) / focal_deep );
		CHECK( near_f( r, 1.5625F, 1e-4F ), "ratio holds at slider %.1f, got %.8f", s, r );
	}

	/* And it does not depend on the configured base focal: halving the focal
	 * halves both styles' focal, so the ratio is unchanged. */
	const float half_base = base * 0.5F;
	const float r2 = ( sep_classic / stereo_style_focal( half_base, true ) )
	               / ( sep_deep / stereo_style_focal( half_base, false ) );
	CHECK( near_f( r2, 1.5625F, 1e-5F ), "ratio holds at base %.0f, got %.8f", half_base, r2 );
}

static void test_zero_plane_is_style_only( void )
{
	/* Depth must not move the zero plane: focal depends on the style alone,
	 * so lowering depth slides the picture flat without drifting the screen
	 * surface through the world. */
	const float base = 750.0F;
	for ( int d = STEREO_DEPTH_MIN; d <= STEREO_DEPTH_MAX; d++ ) {
		CHECK( stereo_style_focal( base, false ) == base, "deep focal fixed at depth %d", d );
		CHECK( stereo_style_focal( base, true ) == 375.0F, "classic focal fixed at depth %d", d );
	}
}

static void test_names_and_defaults( void )
{
	CHECK( STEREO_DEEP_DEFAULT == true, "the default style is Deep" );
	CHECK( STEREO_DEPTH_DEFAULT == 10, "the default depth is full" );
	CHECK( STEREO_DEPTH_MIN == 0, "the depth range starts at 0" );
	CHECK( STEREO_DEPTH_MAX == 10, "the depth range ends at 10" );
	CHECK( STEREO_CLASSIC_FOCAL_SCALE == 0.5F, "classic focal scale is one half" );

	/* The menu shows these words; the old in-game menu draws its own capitals,
	 * so keep the strings short and stable. */
	CHECK( strcmp( stereo_style_name( false ), "deep" ) == 0, "style name for deep is \"deep\", got \"%s\"", stereo_style_name( false ) );
	CHECK( strcmp( stereo_style_name( true ), "classic" ) == 0, "style name for classic is \"classic\", got \"%s\"", stereo_style_name( true ) );

	/* The default settings are Deep at full depth, which reproduces the
	 * shipped picture exactly: sep 30, focal 750. */
	CHECK( stereo_style_eye_sep( 1.0F, STEREO_DEPTH_DEFAULT, !STEREO_DEEP_DEFAULT ) == 30.0F,
		"defaults give the shipped eye sep, got %.6f", stereo_style_eye_sep( 1.0F, STEREO_DEPTH_DEFAULT, !STEREO_DEEP_DEFAULT ) );
	CHECK( stereo_style_focal( 750.0F, !STEREO_DEEP_DEFAULT ) == 750.0F,
		"defaults give the shipped focal, got %.6f", stereo_style_focal( 750.0F, !STEREO_DEEP_DEFAULT ) );
}

int main( void )
{
	test_depth_clamp();
	test_depth_factor();
	test_eye_sep_full_slider();
	test_eye_sep_depth_scaling();
	test_eye_sep_slider();
	test_effective_focal();
	test_far_disparity_ratio();
	test_zero_plane_is_style_only();
	test_names_and_defaults();

	if ( failures ) {
		printf( "test_stereo_style: %d FAILURE(S)\n", failures );
		return 1;
	}
	printf( "test_stereo_style: ok\n" );
	return 0;
}
