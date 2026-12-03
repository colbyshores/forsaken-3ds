/* aijump.cpp -- AI_JUMP, Boss_Ramqan's hopping brain (ENEMY_CONTROLTYPE_JUMP_AI)
 *
 * A port of Forsaken Remastered's kexForsakenAIBrainJump; Boss_Ramqan is its
 * only user, and the whole file is EDITION_REMASTER only. Each frame does
 * what KEX does each tick (addresses are the ForsakenEx Linux build):
 *
 *   MODE_FollowPath (0x005e9c90): think, update the guns (also airborne),
 *   then, while a player is in range, count the brain timer down and, once
 *   it is out and the current anim has finished, step the sequence:
 *   idle -> squat -> SetupJump (takeoff) -> jump-idle; landing -> idle and
 *   the timer restarts at the type's IdleTime.
 *   ProcessControl (0x005e9920): airborne -> DoMovement (0x005e97a0), a
 *   75-tick parametric arc that writes Object.Pos directly.
 *
 * KEX brains count 60 Hz ticks; this engine counts framelag at 71 Hz. The
 * brain's own constants (75-tick hop) are scaled by 60/71 here; times read
 * from the KEX defs (IdleTime) are already in 1998 units (KEX's def loader
 * divides them by 71/60), so the timer counts framelag as they stand.
 *
 * State lives in 5 ENEMY fields (JumpT, JumpInAir, JumpStart, JumpTarget,
 * JumpApexY) under EDITION_REMASTER; JumpT counts KEX ticks.
 */

#include <stdio.h>
#include <math.h>
#include <float.h>

#include "game/main.h"
#include "math/new3d.h"
#include "data/mload.h"
#include "game/object.h"
#include "world/node.h"
#include "world/collision.h"
#include "game/enemies.h"
#include "game/trigarea.h"
#include "game/boss_ramqan.h"
#include "ai/ai.h"
#include "game/oct2.h"

/* Boss_Ramqan's jump AI is Remaster-only content: the ENEMY state
 * fields it drives exist only under EDITION_REMASTER (enemies.h), and
 * the dispatch slot is never selected in the 1998 build. The whole
 * body is compiled out of the original edition. */
#ifdef EDITION_REMASTER

constexpr float KEX_TICKS_PER_FRAMELAG = ( 60.0F / 71.0F );
constexpr float JUMP_DURATION_TICKS = 75.0F;	/* DoMovement */
constexpr float JUMP_ARC_SCALE = 4.0F;			/* DoMovement */
constexpr float JUMP_FLOOR_TRACE = 1000.0F;	/* SetupJump, ClampToFloor */
constexpr u_int16_t NODE_DISABLED = 0x20;		/* kexForsakenNodeManager::DisableNode */

/* RamqanSeqs (boss_ramqan.cpp, KEX defs/animSeq.txt "RamqanSeqs"). */
constexpr int16_t JUMPSEQ_Idle = 0;
constexpr int16_t JUMPSEQ_Squat = 1;
constexpr int16_t JUMPSEQ_Jump = 2;
constexpr int16_t JUMPSEQ_JumpIdle = 3;
constexpr int16_t JUMPSEQ_Land = 4;

u_int16_t MoveGroup( MLOADHEADER * m, VECTOR * StartPos,
							u_int16_t StartGroup, VECTOR * MoveOffset );

/* The floor up to JUMP_FLOOR_TRACE below Pos (KEX traces straight down in
 * SetupJump and ClampToFloor). False: nothing within range. */
static bool JumpFloorBelow( VECTOR * Pos, u_int16_t Group, VECTOR * Floor )
{
	VECTOR		Move_Off = { 0.0F, -JUMP_FLOOR_TRACE, 0.0F };
	VECTOR		TempPos_New;
	NORMAL		TempNormal;
	u_int16_t	TempGroup;

	return( BackgroundCollide( &MCloadheadert0, &Mloadheader, Pos, Group, &Move_Off,
							   Floor, &TempGroup, &TempNormal, &TempPos_New, false, nullptr ) );
}

/* KEX ClampToFloor (0x005e9380) puts a grounded boss on the floor below it
 * every tick. A grounded boss never moves, so doing it once when it comes
 * to rest (load, landing) gives the same position. The floor-normal tilt
 * ClampToFloor also applies is not ported: every pad Ramqan uses is flat. */
void JumpSnapToFloor( ENEMY * Enemy )
{
	VECTOR	Floor;

	if( JumpFloorBelow( &Enemy->Object.Pos, Enemy->Object.Group, &Floor ) )
		Enemy->Object.Pos.y = Floor.y;
}

/* KEX ChooseNextNode (0x005e99c0). Starts from the nearest node. A node
 * with a single link always takes it (dead-end pads send the boss back).
 * Otherwise the pick is among links that are enabled, in the boss's
 * network and neither the previous nor the current node: the first such
 * link, replaced by each later one when rand % (NumOfLinks / 2) is
 * non-zero. With no such link the current node stays the target, so the
 * boss hops in place. */
static void JumpChooseNextNode( ENEMY * Enemy )
{
	NODE *	cur;
	NODE *	link;
	NODE *	pick = nullptr;
	int		i;

	if( !Enemy->TNode )
		Enemy->TNode = Enemy->Object.NearestNode;
	cur = (NODE *) Enemy->TNode;
	if( !cur || !NodeNetworkHeader.State ) return;

	if( cur->NumOfLinks == 1 )
	{
		Enemy->LastTNode = cur;
		Enemy->TNode = cur->NodeLink[ 0 ];
		return;
	}

	for( i = 0; i < cur->NumOfLinks; i++ )
	{
		link = cur->NodeLink[ i ];
		if( !link ) continue;
		if( link->Flags & NODE_DISABLED ) continue;
		if( !( link->NetMask & Enemy->Object.NodeNetwork ) ) continue;
		if( link == (NODE *) Enemy->LastTNode || link == cur ) continue;

		if( !pick )
			pick = link;
		else if( Random_Range( (u_int16_t) ( cur->NumOfLinks >> 1 ) ) )
			pick = link;
	}

	if( pick )
	{
		Enemy->LastTNode = cur;
		Enemy->TNode = pick;
	}
}

/* KEX SetupJump (0x005e9af0): take off for the next node. The landing
 * point is the node's SolidPos (floor + 75, Nodeload) traced down to the
 * floor; the arc's apex height is the node's authored Pos.y. */
static void JumpBegin( ENEMY * Enemy )
{
	NODE *	target;
	VECTOR	Floor;

	JumpChooseNextNode( Enemy );
	target = (NODE *) Enemy->TNode;
	if( !target )
	{
		SetCurAnimSeq( JUMPSEQ_Idle, &Enemy->Object );
		Enemy->Timer = EnemyTypes[ Enemy->Type ].Behave.IdleTime;
		return;
	}

	Enemy->JumpInAir = true;
	Enemy->JumpT = 0.0F;
	SetCurAnimSeq( JUMPSEQ_Jump, &Enemy->Object );

	Enemy->JumpStart = Enemy->Object.Pos;
	Enemy->JumpTarget = target->SolidPos;
	if( JumpFloorBelow( &target->SolidPos, target->Group, &Floor ) )
		Enemy->JumpTarget = Floor;
	Enemy->JumpApexY = target->Pos.y;
	Enemy->Object.NearestNode = target;
}

/* Finite: NaN fails both comparisons and the infinities fail the bounds. */
static bool JumpFinite( float x )
{
	return ( x >= -FLT_MAX ) && ( x <= FLT_MAX );
}

/* Bound on a saved hop coordinate. The largest level coordinate in the
 * shipped levels is 28071 (azt-sp01; vertices and group boxes of all 62
 * .mxv files). 1.0e6 leaves a wide margin and keeps the arc's
 * ( apex - landing ) * JUMP_ARC_SCALE and MoveGroup's distances far from
 * overflow; a finite but huge value would still hang MoveGroup. NaN fails
 * both comparisons. */
constexpr float JUMP_COORD_LIMIT = 1.0e6F;

static bool JumpCoordValid( float x )
{
	return ( x >= -JUMP_COORD_LIMIT ) && ( x <= JUMP_COORD_LIMIT );
}

/* Whether a hop state read back from a save is one the brain can have made
 * (EnemyPool::restore refuses the file if not). JumpT is finite and not
 * negative. An airborne hop is short of its landing, because JumpDoMovement
 * lands it on the step that reaches JUMP_DURATION_TICKS, and its arc lies
 * within level range. A grounded boss keeps the last step's JumpT, which
 * is past 75 by up to one step, until its next hop resets it. A step has no
 * fixed limit (the framelag clamp in MainGame exists only in DEBUG_ON
 * builds, and the 3DS build does not define it), so grounded JumpT is not
 * bounded above. A corrupt value must not get through: a NaN JumpT
 * never lands, and MoveGroup loops forever on a NaN position, including
 * one an overflowing arc produces. */
bool JumpStateValid( const ENEMY * Enemy )
{
	if( !JumpFinite( Enemy->JumpT ) || ( Enemy->JumpT < 0.0F ) )
		return false;
	if( !Enemy->JumpInAir )
		return true;
	return ( Enemy->JumpT < JUMP_DURATION_TICKS )
		&& JumpCoordValid( Enemy->JumpStart.x ) && JumpCoordValid( Enemy->JumpStart.y ) && JumpCoordValid( Enemy->JumpStart.z )
		&& JumpCoordValid( Enemy->JumpTarget.x ) && JumpCoordValid( Enemy->JumpTarget.y ) && JumpCoordValid( Enemy->JumpTarget.z )
		&& JumpCoordValid( Enemy->JumpApexY );
}

/* KEX DoMovement (0x005e97a0): one step of the 75-tick arc, lerp in x/z
 * and y plus a parabola (apex - landing) * 4 * (u - u^2), then the group
 * move and the enemy trigger-area checks for the new and old group. */
static void JumpDoMovement( ENEMY * Enemy )
{
	float		u, arc;
	VECTOR *	s = &Enemy->JumpStart;
	VECTOR *	d = &Enemy->JumpTarget;
	VECTOR		StartPos = Enemy->Object.Pos;
	VECTOR		MoveOff;
	u_int16_t	OldGroup = Enemy->Object.Group;

	Enemy->JumpT += framelag * KEX_TICKS_PER_FRAMELAG;

	if( Enemy->JumpT >= JUMP_DURATION_TICKS )
	{
		Enemy->JumpInAir = false;
		Enemy->Object.Pos = *d;
		SetCurAnimSeq( JUMPSEQ_Land, &Enemy->Object );
	}
	else
	{
		u = Enemy->JumpT / JUMP_DURATION_TICKS;
		arc = ( Enemy->JumpApexY - d->y ) * JUMP_ARC_SCALE * ( u - ( u * u ) );
		Enemy->Object.Pos.x = s->x + ( d->x - s->x ) * u;
		Enemy->Object.Pos.y = s->y + ( d->y - s->y ) * u + arc;
		Enemy->Object.Pos.z = s->z + ( d->z - s->z ) * u;
	}

	MoveOff.x = Enemy->Object.Pos.x - StartPos.x;
	MoveOff.y = Enemy->Object.Pos.y - StartPos.y;
	MoveOff.z = Enemy->Object.Pos.z - StartPos.z;
	Enemy->Object.Group = MoveGroup( &Mloadheader, &StartPos, OldGroup, &MoveOff );

	if( !Enemy->JumpInAir )
		JumpSnapToFloor( Enemy );

	TriggerAreaEnemyCheck( &StartPos, &Enemy->Object.Pos, Enemy->Object.Group );
	if( Enemy->Object.Group != OldGroup )
		TriggerAreaEnemyCheck( &StartPos, &Enemy->Object.Pos, OldGroup );
}

/* KEX DoScan (0x005d54c0): target the nearest player. */
static void JumpScan( ENEMY * Enemy )
{
	Tinfo->Flags = 0;
	SET_TARGET_PLAYERS;
	AI_GetDistToNearestTarget( Enemy );
	if( Tinfo->TObject ) Enemy->TShip = Tinfo->TObject;
}

/* The in-range part of KEX MODE_FollowPath: scan for a target when none
 * is seen, run the brain timer, then step the anim sequence once the
 * current one has played out. Seq 3 (jump idle) is left by the landing in
 * JumpDoMovement. */
static void JumpFollowPathStep( ENEMY * Enemy )
{
	if( !( Enemy->AIFlags & AI_ICANSEEPLAYER ) && !Enemy->TShip )
		JumpScan( Enemy );

	Enemy->Timer -= framelag;
	if( Enemy->Timer > 0.0F ) return;
	Enemy->Timer = 0.0F;

	if( Enemy->Object.Animating ) return;

	switch( Enemy->Object.CurAnimSeq )
	{
	case JUMPSEQ_Idle:
		SetCurAnimSeq( JUMPSEQ_Squat, &Enemy->Object );
		break;
	case JUMPSEQ_Squat:
		JumpBegin( Enemy );
		break;
	case JUMPSEQ_Jump:
		SetCurAnimSeq( JUMPSEQ_JumpIdle, &Enemy->Object );
		break;
	case JUMPSEQ_Land:
		SetCurAnimSeq( JUMPSEQ_Idle, &Enemy->Object );
		Enemy->Timer = EnemyTypes[ Enemy->Type ].Behave.IdleTime;
		break;
	default:
		break;
	}
}

/*===================================================================
	AI_JUMP_FOLLOWPATH — main per-frame entry from AI_JUMP_Mode[].
===================================================================*/
void AI_JUMP_FOLLOWPATH( ENEMY * Enemy )
{
	GUNOBJECT *	GunObject;

	/* kexForsakenEnemy::Tick (0x005f3f80) zeroes every gun's aim error
	 * before the brain runs, so a gun the brain does not aim this tick
	 * (the target is not seen) stops turning. The precise-rotation guns
	 * turn by AI_Angle every frame the boss is in range; without this they
	 * would keep turning by a stale error (or, before the first aim, by
	 * uninitialised memory: NaN on the 3DS, EMULATOR run emu1). */
	for( GunObject = Enemy->Object.FirstGun; GunObject; GunObject = GunObject->Next )
	{
		GunObject->AI_Angle.x = 0.0F;
		GunObject->AI_Angle.y = 0.0F;
		GunObject->AI_Angle.z = 0.0F;
	}

	/* KEX turns no part of the body here: kexForsakenAIBrain::AimAtTarget
	 * (0x005d46b0) aims the turret components (wired in boss_ramqan.cpp);
	 * the body keeps its spawn orientation. */
	AI_THINK( Enemy, false, false );
	AI_UPDATEGUNS( Enemy );

	if( Enemy->AIFlags & AI_ANYPLAYERINRANGE )
		JumpFollowPathStep( Enemy );

	if( Enemy->JumpInAir )
		JumpDoMovement( Enemy );
}

/* Reuse 1998 IDLE/SCAN handlers — the KEX brain doesn't differentiate
 * between scan and idle; both just tick down before the next hop
 * decision. Wire to AI_CRAWL_IDLE/SCAN to avoid duplicating logic. */

void (* AI_JUMP_Mode[ ])( ENEMY * Enemy ) = {
	nullptr,
	AI_JUMP_FOLLOWPATH,	/* AIMODE_FOLLOWPATH */
	AI_CRAWL_IDLE,		/* AIMODE_IDLE */
	AI_CRAWL_SCAN,		/* AIMODE_SCAN */
	nullptr,			/* MOVETOTARGET */
	nullptr,			/* FIREATTARGET */
	nullptr,			/* DOGFIGHT */
	nullptr,			/* KILLMINE */
	nullptr,			/* RETREAT */
	nullptr,			/* FORMATION */
	nullptr,			/* DEATH_CRASHNBURN */
	nullptr,			/* DEATH_PINGOFF */
};

void AI_JUMP( ENEMY * Enemy )
{
	if( AI_JUMP_Mode[ Enemy->Object.AI_Mode ] )
		( * AI_JUMP_Mode[ Enemy->Object.AI_Mode ] )( Enemy );
}
#endif /* EDITION_REMASTER */
