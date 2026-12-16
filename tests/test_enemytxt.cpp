/* test_enemytxt.cpp -- ReadEnemyTxtFile on the shipped enemies.txt
 *
 * Links the real enemies.cpp and compobjects.cpp; only ReadEnemyTxtFile,
 * its readers and the EnemyTypes table are reached (the link drops the
 * rest, see the Makefile). file_open, Msg and DebugPrintf are defined here.
 *
 * Checks:
 * 1. Every "EnemyType <name>" in the file names a type the reader knows.
 *    An unknown name leaves the reader on the type before it, so that
 *    type's values are overwritten (the Lazer Bot block went to the Beam
 *    Turret; the AirMoble, Leader AirMoble and Duel blocks to the Leader
 *    Max).
 * 2. After reading the file, each of those types holds its own block's
 *    values, the same values Forsaken Remastered gives it (KPF
 *    defs/enemies.txt), and the Beam Turret and Leader Max keep theirs.
 * 3. The Leader Lazer Bot (no block in the file) is the Lazer Bot as read,
 *    with Remastered's leader model, MaxMoveRate 15 and Shield 2048.
 *
 * Usage: test_enemytxt <enemies.txt>          run the checks
 *        test_enemytxt --dump <enemies.txt>   print types 0-55 after reading
 */
#include <stdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdarg.h>
#include <unistd.h>

#include "game/main.h"
#include "math/new3d.h"
#include "math/quat.h"
#include "game/compobjects.h"
#include "game/object.h"
#include "game/enemies.h"
#include "ai/ai.h"
#include "game/secondary.h"

FILE * file_open( const char * filename, const char * mode )
{
	return fopen( filename, mode );
}
int Msg( const char * fmt, ... )
{
	va_list ap;
	va_start( ap, fmt );
	vfprintf( stderr, fmt, ap );
	va_end( ap );
	return 0;
}
void DebugPrintf( const char * fmt, ... )
{
	va_list ap;
	va_start( ap, fmt );
	vfprintf( stderr, fmt, ap );
	va_end( ap );
}

static int failures;
static void check( bool ok, const char * what )
{
	printf( "%s: %s\n", ok ? "PASS" : "FAIL", what );
	if( !ok ) failures++;
}

static ENEMY_TYPES compiled[ MAX_ENEMY_TYPES ];
static void restore_table( void )
{
	memcpy( EnemyTypes, compiled, sizeof( compiled ) );
}

static char tmp_path[] = "/tmp/test_enemytxt_XXXXXX";

/* Reads a two-block file: a Mekton block, then a block under `name`.
 * Returns the type that took the second block's Shield, or -1. */
static int type_for_name( const char * name )
{
	const int16_t marker = 31111;
	restore_table();
	FILE * f = fopen( tmp_path, "w" );
	fprintf( f, "EnemyType ENEMY_Mekton\nShield 1\nEnemyType %s\nShield %d\n", name, marker );
	fclose( f );
	ReadEnemyTxtFile( tmp_path );
	int found = -1, count = 0;
	for( int t = 0; t < MAX_ENEMY_TYPES; t++ )
		if( EnemyTypes[ t ].Shield == marker ) { found = t; count++; }
	return count == 1 ? found : -1;
}

static void dump( void )
{
	for( int t = 0; t < 56; t++ )
	{
		const ENEMY_TYPES & e = EnemyTypes[ t ];
		if( !e.ModelFilename ) continue;
		printf( "%d %s ctl=%u ai=%u guns=%u move=%g turn=%g maccel=%g taccel=%g view=%g min=%g max=%g "
			"shield=%d radius=%g pfire=%g sfire=%g power=%d pweap=%u sweap=%u flags=0x%x antic=%g "
			"net=%g think=%g thinkrange=%g hear=%g blind=%g\n",
			t, e.ModelFilename, e.ControlType, e.AiMode, e.NumOfGuns, e.MaxMoveRate, e.MaxTurnRate,
			e.MoveRateAccell, e.TurnRateAccell, e.Viewcone, e.MinRange, e.MaxRange, e.Shield, e.Radius,
			e.PrimaryFireRate, e.SecondaryFireRate, e.PowerLevel, e.PrimaryWeaponType,
			e.SecondaryWeaponType, e.Behave.Flags, e.Behave.Anticipate_Move, e.Behave.NetworkRange,
			e.Behave.ThinkTime, e.Behave.ThinkRange, e.Behave.HearRange, e.Behave.BlindSearchTime );
	}
}

int main( int argc, char ** argv )
{
	bool dump_only = argc == 3 && !strcmp( argv[ 1 ], "--dump" );
	if( argc != 2 && !dump_only )
	{
		fprintf( stderr, "usage: %s [--dump] <enemies.txt>\n", argv[ 0 ] );
		return 2;
	}
	const char * path = argv[ argc - 1 ];
	memcpy( compiled, EnemyTypes, sizeof( compiled ) );

	if( dump_only )
	{
		if( !ReadEnemyTxtFile( path ) ) return 2;
		dump();
		return 0;
	}

	/* 1. every block name in the file resolves to its own type */
	int fd = mkstemp( tmp_path );
	if( fd < 0 ) { perror( "mkstemp" ); return 2; }
	FILE * src = fopen( path, "r" );
	if( !src ) { perror( path ); return 2; }
	char word[ 256 ], name[ 256 ];
	int blocks = 0, unknown = 0;
	while( fscanf( src, "%255s", word ) == 1 )
	{
		if( strcasecmp( word, "EnemyType" ) || fscanf( src, "%255s", name ) != 1 ) continue;
		blocks++;
		int t = type_for_name( name );
		bool ok = t >= 0 && ( t != ENEMY_Mekton || !strcasecmp( name, "ENEMY_Mekton" ) );
		if( !ok )
		{
			printf( "FAIL: block \"%s\" did not reach its own type (went to %d)\n", name, t );
			unknown++;
		}
	}
	fclose( src );
	unlink( tmp_path );
	char what[ 128 ];
	snprintf( what, sizeof( what ), "all %d EnemyType names in the file resolve", blocks );
	check( unknown == 0 && blocks > 0, what );

	check( type_for_name( "ENEMY_Lazbot" ) == ENEMY_LazerBot, "ENEMY_Lazbot -> Lazer Bot" );
	check( type_for_name( "ENEMY_Airmobil" ) == ENEMY_AirMoble, "ENEMY_Airmobil -> AirMoble" );
	check( type_for_name( "ENEMY_Leader_Airmobil" ) == ENEMY_LEADER_AirMoble, "ENEMY_Leader_Airmobil -> Leader AirMoble" );
	check( type_for_name( "ENEMY_Duel" ) == ENEMY_DuelTurret, "ENEMY_Duel -> Duel Turret" );
	check( type_for_name( "ENEMY_NoSuchType" ) == -1 && EnemyTypes[ ENEMY_Mekton ].Shield == 1,
		"an unknown name's block is dropped, not written over the type before it" );

	/* 2. the real file, values against Remastered's definitions */
	restore_table();
	check( ReadEnemyTxtFile( path ), "the file reads" );

	const ENEMY_TYPES & lb = EnemyTypes[ ENEMY_LazerBot ];
	check( lb.Shield == 512 && lb.Radius == 90.0F && lb.PrimaryFireRate == 7.0F &&
		lb.MinRange == 64.0F && lb.Viewcone == 360.0F && lb.Behave.HearRange == 3072.0F &&
		lb.Behave.ThinkTime == 10.0F && lb.Behave.Anticipate_Move == 0.89F,
		"Lazer Bot: shield 512, radius 90, fire 7, min range 64, hear 3072, think 10, anticipate 0.89" );
	check( lb.Behave.Flags == ( AI_BEHAVIOUR_AVOID_MINES | AI_BEHAVIOUR_ANTICIPATE_MOVE |
		AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_ATTACK_FIND ),
		"Lazer Bot: flags avoid mines, anticipate, attack on site, attack find" );
	check( lb.MaxMoveRate == 10.0F, "Lazer Bot: MaxMoveRate 10 (the block's 1 is not applied)" );

	const ENEMY_TYPES & bt = EnemyTypes[ ENEMY_BeamTurret ];
	const ENEMY_TYPES & btc = compiled[ ENEMY_BeamTurret ];
	check( bt.Shield == 160 && bt.Radius == 75.0F && bt.Viewcone == 360.0F,
		"Beam Turret: its own block (shield 160, radius 75)" );
	check( bt.MaxMoveRate == btc.MaxMoveRate && bt.MinRange == btc.MinRange &&
		bt.PrimaryFireRate == btc.PrimaryFireRate && bt.Behave.Flags == btc.Behave.Flags &&
		bt.Behave.HearRange == btc.Behave.HearRange && bt.Behave.ThinkTime == btc.Behave.ThinkTime &&
		bt.Behave.Anticipate_Move == btc.Behave.Anticipate_Move,
		"Beam Turret: nothing from the Lazer Bot block" );

	const ENEMY_TYPES & dt = EnemyTypes[ ENEMY_DuelTurret ];
	check( dt.Shield == 300 && dt.Radius == 190.0F && dt.Behave.Anticipate_Move == 0.2F &&
		dt.Behave.Flags == AI_BEHAVIOUR_ANTICIPATE_MOVE,
		"Duel Turret: shield 300, radius 190, anticipate 0.2" );

	const ENEMY_TYPES & am = EnemyTypes[ ENEMY_AirMoble ];
	check( am.Shield == 512 && am.Radius == 145.0F && am.Viewcone == 90.0F && am.MaxRange == 1024.0F,
		"AirMoble: shield 512, radius 145, view 90" );
	const ENEMY_TYPES & lam = EnemyTypes[ ENEMY_LEADER_AirMoble ];
	check( lam.Shield == 600 && lam.Radius == 145.0F && lam.Viewcone == 180.0F,
		"Leader AirMoble: shield 600, radius 145, view 180" );

	const ENEMY_TYPES & lm = EnemyTypes[ ENEMY_LEADER_Max ];
	check( lm.Shield == 1024 && lm.Radius == 190.0F && lm.Viewcone == 360.0F &&
		lm.MaxMoveRate == 6.0F && lm.MaxTurnRate == 3.0F && lm.MinRange == 64.0F &&
		lm.PrimaryFireRate == 2.0F,
		"Leader Max: its own block (shield 1024, move 6, turn 3, fire 2)" );
	check( ( lm.Behave.Flags & AI_BEHAVIOUR_ATTACK_ONSITE ) != 0,
		"Leader Max: attacks on sight (its own flags, not the Duel block's)" );

	/* 3. Leader Lazer Bot = Lazer Bot + Remastered's leader values */
	ENEMY_TYPES leader, base;
	memcpy( &leader, &EnemyTypes[ ENEMY_LEADER_LazerBot ], sizeof( leader ) );
	memcpy( &base, &EnemyTypes[ ENEMY_LazerBot ], sizeof( base ) );
	check( !strcasecmp( leader.ModelFilename, "LLazbot.cob" ) && leader.MaxMoveRate == 15.0F &&
		leader.Shield == 2048, "Leader Lazer Bot: LLazbot.cob, MaxMoveRate 15, shield 2048" );
#ifdef EDITION_REMASTER
	/* Remastered's Gun_LazerBot: gun 2 as read, firing Solaris missiles, its
	 * turn values KEX's per-tick ones at 60 ticks a second */
	const u_int16_t lazer_gun = GUN_LazerBot;
	const GUNTYPE & lg = GunTypes[ GUN_LazerBot ];
	const GUNTYPE & pg = GunTypes[ GUN_Pulse ];
	check( lg.WeaponType == SOLARISMISSILE && lg.PrimarySecondary &&
		pg.WeaponType == ENEMYHOMINGMISSILE && pg.PrimarySecondary,
		"Lazer Bot gun fires Solaris missiles; gun 2 keeps the homing missile" );
	const float tick = 60.0F / 71.0F;
	check( fabsf( lg.gtMaxTurnSpeed - ( pg.gtMaxTurnSpeed * tick ) ) < 1.0e-4F &&
		fabsf( lg.gtTurnAccell - ( pg.gtTurnAccell * tick ) ) < 1.0e-5F &&
		fabsf( lg.gtTurnDecell - ( 1.0F - powf( 1.0F - pg.gtTurnDecell, tick ) ) ) < 1.0e-4F,
		"Lazer Bot gun: gun 2's turn values at KEX's 60 ticks a second" );
	check( lg.ReloadTime == pg.ReloadTime && lg.BurstMasterTime == pg.BurstMasterTime &&
		lg.BurstMasterCount == pg.BurstMasterCount && lg.BurstAngle == pg.BurstAngle &&
		lg.XRotMin == pg.XRotMin && lg.XRotMax == pg.XRotMax && lg.PowerLevel == pg.PowerLevel,
		"Lazer Bot gun: every other value equals gun 2 as read" );
	check( lg.KexFlight && !pg.KexFlight, "Lazer Bot gun: its missiles fly as KEX flies them; gun 2's do not" );
	const VECTOR * aim = EnemyTypes[ ENEMY_LazerBot ].GunAimPos[ 0 ];
	check( aim->x == 0.0F && aim->y == 82.5F && aim->z == -100.0F,
		"Lazer Bot: aims from KEX gunAimPositions (0 -100 82.5, z up)" );
	/* homing from launch on the bot's target (KEX AimAtTarget), launched
	 * along the gun (Gun_LazerBot bPreciseRotation FALSE, muzzle dir forward) */
	check( lg.HomeOnTarget && !lg.AutoAim && !lg.FireAlongFirePosDir,
		"Lazer Bot gun: its missiles home on its target, launched along the gun" );
	check( base.GunType[ 0 ] == GUN_LazerBot, "Lazer Bot: Gun_LazerBot" );
#else
	const u_int16_t lazer_gun = GUN_Pulse;
	check( base.GunType[ 0 ] == GUN_Pulse && GunTypes[ GUN_Pulse ].WeaponType == ENEMYHOMINGMISSILE,
		"Lazer Bot: gun 2, homing missiles (1998)" );
#endif
	check( leader.ControlType == ENEMY_CONTROLTYPE_CRAWL_AI && leader.AiMode == AIMODE_FOLLOWPATH &&
		leader.NumOfGuns == 1 && leader.GunType[ 0 ] == lazer_gun,
		"Leader Lazer Bot: crawl brain, follows its path, the Lazer Bot's gun" );
	base.ModelFilename = leader.ModelFilename;
	base.MaxMoveRate = leader.MaxMoveRate;
	base.Shield = leader.Shield;
	check( !memcmp( &leader, &base, sizeof( base ) ),
		"Leader Lazer Bot: every other field equals the Lazer Bot's" );

	printf( "%s (%d failures)\n", failures ? "FAILED" : "ALL PASS", failures );
	return failures ? 1 : 0;
}
