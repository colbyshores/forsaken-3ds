/* test_net_wire.cpp -- byte fixtures for the multiplayer wire records
 *
 * Each fixture builds the canonical bytes of one record by hand: every field
 * written at its offset from tests/net_wire_manifest.golden (the desktop
 * layout at f267f915), little-endian, IEEE-754 floats, padding zero. Then it
 * checks both directions against the real record types:
 *   encode -- a zeroed record with its fields assigned, as the senders do,
 *             must equal the canonical bytes;
 *   decode -- the canonical bytes copied into an aligned record must read
 *             back as the intended values.
 * The values are asymmetric and nonzero (distinct bytes per field, negative
 * shorts, fractional floats) so a swapped axis, field, sign or byte order
 * cannot pass. The fixtures cover the spec's set: a named mesh peer, an
 * advertised port, the transport connect/ID/punch records, a join request,
 * initialization, full and short movement, a firing update, status, chat and
 * a late-join world-state record. net_wire_manifest pins every other offset,
 * for the host and (with devkitARM) for the 3DS compiler.
 */

#include <stdio.h>
#include <string.h>
#include "net/networking.h"
#include "net/p2p_wire.h"

static int failures = 0;

#define CHECK( cond ) do { if( !( cond ) ) { printf( "  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond ); failures++; } } while( 0 )

struct Canon {
	unsigned char b[ MAX_BUFFER_SIZE ];
	size_t n;
};

static void canon_init( Canon & c, size_t n ) { memset( c.b, 0, sizeof( c.b ) ); c.n = n; }
static void put8( Canon & c, size_t off, unsigned v ) { c.b[off] = (unsigned char) v; }
static void put16( Canon & c, size_t off, unsigned v ) { put8( c, off, v & 0xff ); put8( c, off + 1, ( v >> 8 ) & 0xff ); }
static void put32( Canon & c, size_t off, uint32_t v ) { put16( c, off, v & 0xffff ); put16( c, off + 2, v >> 16 ); }
static void putf( Canon & c, size_t off, float f ) { uint32_t u; memcpy( &u, &f, 4 ); put32( c, off, u ); }
static void putvec( Canon & c, size_t off, float x, float y, float z ) { putf( c, off, x ); putf( c, off + 4, y ); putf( c, off + 8, z ); }
static void putsvec( Canon & c, size_t off, int x, int y, int z ) { put16( c, off, (uint16_t) x ); put16( c, off + 2, (uint16_t) y ); put16( c, off + 4, (uint16_t) z ); }
static void putbytes( Canon & c, size_t off, const void * p, size_t n ) { memcpy( c.b + off, p, n ); }

static void check_bytes( const char * name, const void * rec, size_t n, const Canon & c )
{
	const unsigned char * p = (const unsigned char *) rec;
	if( n != c.n )
	{
		printf( "  FAIL %s: record is %zu bytes, canonical %zu\n", name, n, c.n );
		failures++;
		return;
	}
	for( size_t i = 0; i < n; i++ )
	{
		if( p[i] != c.b[i] )
		{
			printf( "  FAIL %s: byte %zu is %02x, canonical %02x\n", name, i, p[i], c.b[i] );
			failures++;
			return;
		}
	}
}

/* decode: the canonical bytes into a properly aligned record */
#define DECODE( T, var, canon ) T var; memset( &var, 0xa5, sizeof( var ) ); memcpy( &var, (canon).b, sizeof( var ) )

/* ---- transport (channel 0) ------------------------------------------- */

static void fixture_p2p_name( void )
{
	Canon c; canon_init( c, 20 );
	put32( c, 0, NAME );
	putbytes( c, 4, "Pilot-A3ds", 10 );

	p2p_name_packet_t p; memset( &p, 0, sizeof( p ) );
	p.type = NAME;
	memcpy( p.name, "Pilot-A3ds", 10 );
	check_bytes( "p2p NAME", &p, sizeof( p ), c );

	DECODE( p2p_name_packet_t, d, c );
	CHECK( d.type == NAME );
	CHECK( !strcmp( d.name, "Pilot-A3ds" ) );
}

static void fixture_p2p_connect_port( void )
{
	Canon c; canon_init( c, 8 );
	put32( c, 0, CONNECT_PORT );
	put32( c, 4, 23017 );

	p2p_number_packet_t p; memset( &p, 0, sizeof( p ) );
	p.type = CONNECT_PORT;
	p.number = 23017;
	check_bytes( "p2p CONNECT_PORT", &p, sizeof( p ), c );

	DECODE( p2p_number_packet_t, d, c );
	CHECK( d.type == CONNECT_PORT );
	CHECK( d.number == 23017 );
}

static void fixture_p2p_ids( void )
{
	Canon c; canon_init( c, 8 );
	put32( c, 0, YOUR_ID );
	put8( c, 4, 0xc7 );

	p2p_id_packet_t p; memset( &p, 0, sizeof( p ) );
	p.type = YOUR_ID;
	p.id = 0xc7;
	check_bytes( "p2p YOUR_ID", &p, sizeof( p ), c );

	DECODE( p2p_id_packet_t, d, c );
	CHECK( d.type == YOUR_ID );
	CHECK( d.id == 0xc7 );

	Canon b; canon_init( b, 4 );
	put32( b, 0, ACK_MY_ID );
	p2p_packet_t bare; bare.type = ACK_MY_ID;
	check_bytes( "p2p ACK_MY_ID", &bare, sizeof( bare ), b );
}

static void fixture_p2p_connect( void )
{
	/* 192.168.4.20, port 2301, peer id 3: host in network order, port LE */
	Canon c; canon_init( c, 16 );
	put32( c, 0, CONNECT );
	put8( c, 4, 192 ); put8( c, 5, 168 ); put8( c, 6, 4 ); put8( c, 7, 20 );
	put16( c, 8, 2301 );
	put8( c, 12, 3 );

	p2p_connect_packet_t p; memset( &p, 0, sizeof( p ) );
	p.type = CONNECT;
	memcpy( &p.address.host, "\xc0\xa8\x04\x14", 4 );
	p.address.port = 2301;
	p.id = 3;
	check_bytes( "p2p CONNECT", &p, sizeof( p ), c );

	DECODE( p2p_connect_packet_t, d, c );
	CHECK( d.type == CONNECT );
	CHECK( !memcmp( &d.address.host, "\xc0\xa8\x04\x14", 4 ) );
	CHECK( d.address.port == 2301 );
	CHECK( d.id == 3 );
}

static void fixture_p2p_punch( void )
{
	/* seen at 10.0.0.7:40123, listening on 2302 */
	Canon c; canon_init( c, 16 );
	put32( c, 0, NAT_PUNCH_THROUGH_LIST );
	put8( c, 4, 10 ); put8( c, 5, 0 ); put8( c, 6, 0 ); put8( c, 7, 7 );
	put16( c, 8, 40123 );
	put16( c, 12, 2302 );

	p2p_punch_packet_t p; memset( &p, 0, sizeof( p ) );
	p.type = NAT_PUNCH_THROUGH_LIST;
	memcpy( &p.address.host, "\x0a\x00\x00\x07", 4 );
	p.address.port = 40123;
	p.connect_port = 2302;
	check_bytes( "p2p NAT_PUNCH_THROUGH_LIST", &p, sizeof( p ), c );

	DECODE( p2p_punch_packet_t, d, c );
	CHECK( d.type == NAT_PUNCH_THROUGH_LIST );
	CHECK( d.address.port == 40123 );
	CHECK( d.connect_port == 2302 );
}

/* ---- game messages (channels 1 and 2) -------------------------------- */

static void fixture_hereiam( void )
{
	Canon c; canon_init( c, 3 );
	put8( c, 0, MSG_HEREIAM ); put8( c, 1, UNASSIGNED_SHIP ); put8( c, 2, 118 );

	HEREIAMMSG m; memset( &m, 0, sizeof( m ) );
	m.MsgCode = MSG_HEREIAM;
	m.WhoIAm = UNASSIGNED_SHIP;
	m.MPVersion = 118;
	check_bytes( "HEREIAMMSG", &m, sizeof( m ), c );

	DECODE( HEREIAMMSG, d, c );
	CHECK( d.MsgCode == MSG_HEREIAM && d.WhoIAm == UNASSIGNED_SHIP && d.MPVersion == 118 );
}

static void fixture_init( void )
{
	Canon c; canon_init( c, 408 );
	INITMSG m; memset( &m, 0, sizeof( m ) );
	int i, j;

	put8( c, 0, MSG_INIT ); m.MsgCode = MSG_INIT;
	for( i = 0; i < MAX_PLAYERS; i++ )
	{
		put8( c, 1 + i, ( i & 1 ) ); m.PlayerReady[i] = ( i & 1 );
		put8( c, 29 + i, 0x40 + i ); m.TeamNumber[i] = 0x40 + i;
		put8( c, 45 + i, 0x60 + i ); m.GameStatus[i] = 0x60 + i;
		put8( c, 320 + i, 0x80 + i ); m.BonusStats[i] = 0x80 + i;
		put8( c, 336 + i, 0xa0 + i ); m.KillCounter[i] = 0xa0 + i;
		for( j = 0; j < MAX_PLAYERS; j++ )
		{
			put8( c, 64 + i * MAX_PLAYERS + j, ( i * 16 + j + 1 ) & 0xff );
			m.KillStats[i][j] = ( i * 16 + j + 1 ) & 0xff;
		}
	}
	put8( c, 17, 2 ); m.RandomPickups = 2;
	put8( c, 18, 3 ); m.TeamGame = 3;
	put8( c, 19, 4 ); m.CaptureTheFlag = 4;
	put8( c, 20, 5 ); m.CTF = 5;
	put8( c, 21, 6 ); m.BountyHunt = 6;
	put8( c, 22, 7 ); m.ResetKillsPerLevel = 7;
	put8( c, 23, 8 ); m.UseShortPackets = 8;
	put8( c, 24, 9 ); m.WhoIAm = 9;			// the sender (host's ship slot)
	put8( c, 25, 10 ); m.YouAre = 10;		// the joiner's slot
	put8( c, 26, 11 ); m.OverallGameStatus = 11;
	put8( c, 27, 12 ); m.NumPrimaryPickups = 12;
	put8( c, 28, 13 ); m.MaxKills = 13;
	put8( c, 61, 14 ); m.ColPerspective = 14;
	put8( c, 62, 15 ); m.CTF_Type = 15;
	put8( c, 63, 16 ); m.TimeLimit = 16;
	put16( c, 352, 0x0102 ); m.RandomStartPosModify = 0x0102;
	put16( c, 354, 0x1234 ); m.Seed1 = 0x1234;
	put16( c, 356, 0xbeef ); m.Seed2 = 0xbeef;
	put16( c, 358, (uint16_t) -3 ); m.GoalScore = -3;
	put16( c, 360, 0x7f01 ); m.BountyBonusInterval = 0x7f01;
	put32( c, 364, 0x89abcdefu ); m.PickupFlags[0] = 0x89abcdefu;
	put32( c, 368, 0x01234567u ); m.PickupFlags[1] = 0x01234567u;
	putf( c, 372, 4.25F ); m.NetUpdateInterval = 4.25F;
	putbytes( c, 376, "nps-sp01", 8 ); memcpy( m.LevelName, "nps-sp01", 8 );
	check_bytes( "INITMSG", &m, sizeof( m ), c );

	DECODE( INITMSG, d, c );
	CHECK( d.MsgCode == MSG_INIT );
	CHECK( d.WhoIAm == 9 && d.YouAre == 10 );
	CHECK( d.PlayerReady[0] == 0 && d.PlayerReady[1] == 1 && d.PlayerReady[15] == 1 );
	CHECK( d.TeamNumber[3] == 0x43 && d.GameStatus[15] == 0x6f );
	CHECK( d.KillStats[2][5] == 2 * 16 + 5 + 1 );		// off-diagonal, row 2
	CHECK( d.KillStats[15][0] == ( ( 15 * 16 + 1 ) & 0xff ) );
	CHECK( d.BonusStats[7] == 0x87 && d.KillCounter[9] == 0xa9 );
	CHECK( d.RandomStartPosModify == 0x0102 && d.Seed1 == 0x1234 && d.Seed2 == 0xbeef );
	CHECK( d.GoalScore == -3 && d.BountyBonusInterval == 0x7f01 );
	CHECK( d.PickupFlags[0] == 0x89abcdefu && d.PickupFlags[1] == 0x01234567u );
	CHECK( d.NetUpdateInterval == 4.25F );
	CHECK( !strcmp( d.LevelName, "nps-sp01" ) );
	CHECK( d.ColPerspective == 14 && d.CTF_Type == 15 && d.TimeLimit == 16 );
}

static void fixture_status( void )
{
	Canon c; canon_init( c, 24 );
	put8( c, 0, MSG_STATUS ); put8( c, 1, 5 );
	put32( c, 4, 1 );			// IsHost (net_bool_t is an int)
	put8( c, 8, 0x21 ); put8( c, 9, 2 );
	put32( c, 12, 1 );			// IAmReady
	put8( c, 16, 31 ); put8( c, 17, 4 ); put8( c, 18, 6 ); put8( c, 19, 9 ); put8( c, 20, 13 );

	STATUSMSG m; memset( &m, 0, sizeof( m ) );
	m.MsgCode = MSG_STATUS; m.WhoIAm = 5; m.IsHost = 1; m.Status = 0x21; m.TeamNumber = 2;
	m.IAmReady = 1; m.Pickups = 31; m.RegenSlots = 4; m.Mines = 6; m.Triggers = 9; m.TrigVars = 13;
	check_bytes( "STATUSMSG", &m, sizeof( m ), c );

	DECODE( STATUSMSG, d, c );
	CHECK( d.WhoIAm == 5 && d.IsHost == 1 && d.Status == 0x21 && d.TeamNumber == 2 && d.IAmReady == 1 );
	CHECK( d.Pickups == 31 && d.RegenSlots == 4 && d.Mines == 6 && d.Triggers == 9 && d.TrigVars == 13 );
}

static void fixture_update( void )
{
	Canon c; canon_init( c, 68 );
	put8( c, 0, MSG_UPDATE ); put8( c, 1, 4 );
	put32( c, 4 + 0, 0x40021c05u );			// Flags
	put8( c, 4 + 4, 0x12 ); put8( c, 4 + 5, 37 );	// Status, GroupImIn
	putvec( c, 4 + 8, 1024.5F, -768.25F, 3.0F );	// Pos
	putvec( c, 4 + 20, 0.5F, -0.125F, 2.75F );		// Move_Off
	putvec( c, 4 + 32, -1.5F, 0.25F, 7.0F );		// Angle
	put16( c, 4 + 44, (uint16_t) -1234 );			// Bank
	putf( c, 4 + 48, 0.875F ); putf( c, 4 + 52, -0.25F ); putf( c, 4 + 56, 0.375F ); putf( c, 4 + 60, -0.0625F );	// Quat w x y z

	UPDATEMSG m; memset( &m, 0, sizeof( m ) );
	m.MsgCode = MSG_UPDATE; m.WhoIAm = 4;
	m.ShortGlobalShip.Flags = 0x40021c05u;
	m.ShortGlobalShip.Status = 0x12; m.ShortGlobalShip.GroupImIn = 37;
	m.ShortGlobalShip.Pos = { 1024.5F, -768.25F, 3.0F };
	m.ShortGlobalShip.Move_Off = { 0.5F, -0.125F, 2.75F };
	m.ShortGlobalShip.Angle = { -1.5F, 0.25F, 7.0F };
	m.ShortGlobalShip.Bank = -1234;
	m.ShortGlobalShip.Quat.w = 0.875F; m.ShortGlobalShip.Quat.x = -0.25F;
	m.ShortGlobalShip.Quat.y = 0.375F; m.ShortGlobalShip.Quat.z = -0.0625F;
	check_bytes( "UPDATEMSG", &m, sizeof( m ), c );

	DECODE( UPDATEMSG, d, c );
	CHECK( d.WhoIAm == 4 && d.ShortGlobalShip.Flags == 0x40021c05u );
	CHECK( d.ShortGlobalShip.Pos.x == 1024.5F && d.ShortGlobalShip.Pos.y == -768.25F && d.ShortGlobalShip.Pos.z == 3.0F );
	CHECK( d.ShortGlobalShip.Move_Off.y == -0.125F && d.ShortGlobalShip.Angle.z == 7.0F );
	CHECK( d.ShortGlobalShip.Bank == -1234 );
	CHECK( d.ShortGlobalShip.Quat.w == 0.875F && d.ShortGlobalShip.Quat.z == -0.0625F );
}

static void fixture_very_short_update( void )
{
	Canon c; canon_init( c, 40 );
	put8( c, 0, MSG_VERYSHORTUPDATE ); put8( c, 1, 11 );
	put32( c, 4, 0x00048402u );
	put8( c, 8, 0x13 ); put8( c, 9, 201 );
	putsvec( c, 10, 3071, -2012, -7426 );		// Pos
	putsvec( c, 16, -32767, 129, 16000 );		// Move_Off (unit, x32767)
	putsvec( c, 22, 700, -701, 2 );				// Angle
	put16( c, 28, (uint16_t) -32000 );			// Bank
	put16( c, 30, 513 );						// Move_Off_Scalar
	putsvec( c, 32, 32767, -3, 4 ); put16( c, 38, (uint16_t) -5 );	// Quat w x y z

	VERYSHORTUPDATEMSG m; memset( &m, 0, sizeof( m ) );
	m.MsgCode = MSG_VERYSHORTUPDATE; m.WhoIAm = 11;
	m.ShortGlobalShip.Flags = 0x00048402u;
	m.ShortGlobalShip.Status = 0x13; m.ShortGlobalShip.GroupImIn = 201;
	m.ShortGlobalShip.Pos = { 3071, -2012, -7426 };
	m.ShortGlobalShip.Move_Off = { -32767, 129, 16000 };
	m.ShortGlobalShip.Angle = { 700, -701, 2 };
	m.ShortGlobalShip.Bank = -32000;
	m.ShortGlobalShip.Move_Off_Scalar = 513;
	m.ShortGlobalShip.Quat = { 32767, -3, 4, -5 };
	check_bytes( "VERYSHORTUPDATEMSG", &m, sizeof( m ), c );

	DECODE( VERYSHORTUPDATEMSG, d, c );
	CHECK( d.ShortGlobalShip.Pos.x == 3071 && d.ShortGlobalShip.Pos.y == -2012 && d.ShortGlobalShip.Pos.z == -7426 );
	CHECK( d.ShortGlobalShip.Move_Off.x == -32767 && d.ShortGlobalShip.Bank == -32000 );
	CHECK( d.ShortGlobalShip.Move_Off_Scalar == 513 );
	CHECK( d.ShortGlobalShip.Quat.w == 32767 && d.ShortGlobalShip.Quat.z == -5 );
}

static void fixture_very_short_fupdate( void )
{
	Canon c; canon_init( c, 44 );
	put8( c, 0, MSG_VERYSHORTFUPDATE ); put8( c, 1, 2 );
	put32( c, 4, 0x0000a001u );
	put8( c, 8, 3 ); put8( c, 9, 7 ); put8( c, 10, 99 ); put8( c, 11, 2 );	// Primary Secondary GroupImIn PrimPowerLevel
	putsvec( c, 12, -100, 200, -300 );
	putsvec( c, 18, 1, -2, 3 );
	putsvec( c, 24, -4, 5, -6 );
	put16( c, 30, 77 );
	put16( c, 32, 640 );
	putsvec( c, 34, 9, -10, 11 ); put16( c, 40, (uint16_t) -12 );

	VERYSHORTFUPDATEMSG m; memset( &m, 0, sizeof( m ) );
	m.MsgCode = MSG_VERYSHORTFUPDATE; m.WhoIAm = 2;
	m.ShortGlobalShip.Flags = 0x0000a001u;
	m.ShortGlobalShip.Primary = 3; m.ShortGlobalShip.Secondary = 7;
	m.ShortGlobalShip.GroupImIn = 99; m.ShortGlobalShip.PrimPowerLevel = 2;
	m.ShortGlobalShip.Pos = { -100, 200, -300 };
	m.ShortGlobalShip.Move_Off = { 1, -2, 3 };
	m.ShortGlobalShip.Angle = { -4, 5, -6 };
	m.ShortGlobalShip.Bank = 77;
	m.ShortGlobalShip.Move_Off_Scalar = 640;
	m.ShortGlobalShip.Quat = { 9, -10, 11, -12 };
	check_bytes( "VERYSHORTFUPDATEMSG", &m, sizeof( m ), c );

	DECODE( VERYSHORTFUPDATEMSG, d, c );
	CHECK( d.ShortGlobalShip.Primary == 3 && d.ShortGlobalShip.Secondary == 7 && d.ShortGlobalShip.PrimPowerLevel == 2 );
	CHECK( d.ShortGlobalShip.Pos.z == -300 && d.ShortGlobalShip.Quat.z == -12 );
}

static void fixture_text( void )
{
	Canon c; canon_init( c, 515 );
	put8( c, 0, MSG_TEXTMSG ); put8( c, 1, 6 );
	putbytes( c, 2, "gg from the 3ds", 15 );
	put8( c, 514, TEXTMSGTYPE_TitleMessage );

	TEXTMSG m; memset( &m, 0, sizeof( m ) );
	m.MsgCode = MSG_TEXTMSG; m.WhoIAm = 6;
	memcpy( m.Text, "gg from the 3ds", 15 );
	m.TextMsgType = TEXTMSGTYPE_TitleMessage;
	check_bytes( "TEXTMSG", &m, sizeof( m ), c );

	DECODE( TEXTMSG, d, c );
	CHECK( d.WhoIAm == 6 && !strcmp( d.Text, "gg from the 3ds" ) && d.TextMsgType == TEXTMSGTYPE_TitleMessage );
}

static void fixture_short_mine( void )
{
	/* late join: one mine of a list of 7 */
	Canon c; canon_init( c, 232 );
	put8( c, 0, MSG_SHORTMINE ); put8( c, 1, 0 ); put8( c, 2, 1 ); put8( c, 3, 7 );
	put16( c, 4 + 0, 1 ); put16( c, 4 + 2, 3 ); put16( c, 4 + 4, 0x0fed ); put16( c, 4 + 6, 42 );
	putvec( c, 4 + 8, -512.5F, 64.0F, 1.25F );
	putvec( c, 4 + 20, 0.0F, -2.0F, 0.5F );
	putvec( c, 4 + 32, 0.6F, 0.0F, -0.8F );
	putvec( c, 4 + 44, 0.0F, 1.0F, 0.0F );
	putvec( c, 4 + 56, -0.8F, 0.0F, 0.6F );
	put16( c, 4 + 68, 23 );
	putf( c, 4 + 72, 1777.5F );

	SHORTMINEMSG m; memset( &m, 0, sizeof( m ) );
	m.MsgCode = MSG_SHORTMINE; m.WhoIAm = 0; m.HowManyMines = 1; m.Mines = 7;
	SHORTMINE & s = m.ShortMine[0];
	s.OwnerType = 1; s.Owner = 3; s.BulletID = 0x0fed; s.Group = 42;
	s.Pos = { -512.5F, 64.0F, 1.25F };
	s.Offset = { 0.0F, -2.0F, 0.5F };
	s.Dir = { 0.6F, 0.0F, -0.8F };
	s.UpVector = { 0.0F, 1.0F, 0.0F };
	s.DropDir = { -0.8F, 0.0F, 0.6F };
	s.Weapon = 23;
	s.LifeCount = 1777.5F;
	check_bytes( "SHORTMINEMSG", &m, sizeof( m ), c );

	DECODE( SHORTMINEMSG, d, c );
	CHECK( d.HowManyMines == 1 && d.Mines == 7 );
	CHECK( d.ShortMine[0].BulletID == 0x0fed && d.ShortMine[0].Group == 42 && d.ShortMine[0].Weapon == 23 );
	CHECK( d.ShortMine[0].Pos.x == -512.5F && d.ShortMine[0].DropDir.z == 0.6F && d.ShortMine[0].LifeCount == 1777.5F );
	CHECK( d.ShortMine[1].Owner == 0 && d.ShortMine[2].LifeCount == 0.0F );
}

static void fixture_ship_health( void )
{
	Canon c; canon_init( c, 4 );
	put8( c, 0, MSG_SHIPHEALTH ); put8( c, 1, 14 ); put8( c, 2, 200 ); put8( c, 3, 17 );

	SHIPHEALTHMSG m;
	m.MsgCode = MSG_SHIPHEALTH; m.WhoIAm = 14; m.Hull = 200; m.Shield = 17;
	check_bytes( "SHIPHEALTHMSG", &m, sizeof( m ), c );
}

int main( void )
{
	fixture_p2p_name();
	fixture_p2p_connect_port();
	fixture_p2p_ids();
	fixture_p2p_connect();
	fixture_p2p_punch();
	fixture_hereiam();
	fixture_init();
	fixture_status();
	fixture_update();
	fixture_very_short_update();
	fixture_very_short_fupdate();
	fixture_text();
	fixture_short_mine();
	fixture_ship_health();

	if( failures )
	{
		printf( "test_net_wire: %d FAILED\n", failures );
		return 1;
	}
	printf( "test_net_wire: all fixtures pass (14 records, encode + decode)\n" );
	return 0;
}
