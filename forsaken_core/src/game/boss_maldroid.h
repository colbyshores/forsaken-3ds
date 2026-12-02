#pragma once

/* boss_maldroid.h -- Boss_Maldroid (enemy 104), Forsaken Remastered's N64
 * walking boss, set up the way the Remaster (KEX engine) sets it up.
 *
 * Remaster only. The enemy type comes from MaldroidSetupType, called by
 * PreLoadEnemies after it copies the Mekton type (the CRAWL_AI brain) into
 * slot 104; the turret components and the spawn orientation come from
 * MaldroidLoadSetup, called by LoadEnemies after the .cob is loaded. See
 * boss_maldroid.cpp for the KEX evidence behind each value.
 */

#include "game/enemies.h"

#ifdef EDITION_REMASTER

void MaldroidSetupType( ENEMY_TYPES & Type );
void MaldroidLoadSetup( ENEMY * Enemy, COMP_OBJ * Comp );

#endif /* EDITION_REMASTER */
