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

#ifdef NET_ENET_2
#include "game/main.h"
#include "net/net.h"
#include "net/net_enet_2.h"
#include "net/p2p_wire.h"
#include "enet/enet.h"
#include <stdio.h>
#include <string.h>
#ifdef __3DS__
#include "util/platform.h"
#else
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <sys/random.h>
#endif

// debug print f
#include "util/util.h"

// id stuff
typedef unsigned char peer_id_t;
constexpr int NO_ID = 0;
constexpr int LOWEST_ID = 1;
constexpr int HIGHEST_ID = 255;

/*
 *
 *  settings
 *
 */

// What the backend holds, each released on its own (enet_cleanup), so a
// setup that failed part-way and a repeated cleanup both unwind exactly what
// exists, in reverse order:
//   platform_acquired  the 3DS socket service (platform_net_acquire)
//   initialized        enet_initialize succeeded
//   enet_host          the host, its socket and, on its peers, our peer data
#ifdef __3DS__
static bool platform_acquired = false;
#endif
static int initialized;
ENetHost* enet_host = nullptr;

// network_pump is delivering events; a network_cleanup called from one of
// them (the game tearing the session down) is done when the pump unwinds,
// since the pump is still inside enet_host_service on enet_host.
static bool pumping = false;
static bool cleanup_deferred = false;

// network_keepalive: events taken off the host while the game could not
// handle them; network_pump handles them first
static ENetEvent * held_events = nullptr;
static int held_count = 0;
static int held_capacity = 0;
static bool held_disconnect = false;		// one is held: take nothing more before it is handled
static enet_uint32 last_keepalive = 0;
constexpr int HELD_EVENTS_FIRST = 64;
constexpr int HELD_EVENTS_MAX = 4096;
constexpr enet_uint32 KEEPALIVE_INTERVAL_MS = 50;

// session loss (network_session_loss): set by the pump and by
// lost_connection, cleared by network_setup
static network_loss_t session_loss = NETWORK_LOSS_NONE;
static int service_failures = 0;		// consecutive pumps whose enet_host_service failed
constexpr int SERVICE_FAILURES_LOST = 30;	// about half a second of them

// the host player
static ENetPeer* host;

// net.h globals
network_players_t network_players;
network_state_t network_state;

// my settings
static int i_am_host = 0;
peer_id_t my_id = NO_ID; // assigned by the host (YOUR_ID); LOWEST_ID when hosting
char my_player_name[NETWORK_MAX_NAME_LENGTH] = {0};
int my_local_port = 0;

// settings
static int max_peers = 40;
static int max_channels = 50;

/* What one peer may make this machine hold. ENet's defaults (32 MB for a
 * packet, 32 MB of a peer's received data not yet handed to the game) let a
 * joined peer claim a 32 MB packet in its first fragment or queue reliable
 * data out of order until 32 MB are buffered - per peer, on a 3DS whose
 * whole heap is 32 MB.
 * - Packets: the largest message the game sends is a MSG_TEXTMSG of 515
 *   bytes (networking.cpp checks every message against MAX_BUFFER_SIZE,
 *   1024, when it builds); the transport's own records are at most 20
 *   bytes. ENet refuses to send or take a packet over NETWORK_MAX_PACKET
 *   (net.h), or a fragment claiming more.
 * - Waiting data: ENet counts what a peer sent that the game has not taken
 *   yet. network_pump (each frame) and network_keepalive (during a load)
 *   take whatever can be delivered, so what waits is reliable data that
 *   arrived after a lost packet, until that packet's resend arrives. While
 *   a peer's count is at NET_MAX_WAITING, ENet refuses every new command
 *   from it (enet_peer_queue_incoming_command): reliable data goes
 *   unacknowledged, unreliable data is dropped, and so is the resend that
 *   would let the queue drain. A backlog that reaches the cap therefore
 *   ends that connection, by ENet's timeout (5 to 30 s).
 * - Why 16 KB: honest play sends at most about 370 bytes of reliable data a
 *   second per player (the busiest second measured; 100 B/s on average),
 *   so a lost packet would have to hold up 44 s of it to reach the cap,
 *   longer than ENet's own timeout lets a connection live while a packet
 *   is not getting through. Within 5 s the cap binds only a peer sending
 *   over 3.3 KB/s of reliable data, 9 times the busiest honest second, and
 *   it ends only that peer's connection. A larger cap costs memory: 16 KB x
 *   max_peers (40) bounds this machine at 640 KB, where ENet's 64 KB
 *   reliable window would be 2.6 MB, on an Old 3DS with about 1 MB to
 *   spare. */
constexpr size_t NET_MAX_WAITING = 16 * 1024;
static int system_channel = 0;

/*
 *
 * Debug Helpers
 *
 */

// returns host:port syntax copy data right away as ip is overwritten next call
static char* address_to_str( ENetAddress * address )
{
	char temp[INET_ADDRSTRLEN] = "";	// what enet_address_get_host_ip may write
	static char ip[INET_ADDRSTRLEN+10] = "";
	enet_address_get_host_ip( address, temp, INET_ADDRSTRLEN );
	snprintf( ip, sizeof( ip ), "%s:%d", temp, address->port );
	return ip;
}

/*
 *
 *  peer helpers
 *
 */

enum network_peer_state_t {
	PLAYING,    // peer is valid player in game
	UNUSED,     // unused peer
	CONNECTED,  // this must match other enum which defines CONNECTED as well
	CONNECTING, // host told us to connect
	ACKING,     // waiting for peer to ack my id
	SYNCHING,   // host telling everyone to synch
};

// what each ENet peer's peer->data points to
struct network_peer_data_t {
	peer_id_t id;
	network_peer_state_t state;
	network_player_t * player;
	int connect_port;
	uint32_t capabilities; // P2P_CAP_* from its CAPABILITIES record (0: a build without one)
	ENetPeer ** connected_peers; // used by host to keep track of connections
	bool incoming;      // it connected to this machine (a joiner's view of the players there)
	uint32_t token;     // the ENet connect data it connected with (an incoming peer's token)
	peer_id_t held_id;  // the id its MY_ID claims, held until it can be judged (PacketMyId)
};

#define PEER_USED( peer )\
	( ( (network_peer_data_t*) (peer)->data )->state != UNUSED )

#define PEER_CONNECT_PORT( peer )\
	( (network_peer_data_t*) (peer)->data )->connect_port

#define PEER_STATE( peer )\
	( (network_peer_data_t*) (peer)->data )->state

#define PEER_ID( peer )\
	( (network_peer_data_t*) (peer)->data )->id

#define PEER_INCOMING( peer )\
	( (network_peer_data_t*) (peer)->data )->incoming

#define PLAYER_ID( player )\
	PEER_ID( ( (ENetPeer*) (player)->data ) )

static void init_connected_list( network_peer_data_t * peer_data )
{
	int x;
	for( x = 0; x < max_peers; x++ )
		peer_data->connected_peers[x] = nullptr;
}

// false only when the first init of a peer cannot allocate its data
static bool init_peer( ENetPeer * peer )
{
	network_peer_data_t * data = (network_peer_data_t*)peer->data;
	if( data == nullptr ) // first init
	{
		data = (network_peer_data_t*)malloc( sizeof(network_peer_data_t) );
		if( data == nullptr )
			return false;
		data->connected_peers = (ENetPeer**)malloc( sizeof(void*) * max_peers );
		if( data->connected_peers == nullptr )
		{
			free( data );
			return false;
		}
		peer->data = data;
	}
	init_connected_list( data );
	data->state = UNUSED;
	data->player = nullptr;
	data->connect_port = 0;
	data->capabilities = 0;
	data->id = NO_ID;
	data->incoming = false;
	data->token = 0;
	data->held_id = NO_ID;
	return true;
}

static bool init_peers( void )
{
	size_t x;
	for( x = 0; x < enet_host->peerCount; x++ )
		if( ! init_peer( &enet_host->peers[x] ) )
			return false;
	return true;
}

static void cleanup_peer( ENetPeer * peer )
{
	network_peer_data_t * data = (network_peer_data_t*)peer->data;
	if( ! data ) return;
	if( data->connected_peers )
	{
		free( data->connected_peers );
		data->connected_peers = nullptr;
	}
	free( data );
	peer->data = nullptr;
}

static void cleanup_peers( void )
{
	size_t x;
	for( x = 0; x < enet_host->peerCount; x++ )
		cleanup_peer( &enet_host->peers[x] );
}

/* The players the host listed in its NAT_PUNCH_THROUGH_LIST records, with
 * their ids (a host with P2P_CAP_PUNCH_IDS). While this machine joins, the
 * players already there connect to it; one whose address the host listed
 * is that player, as a CONNECT record names the player an outgoing
 * connection reaches, so its MY_ID must agree (PacketMyId). Kept until this
 * machine has joined. */
struct punch_id_t {
	ENetAddress address;
	peer_id_t id;
};
constexpr int PUNCH_IDS_MAX = 64;
static punch_id_t punch_ids[ PUNCH_IDS_MAX ];
static int punch_id_count = 0;

static peer_id_t punch_id_for( const ENetAddress * address )
{
	for( int i = 0; i < punch_id_count; i++ )
		if( punch_ids[i].address.host == address->host && punch_ids[i].address.port == address->port )
			return punch_ids[i].id;
	return NO_ID;
}

/* Vouching (P2P_CAP_VOUCH). When a joiner has acknowledged its id, the host
 * draws a token for each player that is to connect to it and sends the
 * player the token with the joiner's id (VOUCH), and the joiner the same
 * token with the player's id (IDENTITY; token 0 where the player cannot
 * present one). The player passes the token as the ENet connect data of its
 * connection to the joiner. So the joiner knows which incoming connection is
 * which player whatever address it comes from, and a connection the host did
 * not arrange cannot take a player's id. Tokens come from the system's
 * generator: one a player is given must not tell it another's. */
struct token_entry_t {
	peer_id_t id;
	uint32_t token;
};
constexpr int TOKENS_MAX = 64;
static token_entry_t vouches[ TOKENS_MAX ];		// a player: the token to present, by joiner id
static int vouch_count = 0;
static token_entry_t identities[ TOKENS_MAX ];	// a joiner: the token each player presents, by its id
static int identity_count = 0;

static const token_entry_t * token_find( const token_entry_t * table, int count, peer_id_t id )
{
	for( int i = 0; i < count; i++ )
		if( table[i].id == id )
			return &table[i];
	return nullptr;
}

static void token_set( token_entry_t * table, int & count, peer_id_t id, uint32_t token )
{
	for( int i = 0; i < count; i++ )
	{
		if( table[i].id == id )
		{
			table[i].token = token;
			return;
		}
	}
	if( count < TOKENS_MAX )
	{
		table[ count ].id = id;
		table[ count ].token = token;
		count++;
	}
}

static void judge_held( void );	// MY_ID claims waiting on the host (PacketMyId)

// a fresh token, or 0 when the system gives no random bytes (the host then
// cannot vouch, and the joiner falls back on addresses)
static uint32_t draw_token( void )
{
	uint32_t token = 0;
#ifdef __3DS__
	if( ! platform_random_bytes( &token, sizeof( token ) ) )
		return 0;
#else
	if( getrandom( &token, sizeof( token ), 0 ) != (ssize_t) sizeof( token ) )
		return 0;
#endif
	return token != 0 ? token : 1;
}

static ENetPeer * find_peer_by_id( peer_id_t id )
{
	size_t x;
	if(!id) return nullptr;
	for( x = 0; x < enet_host->peerCount; x++ )
	{
		ENetPeer * peer = &enet_host->peers[x];
		if( PEER_USED(peer) && PEER_ID(peer) == id )
			return peer;
	}
	return nullptr;
}

static peer_id_t find_free_id( void )
{
	static peer_id_t last = LOWEST_ID;
	if( last == HIGHEST_ID )
		last = LOWEST_ID;
	last++;
	// int, not peer_id_t: an unsigned char counter never exceeds HIGHEST_ID
	// (255), so the loop would wrap to NO_ID (0) instead of ending
	for( int id = last; id <= HIGHEST_ID; id++ )
	{
		if( id != my_id && ! find_peer_by_id( (peer_id_t) id ) )
		{
			last = (peer_id_t) id;
			return (peer_id_t) id;
		}
	}
	return NO_ID;
}

/*
 *
 *  enet helpers
 *
 */

// the host (closing its socket), then ENet, then the socket service
static void enet_cleanup( void )
{
	punch_id_count = 0;
	vouch_count = 0;
	identity_count = 0;
	if( enet_host != nullptr )
	{
		enet_host_destroy( enet_host );
		enet_host = nullptr;
	}
	if( initialized )
	{
		enet_deinitialize();
		initialized = 0;
	}
#ifdef __3DS__
	if( platform_acquired )
	{
		platform_net_release();
		platform_acquired = false;
	}
#endif
	DebugPrintf("network: enet cleanup finished\n");
}

static network_return_t enet_setup( char* str_address, int port )
{
	ENetAddress address;

#ifdef __3DS__
	if( ! platform_acquired )
	{
		if( ! platform_net_acquire() )
			return NETWORK_ERROR_INIT;
		platform_acquired = true;
	}
	{
		// Wi-Fi off or not connected: nothing to host or join on
		char ip[ INET_ADDRSTRLEN ];
		if( ! platform_net_local_ipv4( ip, sizeof( ip ) ) )
		{
			DebugPrintf("network: no LAN address (Wi-Fi off or not connected)\n");
			enet_cleanup();
			return NETWORK_ERROR_NO_NETWORK;
		}
	}
#endif

	if ( ! initialized )
	{
		if (enet_initialize() != 0)
		{
			enet_cleanup();
			return NETWORK_ERROR_INIT;
		}
		initialized = 1;
	}

	DebugPrintf("network: enet setup initialized\n");

	if ( ! str_address ) address.host = ENET_HOST_ANY;
	else enet_address_set_host( &address, str_address );

	address.port = (port) ? port : NETWORK_DEFAULT_PORT;
	my_local_port = address.port;

	DebugPrintf("network: enet setup address %s\n",
		address_to_str(&address));

	enet_host = enet_host_create( &address, max_peers, 0, 0, 0 );

	if ( enet_host == nullptr )
	{
		enet_cleanup();
		return NETWORK_ERROR_BIND;
	}
	enet_host->maximumPacketSize = NETWORK_MAX_PACKET;
	enet_host->maximumWaitingData = NET_MAX_WAITING;

	DebugPrintf("network: enet setup initializing peers\n");

	if( ! init_peers() )
	{
		DebugPrintf("network: no memory for the peer data\n");
		cleanup_peers();
		enet_cleanup();
		return NETWORK_ERROR_INIT;
	}

	DebugPrintf("network: enet setup finished\n");

	return NETWORK_OK;
}

static int enet_connect( char* str_address, int port )
{
	ENetAddress address;
	ENetPeer* peer;
	network_peer_data_t * peer_data;

	if ( ! str_address ) address.host = ENET_HOST_ANY;
	else enet_address_set_host( &address, str_address );

	address.port = (port) ? port : NETWORK_DEFAULT_PORT;

	DebugPrintf("network: enet connect to address %s\n",
		address_to_str(&address));

	peer = enet_host_connect( enet_host, &address, max_channels, 0 );

	if (peer == nullptr)
	{
		return -1;
	}

	init_peer( peer );
	peer_data = (network_peer_data_t*)peer->data;
	peer_data->state = CONNECTING;

	if( network_state == NETWORK_CONNECTING )
		host = peer;

	DebugPrintf("network: enet connect pending\n");

	return 1;
}

enum flush_t {
	NO_FLUSH = 0,
	FLUSH = 2,
};

// true when ENet queued the packet. ENet refuses one for a peer that is not
// connected, over NETWORK_MAX_PACKET, or when it has no memory; the caller
// then still owns the packet.
static bool enet_send_packet( ENetPeer* peer, ENetPacket* packet, int channel, flush_t flush )
{
	if ( packet == nullptr )
	{
		DebugPrintf("network: enet send packet received null for packet\n");
		return false;
	}
	if( enet_peer_send( peer, (enet_uint8) channel, packet ) < 0 )
	{
		DebugPrintf("network: enet refused to send %u bytes on channel %d to %s\n",
			(unsigned) packet->dataLength, channel, address_to_str(&peer->address) );
		return false;
	}
	if ( flush )
		enet_host_flush( enet_host );
	return true;
}

static void enet_send(
	ENetPeer* peer, void* data, int size,
	enet_uint32 type, int channel, flush_t flush
	)
{
	ENetPacket * packet = enet_packet_create( data, size, type );
	if( ! enet_send_packet( peer, packet, channel, flush ) && packet != nullptr && packet->referenceCount == 0 )
		enet_packet_destroy( packet );
}

static network_player_t * find_player_with_lowest_id( void )
{
	peer_id_t id = HIGHEST_ID;
	network_player_t * lowest = nullptr;
	network_player_t * player = network_players.first;
	if( enet_host == nullptr ) return nullptr;
	while( player )
	{
		ENetPeer * player_peer = (ENetPeer*) player->data;
		peer_id_t player_id = PEER_ID(player_peer);
		if( player_id < id && player_id != NO_ID )
		{
			id = player_id;
			lowest = player;
		}
		player = player->next;
	}
	if ( my_id < id )
	{
		return nullptr; // I am the lowest
	}
	return lowest;
}

static void migrate_host( void )
{
	network_player_t * player = find_player_with_lowest_id();
	if ( ! player )
	{
		i_am_host = 1;
		host = nullptr;
		player = nullptr;
		DebugPrintf("network: I am the new host\n");
	}
	else
	{
		host = (ENetPeer*) player->data;
		DebugPrintf("network: host has been migrated to player %d\n",
			PLAYER_ID(player));
	}
	network_event( NETWORK_HOST, player );
}

/*
 *
 *  internal helpers
 *
 */

static enet_uint32 convert_flags( network_flags_t flags )
{
	// our default is unreliable and unsequenced
	enet_uint32 enet_flags = ENET_PACKET_FLAG_UNSEQUENCED;
	if ( flags )
	{
		// sequenced and unreliable
		if ( flags & NETWORK_SEQUENCED )
			enet_flags = 0;
		// note: enet reliable is always sequenced
		if ( flags & NETWORK_RELIABLE  )
			enet_flags |= ENET_PACKET_FLAG_RELIABLE;
	}
	return enet_flags;
}

static void update_player( network_player_t* player )
{
	ENetPeer * peer = (ENetPeer*) player->data;
	if(!peer) return;
	if( player->ping != peer->roundTripTime )
	{
		player->ping = peer->roundTripTime;
	}
	if( player->packet_loss != peer->packetLoss )
	{
		player->packet_loss = peer->packetLoss;
	}
	if( player->packets_lost != peer->packetsLost )
	{
		player->packets_lost = peer->packetsLost;
	}
}

static void update_players( void )
{
	network_player_t * player = network_players.first;
	if( enet_host == nullptr ) return;
	while( player )
	{
		update_player( player );
		player = player->next;
	}
}

/* target: a NETWORK_MAX_NAME_LENGTH-byte player name */
static void set_player_name( char * target, const char * source )
{
	copy_string( target, NETWORK_MAX_NAME_LENGTH, source );
}

static network_player_t * create_player( ENetPeer * peer )
{
	network_peer_data_t * peer_data = (network_peer_data_t*)peer->data;
	network_player_t * player = (network_player_t*)malloc( sizeof( network_player_t ) );

	if( player == nullptr )
		return nullptr;

	// name
	set_player_name( player->name, "NULL" );

	// dotted decimal ip
	enet_address_get_host_ip( &peer->address, player->ip, sizeof(player->ip) );

	// static settings
	player->port   = peer->address.port;
	player->bw_in  = peer->incomingBandwidth;
	player->bw_out = peer->outgoingBandwidth;

	// this is how we maintain relationship between peer and player
	player->data = peer;
	peer_data->player = player;

	// player is only added to list once in game
	player->prev = nullptr;
	player->next = nullptr;

	// update dynamic data (ping etc..)
	update_player( player );

	return player;
}

static void append_player( network_player_t * player )
{
	// TODO - this should never happen but it does
	if(!player)
		return;
	player->prev = network_players.last;
	if(player->prev)
		player->prev->next = player;
	player->next = nullptr;
	network_players.last = player;
	if( network_players.first == nullptr )
		network_players.first = player;
	network_players.length++;
}

static void destroy_player( network_player_t * player )
{
	ENetPeer * peer = (ENetPeer*)player->data;
	network_peer_data_t * peer_data = nullptr;
	if( peer )
		peer_data = (network_peer_data_t*)peer->data;

	// join previous and next players together
	if( player->prev != nullptr )	player->prev->next = player->next;
	if( player->next != nullptr ) 	player->next->prev = player->prev;

	// reset first and last player
	if( player == network_players.first ) network_players.first = player->next;
	if( player == network_players.last  ) network_players.last  = player->prev;

	// drop the count
	network_players.length--;

	// remove peer/player associations
	player->data = nullptr;
	if( peer_data )
		peer_data->player = nullptr;

	// cleanup peer data
	if( peer )
		init_peer( peer );

	// destroy the player
	free( player );
}

static void destroy_players( void )
{
	network_player_t * player = network_players.first;
	while( player )
	{
		// destroy_player frees player hence player->next will be invalid
		network_player_t * next_player = player->next;
		destroy_player( player );
		player = next_player;
	}
	network_players.length = 0;
	network_players.first  = nullptr;
	network_players.last   = nullptr;
}

/*
 *
 *  hand shaking helpers
 *
 */

static void add_peer_to_connected_list( ENetPeer ** connected_list, ENetPeer * peer )
{
	int x;
	DebugPrintf("network: adding peer to connected list\n");
	for( x = 0; x < max_peers; x++ )
	{
		ENetPeer * connected = connected_list[x];
		if( connected == peer )
		{
			DebugPrintf("network: peer already on connected list\n");
			return; // already added
		}
		if( connected == nullptr )
		{
			connected_list[x] = peer;
			DebugPrintf("network: added peer to connected list\n");
			return; // added
		}
	}
	DebugPrintf("network: connected list is already full\n");
}

static int peer_on_connected_list( ENetPeer ** connected_list, ENetPeer * peer )
{
	int x;
	for( x = 0; x < max_peers; x++ )
		if( peer == connected_list[x] )
			return 1;
	return 0;
}

static int all_players_on_connected_list( ENetPeer ** connected_list, ENetPeer * joiner )
{
	size_t x;
	for( x = 0; x < enet_host->peerCount; x++ )
	{
		ENetPeer * peer = &enet_host->peers[x];
		if( PEER_STATE(peer) != PLAYING ) continue;
		if( peer == joiner ) continue;
		if( ! peer_on_connected_list( connected_list, peer ) )
			return 0;
	}
	return 1;
}

/*
 *
 *  event system
 *
 */

/* The channel-0 records and their tags are in net/p2p_wire.h: fixed-width
 * fields, so every build sends the layout the desktop always has. */
static_assert( P2P_NAME_LENGTH == NETWORK_MAX_NAME_LENGTH, "p2p name field is a player name" );

/* an ENetAddress as the records carry it, and back */
static p2p_address_t wire_address( const ENetAddress * address )
{
	p2p_address_t wire = {};
	wire.host = address->host;
	wire.port = address->port;
	return wire;
}

static ENetAddress enet_address( const p2p_address_t * wire )
{
	ENetAddress address;
	address.host = wire->host;
	address.port = wire->port;
	return address;
}

/* the record each tag travels in; 0 = not a record tag */
static size_t p2p_record_size( uint32_t type )
{
	switch( type )
	{
	case NAME:						return sizeof( p2p_name_packet_t );
	case CONNECT:					return sizeof( p2p_connect_packet_t );
	case CONNECT_PORT:				return sizeof( p2p_number_packet_t );
	case NAT_PUNCH_THROUGH_LIST:	return sizeof( p2p_punch_packet_t );
	case CAPABILITIES:				return sizeof( p2p_capabilities_packet_t );
	case IDENTITY:
	case VOUCH:						return sizeof( p2p_token_packet_t );
	case ACK_ID:
	case ACK_MY_ID:					return sizeof( p2p_packet_t );
	case CONNECTED_TO:
	case LOST_CONNECTION:
	case DISCONNECT:
	case NEW_PLAYER:
	case YOUR_ID:
	case MY_ID:						return sizeof( p2p_id_packet_t );
	}
	return 0;
}

/* a received record, copied out of the packet into aligned storage */
union p2p_record_t {
	p2p_packet_t			bare;
	p2p_name_packet_t		name;
	p2p_connect_packet_t	connect;
	p2p_number_packet_t		number;
	p2p_id_packet_t			id;
	p2p_punch_packet_t		punch;
	p2p_capabilities_packet_t	capabilities;
	p2p_token_packet_t		token;
};

static void disconnect_all( void )
{
	size_t x;
	for( x = 0; x < enet_host->peerCount; x++ )
	{
		if ( enet_host->peers[x].state != ENET_PEER_STATE_DISCONNECTED )
			enet_peer_disconnect_now( &enet_host->peers[x], I_QUIT );
	}
	init_peers();
}

static void new_connection( ENetPeer * peer )
{
	network_peer_data_t * peer_data = (network_peer_data_t*)peer->data;

	// print debug info
	DebugPrintf("network: new connection from address %s\n",
		address_to_str(&peer->address));

	// some reason connection list was getting dirty
	// this makes sure it's clean before we commence
	init_connected_list( peer_data );

	// a player already in the game connecting to this joiner: the host
	// listed its address with its id
	if( ! i_am_host && peer != host && peer_data->id == NO_ID )
	{
		peer_data->id = punch_id_for( &peer->address );
		if( peer_data->id != NO_ID )
			DebugPrintf("network: the host listed %s as player %d\n",
				address_to_str(&peer->address), peer_data->id );
	}

	// create the player structure
	peer_data->player = create_player( peer );
	if( peer_data->player == nullptr )
	{
		DebugPrintf("network: no memory for a new connection, dropping it\n");
		enet_peer_disconnect_now( peer, I_QUIT );
		init_peer( peer );
		return;
	}

	// tell player my id
	if( peer != host )
	{
		p2p_id_packet_t packet = {};
		packet.type = MY_ID;
		packet.id = my_id;
		enet_send( peer, &packet, sizeof(packet),
			convert_flags(NETWORK_RELIABLE), system_channel, NO_FLUSH );
		DebugPrintf("network: sent my id (%d) to new connection\n", my_id);
	}

	// tell the player my external port people should connect to
	// we need to send this to everyone in case they become host later
	{
		p2p_number_packet_t packet = {};
		packet.type = CONNECT_PORT;
		packet.number = my_local_port;
		enet_send( peer, &packet, sizeof(packet),
			convert_flags(NETWORK_RELIABLE), system_channel, NO_FLUSH );
		DebugPrintf("network: sent my connect port (%d) to new connection\n",
			my_local_port);
	}

	// Send my player name to the new connection
	{
		p2p_name_packet_t packet = {};
		packet.type = NAME;
		set_player_name( packet.name, my_player_name );
		enet_send( peer, &packet, sizeof(packet),
			convert_flags(NETWORK_RELIABLE), system_channel, NO_FLUSH );
		DebugPrintf("network: sent my name (%s) to new connection\n",
			my_player_name);
	}

	// tell the new connection what this build can do beyond the 1998 protocol
	{
		p2p_capabilities_packet_t packet = {};
		packet.type = CAPABILITIES;
		packet.capabilities = P2P_CAP_SCORE_SNAPSHOT | P2P_CAP_PUNCH_IDS | P2P_CAP_VOUCH;
		enet_send( peer, &packet, sizeof(packet),
			convert_flags(NETWORK_RELIABLE), system_channel, NO_FLUSH );
	}

	//
	if ( i_am_host )
	{
		// tell the new player his id
		p2p_id_packet_t packet = {};
		peer_data->id = find_free_id();
		packet.type = YOUR_ID;
		packet.id = peer_data->id;
		enet_send( peer, &packet, sizeof(packet),
			convert_flags(NETWORK_RELIABLE), system_channel, NO_FLUSH );
		DebugPrintf("network: sent new player his id %d\n",
			peer_data->id);
		peer_data->state = CONNECTED;
		////
		// TODO A better approach would probably be to just have joiner connect
		//      to the other hosts as well.  To protect against multiple connections
		//      check if the player is already connected and disconnect the new connection.
		//      But by doing a real connection you still get udp punch through AND
		//      in the case of that the joiner has symmetric nat (which will fail with
		//      nat punch through) you still have the chance that if the other side
		//      has the port open so a connection can be made...
		////
		// send the list of player addressess and connect ports to the joiner
		// the joiner will send an empty udp packet at these addresses
		// this will cause the joiners nat router to allow return traffic
		// which effectively punches a hole so existing players can connect
		// http://en.wikipedia.org/wiki/UDP_hole_punching
		////
		size_t x;
		for( x = 0; x < enet_host->peerCount; x++ )
		{
			ENetPeer * _peer = &enet_host->peers[x];
			if ( ! PEER_USED( _peer ) ) continue;
			if ( peer == _peer ) continue; // the peer does not need to send packets to him self
			p2p_punch_packet_t packet = {};
			packet.type         = NAT_PUNCH_THROUGH_LIST;
			packet.address      = wire_address( &_peer->address ); // ip and port as the host see's it
			packet.connect_port = (uint16_t) PEER_CONNECT_PORT( _peer );
			packet.id           = PEER_ID( _peer );
			enet_send( peer, &packet, sizeof(packet),
				convert_flags(NETWORK_RELIABLE), system_channel, NO_FLUSH );
			DebugPrintf("network: sent new player %d the ip/port (%s) and connect_port (%hu) for peer %hhu\n",
				peer_data->id,
				address_to_str(&_peer->address),
				PEER_CONNECT_PORT(_peer),
				PEER_ID(_peer));
		}
	}

	// I'm not the host
	else
	{
		// if we started this connection
		if( peer_data->state == CONNECTING )
		{
			// we connected to the host
			if( peer == host )
			{
				network_state = NETWORK_SYNCHING;
				DebugPrintf("network: we have connected to the host...\n");
				peer_data->state = CONNECTED;
			}
			else
			{
				//  we connected to a new player
				//  we must now wait for them to ack our id
				//  then we can tell the host that we connected
				peer_data->state = ACKING;
			}
		}
		else
		{
			DebugPrintf("network security: we didn't start this connection\n");
			peer_data->state = CONNECTED;
			peer_data->incoming = true;
		}
	}
}

static void lost_connection( ENetPeer * peer, enet_uint32 data )
{
	// the disconnect data: reason in the low byte, a player id in the next
	unsigned char reason[2] = { (unsigned char)( data & 0xff ), (unsigned char)( ( data >> 8 ) & 0xff ) };
	network_peer_data_t * peer_data = (network_peer_data_t*)peer->data;
	// a joiner (not a host) losing a player who did not say why: a timeout
	bool joiner_timeout = ! i_am_host && reason[0] == 0 && peer_data->state == PLAYING;

	// print debug info
	{
		const char * name = "NULL";
		if( peer_data->player && (peer_data->player->name[0] != 0) )
			name = peer_data->player->name;
		DebugPrintf("network security: lost connection from %s %d (%s@%s)\n",
			( host==peer ) ? "host" : "player",
			peer_data->id,
			name,
			address_to_str(&peer->address));
		switch(reason[0])
		{
		case FAILED_SYNCH:
			DebugPrintf("network: reason was because you failed to synch with player %d\n", reason[1]);
			break;
		case HOST_SAID_SO:
			DebugPrintf("network: reason was because host told me to disconnect from you\n");
			break;
		case I_QUIT:
			DebugPrintf("network: reason was because I'm leaving the game\n");
			break;
		default:
			DebugPrintf("network: reason was unspecified\n");
		}
	}

	// I'm still trying to connect to host
	if( network_state == NETWORK_CONNECTING )
	{
		// we failed to connect to host
		if ( host == peer )
			network_state = NETWORK_DISCONNECTED;
	}

	// I'm trying to synch with everyone
	if( network_state == NETWORK_SYNCHING )
	{
		// we failed to connect to host
		if ( host == peer )
			network_state = NETWORK_SYNCH_FAILED;
	}

	// we are in the game
	if ( network_state == NETWORK_CONNECTED )
	{
		// backup data so we can kill peer before we broadcast
		peer_id_t id = peer_data->id;

		// if player was in the game
		if( peer_data->state == PLAYING )
		{
			// we lost a player
			network_event( NETWORK_LEFT,  peer_data->player );
			if( peer_data->player )
				destroy_player( peer_data->player );
			peer_data->player = nullptr;

			// host left the game
			if ( host == peer )
			{
				host = nullptr;
				migrate_host();
			}
		}

		// connection had a valid id
		if( id )
		{
			// if i am host
			if( i_am_host )
			{
				// tell everyone to drop the connection
				p2p_id_packet_t packet = {};
				packet.type = DISCONNECT;
				packet.id = id;
				network_broadcast( &packet, sizeof(packet),
					NETWORK_RELIABLE, system_channel );
				DebugPrintf("network: telling everyone to drop connection\n");
			}
			// I am not the host
			else
			{
				// tell host that we lost a connection
				network_peer_data_t * host_data = (network_peer_data_t*)host->data;
				p2p_id_packet_t packet = {};
				packet.type = LOST_CONNECTION;
				packet.id = id;
				network_send( host_data->player, &packet, sizeof(packet),
					NETWORK_RELIABLE, system_channel );
				DebugPrintf("network: telling host that we lost connection\n");
			}
		}
	}

	// make sure we don't leak and clean everything up

	if( peer_data->player )
		destroy_player( peer_data->player );
	peer_data->player = nullptr;

	init_peer( peer );

	// every other player timed out on a joiner: it is this machine that dropped
	if( joiner_timeout && network_players.length == 0 && network_state == NETWORK_CONNECTED )
	{
		DebugPrintf("network: every other player timed out; this machine lost the session\n");
		session_loss = NETWORK_LOSS_ALL_PEERS;
	}
}

/* The host, before telling `player` to connect to `joiner`: a token for that
 * connection, to the player (VOUCH, when it takes one) and to the joiner
 * (IDENTITY, when it takes one; token 0 when the player cannot present it). */
static void vouch_for( ENetPeer * player, ENetPeer * joiner )
{
	const network_peer_data_t * player_data = (const network_peer_data_t *) player->data;
	const network_peer_data_t * joiner_data = (const network_peer_data_t *) joiner->data;
	if( ! ( joiner_data->capabilities & P2P_CAP_VOUCH ) )
		return;
	uint32_t token = ( player_data->capabilities & P2P_CAP_VOUCH ) ? draw_token() : 0;
	p2p_token_packet_t packet = {};
	if( token )
	{
		packet.type = VOUCH;
		packet.token = token;
		packet.id = PEER_ID( joiner );
		enet_send( player, &packet, sizeof(packet),
			convert_flags(NETWORK_RELIABLE), system_channel, NO_FLUSH );
	}
	packet.type = IDENTITY;
	packet.token = token;
	packet.id = PEER_ID( player );
	enet_send( joiner, &packet, sizeof(packet),
		convert_flags(NETWORK_RELIABLE), system_channel, NO_FLUSH );
}

// other wise multiple players joining at once would block each other
static void tell_peer_to_connect_to_synchers( network_player_t * player )
{
	size_t x;
	ENetPeer * player_peer = (ENetPeer*)player->data;
	DebugPrintf("network: telling new player %d to connect to synchers\n",
		PEER_ID(player_peer));
	for( x = 0; x < enet_host->peerCount; x++ )
	{
		ENetPeer * peer = &enet_host->peers[x];
		if( PEER_STATE(peer) == SYNCHING && player_peer != peer )
		{
			vouch_for( player_peer, peer );
			p2p_connect_packet_t packet = {};
			packet.type = CONNECT;
			packet.id = PEER_ID(peer);
			packet.address = wire_address( &peer->address );
			packet.address.port = (uint16_t) PEER_CONNECT_PORT(peer);
			network_send( player, &packet, sizeof(packet),
				NETWORK_RELIABLE, system_channel );
			DebugPrintf("network: sending connect for syncher %d\n",
				PEER_ID(player_peer));
		}
	}
}

static void send_new_player_event( ENetPeer * peer )
{
	p2p_id_packet_t packet = {};
	packet.type = NEW_PLAYER;
	packet.id = PEER_ID(peer);
	network_broadcast( &packet, sizeof(packet),
		NETWORK_RELIABLE, system_channel );
	DebugPrintf("network: sent new player event for player (%d) to everyone\n",
		PEER_ID(peer));
}

static void send_new_player_event_for_existing_players( network_player_t * joiner )
{
	network_player_t * player = network_players.first;
	DebugPrintf("network: sending new player events to new player %d for existing players\n",
		PLAYER_ID(joiner));
	while( player )
	{
		p2p_id_packet_t packet = {};
		packet.type = NEW_PLAYER;
		packet.id = PLAYER_ID(player);
		network_send( joiner, &packet, sizeof(packet),
			NETWORK_RELIABLE, system_channel );
		DebugPrintf("network: sent new player event for existing player %d\n",
			PLAYER_ID(player));
		player = player->next;
	}
	// still need to send a new player event for me
	{
		p2p_id_packet_t packet = {};
		packet.type = NEW_PLAYER;
		packet.id = my_id;
		network_send( joiner, &packet, sizeof(packet),
			NETWORK_RELIABLE, system_channel );
		DebugPrintf("network: sent new player event for existing player %d (HOST)\n", my_id );
	}
}

static void new_player( ENetPeer * peer )
{
	network_peer_data_t * peer_data = (network_peer_data_t*)peer->data;

	// we are not even connected yet...
	// only thing that should cause this is host telling us to connect to someone
	// but new_connection hasn't fired yet and he's giving us a new player event
	if(peer_data->state == CONNECTING || peer_data->player->name[0] == 0)
	{
		DebugPrintf("network error: "
			"got new player message for %hhu "
			"but they are still in state=CONNECTING or their name got wiped out! "
			"This new player event will be ignored !!!\n", peer_data->id);
		return;
	}

	DebugPrintf("network: player %s joined the game\n",
		peer_data->player->name);

	if( i_am_host )
	{
		send_new_player_event( peer ); // player never receives his own new player event
		send_new_player_event_for_existing_players( peer_data->player );
		tell_peer_to_connect_to_synchers( peer_data->player );
	}

	// once host starts sending me new player events then I'm in the game
	if( network_state != NETWORK_CONNECTED )
	{
		DebugPrintf("network: we have joined the game\n");
		network_state = NETWORK_CONNECTED;
		punch_id_count = 0;
		identity_count = 0;
		network_event( NETWORK_JOIN, nullptr   );  // we joined the game
		DebugPrintf("network: host will now send us new player events for all existing players\n");
	}

	append_player( peer_data->player );
	peer_data->state = PLAYING;
	network_event( NETWORK_JOIN, peer_data->player );  // new player joined

	if( peer == host )
		network_event( NETWORK_HOST, peer_data->player );  // host has been set

	// for simplicity user may desire to rely on only name events to set the name
	DebugPrintf("network: firing off name event because we received a new player event\n");
	network_event( NETWORK_NAME, peer_data->player );
}

static void peer_connected_to( ENetPeer * peer, peer_id_t id )
{
	network_peer_data_t * joiner_data;
	ENetPeer * joiner = find_peer_by_id( id );
	if( ! joiner )
	{
		DebugPrintf("network security: failed to find joiner by id %d\n", id);
		return;
	}
	if( PEER_STATE( joiner ) == PLAYING )
	{
		network_peer_data_t * peer_data = (network_peer_data_t*)peer->data;
		DebugPrintf("network security: player %d @ %s sent us a succesfully-connected-to-new-player message for player %d but player %d is already in the game!\n",
			peer_data->id, address_to_str(&peer->address), id, id);
		return;
	}
	joiner_data = (network_peer_data_t*)joiner->data;
	add_peer_to_connected_list( joiner_data->connected_peers, peer );
	if( all_players_on_connected_list( joiner_data->connected_peers, joiner ) )
	{
		DebugPrintf("network: all players have connected to player %d\n",
			joiner_data->id);
		new_player( joiner );
	}
}

static void pump_synchers( void )
{
	size_t x;
	for( x = 0; x < enet_host->peerCount; x++ )
	{
		ENetPeer * peer = &enet_host->peers[x];
		network_peer_data_t * peer_data = (network_peer_data_t*) peer->data;
		if( PEER_STATE(peer) == SYNCHING )
		{
			if( all_players_on_connected_list( peer_data->connected_peers, peer ) )
			{
				DebugPrintf("network: player %d is fully synched firing new player revent\n",
					peer_data->id);
				new_player( peer );
			}
		}
	}
}

/* YOUR_ID */
[[gnu::always_inline]] static inline void PacketYourId( const p2p_id_packet_t * packet, ENetPeer *& peer )
{
	{
		if( peer == host )
		{
			my_id = packet->id;
			DebugPrintf("network: host says my id is %d\n", my_id );
			judge_held();
			// ack my id
			{
				p2p_packet_t packet = {};
				packet.type = ACK_MY_ID;
				enet_send( peer, &packet, sizeof(packet),
					convert_flags(NETWORK_RELIABLE), system_channel, NO_FLUSH );
				DebugPrintf("network: acking my id\n");
			}
		}
		else
		{
			DebugPrintf("network security: %s tried to give me my id but they aren't the host\n",
				address_to_str(&peer->address));
		}
	}
}

/* MY_ID
 * A player's id decides who becomes host when the host leaves (the lowest
 * id left, find_player_with_lowest_id), so a peer may only announce an id
 * that contradicts nothing this machine knows: not NO_ID, not mine, not a
 * different one from the id the host gave it (CONNECT, or the punch list
 * while this machine joins) or it announced before, not LOWEST_ID unless
 * it is the host (only the first host has it: find_free_id never gives it
 * out), and not one another peer holds. */
static const char * my_id_refused( const p2p_id_packet_t * packet, ENetPeer * peer, const network_peer_data_t * peer_data )
{
	ENetPeer * other = find_peer_by_id( packet->id );
	if( packet->id == NO_ID ) return "no id";
	if( packet->id == my_id ) return "my own id";
	if( peer_data->id != NO_ID && peer_data->id != packet->id ) return "it already has another";
	if( peer != host && packet->id == LOWEST_ID ) return "only the first host has it";
	if( other != nullptr && other != peer ) return "another player has it";
	return nullptr;
}

/* A MY_ID from a player connecting to this joiner (an incoming peer) is
 * judged against what the host said, not taken from the first claimant:
 * - with no host yet, nobody can have been told to connect here: refused;
 * - before the host has given this machine its id (YOUR_ID, which follows
 *   the host's CAPABILITIES), and, from a host with P2P_CAP_VOUCH, before
 *   its IDENTITY for that id: held, judged when it comes (judge_held);
 * - an IDENTITY with a token: the claim stands only if the connection
 *   presented that token;
 * - otherwise (an older host, or a player that cannot present a token): the
 *   rules of my_id_refused, with the punch list's address binding.
 * Returns: 1 accepted (or kept the id the host gave it), 0 held, -1 refused. */
static int judge_my_id( peer_id_t claim, ENetPeer * peer, network_peer_data_t * peer_data )
{
	const char * refused = nullptr;
	if( peer_data->incoming && peer != host )
	{
		const network_peer_data_t * host_data = host ? (const network_peer_data_t *) host->data : nullptr;
		if( host == nullptr )
			refused = "this machine has no host, so nobody was told to connect to it";
		else if( my_id == NO_ID )
		{
			peer_data->held_id = claim;
			DebugPrintf("network: %s says their id is %d, held until the host has given me mine\n",
				address_to_str(&peer->address), claim );
			return 0;
		}
		else
		{
			// the player the host's token names for this connection; an id
			// its address was listed with stands only if the token agrees
			for( int i = 0; i < identity_count && peer_data->token != 0; i++ )
			{
				if( identities[i].token == peer_data->token && peer_data->id == NO_ID )
				{
					peer_data->id = identities[i].id;
					DebugPrintf("network: the host's token names %s player %d\n",
						address_to_str(&peer->address), peer_data->id );
				}
			}
			const token_entry_t * listed = token_find( identities, identity_count, peer_data->id );
			if( peer_data->id != NO_ID && listed && listed->token != 0 && listed->token != peer_data->token )
				peer_data->id = NO_ID;
			const token_entry_t * named = token_find( identities, identity_count, claim );
			if( ( host_data->capabilities & P2P_CAP_VOUCH ) && ! named && peer_data->id == NO_ID
				&& network_state == NETWORK_CONNECTED )
				refused = "this machine has joined, and no player connects to it now";
			else if( ( host_data->capabilities & P2P_CAP_VOUCH ) && ! named && peer_data->id == NO_ID )
			{
				peer_data->held_id = claim;
				DebugPrintf("network: %s says their id is %d, held until the host has said who that is\n",
					address_to_str(&peer->address), claim );
				return 0;
			}
			if( named && named->token != 0 && named->token != peer_data->token )
				refused = "the host named another connection for that id";
		}
	}
	peer_data->held_id = NO_ID;
	if( refused == nullptr )
	{
		p2p_id_packet_t claim_packet = {};
		claim_packet.type = MY_ID;
		claim_packet.id = claim;
		refused = my_id_refused( &claim_packet, peer, peer_data );
	}
	if( refused )
	{
		DebugPrintf("network security: %s says their id is %d, refused: %s (it is %d)\n",
			address_to_str(&peer->address), claim, refused, peer_data->id );
		// with the id the host gave it (CONNECT, the punch list), the
		// handshake goes on with that one
		if( peer_data->id == NO_ID )
			return -1;
	}
	else
	{
		peer_data->id = claim;
		DebugPrintf("network: %s says their id is %d\n",
			address_to_str(&peer->address), peer_data->id );
	}
	// ack the player id
	{
		p2p_packet_t packet = {};
		packet.type = ACK_ID;
		enet_send( peer, &packet, sizeof(packet),
			convert_flags(NETWORK_RELIABLE), system_channel, NO_FLUSH );
		DebugPrintf("network: acking his id\n");
	}
	return 1;
}

// judge the claims held for want of YOUR_ID or of the host's IDENTITY
static void judge_held( void )
{
	if( enet_host == nullptr ) return;
	for( size_t x = 0; x < enet_host->peerCount; x++ )
	{
		ENetPeer * peer = &enet_host->peers[x];
		network_peer_data_t * peer_data = (network_peer_data_t*) peer->data;
		if( PEER_USED( peer ) && peer_data->held_id != NO_ID )
			judge_my_id( peer_data->held_id, peer, peer_data );
	}
}

[[gnu::always_inline]] static inline void PacketMyId( const p2p_id_packet_t * packet, ENetPeer *& peer, network_peer_data_t *& peer_data )
{
	if ( ! i_am_host )
		judge_my_id( packet->id, peer, peer_data );
	else
		DebugPrintf("network security: %s is telling me their id (%d) but I'm the host\n",
			address_to_str(&peer->address), packet->id);
}

/* IDENTITY: the host says which token the player with this id presents */
[[gnu::always_inline]] static inline void PacketIdentity( const p2p_token_packet_t * packet, ENetPeer *& peer )
{
	if( i_am_host || peer != host )
	{
		DebugPrintf("network security: %s sent an identity but they are not the host\n",
			address_to_str(&peer->address));
		return;
	}
	token_set( identities, identity_count, packet->id, packet->token );
	DebugPrintf("network: the host says player %d connects %s\n", packet->id,
		packet->token ? "with a token" : "without a token" );
	judge_held();
}

/* VOUCH: the host's token for this machine's connection to a joiner */
[[gnu::always_inline]] static inline void PacketVouch( const p2p_token_packet_t * packet, ENetPeer *& peer )
{
	if( i_am_host || peer != host )
	{
		DebugPrintf("network security: %s sent a token but they are not the host\n",
			address_to_str(&peer->address));
		return;
	}
	token_set( vouches, vouch_count, packet->id, packet->token );
}

/* ACK_ID */
[[gnu::always_inline]] static inline void PacketAckId( ENetPeer *& peer, network_peer_data_t *& peer_data )
{
	DebugPrintf("network: player %d has acked my id\n", peer_data->id);
	if( peer_data->state == ACKING ) // we were waiting for him to ack so we could tell host
	{
		if( peer_data->id == NO_ID )
		{
			DebugPrintf("network security: %s has ack'd my id before telling me their id!\n",
				address_to_str(&peer->address));
		}
		else // tell the host that we connected successfully
		{
			network_peer_data_t * host_data = (network_peer_data_t*)host->data;
			p2p_id_packet_t packet = {};
			packet.type = CONNECTED_TO;
			packet.id = peer_data->id;
			network_send( host_data->player, &packet, sizeof(packet),
				NETWORK_RELIABLE, system_channel );
			DebugPrintf("network: telling host that we have connected to new player %d\n",
				peer_data->id);
			peer_data->state = CONNECTED;
		}
	}
}

/* ACK_MY_ID */
[[gnu::always_inline]] static inline void PacketAckMyId( ENetPeer *& peer, network_peer_data_t *& peer_data )
{
	if( i_am_host )
	{
		DebugPrintf("network: player %d has acked their id\n",
			peer_data->id);
		if( peer_data->connect_port )
		{
			// a token for each player's connection to the new player, then
			// tell everyone to connect to it
			for( network_player_t * player = network_players.first; player; player = player->next )
				if( player->data )
					vouch_for( (ENetPeer *) player->data, peer );
			p2p_connect_packet_t packet = {};
			packet.type = CONNECT;
			packet.id = peer_data->id;
			packet.address = wire_address( &peer->address );
			packet.address.port = (uint16_t) peer_data->connect_port;
			network_broadcast( &packet, sizeof(packet),
				NETWORK_RELIABLE, system_channel );
			peer_data->state = SYNCHING;
			DebugPrintf("network: telling everyone to connect to player %d\n",
				peer_data->id);
		}
		else
		{
			DebugPrintf("network security: %s acked their id before telling me their connect port!\n",
				address_to_str(&peer->address));
		}
	}
	else
	{
		DebugPrintf("network security: %s acked their id but I'm not the host!\n",
			address_to_str(&peer->address));
	}
}

/* NEW_PLAYER */
[[gnu::always_inline]] static inline void PacketNewPlayer( const p2p_id_packet_t * packet, ENetPeer *& peer )
{
	if( ! i_am_host )
	{
		if( peer == host )
		{
			ENetPeer * new_peer = find_peer_by_id( packet->id );
			DebugPrintf("network: host sent us new player event for player %d\n",
				packet->id);
			const token_entry_t * named = token_find( identities, identity_count, packet->id );
			if( new_peer && named && named->token != 0 && PEER_INCOMING( new_peer )
				&& ( (network_peer_data_t *) new_peer->data )->token != named->token )
			{
				DebugPrintf("network security: player %d is not the connection the host named for it\n",
					packet->id);
				return;
			}
			if( new_peer )
			{
				new_player( new_peer );
			}
			else
			{
				DebugPrintf("network security: failed to find new player by id %d\n",
					packet->id);
				return;
			}
		}
		// peer is not the host
		else
		{
			DebugPrintf("network security: %s sent us new-player event but they are not the host\n",
				address_to_str(&peer->address));
		}
	}
	// I am not host
	else
	{
		DebugPrintf("network security: %s sent us new player event but I am the host\n",
				address_to_str(&peer->address));
	}
}

/* NAME */
[[gnu::always_inline]] static inline void PacketName( const p2p_name_packet_t * packet, network_peer_data_t *& peer_data )
{
	{
		DebugPrintf("network: player %d has updated their name from '%s'",
			peer_data->id, peer_data->player->name );

		// the field holds at most 14 characters and a terminator; a sender
		// that leaves the terminator out still cannot make us read past it
		char name[ P2P_NAME_LENGTH + 1 ];
		memcpy( name, packet->name, P2P_NAME_LENGTH );
		name[ P2P_NAME_LENGTH ] = 0;
		set_player_name( peer_data->player->name, name );

		DebugPrintf_(" to '%s'\n",
			peer_data->player->name );

		if( peer_data->state == PLAYING )
			network_event( NETWORK_NAME, peer_data->player );
	}
}

/* DISCONNECT */
[[gnu::always_inline]] static inline void PacketDisconnect( const p2p_id_packet_t * packet, ENetPeer *& peer )
{
	{
		// host is telling us to disconnect from someone
		if( peer == host )
		{
			ENetPeer * bad_peer = find_peer_by_id( packet->id );
			// bank if we can't find the peer
			if(!bad_peer)
			{
				DebugPrintf("network security: host told us to disconnect from unknown player %d\n",
					packet->id );
				return;
			}
			// if not the host
			else
			{
				DebugPrintf("network: host told us to disconnect from player %d\n",
					packet->id);
				// dissconnect message will fire and cleanup player
				enet_peer_disconnect(bad_peer,HOST_SAID_SO);
			}
		}
		else
		{
			DebugPrintf("network security: %s told us to disconnect but they are not the host\n",
				address_to_str(&peer->address));
		}
	}
}

/* LOST_CONNECTION */
[[gnu::always_inline]] static inline void PacketLostConnection( const p2p_id_packet_t * packet, network_peer_data_t *& peer_data )
{
	{
		// player is telling the host that he lost connection to someone
		ENetPeer * bad_peer = find_peer_by_id( packet->id );
		if(!bad_peer)
		{
			DebugPrintf("network security: player %d told us he lost connection from unknown player %d\n",
				peer_data->id, packet->id );
			return;
		}
		if( i_am_host )
		{
			if( PEER_STATE(bad_peer) == SYNCHING )
			{
				// tell everyone to drop the connection
				DebugPrintf("network: dropping player %d because they failed to synch with %d\n",
					packet->id, peer_data->id );
				// lost connection event will fire
				// this will send a DISCONNECT message for us to everyone
				// and will cleanup the peer and everything else
				enet_peer_disconnect_later(bad_peer,FAILED_SYNCH | peer_data->id << 8);
			}
			if( PEER_STATE(bad_peer) == PLAYING )
			{
				// tell them to reconnect cause bad_peer is valid
				p2p_connect_packet_t packet2 = {};
				packet2.type = CONNECT;
				packet2.id = packet->id;
				packet2.address = wire_address( &bad_peer->address );
				packet2.address.port = (uint16_t) PEER_CONNECT_PORT( bad_peer );
				network_send( peer_data->player, &packet2, sizeof(packet2),
					NETWORK_RELIABLE, system_channel );
				DebugPrintf("network: telling player %d to reconnect to valid player %d\n",
					peer_data->id, packet->id );
			}
		}
		else
		{
			DebugPrintf("network security: player %d told us he lost-connection but we are not host\n",
				peer_data->id);
		}
	}
}

/* CONNECTED_TO */
[[gnu::always_inline]] static inline void PacketConnectedTo( const p2p_id_packet_t * packet, ENetPeer *& peer, network_peer_data_t *& peer_data )
{
	{
		// player tells host that he successfully connected to new connection
		if( i_am_host )
		{
			// if we are also connected to this connection
			ENetPeer * target = find_peer_by_id( packet->id );
			if( target )
			{
				DebugPrintf("network: player %d succesfully connected with player %d\n",
					peer_data->id, packet->id);
				peer_connected_to( peer, packet->id );
			}
			// if we are not connected to this connection
			else
			{
				// tell the player to drop the connection
				p2p_id_packet_t packet2 = {};
				packet2.type = DISCONNECT;
				packet2.id = packet->id;
				network_send( peer_data->player, &packet2, sizeof(packet2),
					NETWORK_RELIABLE, system_channel );
				DebugPrintf("network security: telling player %d to drop unknown player %d\n",
					peer_data->id, packet->id);
			}
		}
		else
		{
			DebugPrintf("network security: %s told me they connected to someone but I'm not the host\n",
				address_to_str(&peer->address));
		}
	}
}

/* A peer at an address that a new session now uses (a player that crashed
 * and came back on its port before ENet timed the old session out) is
 * stale: end it now, as its timeout would, and silently, so that nothing
 * more goes from it to the new session's socket (whose peer slots and
 * session numbers a fresh process hands out the same way, so ENet could
 * take an old disconnect for the new one). Called when a connection is
 * made, and before connecting where the host says a new player is. */
static void drop_stale_peers( const ENetAddress * address, ENetPeer * except )
{
	for( size_t x = 0; x < enet_host->peerCount; x++ )
	{
		ENetPeer * peer = &enet_host->peers[x];
		if( peer == except || ! PEER_USED( peer ) || peer->state == ENET_PEER_STATE_DISCONNECTED )
			continue;
		if( peer->address.host != address->host || peer->address.port != address->port )
			continue;
		DebugPrintf("network: %s is a new session; the stale one (player %d) ends\n",
			address_to_str(&peer->address), PEER_ID( peer ) );
		lost_connection( peer, 0 );
		enet_peer_reset( peer );
	}
}

/* CONNECT */
[[gnu::always_inline]] static inline void PacketConnect( const p2p_connect_packet_t * packet, ENetPeer *& peer )
{
	{
		ENetAddress connect_address = enet_address( &packet->address );
		ENetAddress * address = &connect_address;
		// host tells player to connect to a new connection (only the host may:
		// any other peer could make this machine connect wherever it likes)
		if( ! i_am_host && peer == host )
		{
			ENetPeer* new_peer;
			network_peer_data_t * new_peer_data;
			DebugPrintf("network: host told us to connect to player %d address %s\n",
				packet->id, address_to_str( address ));
			drop_stale_peers( address, nullptr );
			// the host's token for this joiner, if it gave one (VOUCH)
			const token_entry_t * vouch = token_find( vouches, vouch_count, packet->id );
			new_peer = enet_host_connect( enet_host, address, max_channels, vouch ? vouch->token : 0 );
			if(!new_peer)
			{
				DebugPrintf("network: enet host connect returned NULL.\n");
			}
			else
			{
				new_peer_data = (network_peer_data_t*)new_peer->data;
				new_peer_data->state = CONNECTING;
				new_peer_data->id = packet->id;
			}
		}
		// I'm the host, or the sender is not
		else
		{
			DebugPrintf("network security: %s told me to connect to someone but %s\n",
				address_to_str(&peer->address), i_am_host ? "I am the host" : "they are not the host" );
		}
	}
}

/* NAT_PUNCH_THROUGH_LIST */
[[gnu::always_inline]] static inline void PacketNatPunchThroughList( const p2p_punch_packet_t * packet, ENetPeer *& peer )
{
	// only the host sends the joiner this list; from anyone else it would make
	// this machine send datagrams to any address it names
	if( peer != host )
	{
		DebugPrintf("network security: %s sent a nat punch-through list but they are not the host\n",
			address_to_str(&peer->address));
		return;
	}
	{
		ENetAddress seen_address = enet_address( &packet->address );
		ENetAddress * address  = &seen_address;
		ENetAddress address2 = seen_address;	// a copy: address keeps the port the host saw
		const network_peer_data_t * host_data = (const network_peer_data_t *) peer->data;
		if( ( host_data->capabilities & P2P_CAP_PUNCH_IDS ) && packet->id != NO_ID
			&& punch_id_count < PUNCH_IDS_MAX && punch_id_for( &seen_address ) == NO_ID )
		{
			punch_ids[ punch_id_count ].address = seen_address;
			punch_ids[ punch_id_count ].id = packet->id;
			punch_id_count++;
		}
		address2.port = packet->connect_port;
		ENetBuffer buffer;
		buffer.data = nullptr;	// an empty datagram: nothing is read
		buffer.dataLength = 0;
		int i;
		for(i=0; i<4; i++)
		{
			DebugPrintf("network: sending nat punch through for %s (%d)\n",
				address_to_str(address), packet->connect_port);
			enet_socket_send( enet_host->socket, address,  &buffer, 1 ); // as host see's them
			enet_socket_send( enet_host->socket, &address2, &buffer, 1 ); // their connect port
		}
	}
}

static void new_packet( ENetEvent * event )
{
	ENetPeer * peer = event->peer;
	network_peer_data_t * peer_data = (network_peer_data_t*) peer->data;
	if ( event->channelID == system_channel )
	{
		// Copy the record out of the packet into aligned storage, and only
		// once its length is the one its tag travels with: the handlers
		// read fixed-width fields and must never run past the packet.
		p2p_record_t record;
		uint32_t type = 0;
		size_t length = event->packet->dataLength;
		size_t expected = 0;
		if( length >= sizeof( type ) )
		{
			memcpy( &type, event->packet->data, sizeof( type ) );
			expected = p2p_record_size( type );
		}
		if( length < sizeof( type ) || expected == 0 )
		{
			DebugPrintf("network security: received unknown packet type: %u (%u bytes)\n",
				(unsigned) type, (unsigned) length);
		}
		else if( length != expected )
		{
			DebugPrintf("network security: dropping packet type %u of %u bytes, expected %u\n",
				(unsigned) type, (unsigned) length, (unsigned) expected);
		}
		else
		{
			memcpy( &record, event->packet->data, length );
			switch( type )
			{
			case YOUR_ID:
				PacketYourId( &record.id, peer );
				break;
			case MY_ID:
				PacketMyId( &record.id, peer, peer_data );
				break;
			case ACK_ID:
				PacketAckId( peer, peer_data );
				break;
			case CONNECT_PORT:
				peer_data->connect_port = record.number.number;
				DebugPrintf("network: player %d says their connect port is %d\n",
					peer_data->id, peer_data->connect_port );
				break;
			case ACK_MY_ID:
				PacketAckMyId( peer, peer_data );
				break;
			case NEW_PLAYER:
				PacketNewPlayer( &record.id, peer );
				break;
			case NAME:
				PacketName( &record.name, peer_data );
				break;
			case DISCONNECT:
				PacketDisconnect( &record.id, peer );
				break;
			case LOST_CONNECTION:
				PacketLostConnection( &record.id, peer_data );
				break;
			case CONNECTED_TO:
				PacketConnectedTo( &record.id, peer, peer_data );
				break;
			case CONNECT:
				PacketConnect( &record.connect, peer );
				break;
			case NAT_PUNCH_THROUGH_LIST: // see explanation of this in new_connection()
				PacketNatPunchThroughList( &record.punch, peer );
				break;
			case IDENTITY:
				PacketIdentity( &record.token, peer );
				break;
			case VOUCH:
				PacketVouch( &record.token, peer );
				break;
			case CAPABILITIES:
				peer_data->capabilities = record.capabilities.capabilities;
				DebugPrintf("network: player %d can do 0x%x\n",
					peer_data->id, (unsigned) peer_data->capabilities );
				break;
			}
		}
	}

	// application packet
	else
	{
		// valid player
		if( peer_data->state == PLAYING )
		{
			network_packet_t packet;
			packet.size = (int) event->packet->dataLength;
			packet.data = (void*) event->packet->data;
			packet.from = peer_data->player;
			network_event( NETWORK_DATA, &packet );
		}

		// not a valid player
		else
		{
			DebugPrintf("network security: got application packet from non player at address %s\n",
				address_to_str(&peer->address) );
		}
	}
	enet_packet_destroy( event->packet );
}

/*
 *
 *  net.h implementation
 *
 */

network_return_t network_setup( char* player_name, int local_port )
{
	network_cleanup();
	session_loss = NETWORK_LOSS_NONE;
	service_failures = 0;
	DebugPrintf("network: setup name='%s' connect_port=%d\n",
		player_name, local_port);
	set_player_name(my_player_name,player_name);
	network_state = NETWORK_DISCONNECTED;
	return enet_setup( nullptr, local_port );
}

int network_join( char* address, int port )
{
	if( enet_host == nullptr )
		return 0;
	DebugPrintf("network: join address '%s', local port %d\n",
		address,port);
	i_am_host = 0;
	my_id = NO_ID;
	if( network_state == NETWORK_CONNECTING )
	{
		DebugPrintf("network: join already connecting...\n");
		return 1;
	}
	network_state = NETWORK_CONNECTING;
	return enet_connect( address, port );
}

void network_host( void )
{
	if( enet_host == nullptr ) return;
	DebugPrintf("network: starting a host session\n");
	i_am_host = 1;
	my_id = LOWEST_ID;
	host = nullptr;
	network_state = NETWORK_CONNECTED;
}

// destroy the packets of held events not handled yet, and the hold
static void release_held_events( void )
{
	for( int i = 0; i < held_count; i++ )
		if( held_events[i].type == ENET_EVENT_TYPE_RECEIVE )
			enet_packet_destroy( held_events[i].packet );
	free( held_events );
	held_events = nullptr;
	held_count = 0;
	held_capacity = 0;
	held_disconnect = false;
}

// room for one more held event (false: none can be made)
static bool hold_room( void )
{
	if( held_count < held_capacity )
		return true;
	if( held_capacity >= HELD_EVENTS_MAX )
		return false;
	int capacity = held_capacity ? held_capacity * 2 : HELD_EVENTS_FIRST;
	ENetEvent * grown = (ENetEvent *) realloc( held_events, sizeof( ENetEvent ) * capacity );
	if( grown == nullptr )
		return false;
	held_events = grown;
	held_capacity = capacity;
	return true;
}

void network_cleanup( void )
{
	if( pumping )
	{
		// an event handler is ending the session: finish when the pump unwinds
		DebugPrintf("network: cleanup requested during pump, deferred\n");
		cleanup_deferred = true;
		network_state = NETWORK_DISCONNECTED;
		return;
	}
	DebugPrintf("network: cleanup\n");
	release_held_events();
	if( enet_host != nullptr )
	{
		enet_host_flush(enet_host); // send any pending packets
		disconnect_all();
		destroy_players();
		cleanup_peers();
	}
	enet_cleanup();
	host = nullptr;
	network_state = NETWORK_DISCONNECTED;
	my_id = NO_ID;
	i_am_host = 0;
}

void network_send(
	network_player_t* player, void* data, int size,
	network_flags_t flags, int channel
	)
{
	if( enet_host == nullptr || player == nullptr || player->data == nullptr ) return;
	enet_send( (ENetPeer*) player->data, data, size,
		convert_flags(flags), channel, (flush_t)(flags & NETWORK_FLUSH) );
}

void network_broadcast( void* data, int size, network_flags_t flags, int channel )
{
	network_player_t * player = network_players.first;
	ENetPacket * packet;
	if(!data)
	{
		DebugPrintf("network: broadcast received bad pointer.\n");
		return;
	}
	if( enet_host == nullptr ) return;
	packet = enet_packet_create( data, size, convert_flags( flags ) );
	if( packet == nullptr )
	{
		DebugPrintf("network: broadcast failed to create packet.\n");
		return;
	}
	while(player)
	{
		ENetPeer * peer = (ENetPeer*) player->data;
		if( peer )
			enet_send_packet( peer, packet, channel, NO_FLUSH );
		player = player->next;
	}
	// no peer queued it: enet frees a packet only through its references
	if( packet->referenceCount == 0 )
		enet_packet_destroy( packet );
	enet_host_flush( enet_host );
}

static void handle_event( ENetEvent * event )
{
	switch (event->type)
	{
	case ENET_EVENT_TYPE_CONNECT:
		drop_stale_peers( &event->peer->address, event->peer );
		( (network_peer_data_t *) event->peer->data )->token = event->data;
		new_connection( event->peer );
		break;
	case ENET_EVENT_TYPE_DISCONNECT:
		lost_connection( event->peer, event->data );
		break;
	case ENET_EVENT_TYPE_RECEIVE:
		new_packet( event );
		break;
	case ENET_EVENT_TYPE_NONE:	// enet_host_service returns > 0 only with an event
		break;
	}
}

void network_keepalive()
{
	ENetEvent event;
	enet_uint32 now;
	if( enet_host == nullptr || pumping || held_disconnect ) return;
	now = enet_time_get();
	if( last_keepalive != 0 && (enet_uint32)( now - last_keepalive ) < KEEPALIVE_INTERVAL_MS ) return;	// wraps with the 32-bit clock
	last_keepalive = now;
	pumping = true;		// nothing is handled here, and nothing may pump or clean up meanwhile
	while( hold_room() && enet_host_service( enet_host, &event, 0 ) > 0 )
	{
		// unreliable data would be stale by the time the game could use it
		if( event.type == ENET_EVENT_TYPE_RECEIVE && !( event.packet->flags & ENET_PACKET_FLAG_RELIABLE ) )
		{
			enet_packet_destroy( event.packet );
			continue;
		}
		held_events[ held_count++ ] = event;
		// the peer is reset now and could be reused by a new connection
		// before this event is handled: take nothing more until then
		if( event.type == ENET_EVENT_TYPE_DISCONNECT )
		{
			held_disconnect = true;
			break;
		}
	}
	// what was received is acknowledged even when nothing more can be held
	enet_host_flush( enet_host );
	pumping = false;
}

void network_pump()
{
	ENetEvent event;
	int serviced = 0;
	if( enet_host == nullptr || pumping ) return;
	pumping = true;
	// first what network_keepalive held, in the order it arrived
	for( int i = 0; i < held_count && ! cleanup_deferred; i++ )
	{
		handle_event( &held_events[i] );
		held_events[i].type = ENET_EVENT_TYPE_NONE;		// handled: its packet is gone
	}
	release_held_events();
	while( ! cleanup_deferred && ( serviced = enet_host_service( enet_host, &event, 0 ) ) > 0 )
		handle_event( &event );
	pumping = false;
	if( cleanup_deferred )
	{
		cleanup_deferred = false;
		network_cleanup();
		return;
	}
	// a socket that keeps failing (send or receive) means the network is gone
	if( serviced < 0 )
	{
		if( ++service_failures == SERVICE_FAILURES_LOST )
		{
			DebugPrintf("network: the socket keeps failing; this machine lost the session\n");
			session_loss = NETWORK_LOSS_SOCKET;
		}
	}
	else
		service_failures = 0;
	update_players();
	if( i_am_host)
		pump_synchers();
}

bool network_player_can_snapshot_scores( network_player_t * player )
{
	if( player == nullptr || player->data == nullptr )
		return false;
	network_peer_data_t * peer_data = (network_peer_data_t *) ( (ENetPeer *) player->data )->data;
	return peer_data != nullptr && ( peer_data->capabilities & P2P_CAP_SCORE_SNAPSHOT );
}

bool network_active( void )
{
	return enet_host != nullptr;
}

network_loss_t network_session_loss( void )
{
	return session_loss;
}

bool network_local_address( char * ip, size_t ip_size, int * port )
{
	if( ip_size > 0 )
		ip[0] = 0;
	if( enet_host == nullptr )
		return false;
	if( port )
		*port = enet_host->address.port ? enet_host->address.port : my_local_port;
	if( ip_size == 0 )
		return true;
#ifdef __3DS__
	platform_net_local_ipv4( ip, ip_size );
#else
	{
		// the first IPv4 address of an interface that is up and not loopback
		struct ifaddrs * list = nullptr;
		if( getifaddrs( &list ) == 0 )
		{
			for( struct ifaddrs * a = list; a != nullptr; a = a->ifa_next )
			{
				if( a->ifa_addr == nullptr || a->ifa_addr->sa_family != AF_INET )
					continue;
				if( !( a->ifa_flags & IFF_UP ) || ( a->ifa_flags & IFF_LOOPBACK ) )
					continue;
				struct sockaddr_in sin;
				memcpy( &sin, a->ifa_addr, sizeof( sin ) );
				if( inet_ntop( AF_INET, &sin.sin_addr, ip, (socklen_t) ip_size ) != nullptr )
					break;
				ip[0] = 0;
			}
			freeifaddrs( list );
		}
	}
#endif
	return true;
}

void network_set_player_name( char* name )
{
	set_player_name( my_player_name, name );
	network_player_t * player = network_players.first;
	ENetPacket * packet;
	p2p_name_packet_t name_packet = {};
	if( enet_host == nullptr ) return;
	DebugPrintf("network: set my player name to %s\n",name);
	name_packet.type = NAME;
	set_player_name( name_packet.name, name );
	packet = enet_packet_create( &name_packet, sizeof(name_packet),
		convert_flags((network_flags_t)(NETWORK_RELIABLE|NETWORK_FLUSH)) );
	if( packet == nullptr )
	{
		DebugPrintf("network: set player name failed to create packet\n");
		return;
	}
	while(player)
	{
		ENetPeer * peer = (ENetPeer*) player->data;
		if( peer )
			enet_send_packet( peer, packet, system_channel, NO_FLUSH );
		player = player->next;
	}
	// no peer queued it: enet frees a packet only through its references
	if( packet->referenceCount == 0 )
		enet_packet_destroy( packet );
	enet_host_flush( enet_host );
}

#endif
