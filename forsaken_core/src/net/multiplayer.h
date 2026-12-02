#pragma once

/* multiplayer.h -- title-menu actions for hosting, joining and team setup
 *
 * multiplayer.cpp backs the network menus in title.cpp. Hosting seeds the
 * shared RNG (Seed1/Seed2), sets the game-type flags (SetUpGameType) and
 * starts the session; the team functions fill the team lists before synchup.
 * The My* settings keep the local player's host preferences, because joining
 * a game overwrites the live settings with the host's. RandomStartPosModify
 * offsets spawn-point and goal selection.
 */

#include "game/main.h"
#include "game/constants.h"
#include "ui/title.h"
#include "net/net.h"

//
// Networking functions mainly used by title.cpp
//

void StartAHostSession ( MENUITEM * Item );
void GetPlayersInCurrentSession( MENUITEM *Item );
void GoToSynchup ( MENUITEM * Item );
void BailMultiplayer( MENU * Menu );
void TeamGoToSynchup ( MENUITEM * Item );
void InitTeamSelection( MENU *Menu );
void InitTeamLists( MENU *Menu );
void BailMultiplayerFrontEnd( MENU * Menu );
void DistributeTeamsToLists(int *dummy);
void SetUpGameType( int type );

// A port typed in a menu field: empty (or blanks) is NETWORK_DEFAULT_PORT;
// otherwise only digits, 1 to 65535. false when the text is not a port.
bool ParsePortText( const char * text, int * port );

// Why network_setup failed, as one line for the player.
const char * NetworkSetupErrorText( network_return_t rv, int local_port );

// The host lobby's "reach me at" line: LAN IPv4 address and UDP port
// (filled by StartAHostSession once the socket is bound).
constexpr int HOST_ADDRESS_TEXT_SIZE = 64;
extern char HostAddressText[ HOST_ADDRESS_TEXT_SIZE ];

/* Defined in multiplayer.cpp; shared with the modules that use it. */
extern u_int16_t RandomStartPosModify;
extern bool ResetKillsPerLevel;
extern MENU * GetPlayerNumMenu;
extern bool MyResetKillsPerLevel;
