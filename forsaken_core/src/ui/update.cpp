/* update.cpp -- the game's seam to the 3DS self-updater; see update.h. */

#include "ui/update.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "util/util.h"
#include "ui/product_version.h"

#ifdef THREEDS_UPDATER
#include "3ds_updater/updater.h"
#include "platform_3ds/main_3ds.h"
#endif

namespace {

struct Snapshot {
	UpdateState state = UpdateState::Unavailable;
	char version[24] = "";
	char error[64] = "";
	int32_t error_code = 0;
	UpdateFailure failure = UpdateFailure::None;
	uint64_t size = 0;
	uint64_t done = 0;
	uint64_t total = 0;
	bool valid = false;
};

Snapshot g_snapshot;
bool g_started = false;
bool g_dismissed = false;
bool g_install_asked = false;

void clear_snapshot( void )
{
	g_snapshot.valid = false;
	g_snapshot.state = UpdateState::Unavailable;
	g_snapshot.version[0] = 0;
	g_snapshot.error[0] = 0;
	g_snapshot.error_code = 0;
	g_snapshot.failure = UpdateFailure::None;
	g_snapshot.size = 0;
	g_snapshot.done = 0;
	g_snapshot.total = 0;
}

#ifdef THREEDS_UPDATER

bool g_initialized = false;
UpdateState g_last_logged_state = UpdateState::Unavailable;

constexpr const char * UPDATER_DIR = "sdmc:/3ds/forsaken";
constexpr const char * UPDATER_CFG = "sdmc:/3ds/forsaken/updater.cfg";
constexpr const char * UPDATER_CA = "sdmc:/3ds/forsaken/updater_ca.pem";
/* The library's own diagnostics, so a failed install can be read off the
 * card (the SVC output only reaches a debugger). */
constexpr const char * UPDATER_LOG = "sdmc:/3ds/forsaken/updater.log";
constexpr const char * UPDATER_TMP = "sdmc:/3ds/forsaken/update_tmp.cia";
constexpr const char * ARCHIVE_META = "https://archive.org/metadata/forsaken3ds";
constexpr const char * ARCHIVE_DL = "https://archive.org/download/forsaken3ds/forsaken3ds.cia";
constexpr const char * ARCHIVE_ARTIFACT = "forsaken3ds.cia";
constexpr const char * GITHUB_LATEST =
	"https://api.github.com/repos/colbyshores/forsaken-3ds/releases/latest";
constexpr const char * USER_AGENT = "User-Agent: Forsaken-3DS-Updater/1.0 (Nintendo 3DS)";

const UpdaterHostInfo HOST_INFO = {
	UPDATER_DIR,
	UPDATER_CFG,
	UPDATER_CA,
	UPDATER_TMP,
	ARCHIVE_META,
	ARCHIVE_DL,
	ARCHIVE_ARTIFACT,
	GITHUB_LATEST,
	USER_AGENT,
};

bool terminal( UpdateState state )
{
	return state == UpdateState::UpToDate || state == UpdateState::Failed ||
		state == UpdateState::Cancelled;
}

/* A state the player can leave and come back to: the update menu stays open
 * on these, and "retry" starts a fresh check from the same library. */
bool retryable( UpdateState state )
{
	return state == UpdateState::Failed || state == UpdateState::Cancelled;
}

void copy_text( char * out, size_t out_size, const char * in )
{
	if( out_size == 0 )
		return;
	if( in == nullptr )
		in = "";
	snprintf( out, out_size, "%s", in );
}

void capture( void )
{
	if( ! g_initialized )
		return;

	UpdaterResult result;
	memset( & result, 0, sizeof( result ) );
	updater_get_result( & result );

	g_snapshot.state = static_cast< UpdateState >( static_cast< int32_t >( updater_status() ) );
	copy_text( g_snapshot.version, sizeof( g_snapshot.version ), result.version );
	copy_text( g_snapshot.error, sizeof( g_snapshot.error ), result.error_text );
	g_snapshot.error_code = result.error;
	g_snapshot.failure = UpdateFailure::None;
	if( result.error == UPDATER_ERR_NO_SPACE )
		g_snapshot.failure = UpdateFailure::NoSpace;
	else if( result.error == UPDATER_ERR_INSTALL )
		g_snapshot.failure = UpdateFailure::Install;
	else if( result.error != UPDATER_ERR_NONE )
		g_snapshot.failure = UpdateFailure::Other;
	g_snapshot.size = result.size;
	updater_get_progress( & g_snapshot.done, & g_snapshot.total );
	g_snapshot.valid = true;
}

void shutdown_library( void )
{
	if( g_initialized )
	{
		updater_shutdown();
		g_initialized = false;
	}
	g_install_asked = false;
}

/* Stop the library cleanly from any state. updater_shutdown() already sets the
 * worker's cancel flag, but cancelling first also moves the library's status
 * out of Checking: the singleton keeps its status across a shutdown, and a
 * stale Checking would make the next start_check() a no-op, so a later retry
 * would never run. Cancelling also aborts an in-flight transfer through the
 * curl progress callback instead of waiting for the join. */
void stop_library( void )
{
	if( g_initialized )
		updater_cancel();
	shutdown_library();
}

/* Start one check pass and report whether the library actually took it.
 *
 * Two failure modes have to be caught here:
 *  - the library stayed inert (missing CA, no WiFi, amInit or threadCreate
 *    failed): updater_init() still returns true, but no worker exists and
 *    start_check() leaves the status at Idle;
 *  - the library is stuck in a stale Checking state from an earlier run:
 *    start_check() refuses a second pass, so nothing would ever run again.
 *
 * Both are detected from the status before and after the call, which is
 * lock-free and safe to read from the main thread. */
bool begin_check( void )
{
	const UpdaterStatus before = updater_status();
	updater_start_check();
	const UpdaterStatus after = updater_status();

	if( after == UpdaterStatus::Idle || before == UpdaterStatus::Checking )
	{
		DebugPrintf( "updater: no worker took the check (before %d, after %d); "
			"update checking off\n", (int) before, (int) after );
		g_snapshot.valid = false;
		g_snapshot.state = UpdateState::Unavailable;
		g_dismissed = true;
		stop_library();
		return false;
	}
	capture();
	return true;
}

bool seed_default_config( void )
{
	FILE * probe = fopen( UPDATER_CFG, "rb" );
	if( probe != nullptr )
	{
		fclose( probe );
		return true;
	}

	mkdir( "sdmc:/3ds", 0777 );
	mkdir( UPDATER_DIR, 0777 );

	FILE * cfg = fopen( UPDATER_CFG, "wb" );
	if( cfg == nullptr )
		return false;

	static const char kDefault[] =
		"# Forsaken 3DS updater settings (seeded on first boot; edit by hand)\n"
		"# checked=1 opts in to update checking on boot.\n"
		"checked=1\n"
		"timeout_sec=30\n"
		"# archive.org is primary; GitHub only when it cannot answer.\n"
		"archive_url=" "https://archive.org/metadata/forsaken3ds" "\n"
		"archive_download_url=" "https://archive.org/download/forsaken3ds/forsaken3ds.cia" "\n"
		"github_url=" "https://api.github.com/repos/colbyshores/forsaken-3ds/releases/latest" "\n"
		"ca_path=" "sdmc:/3ds/forsaken/updater_ca.pem" "\n"
		"# identity of the installed artifact (set on install).\n"
		"installed_size=0\n"
		"installed_mtime=0\n";
	const bool ok = fwrite( kDefault, 1, sizeof( kDefault ) - 1, cfg ) == sizeof( kDefault ) - 1;
	if( ! ok )
	{
		fclose( cfg );
		remove( UPDATER_CFG );
		return false;
	}
	return fclose( cfg ) == 0;
}

bool start_library( void )
{
	if( g_initialized )
		return true;

	if( ! seed_default_config() )
	{
		DebugPrintf( "updater: could not seed %s\n", UPDATER_CFG );
		return false;
	}
	if( ! updater_init( & HOST_INFO ) )
	{
		DebugPrintf( "updater: init refused; update checking off\n" );
		return false;
	}
	g_initialized = true;
	return true;
}

#endif /* THREEDS_UPDATER */

} // namespace

/* ---- the library's host hooks ------------------------------------------ */

#ifdef THREEDS_UPDATER

void updater_host_thread_init( void )
{
	/* R1: curl/mbedtls arithmetic can decay to subnormals; FZ/DN is the
	 * chosen numerical mode. FPSCR is per-thread state. Modern libctru
	 * initializes it on supported entry paths, but this library-owned worker
	 * must establish it defensively before doing any other work. */
	vfp_thread_fz_dn();
}

void updater_host_log( const char * msg )
{
	/* This runs on the updater worker, so it must not touch DebugPrintf's
	 * shared buffer. The SVC output is debugger-visible and needs no lock. */
	if( msg == nullptr )
		return;
	svcOutputDebugString( msg, (s32) strlen( msg ) );
	svcOutputDebugString( "\n", 1 );

	/* The library's diagnostics (the failing Result and the offset it failed
	 * at) are the only way to tell an install failure from a full card, and
	 * the SVC output only reaches a debugger. Write them to the card too, so
	 * the owner can read them off the console. Rare events, and never in the
	 * frame loop. */
	{
		static FILE * log_fp;
		if( log_fp == nullptr )
		{
			mkdir( UPDATER_DIR, 0777 );
			log_fp = fopen( UPDATER_LOG, "a" );
		}
		if( log_fp != nullptr )
		{
			fputs( msg, log_fp );
			fputc( '\n', log_fp );
			fflush( log_fp );
		}
	}
}

void updater_host_local_version( int out[3] )
{
	out[0] = FORSAKEN_PRODUCT_VERSION_MAJOR;
	out[1] = FORSAKEN_PRODUCT_VERSION_MINOR;
	out[2] = FORSAKEN_PRODUCT_VERSION_MICRO;
}

#endif /* THREEDS_UPDATER */

/* ---- facade ------------------------------------------------------------ */

void update_init_and_check( void )
{
#ifdef THREEDS_UPDATER
	if( g_started )
		return;
	g_started = true;

	if( ! start_library() )
		return;

	if( ! updater_check_enabled() )
	{
		DebugPrintf( "updater: checking disabled in %s\n", UPDATER_CFG );
		g_dismissed = true;
		shutdown_library();
		return;
	}

	/* begin_check() stops an unusable library (no worker, no SOC). One retry
	 * with a fresh instance covers the transient cases (SOC busy while the
	 * network stack was still coming up); a second failure means the updater
	 * cannot run here, and the game plays without it. */
	if( ! begin_check() && start_library() )
	{
		g_snapshot.state = UpdateState::Checking;
		begin_check();
	}
	if( g_snapshot.state == UpdateState::Checking )
		DebugPrintf( "updater: check started (archive.org item forsaken3ds)\n" );
#else
	g_started = true;
#endif
}

void update_poll( void )
{
#ifdef THREEDS_UPDATER
	if( ! g_initialized )
		return;

	capture();

	/* Each state transition is logged once, so a log tells a silent check
	 * from a stuck one (the same reasoning as mdk-sdl's updater). The failure
	 * line carries the library's detail and code: the text says WHY, not
	 * just that. */
	if( g_snapshot.state != g_last_logged_state )
	{
		g_last_logged_state = g_snapshot.state;
		DebugPrintf( "updater: state %d\n", (int) g_snapshot.state );
		if( g_snapshot.state == UpdateState::Failed )
			DebugPrintf( "updater: failed: %s (error %d)\n",
				g_snapshot.error[0] ? g_snapshot.error : "no detail",
				(int) g_snapshot.error_code );
	}

	/* A settled check is over: give the SOC buffer and the worker stack back
	 * immediately. The 4 MiB SOC buffer is the difference between a title
	 * screen and a level load that aborts on an exhausted main heap, so it
	 * must not linger. A retry re-initialises the library on demand. */
	if( terminal( g_snapshot.state ) )
	{
		DebugPrintf( "updater: check settled (state %d); releasing memory\n",
			(int) g_snapshot.state );
		shutdown_library();
	}
#endif
}

void update_release( const char * why )
{
#ifdef THREEDS_UPDATER
	if( ! g_initialized )
		return;

	capture();
	const UpdateState was = g_snapshot.state;
	const int was_int = (int) was;
	stop_library();
	g_dismissed = true;
	/* A released library cannot finish an offer, a check or a transfer. Only
	 * the settled results and a finished install survive the release; the rest
	 * must not leave a transient snapshot that looks busy forever. */
	if( ! terminal( was ) && was != UpdateState::ReadyToRelaunch )
		clear_snapshot();
	DebugPrintf( "updater: released (%s; was state %d)\n", why ? why : "-", was_int );
#else
	(void) why;
#endif
}

void update_shutdown( void )
{
#ifdef THREEDS_UPDATER
	stop_library();
#endif
	clear_snapshot();
	g_dismissed = true;
	g_started = true;
}

void update_dismiss( void )
{
	g_dismissed = true;
#ifdef THREEDS_UPDATER
	/* "Not now" means the session is done with the updater: release its SOC
	 * buffer and worker stack now rather than holding 4 MiB through play.
	 * A running download or install keeps its library: cancelling it there
	 * would abort work the player already accepted. */
	if( g_initialized && g_snapshot.state != UpdateState::Downloading &&
		g_snapshot.state != UpdateState::Installing &&
		g_snapshot.state != UpdateState::ReadyToRelaunch )
	{
		stop_library();
		if( ! terminal( g_snapshot.state ) )
			clear_snapshot();
	}
#endif
}

bool update_offer_pending( void )
{
	/* Only an available update is offered. A failed or cancelled check stays
	 * silent — the updater's contract is to degrade quietly when there is no
	 * network — but if the menu was already open when it failed, the result
	 * is shown there with a retry button. */
	return g_snapshot.valid && g_snapshot.state == UpdateState::UpdateAvailable &&
		! g_dismissed;
}

UpdateState update_state( void )
{
	return g_snapshot.state;
}

bool update_busy( void )
{
	switch( g_snapshot.state )
	{
	case UpdateState::Downloading:
	case UpdateState::Installing:
	case UpdateState::ReadyToRelaunch:
		return true;
	case UpdateState::UpdateAvailable:
		return g_install_asked;
	default:
		return false;
	}
}

void update_start_install( void )
{
#ifdef THREEDS_UPDATER
	/* Ask the library's live status, not the cached snapshot: the worker may
	 * have moved on since the last poll, and a request it refuses would
	 * otherwise leave the menu locked in "starting update" forever. */
	if( g_initialized && ! g_install_asked &&
		updater_status() == UpdaterStatus::UpdateAvailable )
	{
		g_install_asked = true;
		updater_start_install();
	}
#endif
}

void update_cancel( void )
{
#ifdef THREEDS_UPDATER
	/* Only a running download can be cancelled. Cancelling while the request
	 * is still queued would be lost (the worker clears the cancel flag when it
	 * picks the request up), and once the install has started the title is
	 * being overwritten: stopping that mid-write is exactly what must not
	 * happen. */
	if( g_initialized && updater_status() == UpdaterStatus::Downloading )
	{
		updater_cancel();
	}
#endif
}

void update_retry_check( void )
{
#ifdef THREEDS_UPDATER
	/* Retrying is valid only after a terminal failed/cancelled check. In
	 * particular, never queue a check behind an active or completed install. */
	if( ! retryable( g_snapshot.state ) )
		return;

	g_dismissed = false;
	g_install_asked = false;
	g_snapshot.error[0] = 0;
	g_snapshot.error_code = 0;
	g_snapshot.failure = UpdateFailure::None;
	g_snapshot.version[0] = 0;
	g_snapshot.size = 0;
	g_snapshot.done = 0;
	g_snapshot.total = 0;

	if( ! g_initialized && ! start_library() )
	{
		g_snapshot.state = UpdateState::Unavailable;
		g_snapshot.valid = false;
		return;
	}

	g_snapshot.state = UpdateState::Checking;
	if( ! begin_check() )
	{
		/* begin_check() stopped an unusable library: bring a fresh one up so
		 * the retry has a worker of its own. */
		if( start_library() )
		{
			g_snapshot.state = UpdateState::Checking;
			begin_check();
		}
	}
#endif
}

bool update_relaunch( void )
{
#ifdef THREEDS_UPDATER
	/* The relaunch only sets APT's chainloader, so it stays valid even if the
	 * library was released (level load, network handoff) after the install. */
	if( g_snapshot.state == UpdateState::ReadyToRelaunch )
	{
		updater_relaunch();
		return true;
	}
#endif
	return false;
}

void update_progress( uint64_t * done, uint64_t * total )
{
	if( done != nullptr )
		* done = g_snapshot.done;
	if( total != nullptr )
		* total = g_snapshot.total;
}

const char * update_version_text( void )
{
	return g_snapshot.version;
}

const char * update_error_text( void )
{
	return g_snapshot.error;
}

UpdateFailure update_failure( void )
{
	return g_snapshot.failure;
}

uint64_t update_artifact_size( void )
{
	return g_snapshot.size;
}
