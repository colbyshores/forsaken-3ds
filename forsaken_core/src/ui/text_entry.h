#pragma once

/* text_entry.h -- may a menu text field use a keyboard that stops the game?
 *
 * On 3DS a menu text field is typed either in the system keyboard applet
 * (keyboard_3ds.cpp), which takes over both screens and blocks the main loop
 * while it is shown, or in the game-rendered editor (text_editor_3ds.cpp),
 * which runs inside the frame while the game goes on. The applet is allowed
 * only while no network session exists, because a session must be serviced
 * every frame: a host in an open lobby has to accept joiners even when alone,
 * a joiner has to finish connecting, and peers time out a player whose game
 * stops pumping. TextEntrySessionLive answers that from the game status and
 * the network state, so the pre-connection fields (pilot name, host address,
 * ports) keep the applet and every field reachable from a lobby, a match or
 * an intermission uses the editor.
 *
 * MyGameStatus == STATUS_Normal or a non-empty player list alone misses
 * cases (a host alone in its lobby, a pending connect), so any one of three
 * signals counts:
 * - the backend's network_state is not NETWORK_DISCONNECTED (PC: from
 *   network_host / network_join until network_cleanup);
 * - a remote player is listed;
 * - MyGameStatus is a status only a multiplayer session passes through
 *   (lobby, joining, synch, match, level end, score). STATUS_BetweenLevels
 *   and the STATUS_InitView_* load steps are not in the list because single
 *   player uses them too; a session in them still has network_state set.
 *
 * Counting a status as live when the applet would have been safe only costs
 * the player the game-rendered editor instead of the system one; missing a
 * live session stalls everyone else's game. The list errs that way.
 */

#include "game/main.h"
#include "net/net.h"

#ifdef __3DS__
/* TextEntrySessionLive for the current MyGameStatus, network_state and
 * network_players (title.cpp). */
bool TextEntrySessionLiveNow( void );
#endif

inline bool TextEntrySessionLive( int game_status, network_state_t net_state, int remote_players )
{
	if ( net_state != NETWORK_DISCONNECTED || remote_players > 0 )
		return true;
	switch ( game_status )
	{
	case STATUS_StartingMultiplayer:
	case STATUS_PreStartingMultiplayerSynch:
	case STATUS_StartingMultiplayerSynch:
	case STATUS_GetPlayerNum:
	case STATUS_Normal:
	case STATUS_LevelEnd:
	case STATUS_ViewingScore:
	case STATUS_WaitingAfterScore:
	case STATUS_Joining:
	case STATUS_WaitingToStartMultiPlayerHost:
	case STATUS_WaitingToStartMultiPlayerClient:
	case STATUS_WaitingToStartTeamGame:
		return true;
	default:
		return false;
	}
}
