#pragma once

/* msg_check.h -- range checks on the body of a received game message
 *
 * EvaluateMessageRejected (networking.cpp) checks a message's type, exact
 * size and sender slot. The handlers behind it also use other fields of the
 * body as array indices, counts, pointer offsets and divisors: a pickup
 * type indexes PickupAttribs[], a group the per-group tables, a killer slot
 * the kill table, a trigger-mod index becomes a pointer, a float becomes an
 * int. A peer on the internet controls every one of those bytes, so
 * MsgCheckFields checks each such field against the range the game itself
 * sends -- the sentinels it uses included (INDEX_NONE, -1, 255, MAX_PLAYERS
 * for a death no player caused) -- and the whole message is dropped if one
 * is out of range. It reads nothing but the message and the limits it is
 * given, so tests/test_net_check.cpp exercises it field by field.
 *
 * The limits come from the running game (MsgCheckLimitsNow in
 * networking.cpp): the loaded level's table sizes, what this machine still
 * expects of the late-join lists, and the engine's fixed array sizes.
 */

#include "net/networking.h"

struct MsgCheckLimits {
	/* the sender, as EvaluateMessageRejected validated it */
	int sender;
	bool from_host;

	/* the loaded level; with none loaded (or one still loading) a group
	 * is only checked against MAXGROUPS, a trigger mod not at all and the
	 * table sizes are -1 (the late-join lists, which are written into
	 * them, never come without a level) */
	int groups;					// valid groups [0, groups): num_groups, or MAXGROUPS
	int regen_points;			// NumRegenPoints, or -1
	int trig_mods;				// NumOfTrigMods, or INDEX_NONE (unchecked)
	int triggers;				// NumOfTriggers, or -1
	int trig_vars;				// NumOfTrigVars, or -1
	int goals;					// NumGoals; 0 = no CTF goals

	/* late-join list sections this machine still expects (Ships[WhoIAm]) */
	int pickup_sections_left;
	int regen_sections_left;
	int mine_sections_left;
	int trigger_sections_left;
	int trigvar_sections_left;

	/* engine table sizes and ids */
	int pickup_types;			// PICKUP_Flag4 + 1: the 1998 types are 0 .. pickup_types-1
	int pickup_n64_first;		// PICKUP_StablizerCrystal .. PICKUP_BlackHoleGunPart4: the N64 types
	int pickup_n64_last;		// (the tables are MAXPICKUPTYPES long; the types between are none)
	int bgobjects;				// MAXBGOBJECTS
	int primary_weapons;		// TOTALPRIMARYWEAPONS
	int secondary_weapons;		// TOTALSECONDARYWEAPONS
	int power_levels;			// MAXPOWERLEVELS
	int enemies;				// MAXENEMIES
	int owner_ship;				// OWNER_SHIP
	int owner_kinds;			// OWNER_MINE + 1: owner types are 0 .. owner_kinds-1
	int player_primaries;		// MAXPRIMARYWEAPONS: fire ids 0..n-1
	int primary_fire_alt1;		// NME_LIGHTNING, also sent as a fire id
	int primary_fire_alt2;		// NME_POWERLASER
	int player_secondaries;		// MAXSECONDARYWEAPONS
	int secondary_fire_first;	// ENEMYSPIRALMISSILE .. ENEMYFIREBALL, also sent as fire ids
	int secondary_fire_last;
	int first_mine;				// PURGEMINE .. SPIDERMINE
	int last_mine;
	int pine_missile;			// PINEMISSILE
	int titan_shrapnel;			// TITANSTARSHRAPNEL
};

// nullptr when every checked field is in range, otherwise the name of the
// first field that is not ("SHIPDIED.WhoKilledMe"). The type and size must
// already have been checked.
const char * MsgCheckFields( const BYTE * msg, const MsgCheckLimits & limits );

// one of the STATUS_* values (main.h)
bool MsgCheckStatus( int status );

// A ship update's SHIP_IsHost is its sender's own claim to be the host.
// Unless the message came from the host's connection (from_host), the bit is
// cleared in the message; true when a claim was cleared. Every other message
// is left as it is.
bool MsgClearForeignHostClaim( BYTE * msg, bool from_host );
