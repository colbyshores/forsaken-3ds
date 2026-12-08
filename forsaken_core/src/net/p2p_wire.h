#pragma once

/* p2p_wire.h -- byte layout of the transport's channel-0 handshake records
 *
 * net_enet_2.cpp runs its mesh handshake (ids, names, connect ports, NAT
 * punch lists, NEW_PLAYER announcements) as small records on enet channel 0.
 * They travel as raw memory, so their layout is the protocol. Builds from
 * before this header declared the tag as a plain enum: 4 bytes under the
 * desktop ABI, 1 byte under devkitARM, whose default for arm-none-eabi is
 * short enums. The ID record then shrank from 8 to 2 bytes and the name
 * record from 20 to 16, and a 3DS and a PC could not read each other's
 * handshake. Every field here has a fixed width, and the static_asserts below
 * pin the layout the desktop builds have always sent; a desktop build and the
 * 3DS build therefore put the same bytes on the wire.
 *
 * The tag is a 32-bit little-endian integer holding the existing values. An
 * address is the four IPv4 bytes in network order (ENetAddress.host) followed
 * by the UDP port as a 16-bit integer in host order, as the desktop has
 * always sent it; every supported target is little-endian, which the assert
 * below states. pad members are the old struct padding: always zero on
 * transmit, ignored on receive.
 *
 * The enumerators are unscoped and unprefixed (NAME, CONNECT, ...) because
 * the transport uses them that way; include this header only from the
 * transport and its tests.
 */

#include <stddef.h>
#include <stdint.h>

static_assert( __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__,
	"the transport records are little-endian on the wire; a big-endian target needs explicit byte order" );

enum p2p_event_t : uint32_t {

	// packet types
	NAME,            // player tells us his name
	CONNECT,         // host tells player to connect to another player
	CONNECTED_TO,    // player tells the host they connected to a player
	LOST_CONNECTION, // tell host that I lost a connection
	DISCONNECT,      // host tells players to disconnect someone
	NEW_PLAYER,      // host tells others that player is now synched
	CONNECT_PORT,    // player telling host which port people should connect to
	YOUR_ID,         // host tells you your id when you connect to them
	MY_ID,           // player tells new player his id on connection
	ACK_ID,          // player tells another player that he now has his id
	ACK_MY_ID,       // player tells host that he has his id

	// disconnect reasons
	FAILED_SYNCH,    // host telling you that you failed to synch with someone
	HOST_SAID_SO,    // host told me to disconnect from you
	I_QUIT,          // I'm leaving the game

	// nat punching
	NAT_PUNCH_THROUGH_LIST, // see explanation in new_connection()

	// what a build understands beyond the 1998 protocol (sent to every peer on
	// connection; a build without it logs an unknown record and goes on, and
	// is then simply never sent what it would not understand)
	CAPABILITIES,

	// vouching (P2P_CAP_VOUCH): the host gives a player that is to connect to
	// a joiner a token for that joiner (VOUCH), and the joiner the same token
	// with the player's id (IDENTITY); the player presents it as the ENet
	// connect data of its connection to the joiner
	IDENTITY,
	VOUCH,

};

constexpr int P2P_NAME_LENGTH = 15;	// NETWORK_MAX_NAME_LENGTH (net.h), asserted in net_enet_2.cpp

/* An IPv4 endpoint as the records carry it (the old ENetAddress copy). */
struct p2p_address_t {
	uint32_t	host;	// IPv4 address, network byte order
	uint16_t	port;	// UDP port, host (little-endian) byte order
	uint16_t	pad;
};

struct p2p_packet_t {
	p2p_event_t	type;
};

struct p2p_name_packet_t {
	p2p_event_t	type;
	char		name[ P2P_NAME_LENGTH ];
	uint8_t		pad;
};

struct p2p_connect_packet_t {
	p2p_event_t		type;
	p2p_address_t	address;
	uint8_t			id;
	uint8_t			pad[ 3 ];
};

struct p2p_number_packet_t {
	p2p_event_t	type;
	int32_t		number;
};

struct p2p_id_packet_t {
	p2p_event_t	type;
	uint8_t		id;
	uint8_t		pad[ 3 ];
};

struct p2p_punch_packet_t {
	p2p_event_t		type;
	p2p_address_t	address;		// ip and port as the host sees them
	uint16_t		connect_port;	// the port the player listens on
	uint8_t			id;				// the player's id, from a host with P2P_CAP_PUNCH_IDS
	uint8_t			pad;			// (a build without it leaves 14-15 unset: read id only with the bit)
}; // see explanation in new_connection()

struct p2p_capabilities_packet_t {
	p2p_event_t	type;
	uint32_t	capabilities;	// P2P_CAP_* bits
};

struct p2p_token_packet_t {
	p2p_event_t	type;			// IDENTITY or VOUCH
	uint32_t	token;			// 0: the host cannot vouch for this player
	uint8_t		id;				// IDENTITY: the player's id; VOUCH: the joiner's
	uint8_t		pad[ 3 ];
};

// the CAPABILITIES bits
constexpr uint32_t P2P_CAP_SCORE_SNAPSHOT = 1u << 0;	// takes MSG_SCORESNAPSHOT (networking.h)
constexpr uint32_t P2P_CAP_PUNCH_IDS = 1u << 1;		// its NAT_PUNCH_THROUGH_LIST records carry the id
constexpr uint32_t P2P_CAP_VOUCH = 1u << 2;			// takes VOUCH / presents its token; as host sends both

/* The desktop layout (x86-64, GCC, plain enum tag), byte for byte. */
static_assert( sizeof( p2p_event_t ) == 4, "tag is 32-bit" );
static_assert( sizeof( p2p_address_t ) == 8 && offsetof( p2p_address_t, host ) == 0 && offsetof( p2p_address_t, port ) == 4, "address layout" );
static_assert( sizeof( p2p_packet_t ) == 4, "bare record" );
static_assert( sizeof( p2p_name_packet_t ) == 20 && offsetof( p2p_name_packet_t, name ) == 4, "name record" );
static_assert( sizeof( p2p_connect_packet_t ) == 16 && offsetof( p2p_connect_packet_t, address ) == 4 && offsetof( p2p_connect_packet_t, id ) == 12, "connect record" );
static_assert( sizeof( p2p_number_packet_t ) == 8 && offsetof( p2p_number_packet_t, number ) == 4, "number record" );
static_assert( sizeof( p2p_id_packet_t ) == 8 && offsetof( p2p_id_packet_t, id ) == 4, "id record" );
static_assert( sizeof( p2p_punch_packet_t ) == 16 && offsetof( p2p_punch_packet_t, address ) == 4 && offsetof( p2p_punch_packet_t, connect_port ) == 12
	&& offsetof( p2p_punch_packet_t, id ) == 14, "punch record" );
static_assert( CAPABILITIES == 15, "a new tag goes after the 1998 ones" );
static_assert( sizeof( p2p_capabilities_packet_t ) == 8 && offsetof( p2p_capabilities_packet_t, capabilities ) == 4, "capabilities record" );
static_assert( IDENTITY == 16 && VOUCH == 17, "new tags go at the end" );
static_assert( sizeof( p2p_token_packet_t ) == 12 && offsetof( p2p_token_packet_t, token ) == 4 && offsetof( p2p_token_packet_t, id ) == 8, "token record" );
