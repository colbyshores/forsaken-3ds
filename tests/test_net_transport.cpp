/* test_net_transport.cpp -- the real ENet backend (net_enet_2.cpp), several
 * processes on loopback
 *
 * Links net_enet_2.cpp against the system ENet and plays the game side
 * itself (network_event below records events instead of running the game).
 * Every role is its own process with its own UDP port, as separate machines
 * would be. Scenarios, each checked by the parent:
 *
 *   mesh      A hosts; B joins, then C joins. Every process must list the
 *             other two exactly once and receive a reliable channel-1 packet
 *             and a sequenced channel-2 packet from each of them. Then A
 *             leaves gracefully: B and C must each see A leave, agree that B
 *             (the lowest remaining id) is host -- B gets NETWORK_HOST with
 *             itself, C with B -- and still exchange data.
 *   bind      setup on a port another socket holds fails with
 *             NETWORK_ERROR_BIND; cleanup can then run twice; setup on a
 *             free port works and cleans up again.
 *   deferred  a joiner tears the session down from inside an event (the
 *             game does this when the host picks a level it lacks); the pump
 *             must finish safely and leave everything released.
 *   limits    ENet takes no packet over NETWORK_MAX_PACKET and buffers a
 *             bounded amount per peer: a peer that sends an oversized
 *             reliable packet (its own limit raised) never gets it through,
 *             while its normal packets on another channel still arrive;
 *             this machine refuses to send one.
 *   authority CONNECT and NAT_PUNCH_THROUGH_LIST records make this machine
 *             contact an address they name: from a peer that is not the
 *             host they are ignored (no datagram reaches the named port);
 *             the same punch list from the host is still followed.
 *   election  X hosts, Y joins, Z joins last (ids 1, 2, 3). Z tells Y its
 *             id is 0, 2, 9 and 1 (MY_ID); Y refuses each. When X leaves,
 *             Y (the lowest id left) becomes host and Z takes Y for it.
 *   punch ids X hosts; B joins and leaves (id 2 is free again); C and Z
 *             join (3, 4). Z then tells the next joiner, Y, that its id
 *             is 2, in the MY_ID it sends when it connects. Y knows Z is
 *             4 from the host's punch list and keeps it: when X leaves, Y
 *             takes C (3) for the host, as C does itself.
 *   rogue     X hosts, B and Z join (2, 3). R, a plain ENet endpoint at an
 *             address the host never listed, connects to Y before Y joins
 *             and tells it, again and again, that its id is 2. Y joins
 *             (4): it must keep the real B as 2, never list R, and when X
 *             leaves take B for the host, as B and Z do.
 *   rejoin    X hosts, B and C join; B's process dies without a word and
 *             at once D starts on B's port and joins. X and C drop the
 *             stale B when D connects from its address, instead of keeping
 *             it until ENet times it out (X and C give their connections a
 *             25-30 s timeout first): D is in the game with both within
 *             10 s, and both have seen B leave.
 *   loss      network_session_loss: a socket that keeps failing reports
 *             SOCKET; a joiner whose host vanishes without a word (the
 *             process dies) reports ALL_PEERS once ENet times it out; a host
 *             whose joiner vanishes keeps hosting and reports nothing.
 *
 * This is the transport smoke test; it says nothing about gameplay.
 */

#include <errno.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include "net/net.h"
#include "net/net_enet_2.h"
#include "net/p2p_wire.h"

/* ---- glue the backend needs from the engine ---- */

static bool verbose = false;

/* The roles' UDP ports: below Linux's ephemeral range (32768-60999 by
 * default), from which the kernel hands any socket bound to port 0 a port
 * at random, and above Mandarine's gdb stub (24689). */
constexpr int PORTS_START = 28000;
constexpr int PORTS_END = 32768;

void DebugPrintf( const char * format, ... )
{
	if( !verbose ) return;
	va_list args;
	va_start( args, format );
	vfprintf( stderr, format, args );
	va_end( args );
}

void DebugPrintf_( const char * format, ... )
{
	if( !verbose ) return;
	va_list args;
	va_start( args, format );
	vfprintf( stderr, format, args );
	va_end( args );
}

bool copy_string( char * dst, size_t size, const char * src )
{
	size_t len = strlen( src );
	size_t n;
	if( size == 0 )
		return false;
	n = ( len < size ) ? len : size - 1;
	memcpy( dst, src, n );
	dst[n] = 0;
	return n == len;
}

/* ---- the game side: record what the backend reports ---- */

struct Seen {
	char name[16];
	bool ch1;
	bool ch2;
	bool after;
	int seq_count;		// "seq <name> <n>" packets received
	bool seq_in_order;	// each one was the next number
};

static const char * role = "?";
static Seen seen[8];
static int nseen = 0;
static int joins_self = 0;		// NETWORK_JOIN with NULL
static int host_self = 0;		// NETWORK_HOST with NULL
static char host_name[16] = "";	// NETWORK_HOST with a player
static int lefts = 0;
static bool cleanup_in_event = false;
static bool cleaned_in_event = false;
static int big_seen = 0;			// packets over NETWORK_MAX_PACKET handed to the game

static Seen * find_seen( const char * name )
{
	for( int i = 0; i < nseen; i++ )
		if( !strcmp( seen[i].name, name ) )
			return &seen[i];
	if( nseen == 8 ) return nullptr;
	memset( &seen[nseen], 0, sizeof( Seen ) );
	copy_string( seen[nseen].name, sizeof( seen[nseen].name ), name );
	return &seen[nseen++];
}

void network_event( network_event_type_t type, void * data )
{
	network_player_t * player = (network_player_t *) data;
	switch( type )
	{
	case NETWORK_JOIN:
		if( player == nullptr )
		{
			joins_self++;
			if( cleanup_in_event && !cleaned_in_event )
			{
				cleaned_in_event = true;
				network_cleanup();		// the game ending the session from an event
			}
		}
		break;
	case NETWORK_LEFT:
		lefts++;
		break;
	case NETWORK_HOST:
		if( player == nullptr ) host_self++;
		else copy_string( host_name, sizeof( host_name ), player->name );
		break;
	case NETWORK_NAME:
		break;
	case NETWORK_DATA:
		{
			network_packet_t * packet = (network_packet_t *) data;
			if( packet->size > (int) NETWORK_MAX_PACKET ) big_seen++;
			char text[64];
			int n = packet->size < 63 ? packet->size : 63;
			memcpy( text, packet->data, n );
			text[n] = 0;
			// "<tag> <name>": tag 1 / 2 / after; "seq <name> <n>"
			char tag[16], name[16];
			int number = 0;
			int fields = sscanf( text, "%15s %15s %d", tag, name, &number );
			if( fields >= 2 )
			{
				Seen * s = find_seen( name );
				if( s )
				{
					if( !strcmp( tag, "ch1" ) ) s->ch1 = true;
					if( !strcmp( tag, "ch2" ) ) s->ch2 = true;
					if( !strcmp( tag, "after" ) ) s->after = true;
					if( !strcmp( tag, "seq" ) && fields == 3 )
					{
						if( s->seq_count == 0 ) s->seq_in_order = true;
						if( number != s->seq_count + 1 ) s->seq_in_order = false;
						s->seq_count = number;
					}
				}
			}
		}
		break;
	}
}

/* ---- helpers ---- */

static double now_s( void )
{
	struct timespec ts;
	clock_gettime( CLOCK_MONOTONIC, &ts );
	return ts.tv_sec + ts.tv_nsec / 1e9;
}

static void pump_for( double seconds )
{
	double end = now_s() + seconds;
	while( now_s() < end )
	{
		network_pump();
		usleep( 1000 );
	}
}

static int count_players( void )
{
	int n = 0;
	for( network_player_t * p = network_players.first; p; p = p->next ) n++;
	return n;
}

static bool listed_once( const char * name )
{
	int n = 0;
	for( network_player_t * p = network_players.first; p; p = p->next )
		if( !strcmp( p->name, name ) ) n++;
	return n == 1;
}

static void say( const char * tag, network_flags_t flags, int channel )
{
	char text[32];
	snprintf( text, sizeof( text ), "%s %s", tag, role );
	network_broadcast( text, (int) strlen( text ), flags, channel );
}

static int fail( const char * what )
{
	printf( "%s: FAIL %s\n", role, what );
	fflush( stdout );
	return 1;
}

/* exchange ch1 (reliable) and ch2 (sequenced) packets until every other
 * name in `others` was seen on both channels, then for one more second: ch2
 * may be dropped, and a process that stopped saying as soon as it had the
 * others' would leave a slower one with nothing left to receive */
static bool exchange( const char * const * others, int count, double timeout )
{
	double end = now_s() + timeout;
	double next_say = 0;
	double linger_end = -1;
	while( now_s() < end || linger_end >= 0 )
	{
		if( now_s() >= next_say )
		{
			say( "ch1", NETWORK_RELIABLE, 1 );
			say( "ch2", NETWORK_SEQUENCED, 2 );
			next_say = now_s() + 0.1;
		}
		network_pump();
		bool all = true;
		for( int i = 0; i < count; i++ )
		{
			Seen * s = find_seen( others[i] );
			if( !s || !s->ch1 || !s->ch2 ) all = false;
		}
		if( all && linger_end < 0 )
			linger_end = now_s() + 1.0;
		if( linger_end >= 0 && now_s() >= linger_end )
			return true;
		usleep( 1000 );
	}
	return false;
}

/* ---- roles ---- */

static int role_mesh( char which, int base )
{
	role = which == 'A' ? "A" : which == 'B' ? "B" : "C";
	int port = base + ( which - 'A' );

	if( network_setup( (char *) role, port ) != NETWORK_OK )
		return fail( "setup" );

	if( which == 'A' )
		network_host();
	else
	{
		if( which == 'C' )
			usleep( 700 * 1000 );	// B is in first
		if( network_join( (char *) "127.0.0.1", base ) != 1 )
			return fail( "join did not start" );
	}

	// wait for the full mesh
	double end = now_s() + 10;
	while( now_s() < end && !( network_state == NETWORK_CONNECTED && count_players() == 2 ) )
	{
		network_pump();
		usleep( 1000 );
	}
	if( count_players() != 2 )
		return fail( "mesh: did not list two players" );
	const char * others_all[3][2] = { { "B", "C" }, { "A", "C" }, { "A", "B" } };
	const char * const * others = others_all[ which - 'A' ];
	if( !listed_once( others[0] ) || !listed_once( others[1] ) )
		return fail( "mesh: a player listed twice or not at all" );
	if( which != 'A' && joins_self != 1 )
		return fail( "mesh: NETWORK_JOIN(NULL) count" );
	if( !exchange( others, 2, 10 ) )
		return fail( "mesh: data from both others on channels 1 and 2" );
	printf( "%s: mesh ok (players %s,%s; ch1+ch2 from both)\n", role, others[0], others[1] );
	fflush( stdout );

	if( which == 'A' )
	{
		pump_for( 1.0 );		// let the others finish their exchange
		network_cleanup();		// the host leaves
		network_cleanup();		// and cleanup repeats safely
		printf( "A: left\n" );
		return 0;
	}

	// survivors: A leaves, B (lowest id) becomes host
	end = now_s() + 10;
	while( now_s() < end && lefts == 0 )
	{
		network_pump();
		usleep( 1000 );
	}
	pump_for( 0.5 );
	if( lefts != 1 )
		return fail( "migration: A's departure" );
	if( which == 'B' && host_self != 1 )
		return fail( "migration: B did not become host" );
	if( which == 'C' && strcmp( host_name, "B" ) )
		return fail( "migration: C does not see B as host" );

	// and the survivors still talk. Each says "after" at once and keeps saying
	// it until it has the other's, then for one more second: a survivor that
	// already had the other's before its first pass, or stopped saying as soon
	// as it had it, could leave without its own ever having been sent, and the
	// other would wait for it in vain.
	const char * other = which == 'B' ? "C" : "B";
	end = now_s() + 5;
	double next_say = 0;
	double linger_end = -1;
	Seen * s = find_seen( other );
	while( now_s() < end )
	{
		if( now_s() >= next_say ) { say( "after", NETWORK_RELIABLE, 1 ); next_say = now_s() + 0.1; }
		if( s->after && linger_end < 0 )
			linger_end = now_s() + 1.0;
		if( linger_end >= 0 && now_s() >= linger_end )
			break;
		network_pump();
		usleep( 1000 );
	}
	if( !s->after )
		return fail( "migration: no data between survivors" );
	printf( "%s: migration ok (host is %s; data with %s after)\n", role, which == 'B' ? "me" : host_name, other );
	network_cleanup();
	return 0;
}

static int role_bind( int base )
{
	role = "D";
	int busy = socket( AF_INET, SOCK_DGRAM, 0 );
	struct sockaddr_in sin;
	memset( &sin, 0, sizeof( sin ) );
	sin.sin_family = AF_INET;
	sin.sin_port = htons( (uint16_t) base );
	sin.sin_addr.s_addr = htonl( INADDR_ANY );
	if( busy < 0 || bind( busy, (struct sockaddr *) &sin, sizeof( sin ) ) != 0 )
		return fail( "bind: could not occupy the port" );

	if( network_setup( (char *) "D", base ) != NETWORK_ERROR_BIND )
		return fail( "bind: setup on a busy port did not report NETWORK_ERROR_BIND" );
	char ip[32];
	if( network_local_address( ip, sizeof( ip ), nullptr ) )
		return fail( "bind: an address after a failed setup" );
	network_cleanup();
	network_cleanup();
	if( network_setup( (char *) "D", base + 1 ) != NETWORK_OK )
		return fail( "bind: setup on a free port after the failure" );
	int port = 0;
	if( !network_local_address( ip, sizeof( ip ), &port ) || port != base + 1 )
		return fail( "bind: bound port not reported" );
	network_cleanup();
	if( network_local_address( ip, sizeof( ip ), &port ) )
		return fail( "bind: an address after cleanup" );
	close( busy );
	printf( "D: bind ok (busy port refused, retry on %d, cleanup repeatable)\n", base + 1 );
	return 0;
}

static int role_deferred( char which, int base )
{
	role = which == 'F' ? "F" : "G";
	int port = base + ( which == 'F' ? 0 : 1 );
	if( network_setup( (char *) role, port ) != NETWORK_OK )
		return fail( "deferred: setup" );
	if( which == 'F' )
	{
		network_host();
		pump_for( 4.0 );
		network_cleanup();
		printf( "F: done\n" );
		return 0;
	}
	usleep( 300 * 1000 );
	cleanup_in_event = true;
	if( network_join( (char *) "127.0.0.1", base ) != 1 )
		return fail( "deferred: join did not start" );
	double end = now_s() + 5;
	while( now_s() < end && !cleaned_in_event )
	{
		network_pump();
		usleep( 1000 );
	}
	if( !cleaned_in_event )
		return fail( "deferred: never joined" );
	network_pump();		// a pump after the deferred cleanup is harmless
	char ip[32];
	if( network_state != NETWORK_DISCONNECTED || network_local_address( ip, sizeof( ip ), nullptr ) )
		return fail( "deferred: session still up after cleanup from an event" );
	printf( "G: deferred ok (cleanup from inside an event finished after the pump)\n" );
	return 0;
}

static int role_loss( char which, int base )
{
	char name[2] = { which, 0 };
	role = which == 'S' ? "S" : which == 'H' ? "H" : which == 'J' ? "J" : which == 'K' ? "K" : "L";
	(void) name;

	if( which == 'S' )
	{
		// the socket goes away under a live session
		if( network_setup( (char *) "S", base ) != NETWORK_OK )
			return fail( "loss: setup" );
		network_host();
		pump_for( 0.2 );
		if( network_session_loss() != NETWORK_LOSS_NONE )
			return fail( "loss: reported before anything failed" );
		close( enet_host->socket );
		pump_for( 1.0 );
		if( network_session_loss() != NETWORK_LOSS_SOCKET )
			return fail( "loss: failing socket not reported" );
		network_cleanup();
		printf( "S: loss ok (a failing socket reports NETWORK_LOSS_SOCKET)\n" );
		return 0;
	}

	// pairs: H hosts, J joins and H dies; K hosts, L joins and L dies
	bool hosting = which == 'H' || which == 'K';
	int port = base + ( which == 'H' ? 1 : which == 'J' ? 2 : which == 'K' ? 3 : 4 );
	int host_port = which == 'J' ? base + 1 : base + 3;
	if( network_setup( (char *) role, port ) != NETWORK_OK )
		return fail( "loss: setup" );
	if( hosting )
		network_host();
	else
	{
		usleep( 300 * 1000 );
		if( network_join( (char *) "127.0.0.1", host_port ) != 1 )
			return fail( "loss: join did not start" );
	}
	double end = now_s() + 10;
	while( now_s() < end && !( network_state == NETWORK_CONNECTED && count_players() == 1 ) )
	{
		network_pump();
		usleep( 1000 );
	}
	if( count_players() != 1 )
		return fail( "loss: pair did not connect" );
	pump_for( 1.0 );

	if( which == 'H' || which == 'L' )
		_exit( 0 );		// vanish: no disconnect sent

	end = now_s() + 45;
	while( now_s() < end && lefts == 0 )
	{
		network_pump();
		usleep( 1000 );
	}
	pump_for( 0.5 );
	if( lefts != 1 )
		return fail( "loss: the vanished peer never timed out" );
	if( which == 'J' && network_session_loss() != NETWORK_LOSS_ALL_PEERS )
		return fail( "loss: a joiner left alone by a timeout did not report ALL_PEERS" );
	if( which == 'K' && ( network_session_loss() != NETWORK_LOSS_NONE || !network_active() ) )
		return fail( "loss: a host whose joiner timed out stopped hosting" );
	printf( "%s: loss ok (%s)\n", role, which == 'J' ? "joiner alone after a timeout reports NETWORK_LOSS_ALL_PEERS"
		: "host whose joiner timed out keeps hosting, no loss" );
	network_cleanup();
	return 0;
}

/* A joiner busy outside its main loop (a level load) for 10 s while the host
 * keeps sending reliable data. P hosts, Q joins and goes silent: the host's
 * ENet drops Q after about 5-7 s (what a slow 3DS level load did to a late
 * joiner). U hosts, V joins and calls network_keepalive every 20 ms while
 * busy: nobody is dropped, and the reliable data held meanwhile is handed
 * over in order when V pumps again. */
static int role_busy( char which, int base )
{
	role = which == 'P' ? "P" : which == 'Q' ? "Q" : which == 'U' ? "U" : "V";
	bool hosting = which == 'P' || which == 'U';
	bool keepalive = which == 'U' || which == 'V';
	int host_port = keepalive ? base + 2 : base;
	int port = hosting ? host_port : host_port + 1;
	if( network_setup( (char *) role, port ) != NETWORK_OK )
		return fail( "busy: setup" );
	if( hosting )
		network_host();
	else
	{
		usleep( 300 * 1000 );
		if( network_join( (char *) "127.0.0.1", host_port ) != 1 )
			return fail( "busy: join did not start" );
	}
	double end = now_s() + 10;
	while( now_s() < end && !( network_state == NETWORK_CONNECTED && count_players() == 1 ) )
	{
		network_pump();
		usleep( 1000 );
	}
	if( count_players() != 1 )
		return fail( "busy: pair did not connect" );
	double connected = now_s();

	if( hosting )
	{
		// send numbered reliable data for 15 s; note when the joiner is dropped
		char text[32];
		int n = 0;
		double left_at = -1, next = 0;
		end = connected + 15;
		while( now_s() < end )
		{
			if( now_s() >= next )
			{
				snprintf( text, sizeof( text ), "seq %s %d", role, ++n );
				network_broadcast( text, (int) strlen( text ), NETWORK_RELIABLE, 1 );
				next = now_s() + 0.05;
			}
			network_pump();
			if( lefts && left_at < 0 )
				left_at = now_s() - connected;
			usleep( 1000 );
		}
		network_cleanup();
		if( which == 'P' )
		{
			if( left_at < 3.0 || left_at > 10.5 )
			{
				printf( "P: joiner dropped at %.1f s\n", left_at );
				return fail( "busy: a silent joiner was not dropped while silent" );
			}
			printf( "P: busy ok (a joiner silent for 10 s was dropped after %.1f s)\n", left_at - 0.5 );
		}
		else
		{
			// (V leaves itself at about 14.5 s)
			if( left_at >= 0 && left_at < 14.0 )
			{
				printf( "U: joiner dropped at %.1f s\n", left_at );
				return fail( "busy: a joiner kept alive was dropped" );
			}
			printf( "U: busy ok (the joiner kept alive was never dropped)\n" );
		}
		return 0;
	}

	// joiner: 0.5 s of play, 10 s busy, then play again
	pump_for( 0.5 );
	end = now_s() + 10;
	while( now_s() < end )
	{
		if( keepalive )
			network_keepalive();
		usleep( 20 * 1000 );
	}
	// what V had before the busy time; the rest was held (keepalive) or comes after
	int before = find_seen( "U" ) ? find_seen( "U" )->seq_count : 0;
	pump_for( 4.0 );
	if( which == 'Q' )
	{
		_exit( 0 );		// what happens to it now is the host's side of the story
	}
	Seen * s = find_seen( "U" );
	if( lefts != 0 || count_players() != 1 )
		return fail( "busy: the joiner kept alive lost the host" );
	// Every packet numbered 1..seq_count arrived, each once and in order
	// (seq_in_order), and the 10 s busy time's own share (U sends at most 20
	// a second, fewer when the machine is loaded: no fixed total) is there.
	if( !s || !s->seq_in_order || s->seq_count - before < 50 )
	{
		printf( "V: %d reliable packets, %d after the busy time began, in order %d\n",
			s ? s->seq_count : 0, s ? s->seq_count - before : 0, s ? (int) s->seq_in_order : 0 );
		return fail( "busy: reliable data held during the busy time was lost or reordered" );
	}
	printf( "V: busy ok (%d reliable packets in order, %d of them from the 10 s of keepalive on)\n",
		s->seq_count, s->seq_count - before );
	network_cleanup();
	return 0;
}

/* ---- limits: O hosts, R joins and misbehaves ---- */
static network_player_t * player_named( const char * name )
{
	for( network_player_t * p = network_players.first; p; p = p->next )
		if( !strcmp( p->name, name ) )
			return p;
	return nullptr;
}

static int pair_up( bool hosting, int port, int host_port )
{
	if( network_setup( (char *) role, port ) != NETWORK_OK )
		return fail( "setup" );
	if( hosting )
		network_host();
	else
	{
		usleep( 300 * 1000 );
		if( network_join( (char *) "127.0.0.1", host_port ) != 1 )
			return fail( "join did not start" );
	}
	double end = now_s() + 10;
	while( now_s() < end && !( network_state == NETWORK_CONNECTED && count_players() >= 1 ) )
	{
		network_pump();
		usleep( 1000 );
	}
	if( count_players() < 1 )
		return fail( "pair did not connect" );
	return 0;
}

static int role_limits( char which, int base )
{
	role = which == 'O' ? "O" : "R";
	bool hosting = which == 'O';
	if( pair_up( hosting, hosting ? base : base + 1, base ) )
		return 1;
	if( enet_host->maximumPacketSize != NETWORK_MAX_PACKET || enet_host->maximumWaitingData > 64 * 1024 )
		return fail( "limits: the ENet host keeps ENet's default limits" );

	static char big[ 4 * NETWORK_MAX_PACKET ];
	memset( big, 'x', sizeof( big ) );
	memcpy( big, "big R", 5 );
	if( which == 'R' )
	{
		// a peer without the limit sends one oversized reliable packet on
		// channel 1, then normal traffic on channel 2
		enet_host->maximumPacketSize = 32 * 1024 * 1024;
		pump_for( 0.5 );
		network_broadcast( big, (int) sizeof( big ), NETWORK_RELIABLE, 1 );
		double end = now_s() + 3, next = 0;
		while( now_s() < end )
		{
			if( now_s() >= next ) { say( "ch2", NETWORK_SEQUENCED, 2 ); next = now_s() + 0.1; }
			network_pump();
			usleep( 1000 );
		}
		pump_for( 1.0 );
		printf( "R: limits ok (sent an oversized packet and normal traffic)\n" );
		_exit( 0 );
	}

	// O: never hands the oversized packet over, still gets channel 2, refuses to send big
	network_broadcast( big, (int) sizeof( big ), NETWORK_RELIABLE, 1 );
	double end = now_s() + 4;
	while( now_s() < end )
	{
		network_pump();
		usleep( 1000 );
	}
	Seen * r = find_seen( "R" );
	if( big_seen )
		return fail( "limits: an oversized packet reached the game" );
	if( !r || !r->ch2 )
		return fail( "limits: the misbehaving peer's normal packets stopped arriving" );
	printf( "O: limits ok (packet cap %u, waiting cap %u per peer; oversized packet refused both ways)\n",
		(unsigned) enet_host->maximumPacketSize, (unsigned) enet_host->maximumWaitingData );
	network_cleanup();
	return 0;
}

/* ---- authority: X hosts, Y and Z join; Z (not the host) tries host-only records on Y ---- */
static int listen_udp( int port )
{
	int fd = socket( AF_INET, SOCK_DGRAM, 0 );
	struct sockaddr_in sin;
	memset( &sin, 0, sizeof( sin ) );
	sin.sin_family = AF_INET;
	sin.sin_addr.s_addr = htonl( INADDR_LOOPBACK );
	sin.sin_port = htons( (uint16_t) port );
	if( fd < 0 || bind( fd, (struct sockaddr *) &sin, sizeof( sin ) ) != 0 )
		return -1;
	struct timeval tv = { 0, 1000 };
	setsockopt( fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof( tv ) );
	return fd;
}

static int count_datagrams( int fd, double seconds )
{
	int n = 0;
	char buf[ 64 ];
	double end = now_s() + seconds;
	while( now_s() < end )
	{
		network_pump();
		if( recv( fd, buf, sizeof( buf ), 0 ) >= 0 ) n++;
	}
	return n;
}

static void send_record( const char * to, const void * record, size_t size )
{
	network_player_t * p = player_named( to );
	if( p && p->data )
	{
		ENetPacket * packet = enet_packet_create( record, size, ENET_PACKET_FLAG_RELIABLE );
		if( enet_peer_send( (ENetPeer *) p->data, 0, packet ) != 0 )
			enet_packet_destroy( packet );
		enet_host_flush( enet_host );
	}
}

static int role_authority( char which, int base )
{
	role = which == 'X' ? "X" : which == 'Y' ? "Y" : "Z";
	int port = base + ( which - 'X' );
	int target = base + 3;		// Y's listener: the address the records name
	if( which == 'Z' )
		usleep( 700 * 1000 );	// Y is in first
	if( network_setup( (char *) role, port ) != NETWORK_OK )
		return fail( "authority: setup" );
	if( which == 'X' )
		network_host();
	else if( network_join( (char *) "127.0.0.1", base ) != 1 )
		return fail( "authority: join did not start" );
	double end = now_s() + 10;
	while( now_s() < end && !( network_state == NETWORK_CONNECTED && count_players() == 2 ) )
	{
		network_pump();
		usleep( 1000 );
	}
	if( count_players() != 2 )
		return fail( "authority: mesh did not form" );
	pump_for( 1.0 );

	p2p_punch_packet_t punch = {};
	punch.type = NAT_PUNCH_THROUGH_LIST;
	punch.address.host = htonl( INADDR_LOOPBACK );
	punch.address.port = (uint16_t) target;
	punch.connect_port = (uint16_t) target;
	p2p_connect_packet_t connect = {};
	connect.type = CONNECT;
	connect.id = 9;
	connect.address.host = htonl( INADDR_LOOPBACK );
	connect.address.port = (uint16_t) target;

	if( which == 'Z' )
	{
		// not the host: tell Y to connect to, and punch at, Y's own listener
		send_record( "Y", &connect, sizeof( connect ) );
		send_record( "Y", &punch, sizeof( punch ) );
		pump_for( 6.0 );
		printf( "Z: authority ok (sent CONNECT and a punch list as a non-host)\n" );
		_exit( 0 );
	}
	if( which == 'X' )
	{
		// the host: after Z's attempt, a real punch list to Y
		pump_for( 3.0 );
		send_record( "Y", &punch, sizeof( punch ) );
		pump_for( 4.0 );
		printf( "X: authority ok\n" );
		_exit( 0 );
	}

	// Y: nothing reaches the listener while only Z speaks; the host's list does
	int fd = listen_udp( target );
	if( fd < 0 )
		return fail( "authority: listener" );
	int from_z = count_datagrams( fd, 2.5 );
	int from_x = count_datagrams( fd, 3.0 );
	close( fd );
	if( from_z != 0 )
	{
		printf( "Y: %d datagrams after the non-host's records\n", from_z );
		return fail( "authority: a non-host made this machine contact an address" );
	}
	if( from_x == 0 )
		return fail( "authority: the host's punch list was not followed (control)" );
	printf( "Y: authority ok (non-host CONNECT/punch ignored: 0 datagrams; host punch list: %d)\n", from_x );
	network_cleanup();
	return 0;
}

/* After the host has left, each survivor checks, then says "after" until it
 * has every other survivor's and for one second more, so that none leaves
 * (a departure the others would count) before all have checked. */
static bool all_checked( const char * const * others, int count )
{
	double end = now_s() + 8, next_say = 0, linger = -1;
	while( now_s() < end )
	{
		if( now_s() >= next_say ) { say( "after", NETWORK_RELIABLE, 1 ); next_say = now_s() + 0.1; }
		bool all = true;
		for( int i = 0; i < count; i++ )
		{
			Seen * s = find_seen( others[i] );
			if( !s || !s->after ) all = false;
		}
		if( all && linger < 0 )
			linger = now_s() + 1.0;
		if( linger >= 0 && now_s() >= linger )
			return true;
		network_pump();
		usleep( 1000 );
	}
	return false;
}

/* ---- election: X hosts, Y joins, Z joins last; Z announces false ids to Y, then X leaves ---- */
static int role_election( char which, int base )
{
	role = which == 'X' ? "X" : which == 'Y' ? "Y" : "Z";
	int port = base + ( which - 'X' );
	if( which == 'Z' )
		usleep( 700 * 1000 );	// Y is in first: Y gets id 2, Z id 3
	if( network_setup( (char *) role, port ) != NETWORK_OK )
		return fail( "election: setup" );
	if( which == 'X' )
		network_host();
	else if( network_join( (char *) "127.0.0.1", base ) != 1 )
		return fail( "election: join did not start" );
	double end = now_s() + 10;
	while( now_s() < end && !( network_state == NETWORK_CONNECTED && count_players() == 2 ) )
	{
		network_pump();
		usleep( 1000 );
	}
	if( count_players() != 2 )
		return fail( "election: mesh did not form" );
	pump_for( 1.0 );

	if( which == 'X' )
	{
		pump_for( 3.0 );		// Z's claims reach Y first
		network_cleanup();		// the host leaves
		printf( "X: election ok (left)\n" );
		return 0;
	}
	if( which == 'Z' )
	{
		// ids that contradict what Y knows: none (0), Y's own (2), another
		// than the 3 the host gave Y for Z (9), and last the first host's
		// (1), which would make Z the lowest id left once X has gone
		static const uint8_t claims[] = { 0, 2, 9, 1 };
		for( uint8_t id : claims )
		{
			p2p_id_packet_t record = {};
			record.type = MY_ID;
			record.id = id;
			send_record( "Y", &record, sizeof( record ) );
		}
	}
	end = now_s() + 12;
	while( now_s() < end && lefts == 0 )
	{
		network_pump();
		usleep( 1000 );
	}
	pump_for( 0.5 );
	bool left_ok = lefts == 1;
	bool ok = which == 'Y' ? host_self == 1 : !host_self && !strcmp( host_name, "Y" );
	if( !ok )
		printf( "%s: takes %s for the host\n", role, host_self ? "itself" : host_name[0] ? host_name : "nobody" );
	static const char * const y_others[] = { "Z" }, * const z_others[] = { "Y" };
	if( !all_checked( which == 'Y' ? y_others : z_others, 1 ) )
		return fail( "election: the other survivor did not check" );
	if( !left_ok )
		return fail( "election: X's departure" );
	if( !ok )
		return fail( which == 'Y' ? "election: Y did not become host" : "election: Z does not take Y for the host" );
	printf( which == 'Y' ? "Y: election ok (Z's MY_ID 0, 2, 9, 1 refused; Y became host)\n" : "Z: election ok (takes Y for the host)\n" );
	network_cleanup();
	return 0;
}

/* ---- punch ids: X hosts, B joins and leaves, C and Z join, Z lies to the next joiner Y ---- */
extern unsigned char my_id;		// net_enet_2.cpp: this machine's id (peer_id_t)

static int role_punch_ids( char which, int base )
{
	role = which == 'X' ? "X" : which == 'B' ? "B" : which == 'C' ? "C" : which == 'Z' ? "Z" : "Y";
	int port = base + ( which == 'X' ? 0 : which == 'B' ? 1 : which == 'C' ? 2 : which == 'Z' ? 3 : 4 );
	double start = now_s();
	// joins one after another (started 0.2 s apart): B, then C at 2.5 s, Z at 4.5 s, Y at 8 s
	if( which == 'C' ) usleep( 2100 * 1000 );
	if( which == 'Z' ) usleep( 3900 * 1000 );
	if( which == 'Y' ) usleep( 7200 * 1000 );
	if( network_setup( (char *) role, port ) != NETWORK_OK )
		return fail( "punch ids: setup" );
	if( which == 'X' )
		network_host();
	else if( network_join( (char *) "127.0.0.1", base ) != 1 )
		return fail( "punch ids: join did not start" );
	int want = which == 'B' || which == 'C' ? 1 : which == 'Z' ? 2 : 3;
	double end = now_s() + 10;
	while( which != 'X' && now_s() < end && !( network_state == NETWORK_CONNECTED && count_players() >= want ) )
	{
		network_pump();
		usleep( 1000 );
	}
	if( which != 'X' && count_players() < want )
		return fail( "punch ids: did not join" );
	if( which == 'B' )
	{
		pump_for( 0.5 );
		network_cleanup();		// id 2 is free again
		printf( "B: punch ids ok (joined and left)\n" );
		return 0;
	}
	if( which == 'Z' )
		my_id = 2;				// what Z now tells a player that joins: a lower id than C's 3
	if( which == 'X' )
	{
		while( now_s() < start + 15.0 )
		{
			network_pump();
			usleep( 1000 );
		}
		network_cleanup();		// the host leaves
		printf( "X: punch ids ok (left)\n" );
		return 0;
	}
	end = start + 25.0;
	while( now_s() < end && lefts == 0 )
	{
		network_pump();
		usleep( 1000 );
	}
	pump_for( 0.5 );
	bool left_ok = lefts == 1;
	bool ok = which == 'Y' ? !host_self && !strcmp( host_name, "C" ) : which == 'C' ? host_self == 1 : true;
	if( !ok )
		printf( "%s: takes %s for the host\n", role, host_self ? "itself" : host_name[0] ? host_name : "nobody" );
	static const char * const c_others[] = { "Z", "Y" }, * const z_others[] = { "C", "Y" }, * const y_others[] = { "C", "Z" };
	if( !all_checked( which == 'C' ? c_others : which == 'Z' ? z_others : y_others, 2 ) )
		return fail( "punch ids: the other survivors did not check" );
	if( !left_ok )
		return fail( "punch ids: X's departure" );
	if( !ok )
		return fail( which == 'Y' ? "punch ids: Y does not take C for the host" : "punch ids: C did not become host" );
	printf( "%s: punch ids ok (%s)\n", role, which == 'Y' ? "Z's MY_ID 2 refused, Z kept as 4; takes C for the host"
		: which == 'C' ? "became host" : "the liar" );
	network_cleanup();
	return 0;
}

/* ---- rogue: X hosts, B and Z join, R (not a player) claims B's id to the joiner Y ---- */
static int rogue_endpoint( int base )
{
	role = "R";
	double start = now_s();
	ENetAddress me;
	me.host = ENET_HOST_ANY;
	me.port = (enet_uint16)( base + 4 );
	ENetHost * h = enet_host_create( &me, 2, 50, 0, 0 );
	if( h == nullptr )
		return fail( "rogue: setup" );
	usleep( 2600 * 1000 );			// at 3.4 s: Y listens from 3.1 s and joins at 4 s
	ENetAddress victim;
	enet_address_set_host( &victim, "127.0.0.1" );
	victim.port = (enet_uint16)( base + 3 );
	ENetPeer * peer = enet_host_connect( h, &victim, 50, 0 );
	bool connected = false;
	double next = 0;
	while( now_s() < start + 14.0 )
	{
		ENetEvent event;
		while( enet_host_service( h, &event, 0 ) > 0 )
		{
			if( event.type == ENET_EVENT_TYPE_CONNECT ) connected = true;
			if( event.type == ENET_EVENT_TYPE_RECEIVE ) enet_packet_destroy( event.packet );
		}
		if( connected && now_s() >= next )
		{
			// what a player would send on connecting, with B's id, every 0.1 s
			p2p_id_packet_t id = {};
			id.type = MY_ID;
			id.id = 2;
			p2p_number_packet_t port = {};
			port.type = CONNECT_PORT;
			port.number = (uint32_t)( base + 4 );
			p2p_name_packet_t name = {};
			name.type = NAME;
			copy_string( name.name, sizeof( name.name ), "R" );
			const void * records[] = { &id, &port, &name };
			const size_t sizes[] = { sizeof( id ), sizeof( port ), sizeof( name ) };
			for( int k = 0; k < 3; k++ )
			{
				ENetPacket * packet = enet_packet_create( records[k], sizes[k], ENET_PACKET_FLAG_RELIABLE );
				if( enet_peer_send( peer, 0, packet ) != 0 )
					enet_packet_destroy( packet );
			}
			enet_host_flush( h );
			next = now_s() + 0.1;
		}
		usleep( 1000 );
	}
	enet_host_destroy( h );
	printf( "R: rogue ok (%s)\n", connected ? "connected to Y and claimed id 2" : "never connected" );
	return connected ? 0 : fail( "rogue: never connected to Y" );
}

static int role_rogue( char which, int base )
{
	if( which == 'R' )
		return rogue_endpoint( base );
	role = which == 'X' ? "X" : which == 'B' ? "B" : which == 'Z' ? "Z" : "Y";
	int port = base + ( which == 'X' ? 0 : which == 'B' ? 1 : which == 'Z' ? 2 : 3 );
	double start = now_s();
	if( which == 'Z' ) usleep( 800 * 1000 );		// B is in first: B gets id 2, Z id 3
	if( which == 'Y' ) usleep( 1900 * 1000 );		// listening from 2.5 s
	if( network_setup( (char *) role, port ) != NETWORK_OK )
		return fail( "rogue: setup" );
	if( which == 'X' )
		network_host();
	else
	{
		if( which == 'Y' )
		{
			while( now_s() < start + 3.4 )			// R connects meanwhile, at 3.2 s
			{
				network_pump();
				usleep( 1000 );
			}
		}
		if( network_join( (char *) "127.0.0.1", base ) != 1 )
			return fail( "rogue: join did not start" );
	}
	int want = which == 'B' ? 1 : 2;
	double end = now_s() + 10;
	while( which != 'X' && now_s() < end && !( network_state == NETWORK_CONNECTED && count_players() >= want ) )
	{
		network_pump();
		usleep( 1000 );
	}
	if( which != 'X' && count_players() < want )
		return fail( "rogue: did not join" );
	if( which == 'X' )
	{
		while( now_s() < start + 10.0 )
		{
			network_pump();
			usleep( 1000 );
		}
		network_cleanup();		// the host leaves
		printf( "X: rogue ok (left)\n" );
		return 0;
	}
	end = start + 20.0;
	while( now_s() < end && lefts == 0 )
	{
		network_pump();
		usleep( 1000 );
	}
	pump_for( 0.5 );
	bool left_ok = lefts == 1;
	bool ok;
	if( which == 'Y' )
	{
		ok = player_named( "B" ) != nullptr && player_named( "R" ) == nullptr && !host_self && !strcmp( host_name, "B" );
		if( !ok )
			printf( "Y: lists B %d, lists R %d, takes %s for the host\n", player_named( "B" ) != nullptr,
				player_named( "R" ) != nullptr, host_self ? "itself" : host_name[0] ? host_name : "nobody" );
	}
	else
		ok = which == 'B' ? host_self == 1 : !host_self && !strcmp( host_name, "B" );
	static const char * const b_others[] = { "Z", "Y" }, * const z_others[] = { "B", "Y" }, * const y_others[] = { "B", "Z" };
	if( !all_checked( which == 'B' ? b_others : which == 'Z' ? z_others : y_others, 2 ) )
		return fail( "rogue: the other survivors did not check" );
	if( !left_ok )
		return fail( "rogue: X's departure" );
	if( !ok )
		return fail( which == 'Y' ? "rogue: Y did not keep B and take it for the host"
			: which == 'B' ? "rogue: B did not become host" : "rogue: Z does not take B for the host" );
	printf( "%s: rogue ok (%s)\n", role, which == 'Y' ? "R's id 2 refused; B kept; takes B for the host"
		: which == 'B' ? "became host" : "takes B for the host" );
	network_cleanup();
	return 0;
}

/* ---- rejoin: X hosts, B and C join, B dies, D starts on B's port and joins ---- */
// ENet's timeout for every connection this machine holds now: 25-30 s
static void long_timeouts( void )
{
	for( size_t x = 0; x < enet_host->peerCount; x++ )
		enet_peer_timeout( &enet_host->peers[x], 32, 25000, 30000 );
}

static int role_rejoin( char which, int base )
{
	role = which == 'X' ? "X" : which == 'B' ? "B" : which == 'C' ? "C" : "D";
	int port = base + ( which == 'X' ? 0 : which == 'C' ? 2 : 1 );	// D takes B's port
	double start = now_s();
	if( which == 'C' ) usleep( 600 * 1000 );		// B is in first
	if( which == 'D' ) usleep( 4000 * 1000 );		// B dies at 4.2 s (later if its join was slow)
	// D: as soon as B's port is free, that is once B has died
	double setup_end = now_s() + ( which == 'D' ? 10 : 0 );
	while( network_setup( (char *) role, port ) != NETWORK_OK )
	{
		if( now_s() >= setup_end )
			return fail( "rejoin: setup" );
		usleep( 50 * 1000 );
	}
	if( which == 'X' )
		network_host();
	else if( network_join( (char *) "127.0.0.1", base ) != 1 )
		return fail( "rejoin: join did not start" );
	double joined_at = now_s();
	int want = which == 'B' ? 1 : 2;
	double end = now_s() + 10;
	while( now_s() < end && !( network_state == NETWORK_CONNECTED && count_players() >= want ) )
	{
		network_pump();
		usleep( 1000 );
	}
	if( count_players() < want )
	{
		printf( "%s: %d players after %.1f s\n", role, count_players(), now_s() - joined_at );
		return fail( which == 'D' ? "rejoin: D was not in the game within 10 s" : "rejoin: did not join" );
	}
	// X and C keep a silent B for 25 s or more: only D's connection can end it in time
	if( which == 'X' || which == 'C' )
		long_timeouts();
	if( which == 'B' )
	{
		while( now_s() < start + 4.0 )
		{
			network_pump();
			usleep( 1000 );
		}
		_exit( 0 );		// dies: no disconnect sent
	}
	bool ok;
	if( which == 'D' )
	{
		printf( "D: in the game with X and C %.1f s after joining\n", now_s() - joined_at );
		ok = true;
	}
	else
	{
		// D in the game and B gone, 10 s after D starts at the latest
		end = start + 15.0;
		while( now_s() < end && !( player_named( "D" ) && !player_named( "B" ) ) )
		{
			network_pump();
			usleep( 1000 );
		}
		ok = player_named( "D" ) && !player_named( "B" ) && lefts == 1;
		if( !ok )
			printf( "%s: lists D %d, lists B %d, lefts %d\n", role, player_named( "D" ) != nullptr, player_named( "B" ) != nullptr, lefts );
	}
	static const char * const x_others[] = { "C", "D" }, * const c_others[] = { "X", "D" }, * const d_others[] = { "X", "C" };
	if( !all_checked( which == 'X' ? x_others : which == 'C' ? c_others : d_others, 2 ) )
		return fail( "rejoin: the others did not check" );
	if( !ok )
		return fail( "rejoin: the stale B was kept or D is not in" );
	printf( "%s: rejoin ok (%s)\n", role, which == 'D' ? "joined on B's port" : "B left, D joined from its address" );
	network_cleanup();
	return 0;
}

/* ---- parent ---- */

/* Whether nothing on the machine holds any of the `span` UDP ports from
 * `base` on (another run of this test, a service): such a port would fail
 * a role's setup. */
static bool ports_free( int base, int span )
{
	bool ok = true;
	for( int k = 0; k < span && ok; k++ )
	{
		struct sockaddr_in sin;
		memset( &sin, 0, sizeof( sin ) );
		sin.sin_family = AF_INET;
		sin.sin_addr.s_addr = htonl( INADDR_ANY );
		sin.sin_port = htons( (uint16_t)( base + k ) );
		int fd = socket( AF_INET, SOCK_DGRAM, 0 );
		ok = fd >= 0 && bind( fd, (struct sockaddr *) &sin, sizeof( sin ) ) == 0;
		if( fd >= 0 )
			close( fd );
	}
	return ok;
}

/* The first free run of `span` ports from `from` on, wrapping round
 * PORTS_START..PORTS_END. */
static int free_ports( int from, int span )
{
	for( int base = from; base + span <= PORTS_END; base += span )
		if( ports_free( base, span ) )
			return base;
	for( int base = PORTS_START; base < from; base += span )
		if( ports_free( base, span ) )
			return base;
	return from;
}

static int run( int count, const char * roles, int base, int (*fn)( char, int ) )
{
	pid_t pids[8];
	for( int i = 0; i < count; i++ )
	{
		pids[i] = fork();
		if( pids[i] == 0 )
		{
			alarm( 60 );
			exit( fn( roles[i], base ) );
		}
		usleep( 200 * 1000 );
	}
	int failures = 0;
	for( int i = 0; i < count; i++ )
	{
		int status = 0;
		waitpid( pids[i], &status, 0 );
		if( !WIFEXITED( status ) || WEXITSTATUS( status ) != 0 )
		{
			printf( "role %c: exit status %d\n", roles[i], status );
			failures++;
		}
	}
	return failures;
}

static int bind_role( char, int base ) { return role_bind( base ); }

int main( int argc, char ** argv )
{
	verbose = argc > 1 && !strcmp( argv[1], "-v" );
	// Each scenario's ports are checked free just before its roles start,
	// from a pid-derived start (so that runs side by side rarely probe the
	// same ones) in PORTS_START..PORTS_END
	int from = PORTS_START + ( getpid() % 190 ) * 24;
	int failures = 0;
	setvbuf( stdout, nullptr, _IOLBF, 0 );

	failures += run( 3, "ABC", free_ports( from, 3 ), role_mesh );
	failures += run( 1, "D", free_ports( from, 2 ), bind_role );
	failures += run( 2, "FG", free_ports( from, 2 ), role_deferred );
	failures += run( 5, "SHJKL", free_ports( from, 5 ), role_loss );
	failures += run( 4, "PQUV", free_ports( from, 4 ), role_busy );
	failures += run( 2, "OR", free_ports( from, 2 ), role_limits );
	failures += run( 3, "XYZ", free_ports( from, 4 ), role_authority );
	failures += run( 3, "XYZ", free_ports( from, 3 ), role_election );
	failures += run( 5, "XBCZY", free_ports( from, 5 ), role_punch_ids );
	failures += run( 5, "XBZYR", free_ports( from, 5 ), role_rogue );
	failures += run( 4, "XBCD", free_ports( from, 3 ), role_rejoin );

	if( failures )
	{
		printf( "test_net_transport: %d role(s) FAILED\n", failures );
		return 1;
	}
	printf( "test_net_transport: mesh of 3, host migration, bind failure/retry, deferred cleanup, session loss, keepalive, limits, authority, election, punch ids, rogue and rejoin pass\n" );
	return 0;
}
