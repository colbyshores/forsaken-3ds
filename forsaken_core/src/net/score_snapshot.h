#pragma once

/* score_snapshot.h -- the late-join score snapshot (MSG_SCORESNAPSHOT)
 *
 * A player joining a match in progress gets the scores in MSG_INIT, sent
 * when it asks for a player number. That copy is incomplete: the kill table
 * travels as BYTE[16][16] and GameStats copies its first 256 bytes, which
 * are the first 64 ints of the int[17][17] table (killer rows 0 to 2 and 13
 * entries of row 3; the bonus and kill-run tables likewise give their first
 * four entries); and every kill between that moment and the joiner reaching
 * play is lost, because a joiner ignores MSG_SHIPDIED until then.
 *
 * The snapshot carries the host's whole kill table, bonus points and kill
 * runs as absolute 32-bit values, in SCORE_SNAPSHOT_PIECES messages of
 * SCORE_SNAPSHOT_ROWS killer rows (a message must fit the receive buffer),
 * all with one snapshot id. The host sends it when a joiner reports
 * STATUS_Normal, and only to a joiner whose build said it takes one (the
 * CAPABILITIES record, network_player_can_snapshot_scores); the joiner
 * replaces its tables when the last piece of an id is in, while in play.
 * Between builds without it nothing changes: the MSG_INIT copy as before.
 *
 * One latency window remains. A kill that happens within one network
 * latency of the host taking the snapshot can reach the joiner on the other
 * side of it: its MSG_SHIPDIED arriving after the snapshot although the host
 * had counted it (counted twice), or before the snapshot although the host
 * had not (lost).
 *
 * Pure functions of the message and the tables, so tests/test_score_snapshot.cpp
 * runs them on the host.
 */

#include "net/networking.h"

struct ScoreTables {
	int kills[ MAX_PLAYERS + 1 ][ MAX_PLAYERS + 1 ];	// [killer][victim]; killer MAX_PLAYERS: no ship
	int bonus[ MAX_PLAYERS + 1 ];					// bonus points
	int counter[ MAX_PLAYERS + 1 ];					// kills this life
};

// the killer rows of a piece
int ScoreSnapshotRows( int piece );

// piece `piece` of snapshot `id` of the tables, from slot `sender`
void ScoreSnapshotPack( SCORESNAPSHOTMSG & msg, BYTE sender, BYTE id, int piece, const ScoreTables & tables );

/* The pieces of the snapshot being received. add() takes a piece that
 * MsgCheckFields has range-checked; a piece of a new id starts over. It
 * returns true when the piece completes its snapshot, which tables() then
 * holds, and starts over for the next one. */
class ScoreSnapshotAssembly {
	public:
	bool add( const SCORESNAPSHOTMSG & msg );
	const ScoreTables & tables() const { return assembled; }

	private:
	int id = -1;
	unsigned have = 0;			// a bit per piece in
	ScoreTables assembled = {};
};
