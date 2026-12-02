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
	 *   gun 0: body-mounted Pulsar (Gun_RamqanBody, comp 11)
	 *   gun 1: left  cannon Solaris rocket (comp 14)
	 *   gun 2: right cannon Suss-bullet cluster ≈ KEX Scatter (comp 13)
	 * Per-COMP_OBJ aim is wired in LoadEnemies's UserContComps
	 * switch case, so each gun's matrix actually points at the
	 * player and the per-gun BurstAngle gates work correctly. */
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

void RamqanSetupComponents( ENEMY * Enemy, COMP_OBJ * Comp )
{
	COMP_OBJ * TempComp;

	/* KEX defs/n64Enemies.txt for Boss_Ramqan:
	 *   turretBaseComponent_1   10  (body yaw)
	 *   turretGunComponent_1    11  (body pitch — Pulsar)
	 *   turretGunComponent_2    14  (L cannon — Solaris)
	 *   turretGunComponent_3    13  (R cannon — Suss-bullet cluster)
	 * The .cob doesn't carry PROPSTATE_UserControl markers
	 * for these comps, so the loader leaves
	 * UserContComps[] empty and every gun falls back to the
	 * body matrix (firing straight forward).  Wire the
	 * pairs (base/yaw + gun/pitch) here; SetTurretVector
	 * + UpdateCompObjChildren + GetLastCompDispMatrix then
	 * give each gun a real aim matrix.  GunNum=i*2 (see
	 * InitGuns) so:
	 *   gun 0 (body)    : UserContComps[0]/[1] = comp 10/11
	 *   gun 1 (L cannon): UserContComps[2]/[3] = comp 10/14
	 *   gun 2 (R cannon): UserContComps[4]/[5] = comp 10/13
	 * The body yaw comp is shared across all three since
	 * KEX only authors one turret base for this rig. */
	/* Force axes unconditionally — ramqan.cob may carry
	 * authored RotateAxis properties for these comps
	 * that GetCompObjAxis would honour and skip our
	 * fallback, leaving the comp rotating around a
	 * non-yaw axis that doesn't track. KEX's
	 * AimAtTarget feeds the turret yaw + pitch directly
	 * regardless of authored axis, so we mirror that. */
	static const int8_t comp_base[3] = { 10, 10, 10 };
	static const int8_t comp_gun[3]  = { 11, 14, 13 };
	int g;
	for( g = 0; g < 3; g++ )
	{
		int slot_base = g * 2;
		int slot_gun  = g * 2 + 1;
		Enemy->Object.UserContComps[ slot_base ] = GetCompObjAddress( comp_base[g], 1, Comp );
		Enemy->Object.UserContComps[ slot_gun  ] = GetCompObjAddress( comp_gun[g],  1, Comp );
		if( Enemy->Object.UserContComps[ slot_base ] )
		{
			TempComp = Enemy->Object.UserContComps[ slot_base ];
			TempComp->UserControl = true;
			TempComp->UserAxis.x = 0.0F;
			TempComp->UserAxis.y = 1.0F;
			TempComp->UserAxis.z = 0.0F;
			TempComp->UserAxisPoint.x = 0.0F;
			TempComp->UserAxisPoint.y = 0.0F;
			TempComp->UserAxisPoint.z = 0.0F;
		}
		if( Enemy->Object.UserContComps[ slot_gun ] )
		{
			TempComp = Enemy->Object.UserContComps[ slot_gun ];
			TempComp->UserControl = true;
			TempComp->UserAxis.x = -1.0F;
			TempComp->UserAxis.y = 0.0F;
			TempComp->UserAxis.z = 0.0F;
			TempComp->UserAxisPoint.x = 0.0F;
			TempComp->UserAxisPoint.y = 0.0F;
			TempComp->UserAxisPoint.z = 0.0F;
		}
	}
}

#endif /* EDITION_REMASTER */
