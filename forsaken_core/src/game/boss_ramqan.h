/* boss_ramqan.h -- Boss_Ramqan (enemy 102) set-up, EDITION_REMASTER only.
 *
 * RamqanInitEnemyType fills EnemyTypes[ ENEMY_Boss_Ramqan ] on every level
 * load (called from PreLoadEnemies' N64 template pass); RamqanLoadSetup
 * wires its turret components and resets the brain once the .cob is loaded
 * (called from LoadEnemies' per-type set-up). The hopping brain is AI_JUMP
 * (aijump.cpp); JumpSnapToFloor is its floor clamp and JumpStateValid
 * checks a hop state read back from a save.
 */
#ifndef BOSS_RAMQAN_INCLUDED
#define BOSS_RAMQAN_INCLUDED

#include "game/enemies.h"
#include "game/compobjects.h"

#ifdef EDITION_REMASTER
void RamqanInitEnemyType( void );
void RamqanLoadSetup( ENEMY * Enemy, COMP_OBJ * Comp );
void JumpSnapToFloor( ENEMY * Enemy );
bool JumpStateValid( const ENEMY * Enemy );
#endif

#endif
