/* net_3ds.cpp -- the 3DS socket service (SOC) under the network backend
 *
 * net_enet_2.cpp is the 3DS's net.h implementation as well as the PC's; its
 * sockets come from ENet's platform layer (enet_socket_3ds.cpp), and those
 * need the SOC service running. This file is that service's one owner,
 * reached through util/platform.h:
 *
 *   platform_net_acquire()  starts the service if it is not running: takes
 *       a SOC_BUFFER_SIZE buffer, 0x1000-aligned and a multiple of 0x1000,
 *       from the ordinary heap and hands it to socInit. On failure it frees
 *       what it took and returns false.
 *   platform_net_release()  socExit, then -- only then -- frees the
 *       buffer. Safe to call at any time, any number of times.
 *   platform_net_local_ipv4()  the console's IPv4 address on its LAN, for
 *       the host screen (false when Wi-Fi gives none).
 *   platform_random_bytes()  bytes from the ssl:C service's generator (the
 *       transport's vouching tokens); the service starts on first use and
 *       stops in platform_net_release.
 *
 * net_enet_2.cpp acquires on the first host or join (network_setup) and
 * releases in network_cleanup after its ENet host and sockets are gone, so
 * single player never holds the buffer or the service. Both CIA profiles
 * already list soc:U.
 */

#ifdef __3DS__

#include <malloc.h>
#include <stdlib.h>
#include <string.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include "game/main.h"
#include "util/util.h"
#include "util/platform.h"
#include "ui/update.h"

namespace {

bool g_sslc_running = false;

constexpr u32 SOC_ALIGN = 0x1000;
constexpr u32 SOC_BUFFER_SIZE = 0x100000;	// 1 MiB; ENet asks each socket for 256 KiB send + 256 KiB receive
static_assert( SOC_BUFFER_SIZE % SOC_ALIGN == 0, "socInit needs a multiple of 0x1000" );

/* SocService -- the SOC service and its buffer.
 *   buffer   the memalign'd block socInit was given (nullptr when none)
 *   running  socInit succeeded and socExit has not run since
 * Used by platform_net_acquire / platform_net_release. */
class SocService {
	u32 * buffer = nullptr;
	bool running = false;

	public:
	bool acquire();
	void release();
};

SocService g_soc;

bool SocService::acquire()
{
	Result rc;

	if( running )
		return true;

	buffer = (u32 *) memalign( SOC_ALIGN, SOC_BUFFER_SIZE );
	if( buffer == nullptr )
	{
		DebugPrintf( "net_3ds: no memory for the %u-byte socket buffer\n", (unsigned) SOC_BUFFER_SIZE );
		return false;
	}

	rc = socInit( buffer, SOC_BUFFER_SIZE );
	if( R_FAILED( rc ) )
	{
		DebugPrintf( "net_3ds: socInit failed 0x%08lx\n", (unsigned long) rc );
		free( buffer );
		buffer = nullptr;
		return false;
	}

	running = true;
	DebugPrintf( "net_3ds: socket service started (%u-byte buffer)\n", (unsigned) SOC_BUFFER_SIZE );
	return true;
}

void SocService::release()
{
	if( running )
	{
		socExit();
		running = false;
		DebugPrintf( "net_3ds: socket service stopped\n" );
	}
	// the service is gone before its memory goes back to the heap
	if( buffer != nullptr )
	{
		free( buffer );
		buffer = nullptr;
	}
}

} // namespace

bool platform_net_acquire( void )
{
	/* The updater owns its own SOC buffer while it is up. Release it (joins
	 * its worker) before ENet takes the service and the heap. */
	update_release( "network" );
	return g_soc.acquire();
}

void platform_net_release( void )
{
	g_soc.release();
	if( g_sslc_running )
	{
		sslcExit();
		g_sslc_running = false;
	}
}

bool platform_random_bytes( void * out, size_t size )
{
	if( ! g_sslc_running )
	{
		if( R_FAILED( sslcInit( 0 ) ) )
			return false;
		g_sslc_running = true;
	}
	return R_SUCCEEDED( sslcGenerateRandomData( (u8 *) out, (u32) size ) );
}

bool platform_net_local_ipv4( char * out, size_t out_size )
{
	struct in_addr ip, netmask, broadcast;

	if( out_size == 0 )
		return false;
	out[0] = 0;
	if( SOCU_GetIPInfo( &ip, &netmask, &broadcast ) != 0 || ip.s_addr == 0 )
		ip.s_addr = (in_addr_t) gethostid();
	if( ip.s_addr == 0 )
		return false;
	return inet_ntop( AF_INET, &ip, out, (socklen_t) out_size ) != nullptr;
}

#endif /* __3DS__ */
