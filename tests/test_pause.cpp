/*
 * test_pause.cpp -- a paused frame does not count against the level clock.
 *
 * Runs the real game-step gate (RunGameStep, game/gamestep.h, as MainGame
 * does) and the real level countdown (screenpolys.cpp's CountdownClock, and
 * util/timer.cpp) on a fake millisecond clock: SDL_GetTicks is defined here.
 * MainRoutines is a stub doing what the real one does for the clock
 * (UpdateCountdownDigits while the clock is on) and counting its calls.
 *
 * The countdown measures wall time (timer_run) and is updated only by the
 * game step, which a paused frame (single-player menu open, framelag 0)
 * does not run. Unless the paused frame restarts the clock's timer, the
 * first frame after the pause takes the whole pause off the clock (case 2
 * fails on that code).
 */
#include <stdio.h>
#include <string.h>

#include "game/main.h"
#include "game/gamestep.h"
#include "game/oct2.h"
#include "net/networking.h"
#include "game/camera.h"
#include "game/debugview.h"
#include "game/triggers.h"
#include "game/models.h"
#include "game/secondary.h"
#include "game/ships.h"
#include "data/mload.h"
#include "data/tload.h"
#include "world/collision.h"
#include "rendering/render.h"
#include "rendering/text.h"
#include "rendering/2dtextures.h"
#include "rendering/screenpolys.h"

/* ---- the fake wall clock ---- */
static Uint32 now_ms = 1000;
extern "C" Uint32 SDLCALL SDL_GetTicks( void ) { return now_ms; }

/* ---- the game step: what MainRoutines does for the clock ---- */
static int steps = 0;
void MainRoutines( void )
{
	steps++;
	if( Countdown.on() ) UpdateCountdownDigits();
}

/* ---- globals screenpolys.cpp reads ---- */
float framelag = 0.0F;
BYTE MyGameStatus = STATUS_SinglePlayer;
BYTE WhoIAm = 0;
BYTE Current_Camera_View = 0;
int16_t Lives = 3;
int16_t LevelNum = 0;
int16_t NewLevelNum = 0;
int16_t NumLevels = 1;
GLOBALSHIP Ships[ MAX_PLAYERS + 1 ];
CAMERA CurrentCamera;
CAMERA MainCamera;
DebugView DebugViews;
MessageColours MsgColours;
TRIGGERVAR * DecreaseTemperature = nullptr;
TRIGGERVAR * TimeLimitTrigger = nullptr;
u_int16_t FirstSecBullUsed = INDEX_NONE;
SECONDARYWEAPONBULLET SecBulls[ MAXSECONDARYWEAPONBULLETS ];
SecondaryWeapons Secondaries;
u_int16_t SecondaryWeapons::TargScrPolys[ 4 ];
MODEL Models[ MAXNUMOFMODELS ];
MLOADHEADER Mloadheader;
MCLOADHEADER MCloadheadert0;
TLOADHEADER Tloadheader;
float SoundInfo[ MAXGROUPS ][ MAXGROUPS ];
u_int32_t TeamFlagMask[ MAX_TEAMS ];
MATRIX ProjMatrix;
float pixel_aspect_ratio = 1.0F;
int FontWidth = 8, FontHeight = 8;
VECTOR Forward, SlideLeft, SlideRight, SlideUp;
FRAME_INFO * Flag_Header = nullptr;
FRAME_INFO * Flags_Header = nullptr;
FRAME_INFO * LensFlare_Header = nullptr;
FRAME_INFO * Numbers_Header = nullptr;
FRAME_INFO * Numbers2_Header = nullptr;
FRAME_INFO * Orb_Header = nullptr;
FRAME_INFO * Solid_Header = nullptr;
FRAME_INFO * Text512_Header = nullptr;
FRAME_INFO * Text512b_Header = nullptr;
FRAME_INFO * Thermo_Header = nullptr;

/* ---- functions screenpolys.cpp calls on paths this test does not take ---- */
static int unexpected = 0;
void AddColourMessageToQue( int, const char *, ... ) {}
bool BackgroundCollide( MCLOADHEADER *, MLOADHEADER *, VECTOR *, u_int16_t, VECTOR *, VECTOR *, u_int16_t *, NORMAL *, VECTOR *, bool, BGOBJECT ** ) { unexpected++; return false; }
bool CheckDecreaseTemperature( void ) { return false; }
void cull_none( void ) {}
void reset_cull( void ) {}
void disable_zbuff( void ) {}
void reset_zbuff( void ) {}
int16_t DoDamage( bool ) { unexpected++; return 0; }
bool draw_2d_object( RENDEROBJECT * ) { unexpected++; return true; }
bool FSLockIndexBuffer( RENDEROBJECT *, u_int16_t ** ) { unexpected++; return false; }
bool FSLockPretransformedVertexBuffer( RENDEROBJECT *, TLVERTEX ** ) { unexpected++; return false; }
bool FSUnlockIndexBuffer( RENDEROBJECT * ) { return false; }
bool FSUnlockVertexBuffer( RENDEROBJECT * ) { return false; }
void GetFinalMatrix( MATRIX * ) {}
int16_t GetTPage( FRAME_INFO *, int16_t ) { return 0; }
bool Msg( const char *, ... ) { return true; }
void RequestTime( void ) { unexpected++; }

static int failures = 0;
#define CHECK( c, what ) do { if( c ) printf( "  ok   %s\n", what ); else { printf( "  FAIL %s\n", what ); failures++; } } while( 0 )

/* one frame of the main loop: wall time passes, then MainGame's game step */
static void frame( float lag, Uint32 ms )
{
	now_ms += ms;
	framelag = lag;
	RunGameStep();
}

int main( void )
{
	const float live = 71.0F / 60.0F;	/* a 60 fps frame */

	Countdown.start( 15, 0 );		/* 15:00.00, in hundredths */
	Countdown.switch_on();

	printf( "case 1: frames with time count wall time\n" );
	for( int i = 0; i < 61; i++ ) frame( live, 16 );	/* the first only starts the timer */
	float before = Countdown.time_left();
	CHECK( before > 90000.0F - 96.5F && before < 90000.0F - 95.5F, "60 frames of 16 ms take 0.96 s off 15:00" );
	CHECK( steps == 61, "each ran the game step" );

	printf( "case 2: a pause does not count\n" );
	for( int i = 0; i < 600; i++ ) frame( 0.0F, 16 );	/* 9.6 s with the menu open */
	CHECK( steps == 61, "no game step while paused" );
	frame( live, 16 );					/* the first frame after the pause */
	float after = Countdown.time_left();
	printf( "       time left %.2f before the pause, %.2f after the next frame\n", before / 100.0F, after / 100.0F );
	CHECK( before - after <= 1.6F, "the next frame takes at most its own 16 ms off the clock" );
	frame( live, 16 );
	CHECK( Countdown.time_left() < after - 1.5F && Countdown.time_left() > after - 1.7F, "and the frame after it counts 16 ms again" );

	CHECK( unexpected == 0, "no stub outside the clock path was reached" );
	if( failures ) { printf( "test_pause: %d FAILED\n", failures ); return 1; }
	printf( "test_pause: all passed\n" );
	return 0;
}
