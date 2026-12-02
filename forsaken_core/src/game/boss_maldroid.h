#pragma once

/* boss_maldroid.h -- Boss_Maldroid (enemy 104), Forsaken Remastered's N64
 * walking boss, set up the way the Remaster (KEX engine) sets it up.
 *
 * Remaster only. The enemy type comes from MaldroidSetupType, called by
 * PreLoadEnemies after it copies the Mekton type (the CRAWL_AI brain) into
 * slot 104; the turret components and the spawn orientation come from
 * MaldroidLoadSetup, called by LoadEnemies after the .cob is loaded, and
 * MaldroidRestoreSetup re-applies them after a saved game is restored; the
 * cannon missiles and rockets are adjusted by MaldroidGunFired, called by
 * AI_UPDATEGUNS right after it fires a secondary weapon. See
 * boss_maldroid.cpp for the KEX evidence behind each value.
 */

#include "game/enemies.h"

#ifdef EDITION_REMASTER

/* KEX leads a gun's shots with its weapon def's lookSpeed
 * (kexForsakenAIBrain::UpdateGuns @005d5710 -> LookAheadPosition):
 * MaldroidMissile's is 36 (defs/secondaryWeaponInfo.txt), while the
 * ENEMYSPIRALMISSILE the cannons fire moves at 13.5. */
constexpr float MALDROID_MISSILE_LOOKSPEED = 36.0F;

[[gnu::always_inline]] static inline float MaldroidGunLookSpeed( u_int16_t GunType, float Speed )
{
	return ( GunType == GUN_MaldroidCannon ) ? MALDROID_MISSILE_LOOKSPEED : Speed;
}

void MaldroidSetupType( ENEMY_TYPES & Type );
void MaldroidLoadSetup( ENEMY * Enemy, COMP_OBJ * Comp );
void MaldroidRestoreSetup( ENEMY * Enemy );
void MaldroidGunFired( u_int16_t GunType, u_int16_t SecBull );

#endif /* EDITION_REMASTER */
