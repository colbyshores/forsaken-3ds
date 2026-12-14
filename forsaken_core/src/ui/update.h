#pragma once

/* update.h -- the game's seam to the 3DS self-updater.
 *
 * Everything here is inert unless Makefile.3ds found curl and the three
 * mbedtls portlib archives and defined THREEDS_UPDATER. The worker does all
 * network, SD and install work; polling and menu actions only read the
 * published snapshot. update_release/update_shutdown are the exception:
 * they join the worker and belong at load/network/teardown boundaries.
 *
 * The updater holds a 4 MiB SOC buffer and a 128 KiB worker stack from the
 * main heap. Release it (update_release) before a level load or before the
 * network backend takes SOC; call update_poll every title frame so a settled
 * background check gives that memory back.
 */

#include <stdint.h>

/* Mirrors the library's UpdaterStatus values. */
enum class UpdateState : int32_t {
	Unavailable = -1,
	Idle = 0,
	Checking,
	UpToDate,
	UpdateAvailable,
	Downloading,
	Installing,
	ReadyToRelaunch,
	Failed,
	Cancelled
};

/* Bring the updater up and start its one boot-time check. Idempotent; a
 * failure leaves the game running with no updater. */
void update_init_and_check( void );

/* Read the worker status into the cached snapshot. Terminal results release
 * the library's heap and SOC ownership. Call once per title frame. */
void update_poll( void );

/* Give the library's memory back before a level load or SOC acquisition.
 * Idempotent and safe at any state; the worker is joined first. */
void update_release( const char * why );

/* Final teardown: release and forget the snapshot. Called from the game's
 * shutdown path; no update UI is reachable after it. */
void update_shutdown( void );

/* The player chose "later": do not auto-show the update menu again this
 * session and release the updater's memory. */
void update_dismiss( void );

/* True when the title screen should present the update menu by itself: an
 * update is available and the player has not dismissed it. A failed or
 * cancelled check stays silent unless the menu was already open. */
bool update_offer_pending( void );

/* The state the UI should draw (the last snapshot, even after a release). */
UpdateState update_state( void );

/* True from the moment install is requested until install finishes or is
 * cancelled: the update menu locks back, and no game may start. */
bool update_busy( void );

void update_start_install( void );
void update_cancel( void );

/* Start another check after a failure or cancellation. Reinitialises the
 * library if the terminal result had already released it. */
void update_retry_check( void );

/* Set APT's chainloader to this title. Returns true once set; the caller then
 * quits the game normally so the installed build starts. Only valid in
 * ReadyToRelaunch. */
bool update_relaunch( void );

/* Download progress in bytes; total is 0 until known. */
void update_progress( uint64_t * done, uint64_t * total );

/* Remote version when an update is available ("" otherwise). */
const char * update_version_text( void );

/* Last failure detail ("" when there is none). */
const char * update_error_text( void );

/* The library's failure code for the same failure (0 when none): it tells
 * TLS from HTTP from a short read when the text cannot. */
int32_t update_error_code( void );

/* The remote artifact's size in bytes (0 when unknown). The install needs
 * room for the download AND for the installed title, so the space the
 * player needs is about twice this. */
uint64_t update_artifact_size( void );
