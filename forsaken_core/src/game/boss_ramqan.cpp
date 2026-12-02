/* boss_ramqan.cpp -- Boss_Ramqan (enemy 102) set-up: enemy type, fire
 * positions and turret components. See boss_ramqan.h; the brain is
 * AI_JUMP in aijump.cpp. The whole file is EDITION_REMASTER only.
 */

#include "game/main.h"
#include "math/new3d.h"
#include "game/compobjects.h"
#include "game/object.h"
#include "game/enemies.h"
#include "game/primary.h"
#include "game/secondary.h"
#include "ai/ai.h"
#include "game/boss_ramqan.h"

#ifdef EDITION_REMASTER

/* RamqanSeqs — from ForsakenEX.kpf defs/animSeq.txt "RamqanSeqs".
 * Times in seconds × ANIM_SECOND (60) = engine ticks.
 * KEX's state machine: idle → squat → SetupJump (seq 2) → arc hold
 * (seq 3, degenerate) → land (seq 4) → back to idle.
 * Seq 3 (jump idle) is intentionally degenerate: Start==End clamps
 * Object.Time to 78 ticks (the mid-air frozen pose), which is exactly
 * what KEX does during the 75-tick arc. That's also what prevents the
 * backward-lean from free-running — the rig is held at the authored
 * airborne pose, not looping through the full body-bob cycle. */
static ANIM_SEQ RamqanSeqs[] = {
	{ 0.0F * ANIM_SECOND, 0.0F * ANIM_SECOND },	// 0: idle (degenerate — standing rest pose)
	{ 0.0F * ANIM_SECOND, 1.0F * ANIM_SECOND },	// 1: squat (pre-jump crouch, 0→60 ticks)
	{ 1.0F * ANIM_SECOND, 1.3F * ANIM_SECOND },	// 2: jump takeoff (60→78 ticks)
	{ 1.3F * ANIM_SECOND, 1.3F * ANIM_SECOND },	// 3: jump idle (degenerate — held at 78 ticks mid-arc)
	{ 1.3F * ANIM_SECOND, 2.0F * ANIM_SECOND },	// 4: land (78→120 ticks)
};

/* Fire points and aim points, KEX defs/firePos.txt:311-333 and
 * defs/n64Enemies.txt:159-164. They are in the gun component's frame, in
 * world units; KEX space is (x, forward, up)
 * (kexForsakenGame::ConvertToKexMatrix 0x00609a40 swaps y and z), so the
 * port value is (kex.x, kex.z, kex.y) with no GLOBAL_SCALE factor (the
 * 1998 MektonTurretFirePos times GLOBAL_SCALE equals KEX's
 * MektonTurretFirePos the same way). The body Pulsar cycles through three
 * points; every point fires along the component's forward axis. */
static FIREPOS RamqanBodyFirePos = {
	3,
	{
		{ 35.81952F, 148.34688F, 55.75424F },
		{ -35.81952F, 148.34688F, 55.75424F },
		{ 0.0F, 148.34688F, 66.90304F },
	},
	{
		{ 0.0F, 0.0F, 1.0F },
		{ 0.0F, 0.0F, 1.0F },
		{ 0.0F, 0.0F, 1.0F },
	}
};
static FIREPOS RamqanLCannonFirePos = {
	1,
	{ { -61.0048F, 152.93952F, 25.14432F } },
	{ { 0.0F, 0.0F, 1.0F } }
};
static FIREPOS RamqanRCannonFirePos = {
	1,
	{ { 61.0048F, 152.93952F, 25.14432F } },
	{ { 0.0F, 0.0F, 1.0F } }
};
static VECTOR RamqanBodyAimPos = { 0.0F, 148.34688F, -64.0F };
static VECTOR RamqanLCannonAimPos = { -61.0048F, 152.93952F, -64.0F };
static VECTOR RamqanRCannonAimPos = { 61.0048F, 152.93952F, -64.0F };

/* Boss_Ramqan (102), KEX defs/n64Enemies.txt:146-213. The Mekton entry
 * is copied first for the fields KEX has no counterpart for (model slot,
 * sphere collision, stealth and level flags); every value KEX defines is
 * then set from its def. KEX def times are 1998 units (its loader divides
 * them by 71/60), so they carry over as written. The weapons live on the
 * three guns, not on the enemy. */
void RamqanInitEnemyType( void )
{
	ENEMY_TYPES & Type = EnemyTypes[ ENEMY_Boss_Ramqan ];

	Type = EnemyTypes[ ENEMY_Mekton ];
	Type.ModelFilename = "n64\\ramqan.cob";
	Type.CompCollision = SPHERECOLLISION;		// bComponentCollision FALSE
	Type.AnimSeqs = RamqanSeqs;					// animSeqDefinition RamqanSeqs
	Type.ControlType = ENEMY_CONTROLTYPE_JUMP_AI;	// kexForsakenAIBrainJump
	Type.AiMode = AIMODE_FOLLOWPATH;			// initialMode MODE_FollowPath

	Type.NumOfGuns = 3;
	Type.GunType[ 0 ] = GUN_RamqanBody;			// gun_1 Gun_RamqanBody
	Type.GunType[ 1 ] = GUN_Ramqan;				// gun_2 Gun_RamqanLCannon
	Type.GunType[ 2 ] = GUN_RamqanScatter;		// gun_3 Gun_RamqanRCannon
	Type.GunFirePoints[ 0 ] = &RamqanBodyFirePos;
	Type.GunFirePoints[ 1 ] = &RamqanLCannonFirePos;
	Type.GunFirePoints[ 2 ] = &RamqanRCannonFirePos;
	Type.GunAimPos[ 0 ] = &RamqanBodyAimPos;
	Type.GunAimPos[ 1 ] = &RamqanLCannonAimPos;
	Type.GunAimPos[ 2 ] = &RamqanRCannonAimPos;

	Type.TurnRateAccell = 0.065F;
	Type.TurnRateDecell = 0.0611F;
	Type.MaxTurnRate = 2.625F;
	Type.MoveRateAccell = 0.065F;
	Type.MoveRateDecell = 0.0611F;
	Type.MaxMoveRate = 5.5F;
	Type.Viewcone = 360.0F;
	Type.MinRange = 512.0F;
	Type.MaxRange = 4096.0F;
	Type.Shield = 15000;
	Type.MoveRestrictClearTime = 30.0F;
	Type.Radius = 250.0F;
	Type.PrimaryFireRate = 20.0F;
	Type.SecondaryFireRate = 30.0F;
	Type.PowerLevel = 2;
	Type.PrimaryWeaponType = NO_PRIMARY;
	Type.SecondaryWeaponType = NO_SECONDARY;

	Type.Behave.Flags = AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_ATTACK_FIND;
	Type.Behave.Anticipate_Move = 0.8F;
	Type.Behave.NetworkRange = 0.0F;
	Type.Behave.Avoid_Primary = 0.0F;
	Type.Behave.Avoid_Secondary = 0.0F;
	Type.Behave.Avoid_Mines = 0.0F;
	Type.Behave.IdleTime = 120.0F;
	Type.Behave.ScanTime = 1.0F;
	Type.Behave.ThinkTime = 1.0F;
	Type.Behave.ThinkRange = 32768.0F;
	Type.Behave.HearRange = 32768.0F;
	Type.Behave.BlindSearchTime = 32768.0F;
	Type.Behave.RetreatTime = 1200.0F;
}

/* The component at a depth-first, pre-order load index (root = 0). KEX
 * numbers .cob components this way: kexForsakenComponent::LoadFromFile
 * (0x006e5c30) stores the owner's running load counter in each component
 * and RecursiveGetComponentFromIndex (0x006e7f60) matches it. That is not
 * the .cob ID GetCompObjAddress looks up: ramqan.cob has two ID -1 (no
 * mesh) pivots under the body, so from index 13 on the two differ. */
static COMP_OBJ * RamqanCompAtLoadIndex( COMP_OBJ * Comps, int16_t NumComps, int & Index )
{
	int16_t		Count;
	COMP_OBJ *	Found;

	for( Count = 0; Count < NumComps; Count++ )
	{
		if( Index-- == 0 ) return( &Comps[ Count ] );
		if( Comps[ Count ].NumChildren )
		{
			Found = RamqanCompAtLoadIndex( Comps[ Count ].Children, Comps[ Count ].NumChildren, Index );
			if( Found ) return( Found );
		}
	}
	return( nullptr );
}

static COMP_OBJ * RamqanComp( COMP_OBJ * Comp, int Index )
{
	if( Index < 0 ) return( nullptr );
	return( RamqanCompAtLoadIndex( Comp, 1, Index ) );
}

/* KEX defs/n64Enemies.txt: turretBaseComponent_1 10, turretGunComponent_1
 * 11, _2 14, _3 13 (load indices). kexForsakenEnemy::InitCommonData
 * (0x005f1120) builds a base list and a gun list from them, and gun g aims
 * with base-list[g] (yaw) and gun-list[g] (pitch) (kexForsakenEnemy::Tick
 * 0x005f3f80, kexForsakenEnemyGun::GetBaseComponent/GetGunComponent
 * 0x005ec940/0x005ec850). With one base entry only gun 0 has a yaw
 * component:
 *   gun 0 body Pulsar : base 10 ram_spineBase, gun 11 ram_spine
 *   gun 1 L cannon    : no base, gun 14 (second null pivot under ram_body)
 *   gun 2 R cannon    : no base, gun 13 (first null pivot under ram_body)
 * spineBase carries the spine, body, head and both cannon pivots, so the
 * whole upper body turns with gun 0 and the cannons pitch on top of it.
 * The head (index 15) and front thigh (index 16) keep their authored
 * animation. Axis and pivot come from each component's first rotation key
 * (KEX kexForsakenComponent::GetObjectAxis 0x006e6b10, the 1998
 * GetCompObjAxis) with the same fall-backs and gun-axis sign rule as the
 * 1998 turrets (LoadEnemyMekton); the spine therefore pitches about its
 * joint at y 105.4, not about the rig origin on the floor. */
static constexpr int RamqanTurretBase[ 3 ] = { 10, -1, -1 };
static constexpr int RamqanTurretGun[ 3 ] = { 11, 14, 13 };

/* Load indices of the components a save made before this wiring may still
 * have under user control: ram_head (15) and ram_thigh_f (16), which the
 * port once looked up as .cob IDs 13 and 14 for the cannons. */
static constexpr int RamqanFormerlyAimed[ 2 ] = { 15, 16 };

/* Put the turret components under user control with their authored axis
 * and pivot, and hand the head and front thigh back to their animation.
 * Run once the .cob is loaded and again after a save is restored, because
 * a save writes each component's UserControl, axis, pivot and angle back
 * over this (LoadAllCompObj), so a save made by an older build would bring
 * back its wiring. */
void RamqanWireComponents( ENEMY * Enemy )
{
	COMP_OBJ *	Comp = Enemy->Object.Components;
	COMP_OBJ *	Base;
	COMP_OBJ *	Gun;
	COMP_OBJ *	Part;
	int			g;

	if( !Comp ) return;

	for( g = 0; g < 2; g++ )
	{
		Part = RamqanComp( Comp, RamqanFormerlyAimed[ g ] );
		if( Part ) Part->UserControl = false;
	}

	for( g = 0; g < 3; g++ )
	{
		Base = RamqanComp( Comp, RamqanTurretBase[ g ] );
		Gun = RamqanComp( Comp, RamqanTurretGun[ g ] );
		Enemy->Object.UserContComps[ g * 2 ] = Base;
		Enemy->Object.UserContComps[ g * 2 + 1 ] = Gun;

		if( Base )
		{
			Base->UserControl = true;
			if( !GetCompObjAxis( Base ) )
			{
				Base->UserAxis.x = 0.0F;
				Base->UserAxis.y = 1.0F;
				Base->UserAxis.z = 0.0F;
				Base->UserAxisPoint.x = 0.0F;
				Base->UserAxisPoint.y = 0.0F;
				Base->UserAxisPoint.z = 0.0F;
			}
		}

		if( Gun )
		{
			Gun->UserControl = true;
			if( !GetCompObjAxis( Gun ) )
			{
				Gun->UserAxis.x = 1.0F;
				Gun->UserAxis.y = 0.0F;
				Gun->UserAxis.z = 0.0F;
				Gun->UserAxisPoint.x = 0.0F;
				Gun->UserAxisPoint.y = 0.0F;
				Gun->UserAxisPoint.z = 0.0F;
			}
			if( Gun->UserAxis.x > 0.0F )
			{
				Gun->UserAxis.x = -Gun->UserAxis.x;
				Gun->UserAxis.y = -Gun->UserAxis.y;
				Gun->UserAxis.z = -Gun->UserAxis.z;
			}
		}
	}
}

void RamqanLoadSetup( ENEMY * Enemy, COMP_OBJ * Comp )
{
	GUNOBJECT *	GunObject;

	/* kexForsakenAIBrainJump::Init (0x005e8ae0): brain timer 0, grounded,
	 * idle seq, and every gun's burst timer at its burstMasterTime, so the
	 * first bursts wait for it. KEX's first grounded tick then clamps the
	 * boss to the floor (the .nme spawn point is 17 units above its ledge). */
	Enemy->Timer = 0.0F;
	Enemy->JumpInAir = false;
	Enemy->JumpT = 0.0F;
	SetCurAnimSeq( 0, &Enemy->Object );
	for( GunObject = Enemy->Object.FirstGun; GunObject; GunObject = GunObject->Next )
		GunObject->BurstTime = GunTypes[ GunObject->Type ].BurstMasterTime;
	JumpSnapToFloor( Enemy );

	Enemy->Object.Components = Comp;
	RamqanWireComponents( Enemy );
}

#endif /* EDITION_REMASTER */
