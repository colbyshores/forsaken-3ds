/* cargodrone.cpp -- CargoDrone, Forsaken Remastered's non-combat N64 drone
 * (enemy 101; kEnemy_CargoDrone in ForsakenEX.kpf defs/n64Enemies.txt). Only
 * defend2 places one: it drives a fixed node track, rides the level's lifts
 * and waits at its barriers until the player works the switches.
 *
 * Remaster runs it on kexForsakenAIBrainCrawl, a C++ port of the 1998 crawl
 * brain, so it keeps the 1998 CRAWL_AI brain of the Mekton type it is copied
 * from and takes every value of the Remaster definition. The definition's
 * numbers are in the 1998 units (KEX divides its times by 71/60 at load to
 * get its 60 Hz ticks), so they are used as written. Two of its AI bits have
 * no 1998 flag: bNoTrackBSP (the drone is never snapped to the floor; see
 * CrawlGroundSnap in enemies.cpp) and bNoTrackBGObjects FALSE (it rides the
 * BG objects under it; the lift ride in bgobjects.cpp).
 *
 * The audit behind every value, with ForsakenEx addresses, is
 * docs/ai_analysis/bosses/cargodrone.md.
 */

#ifdef EDITION_REMASTER

#include "game/main.h"
#include "math/new3d.h"
#include "game/compobjects.h"
#include "game/object.h"
#include "game/enemies.h"
#include "ai/ai.h"
#include "game/primary.h"
#include "game/secondary.h"
#include "game/cargodrone.h"

/*===================================================================
	Procedure	:	Fill EnemyTypes[ ENEMY_CargoDrone ]
	Input		:	Nothing
	Output		:	Nothing
	Called on every single-player level load, after enemies.txt has
	rewritten the Mekton entry it starts from.
===================================================================*/
void CargoDronePreLoadType( void )
{
	ENEMY_TYPES & Type = EnemyTypes[ ENEMY_CargoDrone ];

	Type = EnemyTypes[ ENEMY_Mekton ];		/* CRAWL_AI, AIMODE_FOLLOWPATH, sphere collision */
	Type.ModelFilename = "n64\\cargodrone.mx";	/* the mesh of Remaster's bgobjects/n64/cargodrone.cob */
	Type.AnimSeqs = nullptr;

	Type.NumOfGuns = 0;
	Type.PrimaryWeaponType = NO_PRIMARY;
	Type.SecondaryWeaponType = NO_SECONDARY;

	Type.TurnRateAccell = 0.065F;
	Type.TurnRateDecell = 0.0611F;
	Type.MaxTurnRate = 3.0F;
	Type.MoveRateAccell = 0.065F;
	Type.MoveRateDecell = 0.0611F;
	Type.MaxMoveRate = 8.0F;
	Type.Viewcone = 180.0F;
	Type.MinRange = 768.0F;
	Type.MaxRange = 1152.0F;
	Type.Shield = 25000;
	Type.MoveRestrictClearTime = 30.0F;
	Type.Radius = 75.0F;
	Type.PrimaryFireRate = 20.0F;
	Type.SecondaryFireRate = 30.0F;
	Type.PowerLevel = 2;

	Type.Behave.Flags = AI_BEHAVIOUR_PRECISECONTROL;
	Type.Behave.Anticipate_Move = 0.3F;
	Type.Behave.NetworkRange = 0.0F;
	Type.Behave.Avoid_Primary = 0.0F;
	Type.Behave.Avoid_Secondary = 0.0F;
	Type.Behave.Avoid_Mines = 0.0F;
	Type.Behave.IdleTime = 5.0F;
	Type.Behave.ScanTime = 0.0F;
	Type.Behave.ThinkTime = 0.0F;
	Type.Behave.ThinkRange = 262144.0F;	/* it drives its track wherever the player is */
	Type.Behave.HearRange = 4096.0F;
	Type.Behave.BlindSearchTime = 600.0F;
	Type.Behave.RetreatTime = 1200.0F;
}

#endif
