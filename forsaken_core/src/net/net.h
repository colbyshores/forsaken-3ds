/*
 *
 * Copyright (C) 2009  Daniel Aquino
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program; if not, see <http://www.gnu.org/licenses/>, or write
 * to the Free Software Foundation, Inc., 51 Franklin Street, Fifth Floor,
 * Boston, MA 02110-1301 USA.
 */

#pragma once

/* net.h -- network seam: session setup, players, packets and events
 *
 * Implemented by net_enet_2.cpp on both targets (enet, built with
 * NET_ENET_2): over the system enet on PC, over the pinned enet build and
 * the SOC socket layer (enet_socket_3ds.cpp, net_3ds.cpp) on 3DS. Nothing is
 * allocated and no socket service runs until network_setup; network_cleanup
 * releases all of it again. networking.cpp is the game side: it sends through
 * network_send / network_broadcast and defines network_event, which the
 * backend calls from inside network_pump.
 *
 * network_setup opens the local socket (port 0 = NETWORK_DEFAULT_PORT) and
 * must come first; calling it again tears the old session down. Then
 * network_host makes this machine the host at once, or network_join starts
 * an asynchronous connect (1 = pending, 0 or -1 = failed). A join completes
 * with a NETWORK_JOIN event carrying NULL (we are in), then one JOIN per
 * player already in the game. network_players holds the remote players that
 * finished joining; the local player is never in it. A NULL player in a
 * NETWORK_HOST event means this machine has become the host. The packet in a
 * NETWORK_DATA event is freed when network_event returns.
 */

constexpr int NETWORK_DEFAULT_PORT = 2300;

enum network_return_t {
	NETWORK_OK,			// success
	NETWORK_ERROR_INIT,	// failed to initialize
	NETWORK_ERROR_BIND,	// failed to bind socket
	NETWORK_ERROR_NO_NETWORK	// no network to play on (3DS: Wi-Fi off or not connected)
};

/*
 *  Network State
 */

enum network_state_t {
	NETWORK_CONNECTED,		// in the game
	NETWORK_CONNECTING,		// connecting to host
	NETWORK_DISCONNECTED,	// not connect yet
	NETWORK_SYNCHING,		// connecting to all players
	NETWORK_SYNCH_FAILED,	// failed to synch with other players
};

extern network_state_t network_state;

/*
 *  Main Functions
 */

// 0 for default port
network_return_t network_setup( char* player_name, int local_port ); // must be called first
int  network_join( char* address, int port );
void network_host();

void network_pump();	// process network routines, fire events, marshal packets

// The largest packet sent or taken (net_enet_2.cpp sets ENet's limit to it;
// every game message fits, networking.cpp asserts it).
constexpr size_t NETWORK_MAX_PACKET = 1024;

// Keep the session alive while the game is busy outside its main loop (a
// level load): services the transport so the other players keep getting
// acknowledgements and pings, and holds what arrives (reliable data,
// connections, disconnections) for the next network_pump, which handles it
// first, in order. Unreliable data that arrives meanwhile is dropped (it is
// stale by then). No event is handled inside, so no game code runs. At most
// one service per 50 ms; nothing without a session.
void network_keepalive();
void network_cleanup();	// stop and cleanup networking (safe to repeat; deferred to the end of network_pump when called from an event)

// A session exists: network_setup has succeeded and nothing has cleaned it up.
bool network_active( void );

// The player's build takes the late-join score snapshot (MSG_SCORESNAPSHOT):
// it said so in its CAPABILITIES record. False for a build without one.
struct network_player_t;
bool network_player_can_snapshot_scores( network_player_t * player );

// Why the transport believes this machine has lost its session, as opposed
// to other players leaving it. NETWORK_LOSS_NONE while it has not; the
// value stays until the next network_setup.
//   SOCKET     the socket has kept failing (on 3DS: Wi-Fi went away)
//   ALL_PEERS  this machine joined a game and then every other player,
//              host included, timed out: from their side it is this
//              machine that vanished (a host keeps hosting when its
//              joiners time out; anyone quitting is not a loss)
enum network_loss_t {
	NETWORK_LOSS_NONE,
	NETWORK_LOSS_SOCKET,
	NETWORK_LOSS_ALL_PEERS,
};
network_loss_t network_session_loss( void );

// Where other players reach this machine once network_setup has bound: its
// LAN IPv4 address in dotted form ("" when it has none, e.g. no Wi-Fi) and
// the bound UDP port. false before network_setup.
bool network_local_address( char * ip, size_t ip_size, int * port );

/*
 *  Players
 */

constexpr int NETWORK_MAX_NAME_LENGTH = 15;
#define INET_ADDRSTRLEN 16 // 255.255.255.255\0

struct network_player_t;

struct  network_player_t {
	char name[ NETWORK_MAX_NAME_LENGTH ]; // 14 chars for player name + 1 /0
	char ip[INET_ADDRSTRLEN];
	int  port;
	unsigned long int ping;
	unsigned long int packet_loss;
	unsigned long int packets_lost;
	unsigned long int bw_in;
	unsigned long int bw_out;
	network_player_t * prev;
	network_player_t * next;
	void* data; // internal use only
};

struct network_players_t {
	int length;
	network_player_t * first;
	network_player_t * last;
};

extern network_players_t network_players;

void network_set_player_name( char* name );

/*
 *  Sending Data
 */

// FLAGS

// unsequenced  + unreliable	= is the default
// reliable     + unsequenced	= is not supported
// reliable                   = always sequenced
// sequenced    + unreliable	= will drop late pkts & instantly deliver arrived pkts (position updates)
// sequenced	  + reliable		= will wait for late pkts to arive

// CHANNELS (STREAMS)

// note the word "and" here means different types of packets mixed on a single stream
// the "+" symbol means a single packet with those flags set

// sequenced                  = will take part in the same sequencing order on a channel
// unreliable and unsequenced = all on their own
// unreliable + sequenced     = will get dropped if they are late...
// unreliable and sequenced   = packets will respect sequencing and reliability always

// NOTES

// no need to over channalize
// use different channels for different streams

// The values overlap: NETWORK_FLUSH is RELIABLE | SEQUENCED, not a bit of its
// own, so passing it also makes the packet reliable. The enet backend sends
// at once (flushes) any packet with RELIABLE or SEQUENCED set, and
// network_broadcast always flushes.
enum network_flags_t {
	NETWORK_RELIABLE	= 2, // note: reliable is also sequenced
	NETWORK_SEQUENCED	= 4, //
	NETWORK_FLUSH		= 6, // = RELIABLE | SEQUENCED (see above)
};

// channel 0 is reserved (the enet backend's own handshake traffic)
// data is copied... so you can free it right after function call
void network_send( network_player_t*, void* data, int size, network_flags_t flags, int channel );
void network_broadcast( void* data, int size, network_flags_t flags, int channel );

/*
 *  Network Events
 */

enum network_event_type_t { // data = struct network_player_t or NULL (local player)
	NETWORK_JOIN	= 2,
	NETWORK_LEFT	= 4,
	NETWORK_HOST	= 6,
	NETWORK_NAME	= 8, // player changed name
	NETWORK_DATA	= 10, // data = network_packet_t
};

struct network_packet_t {
	int size;
	void* data;
	network_player_t* from;
};

// implemented by the game (networking.cpp), called by the backend from network_pump
void network_event( network_event_type_t, void* data );
