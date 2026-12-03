/* test_nodeathclamp.cpp -- EnemyNoDeathClamp (Remaster no-death state 8)
 *
 * Links the real enemies.cpp and compobjects.cpp built with
 * EDITION_REMASTER. Only EnemyNoDeathClamp and CompObjStateSet run here;
 * the link drops the rest of the two files (see the Makefile).
 * ApplyTriggerMod is defined here to count calls.
 *
 * The component tree is a root with one child carrying the DreadNaught
 * base component's state keys: state 5 over [0, 90), state 8 over
 * [90, 150), state 6 over [150, 180) (dreadnaught.cob, in ticks).
 */
#include <stdio.h>
#include <string.h>

#include "game/main.h"
#include "math/new3d.h"
#include "math/quat.h"
#include "game/compobjects.h"
#include "game/object.h"
#include "game/triggers.h"
#include "game/enemies.h"

static int trigmod_calls;
static TRIGGERMOD * trigmod_last;
void ApplyTriggerMod( TRIGGERMOD * TrigMod )
{
	trigmod_calls++;
	trigmod_last = TrigMod;
}

static int failures;
static void check( bool ok, const char * what )
{
	printf( "%s: %s\n", ok ? "PASS" : "FAIL", what );
	if( !ok ) failures++;
}

static ANI_PROPERTY props[ 3 ];
static ANI_TRANS trans[ 3 ];
static COMP_OBJ child;
static COMP_OBJ root;
static TRIGGERMOD mod;

static void setup( ENEMY * E, float shield, float time )
{
	const int16_t states[ 3 ] = { 5, PROPSTATE_NoDeath, 6 };
	const float starts[ 3 ] = { 0.0F, 90.0F, 150.0F };
	const float durations[ 3 ] = { 90.0F, 60.0F, 30.0F };

	memset( &child, 0, sizeof( child ) );
	memset( &root, 0, sizeof( root ) );
	for( int i = 0; i < 3; i++ )
	{
		props[ i ].Type = PROPTYPE_State;
		props[ i ].Value = states[ i ];
		trans[ i ].Type = TRANS_PROPERTY;
		trans[ i ].TimeStart = starts[ i ];
		trans[ i ].TimeDuration = durations[ i ];
		trans[ i ].Data = &props[ i ];
	}
	child.NumTrans = 3;
	child.Trans = trans;
	root.NumChildren = 1;
	root.Children = &child;

	memset( E, 0, sizeof( *E ) );
	E->Object.Shield = shield;
	E->Object.Time = time;
	E->Object.Components = &root;
	E->TriggerMod = 71;
	E->TriggerModPtr = &mod;
}

int main( void )
{
	ENEMY E;
	bool r;

	/* shield crossed zero inside the state-8 window */
	setup( &E, -12.5F, 100.0F );
	trigmod_calls = 0;
	r = EnemyNoDeathClamp( &E );
	check( r, "state 8, shield below zero: clamped" );
	check( E.Object.Shield == 1.0F, "shield set to 1" );
	check( ( trigmod_calls == 1 ) && ( trigmod_last == &mod ), "trigger mod applied once" );
	check( ( E.TriggerModPtr == nullptr ) && ( E.TriggerMod == INDEX_NONE ), "trigger mod spent" );

	/* next hit: clamped again, the spent trigger mod is not applied again */
	E.Object.Shield = -3.0F;
	r = EnemyNoDeathClamp( &E );
	check( r && ( E.Object.Shield == 1.0F ), "second hit: clamped to 1" );
	check( trigmod_calls == 1, "second hit: trigger mod not applied again" );

	/* the first tick of the state-8 window */
	setup( &E, -1.0F, 90.0F );
	trigmod_calls = 0;
	check( EnemyNoDeathClamp( &E ) && ( E.Object.Shield == 1.0F ) && ( trigmod_calls == 1 ), "Time 90.0 (state 8 starts): clamped" );

	/* exactly zero counts as crossing */
	setup( &E, 0.0F, 149.9F );
	trigmod_calls = 0;
	check( EnemyNoDeathClamp( &E ) && ( E.Object.Shield == 1.0F ) && ( trigmod_calls == 1 ), "shield 0 at the window end: clamped" );

	/* shield still above zero: nothing happens */
	setup( &E, 0.5F, 100.0F );
	trigmod_calls = 0;
	check( !EnemyNoDeathClamp( &E ) && ( E.Object.Shield == 0.5F ) && ( trigmod_calls == 0 ), "positive shield: untouched" );

	/* outside the window (state 5, then state 6): not clamped */
	setup( &E, -1.0F, 30.0F );
	trigmod_calls = 0;
	check( !EnemyNoDeathClamp( &E ) && ( E.Object.Shield == -1.0F ) && ( trigmod_calls == 0 ), "state 5 window: not clamped" );
	setup( &E, -1.0F, 150.0F );
	check( !EnemyNoDeathClamp( &E ) && ( E.Object.Shield == -1.0F ), "state 6 window (window end 150 excluded from 8): not clamped" );

	/* no components: not clamped */
	setup( &E, -1.0F, 100.0F );
	E.Object.Components = nullptr;
	check( !EnemyNoDeathClamp( &E ) && ( E.Object.Shield == -1.0F ), "no components: not clamped" );

	/* no trigger mod: clamped, nothing applied */
	setup( &E, -1.0F, 100.0F );
	E.TriggerModPtr = nullptr;
	E.TriggerMod = INDEX_NONE;
	trigmod_calls = 0;
	check( EnemyNoDeathClamp( &E ) && ( E.Object.Shield == 1.0F ) && ( trigmod_calls == 0 ), "no trigger mod: clamped only" );

	printf( "test_nodeathclamp: %s\n", failures ? "FAILED" : "all cases pass" );
	return failures ? 1 : 0;
}
