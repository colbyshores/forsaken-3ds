#pragma once

/* cargodrone.h -- CargoDrone (Forsaken Remastered enemy 101) setup.
 *
 * CargoDronePreLoadType fills EnemyTypes[ENEMY_CargoDrone] from the Remaster
 * definition on each level load (PreLoadEnemies). EDITION_REMASTER only; see
 * cargodrone.cpp. The drone's lift, wait and barrier handling lives with the
 * code it changes (enemies.cpp AutoMovementCrawl, aifollow.cpp,
 * bgobjects.cpp, node.cpp).
 */

#ifdef EDITION_REMASTER

void CargoDronePreLoadType( void );

#endif
