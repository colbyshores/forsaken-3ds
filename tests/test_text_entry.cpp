/* test_text_entry.cpp -- host tests for 3DS menu text entry
 *
 * TextEntrySessionLive (forsaken_core/src/ui/text_entry.h): which path a
 * text field gets in each session state (setup, pending connect, empty and
 * full host lobby, match, intermission, after disconnect, single player).
 */
#include <stdio.h>
#include <string.h>

#include "ui/text_entry.h"

static int failures = 0;

#define CHECK(cond, ...) do { \
	if (!(cond)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); \
		putchar('\n'); failures++; } \
} while (0)

static void test_session_predicate(void)
{
	/* Disconnected setup: pilot name, host address and ports on the title. */
	CHECK(!TextEntrySessionLive(STATUS_Title, NETWORK_DISCONNECTED, 0), "title, no session: system keyboard");
	/* Pending connect (joining, connect in progress, still on the title). */
	CHECK(TextEntrySessionLive(STATUS_Title, NETWORK_CONNECTING, 0), "pending connect: editor");
	CHECK(TextEntrySessionLive(STATUS_GetPlayerNum, NETWORK_DISCONNECTED, 0), "getting a player number: editor");
	/* Empty host lobby: PC sets CONNECTED at network_host; the 3DS stub never does. */
	CHECK(TextEntrySessionLive(STATUS_StartingMultiplayer, NETWORK_CONNECTED, 0), "empty host lobby (PC): editor");
	CHECK(TextEntrySessionLive(STATUS_StartingMultiplayer, NETWORK_DISCONNECTED, 0), "empty host lobby (stub): editor");
	/* Full lobby, synch. */
	CHECK(TextEntrySessionLive(STATUS_StartingMultiplayer, NETWORK_CONNECTED, 3), "full lobby: editor");
	CHECK(TextEntrySessionLive(STATUS_StartingMultiplayerSynch, NETWORK_SYNCHING, 1), "synch: editor");
	CHECK(TextEntrySessionLive(STATUS_WaitingToStartTeamGame, NETWORK_DISCONNECTED, 0), "team game wait: editor");
	/* Match. */
	CHECK(TextEntrySessionLive(STATUS_Normal, NETWORK_CONNECTED, 2), "match: editor");
	CHECK(TextEntrySessionLive(STATUS_Normal, NETWORK_CONNECTED, 0), "match, alone: editor");
	/* Intermission. */
	CHECK(TextEntrySessionLive(STATUS_LevelEnd, NETWORK_CONNECTED, 1), "level end: editor");
	CHECK(TextEntrySessionLive(STATUS_ViewingScore, NETWORK_DISCONNECTED, 0), "score: editor");
	CHECK(TextEntrySessionLive(STATUS_WaitingAfterScore, NETWORK_DISCONNECTED, 0), "after score: editor");
	CHECK(TextEntrySessionLive(STATUS_BetweenLevels, NETWORK_CONNECTED, 1), "between levels with peers: editor");
	/* A remote player listed always counts. */
	CHECK(TextEntrySessionLive(STATUS_Title, NETWORK_DISCONNECTED, 1), "player listed: editor");
	/* A failed synch still has its socket. */
	CHECK(TextEntrySessionLive(STATUS_Title, NETWORK_SYNCH_FAILED, 0), "synch failed: editor");
	/* Disconnect: network_cleanup sets DISCONNECTED, the title takes over. */
	CHECK(!TextEntrySessionLive(STATUS_Title, NETWORK_DISCONNECTED, 0), "after disconnect: system keyboard");
	CHECK(!TextEntrySessionLive(STATUS_Left, NETWORK_DISCONNECTED, 0), "left: system keyboard");
	/* Single player never counts. */
	CHECK(!TextEntrySessionLive(STATUS_SinglePlayer, NETWORK_DISCONNECTED, 0), "single player: system keyboard");
	CHECK(!TextEntrySessionLive(STATUS_BetweenLevels, NETWORK_DISCONNECTED, 0), "single-player between levels: system keyboard");
	CHECK(!TextEntrySessionLive(STATUS_ViewingStats, NETWORK_DISCONNECTED, 0), "single-player stats: system keyboard");
}

int main(void)
{
	test_session_predicate();
	if (failures)
	{
		printf("test_text_entry: %d failure(s)\n", failures);
		return 1;
	}
	printf("test_text_entry: all passed\n");
	return 0;
}
