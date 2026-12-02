#pragma once

/* cargodrone.h -- CargoDrone (Forsaken Remastered enemy 101) setup.
 *
 * CargoDronePreLoadType fills EnemyTypes[ENEMY_CargoDrone] from the Remaster
 * definition on each level load (PreLoadEnemies); CargoDroneHoldsAt says
 * whether the drone stays on a node (AutoMovementCrawl, AI_CRAWL_FOLLOWPATH).
 * EDITION_REMASTER only; see cargodrone.cpp. The drone's lift, wait and
 * barrier handling lives with the code it changes (enemies.cpp
 * AutoMovementCrawl, aifollow.cpp, bgobjects.cpp, node.cpp).
 */

#ifdef EDITION_REMASTER

#include "game/main.h"

struct NODE;

void CargoDronePreLoadType( void );
bool CargoDroneHoldsAt( NODE * Node, u_int32_t Network );

#endif
