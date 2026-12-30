/* test_wide_mode.cpp — host harness for the 800px wide-mode policy (issue #8).
 *
 * Tests rendering/wide_mode.h on its own: no engine state, no platform calls.
 * What matters here is that the two decisions the 3DS makes every frame are
 * decided by policy the host can see:
 *
 *   wide mode is entered only with the option on, on hardware that can do it,
 *   and with the 3D slider effectively down; and
 *   the two thresholds are far enough apart that a slider parked between them
 *   never flips the mode, so the top-screen render targets are rebuilt on a
 *   real change and not on contact noise.
 *
 * The stereo predicate is here too because it is the other half of the same
 * frame decision: wide and stereo are mutually exclusive, and depth 0 means
 * flat rather than a stereo pass with no separation.
 */
#include <stdio.h>

#include "rendering/wide_mode.h"

static int failures = 0;

#define CHECK(cond, ...) do { \
	if (!(cond)) { printf("FAIL: "); printf(__VA_ARGS__); \
		putchar('\n'); failures++; } \
} while (0)

/* Drive wide_mode_next over a sequence of slider samples, starting from
 * not-wide, and return the number of times the state changed. */
static int transitions_over( const float *samples, int count, bool enabled, bool supported )
{
	bool wide = false;
	int changes = 0;

	for ( int i = 0; i < count; i++ ) {
		const bool next = wide_mode_next( wide, enabled, supported, samples[i] );
		if ( next != wide ) {
			wide = next;
			changes++;
		}
	}
	return changes;
}

static void test_thresholds_are_ordered( void )
{
	CHECK( WIDE_ENTER_SLIDER > 0.0F, "the enter threshold is above the slider's rest position" );
	CHECK( WIDE_ENTER_SLIDER < WIDE_EXIT_SLIDER, "the enter threshold is below the exit threshold, so there is a band" );
	CHECK( WIDE_EXIT_SLIDER < 0.5F, "both thresholds are near the bottom of the slider, where the mode is meant to start" );
}

static void test_never_wide_when_off_or_unsupported( void )
{
	/* Option off: the pre-issue-#8 behaviour, whatever the slider does. */
	CHECK( wide_mode_next( false, false, true, 0.0F ) == false, "option off, slider down -> not wide" );
	CHECK( wide_mode_next( true,  false, true, 0.0F ) == false, "option off leaves wide at once, even from wide" );
	CHECK( wide_mode_next( true,  false, true, 0.01F ) == false, "option off leaves wide inside the band" );

	/* Unsupported hardware (Old 2DS): never wide, and a wide state that was
	 * somehow left on is dropped immediately. */
	CHECK( wide_mode_next( false, true, false, 0.0F ) == false, "unsupported -> not wide" );
	CHECK( wide_mode_next( true,  true, false, 0.0F ) == false, "unsupported leaves wide at once" );
	CHECK( wide_mode_next( true,  false, false, 0.0F ) == false, "off and unsupported -> not wide" );

	/* No slider value, however low, gets past a disabled or unsupported gate. */
	const float low[] = { 0.0F, 0.001F, 0.01F, 0.02F };
	for ( int i = 0; i < 4; i++ ) {
		CHECK( wide_mode_next( false, false, true, low[i] ) == false, "off never wide at slider %.3f", low[i] );
		CHECK( wide_mode_next( false, true, false, low[i] ) == false, "unsupported never wide at slider %.3f", low[i] );
	}
}

static void test_enter( void )
{
	/* The slider fully down is the normal way in. */
	CHECK( wide_mode_next( false, true, true, 0.0F ) == true, "slider 0.00 enters wide" );
	CHECK( wide_mode_next( false, true, true, 0.01F ) == true, "slider 0.01 enters wide" );
	CHECK( wide_mode_next( false, true, true, WIDE_ENTER_SLIDER ) == true, "slider exactly at the enter threshold enters wide" );

	/* Anything above the enter threshold does not, from a not-wide start. */
	CHECK( wide_mode_next( false, true, true, 0.03F ) == false, "slider 0.03 does not enter wide from not-wide" );
	CHECK( wide_mode_next( false, true, true, WIDE_EXIT_SLIDER ) == false, "slider at the exit threshold does not enter wide from not-wide" );
	CHECK( wide_mode_next( false, true, true, 0.5F ) == false, "slider half up does not enter wide" );
	CHECK( wide_mode_next( false, true, true, 1.0F ) == false, "slider fully up does not enter wide" );

	/* A negative read (no slider state available) counts as down. */
	CHECK( wide_mode_next( false, true, true, -1.0F ) == true, "a negative slider read enters wide" );
}

static void test_hold_inside_the_band( void )
{
	/* Once wide, the band is where the state does not move. */
	CHECK( wide_mode_next( true, true, true, 0.03F ) == true, "slider 0.03 stays wide once active" );
	CHECK( wide_mode_next( true, true, true, 0.04F ) == true, "slider 0.04 stays wide once active" );
	CHECK( wide_mode_next( true, true, true, WIDE_ENTER_SLIDER ) == true, "slider at the enter threshold stays wide" );
	/* The exit is inclusive: a slider sitting exactly on WIDE_EXIT_SLIDER has
	 * already left wide mode, so the band that holds state is open at both ends
	 * (see the threshold comments in rendering/wide_mode.h). */
	CHECK( wide_mode_next( true, true, true, WIDE_EXIT_SLIDER ) == false, "slider exactly at the exit threshold ends wide mode" );

	/* The same value decides differently from each side — that is the
	 * hysteresis, stated as a pair of facts rather than a hidden latch. */
	CHECK( wide_mode_next( false, true, true, 0.04F ) == false, "0.04 from not-wide stays not-wide" );
	CHECK( wide_mode_next( true,  true, true, 0.04F ) == true,  "0.04 from wide stays wide" );
}

static void test_exit( void )
{
	CHECK( wide_mode_next( true, true, true, 0.06F ) == false, "slider 0.06 leaves wide" );
	CHECK( wide_mode_next( true, true, true, 0.1F ) == false, "slider 0.10 leaves wide" );
	CHECK( wide_mode_next( true, true, true, 1.0F ) == false, "slider fully up leaves wide" );
}

static void test_no_chatter( void )
{
	/* A slider resting inside the band, sampled every frame for a while, must
	 * not toggle. One transition: not-wide -> wide, then nothing. */
	const float parked[] = { 0.0F, 0.03F, 0.04F, 0.03F, 0.045F, 0.03F, 0.04F, 0.035F, 0.04F, 0.03F };
	CHECK( transitions_over( parked, 10, true, true ) == 1,
		"a slider parked in the band changes the mode once, not %d times", transitions_over( parked, 10, true, true ) );

	/* Repeating any single value can only ever cost one transition. */
	const float zero[]      = { 0.0F, 0.0F, 0.0F, 0.0F, 0.0F };
	const float mid[]       = { 0.035F, 0.035F, 0.035F, 0.035F, 0.035F };
	const float high[]      = { 0.8F, 0.8F, 0.8F, 0.8F, 0.8F };
	CHECK( transitions_over( zero, 5, true, true ) == 1, "a slider held at 0 changes once" );
	CHECK( transitions_over( mid,  5, true, true ) == 0, "a slider held inside the band never changes" );
	CHECK( transitions_over( high, 5, true, true ) == 0, "a slider held up never changes" );

	/* A real move down then up is exactly two changes, however many frames the
	 * hand takes over the band. */
	const float down_then_up[] = { 0.9F, 0.5F, 0.1F, 0.04F, 0.02F, 0.0F, 0.0F, 0.02F, 0.04F, 0.06F, 0.2F, 0.9F };
	CHECK( transitions_over( down_then_up, 12, true, true ) == 2,
		"one move down and one move up is two changes, got %d", transitions_over( down_then_up, 12, true, true ) );

	/* Turning the option off while wide drops it once and stays down. */
	const float off_mid[] = { 0.0F, 0.0F, 0.0F };
	CHECK( transitions_over( off_mid, 3, false, true ) == 0, "option off never enters, so no transitions" );
}

static void test_stereo_predicate( void )
{
	/* Wide and stereo are mutually exclusive: wide wins, whatever the slider. */
	CHECK( wide_mode_stereo( true, 0.0F, 10 ) == false, "wide -> no stereo" );
	CHECK( wide_mode_stereo( true, 1.0F, 10 ) == false, "wide with the slider up still renders one eye" );
	CHECK( wide_mode_stereo( true, 0.5F, 5 ) == false, "wide never stereo at mid slider and depth" );

	/* Not wide: the slider must be up and the depth non-zero. */
	CHECK( wide_mode_stereo( false, 1.0F, 10 ) == true, "slider up, depth full -> stereo" );
	CHECK( wide_mode_stereo( false, 0.01F, 10 ) == true, "slider barely up -> stereo" );
	CHECK( wide_mode_stereo( false, 0.0F, 10 ) == false, "slider down -> mono" );
	CHECK( wide_mode_stereo( false, 1.0F, 0 ) == false, "depth 0 -> mono, not stereo with no separation" );
	CHECK( wide_mode_stereo( false, 0.0F, 0 ) == false, "slider down and depth 0 -> mono" );
	CHECK( wide_mode_stereo( false, -1.0F, 10 ) == false, "a negative slider read -> mono" );
	CHECK( wide_mode_stereo( false, 1.0F, -3 ) == false, "a negative depth -> mono" );

	for ( int d = 1; d <= 10; d++ )
		CHECK( wide_mode_stereo( false, 0.5F, d ) == true, "any non-zero depth is stereo at slider 0.5, depth %d failed", d );
}

int main( void )
{
	test_thresholds_are_ordered();
	test_never_wide_when_off_or_unsupported();
	test_enter();
	test_hold_inside_the_band();
	test_exit();
	test_no_chatter();
	test_stereo_predicate();

	if ( failures ) {
		printf( "test_wide_mode: %d FAILURE(S)\n", failures );
		return 1;
	}
	printf( "test_wide_mode: ok\n" );
	return 0;
}
