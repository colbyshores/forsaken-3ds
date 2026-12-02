/* enet_socket_3ds.cpp -- ENet's platform layer on libctru sockets
 *
 * Makefile.3ds builds ENet (pinned release, tools/enet-build) without its
 * unix.c; these functions take its place. ENet calls them by name for its
 * sockets, addresses and clock, and enet/enet.h declares them inside its
 * extern "C" block, so they keep C linkage: a real C boundary (AGENTS.md
 * §9). They follow unix.c, adapted to what the SOC service offers:
 *
 *  - SOC has sendto/recvfrom but no sendmsg/recvmsg. A send gathers ENet's
 *    buffers into one datagram and issues one sendto; a receive takes one
 *    datagram with one recvfrom and scatters it over ENet's buffers. Both
 *    go through a scratch buffer one byte longer than the largest datagram
 *    ENet builds (ENET_PROTOCOL_MAXIMUM_MTU), so a longer datagram is seen
 *    and dropped as a unit (-2, which ENet skips) instead of truncated. A
 *    send whose buffers sum past the scratch fails rather than overrun it.
 *  - The NAT punch probes are zero-length datagrams whose buffer pointer is
 *    never set (net_enet_2.cpp); an empty send never reads its buffers.
 *  - ENetAddress.port is host order; htons/ntohs at the socket boundary.
 *  - No data (EWOULDBLOCK/EAGAIN) returns 0; anything else is an error
 *    (-1), except a datagram too long for the buffers (-2).
 *  - The clock is milliseconds from the ARM11 system tick: monotonic, with
 *    ENet's 32-bit wrap. The random seed is the tick.
 *  - libctru defines SO_BROADCAST as 0 ("unrequired"): the option is
 *    accepted without a call. Timeouts, TCP_NODELAY and TTL are not
 *    offered (-1); ENet's UDP host never sets them.
 *  - A host name is looked up only when the text is not a numeric IPv4
 *    address. The lookup blocks; it only ever happens on the join screen.
 *
 * Everything runs on the main thread (network_pump), so the scratch buffer
 * is not shared.
 */

#ifdef __3DS__

#include <3ds.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <unistd.h>
#include "enet/enet.h"

namespace {

/* one datagram, plus the byte that tells a too-long one apart */
alignas( 4 ) unsigned char g_datagram[ ENET_PROTOCOL_MAXIMUM_MTU + 1 ];

/* enet_time_set's base, in the clock's milliseconds */
u64 g_time_base = 0;

u64 clock_ms( void )
{
	return svcGetSystemTick() / ( SYSCLOCK_ARM11 / 1000 );
}

bool would_block( void )
{
	return errno == EWOULDBLOCK || errno == EAGAIN;
}

void to_sockaddr( const ENetAddress * address, struct sockaddr_in * sin )
{
	memset( sin, 0, sizeof( *sin ) );
	sin->sin_family = AF_INET;
	sin->sin_port = ENET_HOST_TO_NET_16( address->port );
	sin->sin_addr.s_addr = address->host;
}

} // namespace

int enet_initialize( void )
{
	return 0;
}

void enet_deinitialize( void )
{
}

enet_uint32 enet_host_random_seed( void )
{
	return (enet_uint32) svcGetSystemTick();
}

enet_uint32 enet_time_get( void )
{
	return (enet_uint32)( clock_ms() - g_time_base );
}

void enet_time_set( enet_uint32 newTimeBase )
{
	g_time_base = clock_ms() - newTimeBase;
}

int enet_address_set_host_ip( ENetAddress * address, const char * name )
{
	struct in_addr in;
	if( inet_pton( AF_INET, name, &in ) != 1 )
		return -1;
	address->host = in.s_addr;
	return 0;
}

int enet_address_set_host( ENetAddress * address, const char * name )
{
	struct hostent * entry;

	if( enet_address_set_host_ip( address, name ) == 0 )
		return 0;
	entry = gethostbyname( name );
	if( entry == nullptr || entry->h_addrtype != AF_INET || entry->h_addr_list == nullptr || entry->h_addr_list[0] == nullptr )
		return -1;
	memcpy( &address->host, entry->h_addr_list[0], sizeof( address->host ) );
	return 0;
}

int enet_address_get_host_ip( const ENetAddress * address, char * name, size_t nameLength )
{
	struct in_addr in;
	in.s_addr = address->host;
	if( inet_ntop( AF_INET, &in, name, (socklen_t) nameLength ) == nullptr )
		return -1;
	return 0;
}

/* no reverse lookups: the dotted address */
int enet_address_get_host( const ENetAddress * address, char * name, size_t nameLength )
{
	return enet_address_get_host_ip( address, name, nameLength );
}

int enet_socket_bind( ENetSocket socket, const ENetAddress * address )
{
	struct sockaddr_in sin;

	if( address != nullptr )
		to_sockaddr( address, &sin );
	else
	{
		memset( &sin, 0, sizeof( sin ) );
		sin.sin_family = AF_INET;
		sin.sin_port = 0;
		sin.sin_addr.s_addr = INADDR_ANY;
	}
	return bind( socket, (struct sockaddr *) &sin, sizeof( sin ) );
}

int enet_socket_get_address( ENetSocket socket, ENetAddress * address )
{
	struct sockaddr_in sin;
	socklen_t length = sizeof( sin );

	if( getsockname( socket, (struct sockaddr *) &sin, &length ) == -1 )
		return -1;
	address->host = (enet_uint32) sin.sin_addr.s_addr;
	address->port = ENET_NET_TO_HOST_16( sin.sin_port );
	return 0;
}

int enet_socket_listen( ENetSocket socket, int backlog )
{
	return listen( socket, backlog < 0 ? 5 : backlog );	// libctru has no SOMAXCONN; ENet's UDP host never listens
}

ENetSocket enet_socket_create( ENetSocketType type )
{
	return socket( AF_INET, type == ENET_SOCKET_TYPE_DATAGRAM ? SOCK_DGRAM : SOCK_STREAM, 0 );
}

int enet_socket_set_option( ENetSocket socket, ENetSocketOption option, int value )
{
	int result = -1;

	switch( option )
	{
	case ENET_SOCKOPT_NONBLOCK:
		{
			int flags = fcntl( socket, F_GETFL, 0 );
			if( flags != -1 )
				result = fcntl( socket, F_SETFL, value ? ( flags | O_NONBLOCK ) : ( flags & ~O_NONBLOCK ) );
		}
		break;
	case ENET_SOCKOPT_BROADCAST:
		result = 0;
		break;
	case ENET_SOCKOPT_REUSEADDR:
		result = setsockopt( socket, SOL_SOCKET, SO_REUSEADDR, &value, sizeof( value ) );
		break;
	case ENET_SOCKOPT_RCVBUF:
		result = setsockopt( socket, SOL_SOCKET, SO_RCVBUF, &value, sizeof( value ) );
		break;
	case ENET_SOCKOPT_SNDBUF:
		result = setsockopt( socket, SOL_SOCKET, SO_SNDBUF, &value, sizeof( value ) );
		break;
	default:
		break;
	}
	return result == -1 ? -1 : 0;
}

int enet_socket_get_option( ENetSocket socket, ENetSocketOption option, int * value )
{
	if( option == ENET_SOCKOPT_ERROR )
	{
		socklen_t length = sizeof( *value );
		return getsockopt( socket, SOL_SOCKET, SO_ERROR, value, &length ) == -1 ? -1 : 0;
	}
	return -1;
}

int enet_socket_connect( ENetSocket socket, const ENetAddress * address )
{
	struct sockaddr_in sin;
	int result;

	to_sockaddr( address, &sin );
	result = connect( socket, (struct sockaddr *) &sin, sizeof( sin ) );
	if( result == -1 && errno == EINPROGRESS )
		return 0;
	return result;
}

ENetSocket enet_socket_accept( ENetSocket socket, ENetAddress * address )
{
	struct sockaddr_in sin;
	socklen_t length = sizeof( sin );
	int result = accept( socket, address != nullptr ? (struct sockaddr *) &sin : nullptr, address != nullptr ? &length : nullptr );

	if( result == -1 )
		return ENET_SOCKET_NULL;
	if( address != nullptr )
	{
		address->host = (enet_uint32) sin.sin_addr.s_addr;
		address->port = ENET_NET_TO_HOST_16( sin.sin_port );
	}
	return result;
}

int enet_socket_shutdown( ENetSocket socket, ENetSocketShutdown how )
{
	return shutdown( socket, (int) how );
}

void enet_socket_destroy( ENetSocket socket )
{
	if( socket != ENET_SOCKET_NULL )
		closesocket( socket );
}

int enet_socket_send( ENetSocket socket, const ENetAddress * address, const ENetBuffer * buffers, size_t bufferCount )
{
	struct sockaddr_in sin;
	const void * data = g_datagram;
	size_t length = 0;
	int sent;

	if( bufferCount == 1 && buffers[0].dataLength > 0 )
	{
		data = buffers[0].data;
		length = buffers[0].dataLength;
	}
	else
	{
		for( size_t i = 0; i < bufferCount; i++ )
		{
			size_t part = buffers[i].dataLength;
			if( part == 0 )
				continue;
			if( part > sizeof( g_datagram ) - 1 - length )
				return -1;
			memcpy( g_datagram + length, buffers[i].data, part );
			length += part;
		}
	}

	if( address != nullptr )
	{
		to_sockaddr( address, &sin );
		sent = sendto( socket, data, length, 0, (struct sockaddr *) &sin, sizeof( sin ) );
	}
	else
		sent = sendto( socket, data, length, 0, nullptr, 0 );

	if( sent == -1 )
		return would_block() ? 0 : -1;
	return sent;
}

int enet_socket_receive( ENetSocket socket, ENetAddress * address, ENetBuffer * buffers, size_t bufferCount )
{
	struct sockaddr_in sin;
	socklen_t length = sizeof( sin );
	size_t capacity = 0;
	size_t offset = 0;
	int received;

	for( size_t i = 0; i < bufferCount; i++ )
		capacity += buffers[i].dataLength;

	memset( &sin, 0, sizeof( sin ) );
	received = recvfrom( socket, g_datagram, sizeof( g_datagram ), 0, (struct sockaddr *) &sin, &length );
	if( received == -1 )
	{
		if( would_block() )
			return 0;
		return errno == EMSGSIZE ? -2 : -1;
	}
	if( (size_t) received > capacity )
		return -2;

	for( size_t i = 0; i < bufferCount && offset < (size_t) received; i++ )
	{
		size_t part = buffers[i].dataLength;
		if( part > (size_t) received - offset )
			part = (size_t) received - offset;
		memcpy( buffers[i].data, g_datagram + offset, part );
		offset += part;
	}

	if( address != nullptr )
	{
		address->host = (enet_uint32) sin.sin_addr.s_addr;
		address->port = ENET_NET_TO_HOST_16( sin.sin_port );
	}
	return received;
}

int enet_socketset_select( ENetSocket maxSocket, ENetSocketSet * readSet, ENetSocketSet * writeSet, enet_uint32 timeout )
{
	struct timeval tv;

	tv.tv_sec = timeout / 1000;
	tv.tv_usec = ( timeout % 1000 ) * 1000;
	return select( maxSocket + 1, readSet, writeSet, nullptr, &tv );
}

int enet_socket_wait( ENetSocket socket, enet_uint32 * condition, enet_uint32 timeout )
{
	struct pollfd poll_socket;
	int count;

	poll_socket.fd = socket;
	poll_socket.events = 0;
	poll_socket.revents = 0;
	if( *condition & ENET_SOCKET_WAIT_SEND )
		poll_socket.events |= POLLOUT;
	if( *condition & ENET_SOCKET_WAIT_RECEIVE )
		poll_socket.events |= POLLIN;

	count = poll( &poll_socket, 1, (int) timeout );
	if( count < 0 )
		return -1;

	*condition = ENET_SOCKET_WAIT_NONE;
	if( count == 0 )
		return 0;
	if( poll_socket.revents & POLLOUT )
		*condition |= ENET_SOCKET_WAIT_SEND;
	if( poll_socket.revents & POLLIN )
		*condition |= ENET_SOCKET_WAIT_RECEIVE;
	return 0;
}

#endif /* __3DS__ */
