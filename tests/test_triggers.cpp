/*
 * test_triggers.cpp -- a trigger mod applied while framelag is 0 is not lost.
 *
 * Links the real triggers.cpp against stubs. A small .trg is built in memory
 * and served to Triggerload through the stubbed Get_File_Size / Read_File; the
 * events it fires (OpenDoor, StartBGOAnim) are recorded by stubs.
 *
 * A paused frame (single-player menu open, framelag 0) runs no game step, so
 * nothing applies mods per frame while paused; mods that do arrive then (a
 * pickup, enemy death or animation end) must take effect, with their events
 * run by the next ProcessActiveConditions. ApplyTriggerMod used to return
 * at once when framelag was 0 and drop them (case 1 fails on that code).
 * Built twice by tests/Makefile: as is, and with -DEDITION_REMASTER.
 */
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <vector>

#include "game/main.h"
#include "game/oct2.h"
#include "net/networking.h"
#include "game/triggers.h"
#include "rendering/screenpolys.h"
#include "game/enemies.h"
#ifdef EDITION_REMASTER
#include "world/node.h"
#endif

/* ---- globals triggers.cpp reads ---- */
float framelag = 0.0F;
BYTE ChangeLevel_MyGameStatus = 0;
BYTE WhoIAm = 0;
GLOBALSHIP Ships[ MAX_PLAYERS + 1 ];
CountdownClock Countdown;
ENEMY * FirstEnemyUsed = nullptr;
#ifdef EDITION_REMASTER
/* the Remaster's node events (25, 26) read it; this test's .trg has none */
NODENETWORKHEADER NodeNetworkHeader;
/* SetEnemyAnimSeq (27) reads these; this test's .trg has none either */
ENEMY Enemies[ MAXENEMIES ];
ENEMY_TYPES EnemyTypes[ MAX_ENEMY_TYPES ];
void SetCurAnimSeq( int16_t, OBJECT * ) {}
#endif

/* ---- recorded events ---- */
static std::vector<int> opened, started;
static int defend_set = -1;
static int defend_clear = 0;

void OpenDoor( u_int16_t door ) { opened.push_back( door ); }
void StartBGOAnim( u_int16_t bgo ) { started.push_back( bgo ); }

/* ---- stubs for the rest ---- */
void CloseDoor( u_int16_t ) {}
void LockDoor( u_int16_t ) {}
void UnlockDoor( u_int16_t ) {}
void StopBGOAnim( u_int16_t ) {}
void SetDefendBGObject( u_int16_t Index ) { defend_set = (int) Index; }
void ClearDefendBGObject( void ) { defend_clear++; }
void EnableEnemy( u_int16_t ) {}
void InitSlotPickup( u_int16_t ) {}
void EnableSpotFX( u_int16_t ) {}
void DisableSpotFX( u_int16_t ) {}
void EnableRemoteCamera( u_int16_t * ) {}
void DisableRemoteCamera( u_int16_t * ) {}
void EnableRTLight( u_int16_t * ) {}
void DisableRTLight( u_int16_t * ) {}
void EnableTriggerArea( u_int16_t * ) {}
void DisableTriggerArea( u_int16_t * ) {}
void StartExternalForce( u_int16_t * ) {}
void StopExternalForce( u_int16_t * ) {}
void StartTeleport( u_int16_t * ) {}
void StopTeleport( u_int16_t * ) {}
void TriggerBackgroundAnimationGo( u_int16_t * ) {}
void TriggerBackgroundAnimationStop( u_int16_t * ) {}
void TriggerTextMessage( u_int16_t * ) {}
void TriggerWaterDrain( u_int16_t * ) {}
void TriggerWaterFill( u_int16_t * ) {}
void CreateCountdownDigits( void ) {}
void StartCountDown( int16_t, int16_t ) {}
void ResetCountDownBombTag( float ) {}
u_int32_t PlaySfx( int16_t, float ) { return 0; }
u_int16_t Random_Range( u_int16_t ) { return 0; }
void DebugPrintf( const char *, ... ) {}
bool Msg( const char * fmt, ... ) { fprintf( stderr, "Msg: %s\n", fmt ); return true; }

/* ---- the .trg served to Triggerload ---- */
/* event types: indices of triggers.cpp's EventList */
constexpr int EVENTTYPE_OpenDoor = 2;
constexpr int EVENTTYPE_StartBGOAnim = 6;
static std::vector<char> trg;
static void put_u8( int v ) { trg.push_back( (char) v ); }
static void put_i32( int v ) { char b[ 4 ]; memcpy( b, &v, 4 ); trg.insert( trg.end(), b, b + 4 ); }
static void put_f32( float v ) { char b[ 4 ]; memcpy( b, &v, 4 ); trg.insert( trg.end(), b, b + 4 ); }
static void put_name( const char * n ) { char b[ 32 ] = {}; strncpy( b, n, 31 ); trg.insert( trg.end(), b, b + 32 ); }
static void put_event( int type, int arg ) { put_u8( type ); char b[ MAXDATAPEREVENT ] = {}; u_int16_t a = (u_int16_t) arg; memcpy( b, &a, 2 ); trg.insert( trg.end(), b, b + MAXDATAPEREVENT ); }

long Get_File_Size( char * ) { return (long) trg.size(); }
long Read_File( char *, char * buf, long n ) { memcpy( buf, trg.data(), (size_t) n ); return n; }

/* vars: 0 LEVEL_END, 1 Door, 2 Delayed, 3 NME_COUNT, 4 EventEnd,
 *       5 DefendSet, 6 DefendClear, 7 Late
 * triggers: 0 = Door Equal 1 (condition 0), 1 = Delayed Equal 1 (condition 1),
 *           2 = EventEnd Equal 1 (condition 2), 3 = DefendSet Equal 1
 *           (condition 3), 4 = DefendClear Equal 1 (condition 4)
 * mods: 0 = Set Door 1 now, 1 = Set Delayed 1 after 0.5 s (30 ticks),
 *       2 = Set NME_COUNT 1, 3 = Set EventEnd 1, 4 = Reset LEVEL_END,
 *       5 = Set DefendSet 1, 6 = Set DefendClear 1, 7 = Set Late 1 after 0.5 s
 * events: 0 = OpenDoor 5, 1 = StartBGOAnim 7, 2 = SetLevelEnd (type 28),
 *         3 = SetDefendBGObject 3 (type 29), 4 = ClearDefendBGObject (type 30)
 * conditions: 0 = [trigger 0] -> [event 0], 1 = [trigger 1] -> [event 1],
 *             2 = [trigger 2] -> [event 2], 3 = [trigger 3] -> [event 3],
 *             4 = [trigger 4] -> [event 4] */
static void build_trg( void )
{
	trg.clear();
	put_i32( (int) MAGIC_NUMBER ); put_i32( 1 );
	put_i32( 8 ); put_i32( 5 ); put_i32( 8 ); put_i32( 5 ); put_i32( 5 );
	put_name( "LEVEL_END" ); put_i32( 0 ); put_i32( 0 );
	put_name( "Door" ); put_i32( 0 ); put_i32( 1 ); put_i32( 0 );
	put_name( "Delayed" ); put_i32( 0 ); put_i32( 1 ); put_i32( 1 );
	put_name( "NME_COUNT" ); put_i32( 0 ); put_i32( 0 );
	put_name( "EventEnd" ); put_i32( 0 ); put_i32( 1 ); put_i32( 2 );
	put_name( "DefendSet" ); put_i32( 0 ); put_i32( 1 ); put_i32( 3 );
	put_name( "DefendClear" ); put_i32( 0 ); put_i32( 1 ); put_i32( 4 );
	put_name( "Late" ); put_i32( 0 ); put_i32( 0 );
	put_u8( TRIGGERTYPE_Equal ); put_i32( 1 ); put_i32( 1 ); put_i32( 1 ); put_i32( 0 );
	put_u8( TRIGGERTYPE_Equal ); put_i32( 2 ); put_i32( 1 ); put_i32( 1 ); put_i32( 1 );
	put_u8( TRIGGERTYPE_Equal ); put_i32( 4 ); put_i32( 1 ); put_i32( 1 ); put_i32( 2 );
	put_u8( TRIGGERTYPE_Equal ); put_i32( 5 ); put_i32( 1 ); put_i32( 1 ); put_i32( 3 );
	put_u8( TRIGGERTYPE_Equal ); put_i32( 6 ); put_i32( 1 ); put_i32( 1 ); put_i32( 4 );
	put_i32( TRIGGEROP_Set ); put_i32( 1 ); put_i32( 1 ); put_f32( 0.0F ); put_i32( -1 );
	put_i32( TRIGGEROP_Set ); put_i32( 2 ); put_i32( 1 ); put_f32( 0.5F ); put_i32( -1 );
	put_i32( TRIGGEROP_Set ); put_i32( 3 ); put_i32( 1 ); put_f32( 0.0F ); put_i32( -1 );
	put_i32( TRIGGEROP_Set ); put_i32( 4 ); put_i32( 1 ); put_f32( 0.0F ); put_i32( -1 );
	put_i32( TRIGGEROP_Set ); put_i32( 0 ); put_i32( 0 ); put_f32( 0.0F ); put_i32( -1 );
	put_i32( TRIGGEROP_Set ); put_i32( 5 ); put_i32( 1 ); put_f32( 0.0F ); put_i32( -1 );
	put_i32( TRIGGEROP_Set ); put_i32( 6 ); put_i32( 1 ); put_f32( 0.0F ); put_i32( -1 );
	put_i32( TRIGGEROP_Set ); put_i32( 7 ); put_i32( 1 ); put_f32( 0.5F ); put_i32( -1 );
	put_event( EVENTTYPE_OpenDoor, 5 );
	put_event( EVENTTYPE_StartBGOAnim, 7 );
	put_event( 28, 0 );
	put_event( 29, 3 );
	put_event( 30, 0 );
	put_i32( 1 ); put_i32( 0 ); put_i32( 1 ); put_i32( 0 );
	put_i32( 1 ); put_i32( 1 ); put_i32( 1 ); put_i32( 1 );
	put_i32( 1 ); put_i32( 2 ); put_i32( 1 ); put_i32( 2 );
	put_i32( 1 ); put_i32( 3 ); put_i32( 1 ); put_i32( 3 );
	put_i32( 1 ); put_i32( 4 ); put_i32( 1 ); put_i32( 4 );
}

static int failures = 0;
#define CHECK( c, what ) do { if( c ) printf( "  ok   %s\n", what ); else { printf( "  FAIL %s\n", what ); failures++; } } while( 0 )

int main( void )
{
	char name[] = "test.trg";
	build_trg();
	if( !Triggerload( name ) ) { printf( "FAIL Triggerload\n" ); return 1; }
	TRIGGERVAR * door = TrigMods[ 0 ].TrigVar;
	TRIGGERVAR * delayed = TrigMods[ 1 ].TrigVar;
	TRIGGERVAR * nme_count = TrigMods[ 2 ].TrigVar;
	TRIGGERVAR * level_end = TrigMods[ 4 ].TrigVar;

	printf( "case 1: a mod applied while framelag is 0 takes effect\n" );
	framelag = 0.0F;
	ApplyTriggerMod( &TrigMods[ 0 ] );
	CHECK( door->State == 1, "Door is 1 right away" );
	CHECK( opened.empty(), "no event before ProcessActiveConditions" );
	framelag = 1.1833333F;			/* the first frame after the pause */
	ProcessActiveConditions();
	CHECK( opened.size() == 1 && opened[ 0 ] == 5, "OpenDoor 5 runs on the next ProcessActiveConditions" );
	ProcessActiveConditions();
	CHECK( opened.size() == 1, "and only once" );

	printf( "case 2: a delayed mod applied while framelag is 0 waits for game time\n" );
	framelag = 0.0F;
	ApplyTriggerMod( &TrigMods[ 1 ] );
	for( int i = 0; i < 100; i++ ) ProcessActiveConditions();
	CHECK( delayed->State == 0, "no game time: still queued after 100 zero-length frames" );
	framelag = 20.0F;
	ProcessActiveConditions();
	CHECK( delayed->State == 0, "20 of 30 ticks: still queued" );
	ProcessActiveConditions();
	CHECK( delayed->State == 1, "40 of 30 ticks: applied" );
	CHECK( started.empty(), "its event waits for the next ProcessActiveConditions" );
	ProcessActiveConditions();
	ProcessActiveConditions();
	CHECK( started.size() == 1 && started[ 0 ] == 7, "StartBGOAnim 7 runs once" );

#ifdef EDITION_REMASTER
	printf( "case 3: KEX SetLevelEnd and defend-BGObject events\n" );
	ApplyTriggerMod( &TrigMods[ 3 ] );	/* EventEnd = 1 -> condition 2 */
	ProcessActiveConditions();
	ProcessActiveConditions();
	CHECK( HasLevelEnded(), "SetLevelEnd event set LEVEL_END" );
	ApplyTriggerMod( &TrigMods[ 5 ] );	/* DefendSet = 1 -> condition 3 */
	ProcessActiveConditions();
	CHECK( defend_set == 3, "SetDefendBGObject event passes BGO 3" );
	ApplyTriggerMod( &TrigMods[ 6 ] );	/* DefendClear = 1 -> condition 4 */
	ProcessActiveConditions();
	CHECK( defend_clear == 1, "ClearDefendBGObject event runs" );
#endif

	printf( "case 4: N64 enemy-count rule (NME_COUNT) ends when the last enemy is removed\n" );
	ApplyTriggerMod( &TrigMods[ 4 ] );	/* LEVEL_END = 0 */
	CHECK( !HasLevelEnded(), "level end reset" );
	ENEMY enemy;
	memset( &enemy, 0, sizeof( enemy ) );
	FirstEnemyUsed = &enemy;
	UpdateN64EnemyCount();
	CHECK( !HasLevelEnded(), "NME_COUNT 0: rule inactive" );
	ApplyTriggerMod( &TrigMods[ 2 ] );	/* NME_COUNT = 1 */
	CHECK( nme_count->State == 1, "NME_COUNT is 1" );
	UpdateN64EnemyCount();
	CHECK( !HasLevelEnded(), "activation step does not end the level" );
	UpdateN64EnemyCount();
	CHECK( !HasLevelEnded(), "one enemy left: level stays open" );
	FirstEnemyUsed = nullptr;
	UpdateN64EnemyCount();
	CHECK( HasLevelEnded(), "last enemy removed: level ends" );
	CHECK( level_end->State == 1, "LEVEL_END is 1" );

	printf( "case 5: the count staying at zero does not end the level again\n" );
	ApplyTriggerMod( &TrigMods[ 4 ] );	/* LEVEL_END = 0 */
	UpdateN64EnemyCount();
	UpdateN64EnemyCount();
	CHECK( !HasLevelEnded(), "zero -> zero: no second level end" );

	printf( "case 6: no enemies left when the rule arms: it never fires (Remastered needs nonzero -> zero)\n" );
	if( !Triggerload( name ) ) { printf( "FAIL Triggerload\n" ); return 1; }
	FirstEnemyUsed = nullptr;
	ApplyTriggerMod( &TrigMods[ 2 ] );	/* NME_COUNT = 1 */
	for( int i = 0; i < 4; i++ )
		UpdateN64EnemyCount();
	CHECK( !HasLevelEnded(), "armed with zero enemies: level stays open" );

	printf( "case 7: two enemies; the level ends only when both are gone\n" );
	if( !Triggerload( name ) ) { printf( "FAIL Triggerload\n" ); return 1; }
	ENEMY enemy2;
	memset( &enemy2, 0, sizeof( enemy2 ) );
	enemy.NextUsed = &enemy2;
	FirstEnemyUsed = &enemy;
	ApplyTriggerMod( &TrigMods[ 2 ] );
	UpdateN64EnemyCount();		/* arms */
	UpdateN64EnemyCount();		/* 2 */
	enemy.NextUsed = nullptr;
	UpdateN64EnemyCount();		/* 1 */
	CHECK( !HasLevelEnded(), "one of two killed: level stays open" );
	FirstEnemyUsed = nullptr;
	UpdateN64EnemyCount();		/* 0 */
	CHECK( HasLevelEnded(), "both killed: level ends" );

	printf( "case 8: the rule's state survives a save\n" );
	if( !Triggerload( name ) ) { printf( "FAIL Triggerload\n" ); return 1; }
	bool active = true;
	int count = -1;
	N64EnemyCountState( &active, &count );
	CHECK( !active && count == 0, "a fresh level: rule off, no count" );
	CHECK( !RestoreN64EnemyCount( true, -1 ) && !RestoreN64EnemyCount( true, MAXENEMIES + 1 ),
		"an out-of-range saved count is refused" );
	CHECK( RestoreN64EnemyCount( true, 1 ), "a saved armed rule with one enemy restores" );
	N64EnemyCountState( &active, &count );
	CHECK( active && count == 1, "restored: armed, one enemy" );
	FirstEnemyUsed = nullptr;
	UpdateN64EnemyCount();
	CHECK( HasLevelEnded(), "the last enemy dying right after the load ends the level at once" );

	printf( "case 9: a delayed mod is not dropped when the queue is full (genstation's Core1 room)\n" );
	if( !Triggerload( name ) ) { printf( "FAIL Triggerload\n" ); return 1; }
	TRIGGERVAR * late = TrigMods[ 7 ].TrigVar;
	TRIGGERVAR * delayed9 = TrigMods[ 1 ].TrigVar;
	framelag = 1.0F;
	for( int i = 0; i < 100; i++ )		/* a P_isin zone queues its delayed mod every frame */
		ApplyTriggerMod( &TrigMods[ 1 ] );
	ApplyTriggerMod( &TrigMods[ 7 ] );
	framelag = 40.0F;
	ProcessActiveConditions();
	CHECK( delayed9->State == 1, "the repeated mod is applied" );
	CHECK( late->State == 1, "the mod queued after the queue filled is applied too" );

	printf( "case 10: a grown queue survives a saved game\n" );
	if( !Triggerload( name ) ) { printf( "FAIL Triggerload\n" ); return 1; }
	framelag = 1.0F;
	for( int i = 0; i < 100; i++ )
		ApplyTriggerMod( &TrigMods[ 1 ] );
	ApplyTriggerMod( &TrigMods[ 7 ] );
	FILE * sf = tmpfile();
	CHECK( sf && SaveAllTriggers( sf ) != nullptr, "saved with 101 queued mods" );
	if( !Triggerload( name ) ) { printf( "FAIL Triggerload\n" ); return 1; }
	CHECK( TrigMods[ 7 ].TrigVar->State == 0, "a fresh level: Late not set" );
	rewind( sf );
	CHECK( LoadAllTriggers( sf ) != nullptr, "the save loads into the level's smaller queue" );
	framelag = 40.0F;
	ProcessActiveConditions();
	CHECK( TrigMods[ 7 ].TrigVar->State == 1, "the queued mod fires after the load" );

	if( failures ) { printf( "test_triggers: %d FAILED\n", failures ); return 1; }
	printf( "test_triggers: all passed\n" );
	return 0;
}
