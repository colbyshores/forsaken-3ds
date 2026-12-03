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
#include "world/node.h"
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
	/* Remastered's ai.thinkTime is 0 (think every tick). Kept at the
	 * Mekton's 10: the drone has no guns and follows no target, so a think
	 * only matters for AI_ANYPLAYERINRANGE, which the range below sets on
	 * every think anyway, while each think can cast a line-of-sight ray. */
	Type.Behave.ThinkTime = 10.0F;
	Type.Behave.ThinkRange = 262144.0F;	/* it drives its track wherever the player is */
	Type.Behave.HearRange = 4096.0F;
	Type.Behave.BlindSearchTime = 600.0F;
	Type.Behave.RetreatTime = 1200.0F;
}

/*===================================================================
	Procedure	:	Does the CargoDrone hold at this node?
	Input		:	NODE	*	Node
				:	u_int32_t	Network		( the drone's node network )
	Output		:	bool		true = it stays on Node
	Remastered holds the drone through its node choice:
	kexForsakenNode::ChooseSplineNode (ForsakenEx 0x6984b0) takes only
	links without flag 0x20 and returns the current node when there is
	none, so the drone keeps re-targeting its node until a trigger enables
	the next one; MODE_FollowPath (0x5dba10) has no other stop. The port's
	FindSuitableSplineNode falls back to disabled links, so the drone asks
	here instead. It holds at an enabled lift wait, and at any node none of
	whose links on its network it may drive to: on defend2 the barrier
	nodes 207, 63 and 22 and the last node 66.
	A disabled lift wait is not a hold, and a link to one counts as one the
	drone may drive to: a lift whose lever was worked before the drone got
	there (another enemy can fire the wait zone first) has run empty and
	disabled its wait, and the drone drives over the wait to the upper node
	as master did, instead of stopping on the node before it for good.
===================================================================*/
bool CargoDroneHoldsAt( NODE * Node, u_int32_t Network )
{
	int	i;

	if( Node->Flags & NODE_LIFTWAIT )
		return !( Node->Flags & NODE_DISABLED );	/* a lift wait holds only while enabled */
	for( i = 0; i < Node->NumOfLinks; i++ )
	{
		if( ( !( Node->NodeLink[ i ]->Flags & NODE_DISABLED ) || ( Node->NodeLink[ i ]->Flags & NODE_LIFTWAIT ) ) &&
			( Node->NodeLink[ i ]->NetMask & Network ) )
			return false;
	}
	return true;
}

#endif
