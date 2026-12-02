/* boss_manmech.cpp -- Boss_Manmech, Forsaken Remastered's N64 walking boss
 * (enemy 100; kEnemy_Boss_Manmech in ForsakenEX.kpf defs/n64Enemies.txt).
 * It is spawned by a trigger on starship only.
 *
 * Remaster runs it on kexForsakenAIBrainCrawl, a C++ port of the 1998 crawl
 * brain, so it keeps the 1998 CRAWL_AI brain of the Mekton type it is copied
 * from and takes every value of the Remaster definition. The definition's
 * numbers are in the 1998 units (KEX divides its times by 71/60 at load to
 * get its 60 Hz ticks), so they are used as written. Vectors from
 * defs/firePos.txt and gunAimPositions are in KEX axes: KEX (x, y, z) is
 * (x, z, y) here.
 *
 * Guns (defs/enemyGuns.txt, GunTypes[] in enemies.cpp): gun 0 is
 * Gun_Manmech on the right arm and gun 1 Gun_Manmech on the left arm
 * (EnemyLightningManmek: NME_LIGHTNING fired straight at the target, AutoAim);
 * gun 2 is Gun_ManmechCannon on the top cannon (EnemySolaris:
 * SOLARISMISSILE launched along the cannon's fire direction, which points
 * mostly up). There is no turret base component, so each gun only pitches,
 * about the joint its .cob animation rotates it around; the authored
 * raise/lower keys of those components never play (user control replaces
 * them, in Remaster as here). The type has no animation sequences.
 *
 * The audit behind every value, with ForsakenEx addresses, is
 * docs/ai_analysis/bosses/manmech.md.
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
#include "game/boss_manmech.h"

namespace {

/* defs/firePos.txt ManmechFirePos_L / _R / _C, in model space at the rest
 * pose: the arm muzzles sit on the front tips of the arms, the cannon's on
 * its top front, pointing 65 degrees up. */
FIREPOS ArmRFirePos = {
	1,
	{ { 142.75F, 180.25F, -16.0F } },
	{ { 0.0F, 0.0F, 1.0F } }
};
FIREPOS ArmLFirePos = {
	1,
	{ { -142.75F, 180.25F, -16.0F } },
	{ { 0.0F, 0.0F, 1.0F } }
};
FIREPOS CannonFirePos = {
	1,
	{ { 0.0F, 276.4F, -91.2F } },
	{ { 0.0F, 0.89F, 0.42F } }
};

/* defs/n64Enemies.txt gunAimPositions_1..3 */
VECTOR ArmRAimPos = { 142.75F, 180.25F, -64.0F };
VECTOR ArmLAimPos = { -142.75F, 180.25F, -64.0F };
VECTOR CannonAimPos = { 0.0F, 220.4F, -120.2F };

/* .cob IDs of the gun components, gun 0..2. KEX turretGunComponent_1..3 are
 * 4, 3, 2: indices in component load order (root 0, body 1, cannon 2,
 * arm_l 3, arm_r 4), not the .cob IDs GetCompObjAddress takes. */
constexpr int16_t GunCompID[ 3 ] = { 3, 2, 1 };

} // namespace

/*===================================================================
	Procedure	:	Fill EnemyTypes[ ENEMY_Boss_Manmech ]
	Input		:	Nothing
	Output		:	Nothing
	Called on every single-player level load, after enemies.txt has
	rewritten the Mekton entry it starts from.
===================================================================*/
void ManmechPreLoadType( void )
{
	ENEMY_TYPES & Type = EnemyTypes[ ENEMY_Boss_Manmech ];

	Type = EnemyTypes[ ENEMY_Mekton ];		/* CRAWL_AI, AIMODE_FOLLOWPATH, sphere collision */
	Type.ModelFilename = "n64\\manmech.cob";
	Type.AnimSeqs = nullptr;

	Type.NumOfGuns = 3;
	Type.GunType[ 0 ] = GUN_Manmech;
	Type.GunFirePoints[ 0 ] = &ArmRFirePos;
	Type.GunAimPos[ 0 ] = &ArmRAimPos;
	Type.GunType[ 1 ] = GUN_Manmech;
	Type.GunFirePoints[ 1 ] = &ArmLFirePos;
	Type.GunAimPos[ 1 ] = &ArmLAimPos;
	Type.GunType[ 2 ] = GUN_ManmechCannon;
	Type.GunFirePoints[ 2 ] = &CannonFirePos;
	Type.GunAimPos[ 2 ] = &CannonAimPos;

	Type.TurnRateAccell = 0.065F;
	Type.TurnRateDecell = 0.0611F;
	Type.MaxTurnRate = 2.625F;
	Type.MoveRateAccell = 0.065F;
	Type.MoveRateDecell = 0.0611F;
	Type.MaxMoveRate = 5.5F;
	Type.Viewcone = 180.0F;
	Type.MinRange = 768.0F;
	Type.MaxRange = 1152.0F;
	Type.Shield = 6500;
	Type.MoveRestrictClearTime = 30.0F;
	Type.Radius = 250.0F;
	Type.PrimaryFireRate = 20.0F;
	Type.SecondaryFireRate = 30.0F;
	Type.PowerLevel = 2;
	Type.PrimaryWeaponType = NO_PRIMARY;		/* the guns fire; the crawl brain reads neither */
	Type.SecondaryWeaponType = SOLARISMISSILE;

	Type.Behave.Flags = AI_BEHAVIOUR_ATTACK_ONSITE | AI_BEHAVIOUR_ATTACK_FIND | AI_BEHAVIOUR_ANTICIPATE_MOVE |
						AI_BEHAVIOUR_NOFRIENDLYFIRE | AI_BEHAVIOUR_ATTACKMINES | AI_BEHAVIOUR_AVOIDMINES |
						AI_BEHAVIOUR_DONTSTOPANDTURN | AI_BEHAVIOUR_CRAWLFOLLOWTARGET;
	Type.Behave.Anticipate_Move = 0.3F;
	Type.Behave.NetworkRange = 0.0F;
	Type.Behave.Avoid_Primary = 0.0F;
	Type.Behave.Avoid_Secondary = 0.0F;
	Type.Behave.Avoid_Mines = 0.0F;
	Type.Behave.IdleTime = 60.0F;
	Type.Behave.ScanTime = 0.0F;
	Type.Behave.ThinkTime = 0.0F;
	Type.Behave.ThinkRange = 16384.0F;
	Type.Behave.HearRange = 16384.0F;
	Type.Behave.BlindSearchTime = 600.0F;
	Type.Behave.RetreatTime = 1200.0F;
}

/*===================================================================
	Procedure	:	Wire a spawned Manmech's gun components
	Input		:	ENEMY		*	Enemy
				:	COMP_OBJ	*	Comp ( root component )
	Output		:	Nothing
	Each gun gets no yaw component and its .cob component as the pitch
	component, turning about the axis and joint of its first authored
	rotation key. Remaster (kexForsakenEnemy::InitCommonData, ForsakenEx
	0x5f1120) forces that axis to +x in its own axes, which mirror ours;
	in ours that is the Mekton gun rule below (axis to -x).
===================================================================*/
void ManmechSetupComps( ENEMY * Enemy, COMP_OBJ * Comp )
{
	COMP_OBJ	*	Gun;
	int				g;

	for( g = 0; g < 3; g++ )
	{
		Enemy->Object.UserContComps[ g * 2 ] = nullptr;
		Gun = GetCompObjAddress( GunCompID[ g ], 1, Comp );
		Enemy->Object.UserContComps[ g * 2 + 1 ] = Gun;
		if( !Gun )
			continue;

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

/*===================================================================
	Procedure	:	Redo a restored Manmech's setup
	Input		:	ENEMY		*	Enemy
	Output		:	Nothing
	A saved game restores each enemy's gun count, gun state and every
	component's user-control fields over what LoadEnemies set up. A save
	made before the Manmech had its own definition (the Mekton copy: one
	gun, no user-controlled parts, Mekton's anim sequences) would leave it
	with one gun and three dead gun parts. Its guns are made again from
	the type when the count differs (they restart idle), its gun parts
	are wired again, and with no anim sequences it free-runs. A save made
	by this version restores what this sets, so for it nothing changes.
	The save format is unchanged; a save from this version must not be
	loaded by an older build, which allots one gun for it.
===================================================================*/
void ManmechRestore( ENEMY * Enemy )
{
	ENEMY_TYPES & Type = EnemyTypes[ ENEMY_Boss_Manmech ];

	if( Enemy->Object.HowManyGuns != Type.NumOfGuns )
		InitGuns( (BYTE) Type.NumOfGuns, &Type.GunType[ 0 ], &Enemy->Object );
	if( Enemy->Object.Components )
		ManmechSetupComps( Enemy, Enemy->Object.Components );
	if( !Enemy->Object.AnimSeqs )
		Enemy->Object.CurAnimSeq = -1;
}

#endif /* EDITION_REMASTER */
