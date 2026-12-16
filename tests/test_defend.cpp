/* test_defend.cpp -- the Remaster defend target (bgobjects.cpp, genstation's
 * reactor cores), against the real BGObjectState.
 *
 * Covers what a shot does to a defended and to an undefended object, the
 * health boundary at which CheckDefendBGObject fails the mission, that it
 * fires once and removes the object, and the saved-game restore of the
 * target, including saves written before the target was saved.
 * The mission-failure block in oct2.cpp's MainRoutines and the trigger events
 * that set the target are covered by test_triggers and the level runs. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game/main.h"
#include "math/new3d.h"
#include "math/quat.h"
#include "game/compobjects.h"
#include "game/object.h"
#include "game/bgobjects.h"
#include "game/primary.h"
#include "game/triggers.h"
#include "game/pickups.h"
#include "audio/sfx.h"
#include "net/networking.h"
#include "game/models.h"
#include "game/secondary.h"
#include "game/spotfx.h"
#include "world/bsp.h"
#include "world/visi.h"
#include "rendering/lights.h"
#include "util/util.h"

/* ---- what the reached functions use ---- */
int DifficultyLevel = 1;
static int model_kills = 0, comp_frees = 0;
void KillUsedModel( u_int16_t ) { model_kills++; }
void FreeCompObjChildren( COMP_OBJ *, int16_t ) { comp_frees++; }
/* door / animation paths of ChangeBGState, not reached by a static object */
BYTE WhoIAm = 0;
int16_t PickupPool::PickupsGot[ MAXPICKUPTYPES ] = {};
PickupPool PickupState;
void ApplyTriggerMod( TRIGGERMOD * ) {}
u_int32_t PlayFixedSpotSfx( int16_t, u_int16_t, VECTOR *, float, float, u_int16_t ) { return 0; }
bool StopSfx( u_int32_t ) { return true; }
void UpdateBGObjectSend( u_int16_t, int16_t, float ) {}
/* ExplodeChildren's effects (the destroyed core's explosion) */
static int explosion_effects = 0;
GLOBALSHIP Ships[ MAX_PLAYERS + 1 ];
BYTE Current_Camera_View = 0;
MODEL Models[ MAXNUMOFMODELS ];
MXLOADHEADER * ModelHeaders = nullptr;
void CreateBigExplosion( VECTOR *, u_int16_t ) { explosion_effects++; }
void CreateSpotFXShrapnel( VECTOR *, VECTOR *, u_int16_t ) { explosion_effects++; }
void MissileShockWave( VECTOR *, float, u_int16_t, float, u_int16_t, BYTE ) {}
u_int32_t PlayPannedSfx( int16_t, u_int16_t, VECTOR *, float ) { return 0; }
bool PointInsideSkin( VECTOR *, u_int16_t ) { return true; }
int VisibleOverlap( u_int16_t, u_int16_t, u_int16_t * ) { return 0; }
void DebugPrintf( const char *, ... ) {}

static int failures = 0;
#define CHECK( cond, what ) \
	do { if( cond ) printf( "  ok   %s\n", what ); \
		 else { printf( "  FAIL %s (%s:%d)\n", what, __FILE__, __LINE__ ); failures++; } } while( 0 )

/* an object in use, as LoadBGObjectData leaves one: a component tree, its
 * own slot index, spawn health */
static BGOBJECT * make_object( float radius )
{
	BGOBJECT * o = FindFreeBGObject();
	o->Type = BGOTYPE_Static;
	o->Children = (COMP_OBJ *) calloc( 1, sizeof( COMP_OBJ ) );
	o->NumChildren = 1;
	o->ModelIndex = INDEX_NONE;
	o->Radius = radius;
	o->Shield = 128.0F;
	return o;
}

int main( void )
{
	static MXLOADHEADER header;		/* every component's model: model 0 */
	ModelHeaders = &header;
	Models[ 0 ].Mat = MATRIX{ 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
	printf( "case 1: only the defended object takes shot damage\n" );
	InitBGObjects();
	BGOBJECT * core = make_object( 300.0F );
	BGOBJECT * other = make_object( 300.0F );
	ChangeBGState( core, OWNER_SHIP, 0, SHOT, 100.0F );
	CHECK( core->Shield == 128.0F, "no target yet: no damage" );
	SetDefendBGObject( core->Index );
	CHECK( DefendBGObjectIndex() == core->Index, "the target is set" );
	ChangeBGState( other, OWNER_SHIP, 0, SHOT, 100.0F );
	CHECK( other->Shield == 128.0F, "an undefended object takes no damage" );
	ChangeBGState( core, OWNER_SHIP, 0, BUMP, 0.0F );
	CHECK( core->Shield == 128.0F, "a bump does no damage" );

	printf( "case 2: damage scales with radius and difficulty (Remastered ChangeState @0x5a7900)\n" );
	DifficultyLevel = 1;		/* scale 24 */
	ChangeBGState( core, OWNER_ENEMY, 0, SHOT, 50.0F );
	CHECK( core->Shield == 128.0F - 50.0F / ( 300.0F / 24.0F ), "normal: 50 / (300 / 24) = 4" );
	float before = core->Shield;
	DifficultyLevel = 0;		/* scale 30 */
	ChangeBGState( core, OWNER_ENEMY, 0, SHOT, 50.0F );
	CHECK( before - core->Shield == 5.0F, "easy: 50 / (300 / 30) = 5" );
	DifficultyLevel = 1;

	printf( "case 3: the mission fails only when the health reaches zero, once\n" );
	core->Shield = 0.01F;
	CHECK( !CheckDefendBGObject(), "health above zero: no failure" );
	ChangeBGState( core, OWNER_ENEMY, 0, SHOT, 1000.0F );
	CHECK( core->Shield == 0.0F, "health clamps at zero" );
	u_int16_t core_index = core->Index;
	CHECK( CheckDefendBGObject(), "health zero: the mission fails" );
	CHECK( explosion_effects > 0 && comp_frees == 1 && core->Children == nullptr, "the core explodes and is removed" );
	CHECK( DefendBGObjectIndex() == INDEX_NONE, "the target is cleared" );
	CHECK( !CheckDefendBGObject(), "and the failure does not fire again" );
	CHECK( !RestoreDefendBGObject( core_index ), "a removed object cannot be restored as the target" );

	printf( "case 4: a cleared target is never failed\n" );
	BGOBJECT * core2 = make_object( 300.0F );
	SetDefendBGObject( core2->Index );
	ClearDefendBGObject();
	ChangeBGState( core2, OWNER_ENEMY, 0, SHOT, 100000.0F );
	CHECK( core2->Shield == 128.0F && !CheckDefendBGObject(), "cleared: no damage, no failure" );

	printf( "case 5: saved games\n" );
	SetDefendBGObject( core2->Index );
	u_int16_t saved = DefendBGObjectIndex();
	ClearDefendBGObject();		/* what a level load leaves */
	CHECK( RestoreDefendBGObject( saved ) && DefendBGObjectIndex() == core2->Index, "the saved target is restored" );
	ChangeBGState( core2, OWNER_ENEMY, 0, SHOT, 50.0F );
	CHECK( core2->Shield < 128.0F, "and takes damage again after the load" );
	CHECK( RestoreDefendBGObject( INDEX_NONE ) && DefendBGObjectIndex() == INDEX_NONE, "no saved target: none" );
	CHECK( !RestoreDefendBGObject( MAXBGOBJECTS ), "an out-of-range slot is refused" );
	BGOBJECT * unused = FindFreeBGObject();
	u_int16_t unused_index = unused->Index;
	KillUsedBGObject( unused );
	CHECK( !RestoreDefendBGObject( unused_index ), "a free slot is refused" );

	printf( "case 6: saves from before the target was saved\n" );
	for( BGOBJECT * o = FirstBGObjectUsed; o; o = o->NextUsed ) o->Shield = 0.0F;
	RestoreLegacyDefendHealth();
	bool all = true;
	for( BGOBJECT * o = FirstBGObjectUsed; o; o = o->NextUsed ) all = all && o->Shield == 128.0F;
	CHECK( all, "pre-1.21.4 save (every health 0): spawn health back" );
	SetDefendBGObject( core2->Index );
	CHECK( !CheckDefendBGObject(), "so setting the target after such a load does not fail the mission" );
	core2->Shield = 64.0F;
	other->Shield = 128.0F;
	RestoreLegacyDefendHealth();
	CHECK( core2->Shield == 64.0F, "1.21.4 save: the saved health is kept" );

	if( failures ) { printf( "test_defend: %d FAILED\n", failures ); return 1; }
	printf( "test_defend: all passed\n" );
	return 0;
}
