#pragma once

/* boss_manmech.h -- Boss_Manmech (Forsaken Remastered enemy 100) setup.
 *
 * ManmechPreLoadType fills EnemyTypes[ENEMY_Boss_Manmech] from the Remaster
 * definition on each level load (PreLoadEnemies); ManmechSetupComps wires the
 * three gun components of a spawned Manmech (LoadEnemies). Both are
 * EDITION_REMASTER only; see boss_manmech.cpp.
 */

#ifdef EDITION_REMASTER

struct ENEMY;
struct COMP_OBJ;

void ManmechPreLoadType( void );
void ManmechSetupComps( ENEMY * Enemy, COMP_OBJ * Comp );

#endif
