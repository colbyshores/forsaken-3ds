/* aidreadnaught.cpp -- Boss_DreadNaught (Remaster enemy 107, munitions)
 *
 * Forsaken Remastered runs the DreadNaught on kexForsakenAIBrainFly, its port
 * of the 1998 FLY_AI brain, so the boss keeps the 1998 fly movement and gun
 * code and gets only what differs:
 *
 *  - Its type (DreadNaughtInitType) from the KEX def (defs/n64Enemies.txt,
 *    "Enemy kEnemy_Boss_DreadNaught"), its three guns (GUN_DreadNaught* in
 *    enemies.cpp) and fire positions (defs/firePos.txt). KEX vectors are
 *    (x, y forward, z up) in world units; here they are (x, z, y).
 *  - Turret components by flat depth-first index (DreadNaughtSetupComps),
 *    as KEX's kexForsakenEnemy::InitCommonData @0x5f1120 does: the gun_1
 *    base is a model-less pivot that has no .cob ID.
 *  - FOLLOWPATH (DreadNaughtFollowPath), a port of
 *    kexForsakenAIBrainFly::MODE_FollowPath @0x5e7020 for a type without
 *    ai.bAttackFind: it never leaves its nodes to dogfight, it fires while
 *    following them, and it honours the disabled node bit (0x20) the level
 *    triggers set and clear (EVENT_EnemySetTargetNode / ...NextTargetNode).
 *  - Its secondary (DreadNaughtFireSecondary), a port of
 *    kexForsakenAIBrainFly::UpdateWeapons @0x5e6e90: two homing missiles
 *    from the nose when the player is ahead, a mine dropped behind otherwise.
 *  - The component states of n64\dreadnaught.cob. Its anim sequences
 *    (stop 0-0.9 s, activate 1.0-1.9 s, squish 2.0-3.0 s) are switched by
 *    the level (EVENT_SetEnemyAnimSeq in triggers.cpp), and the base
 *    component marks 0-1.5 s Invulnerable (5), 1.5-2.5 s state 8 (see
 *    PROPSTATE_NoDeath, handled in DamageEnemy) and 2.5-3.0 s Destroy (6).
 *    KEX kexForsakenEnemy::Tick @0x5f3f80 kills the enemy when Destroy is
 *    active; AI_DREADNAUGHT does the same.
 *
 * The munitions script this serves: the boss waits, invulnerable, until the
 * four pulse turrets in its room die; then its nodes open, it drops its
 * shields and patrols, firing. Damage cannot kill it: at no shield it fires
 * its trigger mod ("DNPanic"), its shields come back and its route now runs
 * through the crusher. Running the crusher while it is inside the kill zone
 * plays the squish sequence, which destroys it and spawns the key that opens
 * the exit. docs/ai_analysis/bosses/dreadnaught.md has the evidence.
 *
 * EDITION_REMASTER only, like every N64 enemy.
 */

#include <stdio.h>
#include <math.h>

#include "game/main.h"
#include "math/new3d.h"
#include "math/quat.h"
#include "data/mload.h"
#include "game/compobjects.h"
#include "game/object.h"
#include "world/node.h"
#include "net/networking.h"
#include "game/ships.h"
#include "game/models.h"
#include "game/enemies.h"
#include "ai/ai.h"
#include "game/primary.h"
#include "game/secondary.h"
#include "game/oct2.h"
#include "audio/sfx.h"

#ifdef EDITION_REMASTER

namespace {

/* Node flag a KEX level trigger sets to close a node (EVENT 26) and clears to
 * open it (EVENT 25); kexForsakenNodeManager::EnableNode @0x697020. */
constexpr u_int16_t KEX_NODE_DISABLED = 0x20;

/* An alt-secondary charge lives 80 KEX frames (60 Hz,
 * particles/mine_quantum_dreadnaught.particle "frames = 80"): 80 * 71 / 60
 * framelag ticks. */
constexpr float DREADNAUGHT_CHARGE_LIFE = 94.666664F;

/* defs/animSeq.txt "DreadNauntSeqs" (sic). */
ANIM_SEQ DreadNaughtSeqs[] = {
	{ 0.0F * ANIM_SECOND, 0.9F * ANIM_SECOND },	// 0: stop (shields up)
	{ 1.0F * ANIM_SECOND, 1.9F * ANIM_SECOND },	// 1: activate (shields drop at 1.5 s)
	{ 2.0F * ANIM_SECOND, 3.0F * ANIM_SECOND },	// 2: squish (Destroy at 2.5 s)
};
constexpr int16_t DREADNAUGHT_NUM_SEQS = 3;

/* defs/firePos.txt, gunAimPositions_1..3. gun_1 is the top cannon at the
 * back (dn_gun2.mx), gun_2 the left cannon (dn_gun1.mx), gun_3 the right
 * one (dn_gun3.mx). */
FIREPOS DreadNaughtTopFirePos = {	// DreadNaughtFirePosCannon2
	1,
	{ { -0.75264F, 110.38976F, -103.17824F } },
	{ { 0.0F, 0.0F, 1.0F } }
};
FIREPOS DreadNaughtLeftFirePos = {	// DreadNaughtFirePosCannon1
	1,
	{ { -249.62816F, 16.22016F, 152.78336F } },
	{ { 0.2F, 0.0F, 0.8F } }
};
FIREPOS DreadNaughtRightFirePos = {	// DreadNaughtFirePosCannon3
	1,
	{ { 122.18624F, 16.22016F, 152.7808F } },
	{ { -0.1F, 0.0F, 0.9F } }
};
VECTOR DreadNaughtTopAimPos = { -0.75264F, 110.38976F, -256.0F };
VECTOR DreadNaughtLeftAimPos = { -255.62816F, 16.22016F, 0.0F };
VECTOR DreadNaughtRightAimPos = { 135.18624F, 16.22016F, 0.0F };

/* The secondary's spawn points: the two projectiles of
 * particles/solaris_dreadnaught.particle and the one of
 * particles/mine_quantum_dreadnaught.particle (which drifts backward). */
FIREPOS DreadNaughtSolarisFirePos = {
	2,
	{ { 77.26592F, 29.58336F, 239.76704F }, { -80.47104F, 29.58336F, 239.7696F } },
	{ { 0.0F, 0.0F, 1.0F }, { 0.0F, 0.0F, 1.0F } }
};
FIREPOS DreadNaughtChargeFirePos = {
	1,
	{ { -154.72128F, 13.6064F, -155.67104F } },
	{ { 0.0F, 0.0F, -1.0F } }
};
VECTOR DreadNaughtNoAimPos = { 0.0F, 0.0F, 0.0F };

/* The component at flat depth-first position Index (the root is 0), the
 * numbering KEX's turret*Component_N use. */
COMP_OBJ * CompObjAtFlatIndex( COMP_OBJ * Children, int16_t NumChildren, int16_t & Index )
{
	COMP_OBJ	*	Found;
	int16_t			Count;

	for( Count = 0; Count < NumChildren; Count++ )
	{
		if( Index == 0 )
			return( Children );
		Index--;

		if( Children->NumChildren )
		{
			Found = CompObjAtFlatIndex( Children->Children, Children->NumChildren, Index );
			if( Found )
				return( Found );
		}
		Children++;
	}
	return( nullptr );
}

COMP_OBJ * DreadNaughtComp( COMP_OBJ * Comp, int16_t FlatIndex )
{
	int16_t	Index = FlatIndex;

	if( FlatIndex < 0 )
		return( nullptr );
	return( CompObjAtFlatIndex( Comp, 1, Index ) );
}

/* kexForsakenAIBrainFly::UpdateWeapons @0x5e6e90 for this boss (it has no
 * primary): a ready secondary fires the Solaris pair when the player is
 * within 45 degrees of the nose, else drops a charge behind. The 1998
 * engine's equivalents are SOLARISMISSILE and an enemy PURGEMINE, the same
 * pattern as Boss_BigGeek's depth charges in AI_AIR_DOGFIGHT. */
void DreadNaughtFireSecondary( ENEMY * Enemy, float Yaw )
{
	FIREPOS	*	FirePosPnt;
	VECTOR		FireOffset;
	VECTOR		FireDir;
	VECTOR		UpVector;
	VECTOR		NoOffset = { 0.0F, 0.0F, 0.0F };
	u_int16_t	Bullet;
	int16_t		i;
	float		Rate = EnemyTypes[ Enemy->Type ].SecondaryFireRate;

	if( Enemy->SecondaryFireTimer > 0.0F )
		return;

	ApplyMatrix( &Enemy->Object.Mat, &SlideUp, &UpVector );

	if( ( Yaw < 45.0F ) && ( Yaw > -45.0F ) )
	{
		Enemy->SecondaryFireTimer = Rate + (float) Random_Range( (u_int16_t) Rate );
		FirePosPnt = &DreadNaughtSolarisFirePos;

		for( i = 0; i < FirePosPnt->NumPoints; i++ )
		{
			ApplyMatrix( &Enemy->Object.Mat, &FirePosPnt->Points[ i ], &FireOffset );
			ApplyMatrix( &Enemy->Object.Mat, &FirePosPnt->Dir[ i ], &FireDir );
			InitOneSecBull( OWNER_ENEMY, Enemy->Index, ++Enemy->BulletID, Enemy->Object.Group,
							&Enemy->Object.Pos, &FireOffset, &FireDir, &UpVector,
							&NoOffset, SOLARISMISSILE, false );
		}
		return;
	}

	Enemy->SecondaryFireTimer = Rate;
	FirePosPnt = &DreadNaughtChargeFirePos;
	ApplyMatrix( &Enemy->Object.Mat, &FirePosPnt->Points[ 0 ], &FireOffset );
	ApplyMatrix( &Enemy->Object.Mat, &FirePosPnt->Dir[ 0 ], &FireDir );
	Bullet = InitOneSecBull( OWNER_ENEMY, Enemy->Index, ++Enemy->BulletID, Enemy->Object.Group,
							 &Enemy->Object.Pos, &FireOffset, &FireDir, &UpVector,
							 &NoOffset, PURGEMINE, false );
	if( Bullet != INDEX_NONE )
	{
		SecBulls[ Bullet ].LifeSpan = DREADNAUGHT_CHARGE_LIFE;
	}
}

/* kexForsakenAIBrainFly::MODE_FollowPath @0x5e7020, ai.bAttackFind clear.
 * The node steering, mine checks and node switching are those of
 * AI_AIR_FOLLOWPATH; what differs is the attack block and the disabled
 * node gate. */
void DreadNaughtFollowPath( ENEMY * Enemy )
{
	NODE	*	TNode;
	OBJECT	*	TObject;
	u_int32_t	Flags = EnemyTypes[ Enemy->Type ].Behave.Flags;

	AI_THINK( Enemy, false, false );

	if( !( Enemy->AIFlags & AI_ANYPLAYERINRANGE ) )
		return;

	if( Flags & AI_BEHAVIOUR_ATTACK_ONSITE )
	{
		Tinfo->Flags = 0;
		SET_TARGET_PLAYERS;
		AI_GetDistToNearestTarget( Enemy );
		Enemy->TShip = Tinfo->TObject;
	}

	TObject = (OBJECT *) Enemy->TShip;
	TNode = (NODE *) Enemy->TNode;

	/* Without ai.bAttackFind KEX stays on its path and shoots from it; it
	 * holds fire while its target node is disabled. */
	if( TObject )
	{
		Enemy->PrimaryFireTimer -= framelag;
		if( Enemy->PrimaryFireTimer < 0.0F )
			Enemy->PrimaryFireTimer = 0.0F;
		Enemy->SecondaryFireTimer -= framelag;
		if( Enemy->SecondaryFireTimer < 0.0F )
			Enemy->SecondaryFireTimer = 0.0F;

		if( ( Enemy->AIFlags & AI_ICANSEEPLAYER ) && TNode && !( TNode->Flags & KEX_NODE_DISABLED ) )
		{
			AI_AimAtTarget( &Enemy->Object.InvMat, &Enemy->Object.Pos, &TObject->Pos );
			DreadNaughtFireSecondary( Enemy, AimData.Angle.y );
			AI_UPDATEGUNS( Enemy );
		}
	}

	if( ( Enemy->AIFlags & AI_MINEAVOID ) && ( Flags & AI_BEHAVIOUR_ATTACKMINES ) )
	{
		Enemy->AvoidTimer = 0.0F;
		AI_SetKILLMINE( Enemy );
		return;
	}

	if( !TNode )
	{
		Enemy->TNode = Enemy->Object.NearestNode;
		return;
	}

	/* A disabled target: hold still if the boss started on a disabled node
	 * and has not yet had an open one, otherwise fall back to the nearest
	 * node unless that is the target itself. */
	if( TNode->Flags & KEX_NODE_DISABLED )
	{
		if( Enemy->HoldAtDisabledNode || ( Enemy->Object.NearestNode != (void *) TNode ) )
		{
			Enemy->TNode = Enemy->Object.NearestNode;
			return;
		}
	}
	else
	{
		Enemy->HoldAtDisabledNode = false;
	}

	if( !( Enemy->Object.NodeNetwork & TNode->NetMask ) && Enemy->Object.LastNearestNode )
	{
		TNode = (NODE *) ( Enemy->TNode = WhichNode( 1, (NODE *) Enemy->Object.NearestNode, (NODE *) Enemy->Object.LastNearestNode ) );
		if( !TNode )
		{
			AI_SetSCAN( Enemy );
			return;
		}
		if( !AI_ClearLOSNonZero( &Enemy->Object, &TNode->Pos, EnemyTypes[ Enemy->Type ].Radius ) )
		{
			TNode = (NODE *) ( Enemy->TNode = Enemy->Object.NearestNode );
		}
	}

	AI_AimAtTarget( &Enemy->Object.InvMat, &Enemy->Object.Pos, &TNode->Pos );
	Enemy->AI_Angle = AimData.Angle;

	if( !( Flags & AI_BEHAVIOUR_ICANTPITCH ) )
	{
		Enemy->AIMoveFlags |= AimData.Flags;
		if( ( Flags & AI_BEHAVIOUR_DONTSTOPANDTURN ) ||
			( ( AimData.Angle.x < 15.0F ) && ( AimData.Angle.x > -15.0F ) && ( AimData.Angle.y < 15.0F ) && ( AimData.Angle.y > -15.0F ) ) )
			Enemy->AIMoveFlags |= AI_CONTROL_FORWARD;
	}
	else
	{
		if( ( Flags & AI_BEHAVIOUR_DONTSTOPANDTURN ) ||
			( ( AimData.Angle.x < 15.0F ) && ( AimData.Angle.x > -15.0F ) && ( AimData.Angle.y < 3.0F ) && ( AimData.Angle.y > -3.0F ) ) )
			Enemy->AIMoveFlags |= AI_CONTROL_FORWARD;
		Enemy->AIMoveFlags |= ( AimData.Flags & ( AI_CONTROL_TURNLEFT + AI_CONTROL_TURNRIGHT ) );
		if( AimData.Flags & AI_CONTROL_TURNUP )
			Enemy->AIMoveFlags |= AI_CONTROL_UP;
		else if( AimData.Flags & AI_CONTROL_TURNDOWN )
			Enemy->AIMoveFlags |= AI_CONTROL_DOWN;
	}

	if( DistanceVector2Vector( &Enemy->Object.Pos, &TNode->Pos ) < 64.0F )
	{
		Tinfo->Flags = 0;
		SET_TARGET_NODES;
		AI_GetDistToNearestTarget( Enemy );
		Enemy->TNode = Tinfo->TObject;
	}

	if( ( Enemy->AIFlags & AI_MINEAVOID ) && ( Flags & AI_BEHAVIOUR_AVOIDMINES ) )
	{
		Enemy->TNode = ChooseAlternateNode( Enemy->Object.NodeNetwork, (NODE *) Enemy->Object.NearestNode, (NODE *) Enemy->TNode );
		Enemy->AIFlags &= ~AI_MINEAVOID;
		Enemy->AIMoveFlags &= ~AI_CONTROL_FORWARD;
	}
}

/* The Destroy state: KEX kexForsakenEnemy::Kill @0x5ed560 with the 1998
 * engine's boss explosion (DamageEnemy's boss branch). KillUsedEnemy drops
 * the held pickup and fires the trigger mod (already spent by then). */
void DreadNaughtDestroyed( ENEMY * Enemy )
{
	VECTOR	Up;
	VECTOR	Pos;

	ApplyMatrix( &Enemy->Object.Mat, &SlideUp, &Up );
	PlaySfx( SFX_BIKER_VP, 0.0F );
	CreateExplosionDonut( &Enemy->Object.Pos, &Up, Enemy->Object.Group );
	CreateNewExplosion( &Enemy->Object.Pos, &Up, Enemy->Object.Group );

	Pos = Enemy->Object.Pos;
	Pos.x += 512.0F;
	ForcePlayPannedSfx( SFX_Exp2, Enemy->Object.Group, &Pos, 0.0F );
	Pos.x -= 1024.0F;
	ForcePlayPannedSfx( SFX_BangBang, Enemy->Object.Group, &Pos, 0.0F );
	Pos.x += 512.0F;
	Pos.z += 512.0F;
	ForcePlayPannedSfx( SFX_Exp3, Enemy->Object.Group, &Pos, 0.0F );
	Pos.z -= 1024.0F;
	ForcePlayPannedSfx( SFX_Exp4, Enemy->Object.Group, &Pos, 0.0F );

	Ships[ WhoIAm ].ShakeTimer = 3.0F * 60.0F;
	Ships[ WhoIAm ].ShakeForce = 3.0F;

	KillUsedEnemy( Enemy );

	/* Keep EnemyFlyUnderAiControl and ProcessEnemies off the freed enemy. */
	Enemy->AIFlags = 0;
	Enemy->Status &= ~ENEMY_STATUS_Enable;
}

}

/*===================================================================
	Procedure	:	Boss_DreadNaught AI, called by AI_AIR before its mode table
	Input		:	ENEMY * Enemy
	Output		:	bool	true: handled (or killed), skip the mode table
===================================================================*/
bool AI_DREADNAUGHT( ENEMY * Enemy )
{
	/* The squish sequence (2) ends in the base component's destroy window
	 * (2.5-3.0 s); a long frame can step Time past the window to the clamped
	 * end of the sequence, so a finished squish counts as destroyed too. */
	if( Enemy->Object.Components &&
		( CompObjStateSet( Enemy->Object.Components, 1, Enemy->Object.Time, PROPSTATE_Destroy ) ||
		  ( ( Enemy->Object.CurAnimSeq == 2 ) && !Enemy->Object.Animating ) ) )
	{
		DreadNaughtDestroyed( Enemy );
		return( true );
	}

	if( Enemy->Object.AI_Mode != AIMODE_FOLLOWPATH )
		return( false );

	DreadNaughtFollowPath( Enemy );
	return( true );
}

/*===================================================================
	Procedure	:	Fill Boss_DreadNaught's type from its KEX def
	Input		:	ENEMY_TYPES * Type
	Output		:	Nothing
	Notes		:	defs/n64Enemies.txt "Enemy kEnemy_Boss_DreadNaught"; the ai.*
					booleans map to the AI_BEHAVIOUR_* bit of the same value
					(KEX's parser in kexEnemyInfoDefinition::OnGameStart @0x5bd800).
===================================================================*/
void DreadNaughtInitType( ENEMY_TYPES * Type )
{
	Type->ModelFilename = "n64\\dreadnaught.cob";
	Type->StealthMode = NO_STEALTH_MODE;
	Type->LevelSpecific = NOT_LEVEL_SPECIFIC;
	Type->CompCollision = COMPONENTCOLLISION;		// bComponentCollision TRUE
	Type->ModelNumber = -1;
	Type->AnimSeqs = DreadNaughtSeqs;				// animSeqDefinition "DreadNauntSeqs"
	Type->NumAnimSeqs = DREADNAUGHT_NUM_SEQS;
	Type->FirePoints = &DreadNaughtSolarisFirePos;
	Type->AimPos = &DreadNaughtNoAimPos;
	Type->ControlType = ENEMY_CONTROLTYPE_FLY_AI;	// kexForsakenAIBrainFly
	Type->AiMode = AIMODE_FOLLOWPATH;				// initialMode MODE_FollowPath

	Type->NumOfGuns = 3;
	Type->GunType[ 0 ] = GUN_DreadNaughtTopPulsar;	// gun_1
	Type->GunType[ 1 ] = GUN_DreadNaughtSide2;		// gun_2
	Type->GunType[ 2 ] = GUN_DreadNaughtSide1;		// gun_3
	Type->GunFirePoints[ 0 ] = &DreadNaughtTopFirePos;
	Type->GunFirePoints[ 1 ] = &DreadNaughtLeftFirePos;
	Type->GunFirePoints[ 2 ] = &DreadNaughtRightFirePos;
	Type->GunAimPos[ 0 ] = &DreadNaughtTopAimPos;
	Type->GunAimPos[ 1 ] = &DreadNaughtLeftAimPos;
	Type->GunAimPos[ 2 ] = &DreadNaughtRightAimPos;

	Type->TurnRateAccell = 0.07F;
	Type->TurnRateDecell = 0.07F;
	Type->MaxTurnRate = 2.5F;
	Type->MoveRateAccell = 0.06F;
	Type->MoveRateDecell = 0.0611F;
	Type->MaxMoveRate = 20.0F;
	Type->Viewcone = 360.0F;
	Type->MinRange = 256.0F;
	Type->MaxRange = 1024.0F;
	Type->Shield = 5000;
	/* moveRestrictClearTime 45 is in KEX 60 Hz ticks: the def loader in
	 * kexEnemyInfoDefinition::OnGameStart divides seven fields by 1.1833
	 * (0x5c00d8..0x5c0167) and not this one (def+0xf8), and
	 * kexForsakenAIBrainFly::DoMovement (0x5e6950) counts brain+0xd8 down
	 * by 1.0 a tick and reloads it from def+0xf8, so it lasts 0.75 s. The
	 * port counts it down in 71 Hz framelag units. */
	Type->MoveRestrictClearTime = 45.0F * ( 71.0F / 60.0F );
	Type->Radius = 75.0F;
	Type->PrimaryFireRate = 180.0F;
	Type->SecondaryFireRate = 100.0F;
	Type->PowerLevel = 2;
	Type->PrimaryWeaponType = NO_PRIMARY;			// no primaryWeaponDef
	Type->SecondaryWeaponType = SOLARISMISSILE;		// secondaryWeaponDef "DreadnaughtSolaris"

	Type->Behave.Flags = AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_AVOID_PRIMARY | AI_BEHAVIOUR_AVOID_SECONDARY |
						 AI_BEHAVIOUR_ANTICIPATE_MOVE | AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_ATTACK_PROVOKE |
						 AI_BEHAVIOUR_WEAPONKNOWLEDGE | AI_BEHAVIOUR_AVOIDMINES;
	Type->Behave.Anticipate_Move = 0.1F;
	Type->Behave.NetworkRange = 4096.0F;
	Type->Behave.Avoid_Primary = 0.95F;
	Type->Behave.Avoid_Secondary = 0.9F;
	Type->Behave.Avoid_Mines = 0.5F;
	Type->Behave.IdleTime = 60.0F;
	Type->Behave.ScanTime = 0.0F;
	Type->Behave.ThinkTime = 0.0F;
	Type->Behave.ThinkRange = 8192.0F;
	Type->Behave.HearRange = 4096.0F;
	Type->Behave.BlindSearchTime = 10240.0F;
	Type->Behave.RetreatTime = 1200.0F;
}

/*===================================================================
	Procedure	:	Wire Boss_DreadNaught's turret components
	Input		:	ENEMY		*	Enemy
				:	COMP_OBJ	*	Comp ( its component tree )
	Output		:	Nothing
	Notes		:	turretBaseComponent_N / turretGunComponent_N are flat
					indices: gun_1 = pivot 2 + dn_gun2 3, gun_2 = dn_gun1 5,
					gun_3 = dn_gun3 4 (no base). The authored rotate axes are
					a clean yaw (0,1,0) and pitch (-1,0,0), so GetCompObjAxis
					is used as for the 1998 turrets.
===================================================================*/
void DreadNaughtSetupComps( ENEMY * Enemy, COMP_OBJ * Comp )
{
	static const int16_t	BaseComp[ 3 ] = { 2, -1, -1 };
	static const int16_t	GunComp[ 3 ] = { 3, 5, 4 };
	COMP_OBJ	*	TempComp;
	NODE		*	Node;
	int16_t			Gun;

	for( Gun = 0; Gun < 3; Gun++ )
	{
		TempComp = DreadNaughtComp( Comp, BaseComp[ Gun ] );
		Enemy->Object.UserContComps[ Gun * 2 ] = TempComp;
		if( TempComp )
		{
			TempComp->UserControl = true;
			if( !GetCompObjAxis( TempComp ) )
			{
				TempComp->UserAxis.x = 0.0F;
				TempComp->UserAxis.y = 1.0F;
				TempComp->UserAxis.z = 0.0F;
				TempComp->UserAxisPoint.x = 0.0F;
				TempComp->UserAxisPoint.y = 0.0F;
				TempComp->UserAxisPoint.z = 0.0F;
			}
		}

		TempComp = DreadNaughtComp( Comp, GunComp[ Gun ] );
		Enemy->Object.UserContComps[ Gun * 2 + 1 ] = TempComp;
		if( TempComp )
		{
			TempComp->UserControl = true;
			if( !GetCompObjAxis( TempComp ) )
			{
				TempComp->UserAxis.x = -1.0F;
				TempComp->UserAxis.y = 0.0F;
				TempComp->UserAxis.z = 0.0F;
				TempComp->UserAxisPoint.x = 0.0F;
				TempComp->UserAxisPoint.y = 0.0F;
				TempComp->UserAxisPoint.z = 0.0F;
			}
			/* SetTurretVector turns the pitch component by +pitch, so its
			 * axis points along -x (LoadEnemyMekton's "Temp Fix"; KEX turns
			 * by -pitch about +x instead). */
			if( TempComp->UserAxis.x > 0.0F )
			{
				TempComp->UserAxis.x = -TempComp->UserAxis.x;
				TempComp->UserAxis.y = -TempComp->UserAxis.y;
				TempComp->UserAxis.z = -TempComp->UserAxis.z;
			}
		}
	}

	Node = (NODE *) Enemy->Object.NearestNode;
	Enemy->HoldAtDisabledNode = ( Node != nullptr ) && ( Node->Flags & KEX_NODE_DISABLED );
}

#endif /* EDITION_REMASTER */
