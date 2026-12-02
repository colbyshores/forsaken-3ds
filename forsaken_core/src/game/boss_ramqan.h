/* boss_ramqan.h -- Boss_Ramqan (enemy 102) set-up, EDITION_REMASTER only.
 *
 * RamqanInitEnemyType fills EnemyTypes[ ENEMY_Boss_Ramqan ] on every level
 * load (called from PreLoadEnemies' N64 template pass); RamqanSetupComponents
 * wires its turret components once the .cob is loaded (called from
 * LoadEnemies' per-type set-up). The hopping brain is AI_JUMP (aijump.cpp).
 */
#ifndef BOSS_RAMQAN_INCLUDED
#define BOSS_RAMQAN_INCLUDED

#include "game/enemies.h"
#include "game/compobjects.h"

#ifdef EDITION_REMASTER
void RamqanInitEnemyType( void );
void RamqanSetupComponents( ENEMY * Enemy, COMP_OBJ * Comp );
#endif

#endif
