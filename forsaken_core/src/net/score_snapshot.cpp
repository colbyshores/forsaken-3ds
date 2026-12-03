/* score_snapshot.cpp -- the late-join score snapshot; see score_snapshot.h */

#include "net/score_snapshot.h"

static_assert( SCORE_SNAPSHOT_PIECES * SCORE_SNAPSHOT_ROWS >= MAX_PLAYERS + 1, "the pieces cover every killer row" );
static_assert( SCORE_SNAPSHOT_PIECES <= 8, "a bit per piece" );

int ScoreSnapshotRows( int piece )
{
	int first = piece * SCORE_SNAPSHOT_ROWS;
	int rows = MAX_PLAYERS + 1 - first;
	return rows < SCORE_SNAPSHOT_ROWS ? rows : SCORE_SNAPSHOT_ROWS;
}

void ScoreSnapshotPack( SCORESNAPSHOTMSG & msg, BYTE sender, BYTE id, int piece, const ScoreTables & tables )
{
	int first = piece * SCORE_SNAPSHOT_ROWS;
	int rows = ScoreSnapshotRows( piece );

	memset( &msg, 0, sizeof( msg ) );
	msg.MsgCode = MSG_SCORESNAPSHOT;
	msg.WhoIAm = sender;
	msg.Snapshot = id;
	msg.Piece = (BYTE) piece;
	msg.Rows = (BYTE) rows;
	for( int r = 0; r < rows; r++ )
	{
		for( int v = 0; v < MAX_PLAYERS + 1; v++ )
			msg.KillStats[r][v] = tables.kills[ first + r ][v];
		msg.BonusStats[r] = tables.bonus[ first + r ];
		msg.KillCounter[r] = tables.counter[ first + r ];
	}
}

bool ScoreSnapshotAssembly::add( const SCORESNAPSHOTMSG & msg )
{
	int first = msg.Piece * SCORE_SNAPSHOT_ROWS;

	if( msg.Snapshot != id )
	{
		id = msg.Snapshot;
		have = 0;
	}
	for( int r = 0; r < msg.Rows; r++ )
	{
		for( int v = 0; v < MAX_PLAYERS + 1; v++ )
			assembled.kills[ first + r ][v] = msg.KillStats[r][v];
		assembled.bonus[ first + r ] = msg.BonusStats[r];
		assembled.counter[ first + r ] = msg.KillCounter[r];
	}
	have |= 1u << msg.Piece;
	if( have != ( 1u << SCORE_SNAPSHOT_PIECES ) - 1 )
		return false;
	id = -1;
	have = 0;
	return true;
}
