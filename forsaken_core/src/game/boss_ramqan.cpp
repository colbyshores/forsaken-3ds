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

/* Boss_Ramqan fire positions. KEX is Z-up; we're Y-up. KEX
 * gunAimPositions per defs/n64Enemies.txt:
 *   body : (   0, -64, 148)
 *   L can: ( -61, -64, 153)
 *   R can: (  61, -64, 153)
 * The values below are not a direct axis swap of those: the body
 * point sits at (0, 150, 80) and the cannons at (±110, 200, 80),
 * i.e. above the pivot and out to the sides, near the boss's
 * head/shoulders rather than its body center. */
static FIREPOS RamqanBodyFirePos = {
	1,
	{ { (    0.0F * GLOBAL_SCALE ), ( 150.0F * GLOBAL_SCALE ), ( 80.0F * GLOBAL_SCALE ) } },
	{ { 0.0F, 0.0F, 1.0F } }
};
static FIREPOS RamqanLCannonFirePos = {
	1,
	{ { ( -110.0F * GLOBAL_SCALE ), ( 200.0F * GLOBAL_SCALE ), ( 80.0F * GLOBAL_SCALE ) } },
	{ { 0.0F, 0.0F, 1.0F } }
};
static FIREPOS RamqanRCannonFirePos = {
	1,
	{ { (  110.0F * GLOBAL_SCALE ), ( 200.0F * GLOBAL_SCALE ), ( 80.0F * GLOBAL_SCALE ) } },
	{ { 0.0F, 0.0F, 1.0F } }
};
static VECTOR RamqanBodyAimPos     = { (    0.0F * GLOBAL_SCALE ), ( 150.0F * GLOBAL_SCALE ), ( 80.0F * GLOBAL_SCALE ) };
static VECTOR RamqanLCannonAimPos  = { ( -110.0F * GLOBAL_SCALE ), ( 200.0F * GLOBAL_SCALE ), ( 80.0F * GLOBAL_SCALE ) };
static VECTOR RamqanRCannonAimPos  = { (  110.0F * GLOBAL_SCALE ), ( 200.0F * GLOBAL_SCALE ), ( 80.0F * GLOBAL_SCALE ) };

/* Boss_Ramqan (102): 19-part walking boss with parametric-
 * arc hop locomotion (kexForsakenAIBrainJump → JUMP_AI,
 * see aijump.cpp). */
void RamqanInitEnemyType( void )
{
	EnemyTypes[ ENEMY_Boss_Ramqan ] = EnemyTypes[ ENEMY_Mekton ];
	EnemyTypes[ ENEMY_Boss_Ramqan ].ModelFilename = "n64\\ramqan.cob";
	EnemyTypes[ ENEMY_Boss_Ramqan ].Shield = 15000; /* KEX defs/n64Enemies.txt */
	EnemyTypes[ ENEMY_Boss_Ramqan ].ControlType = ENEMY_CONTROLTYPE_JUMP_AI;
	/* Three guns per KEX defs/n64Enemies.txt:
	 *   gun 0: body-mounted Pulsar (Gun_RamqanBody)
	 *   gun 1: left  cannon Solaris rocket (Gun_RamqanLCannon)
	 *   gun 2: right cannon Suss-bullet cluster ≈ KEX Scatter (Gun_RamqanRCannon)
	 * Their components are wired in RamqanSetupComponents. */
	EnemyTypes[ ENEMY_Boss_Ramqan ].NumOfGuns = 3;
	EnemyTypes[ ENEMY_Boss_Ramqan ].GunType[0] = GUN_RamqanBody;
	EnemyTypes[ ENEMY_Boss_Ramqan ].GunType[1] = GUN_Ramqan;
	EnemyTypes[ ENEMY_Boss_Ramqan ].GunType[2] = GUN_RamqanScatter;
	EnemyTypes[ ENEMY_Boss_Ramqan ].GunFirePoints[0] = &RamqanBodyFirePos;
	EnemyTypes[ ENEMY_Boss_Ramqan ].GunFirePoints[1] = &RamqanLCannonFirePos;
	EnemyTypes[ ENEMY_Boss_Ramqan ].GunFirePoints[2] = &RamqanRCannonFirePos;
	EnemyTypes[ ENEMY_Boss_Ramqan ].GunAimPos[0]     = &RamqanBodyAimPos;
	EnemyTypes[ ENEMY_Boss_Ramqan ].GunAimPos[1]     = &RamqanLCannonAimPos;
	EnemyTypes[ ENEMY_Boss_Ramqan ].GunAimPos[2]     = &RamqanRCannonAimPos;
	/* Wire the KPF-sourced anim sequences so JumpBegin/JumpDoMovement
	 * can drive the rig through the correct poses at each phase.
	 * See RamqanSeqs[] above for the per-index time ranges. */
	EnemyTypes[ ENEMY_Boss_Ramqan ].AnimSeqs = RamqanSeqs;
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

void RamqanSetupComponents( ENEMY * Enemy, COMP_OBJ * Comp )
{
	COMP_OBJ *	Base;
	COMP_OBJ *	Gun;
	int			g;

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

#endif /* EDITION_REMASTER */
