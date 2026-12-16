#pragma once

/* enemies.h -- enemy types, the enemy pool, spawning and per-frame enemy AI
 *
 * EnemyTypes[] is the per-type table (model file, control type, guns, fire
 * points, AI behaviour). It has a static initializer for the 1998 IDs 0..55;
 * on each single-player level load PreLoadEnemies re-reads
 * data/txt/enemies.txt over it (and over GunTypes[]) and, under
 * EDITION_REMASTER, fills IDs 100..108 by copying a 1998 type and overriding
 * its model and a few fields. The other slots stay empty. Enemies only exist
 * in single player: PreLoadEnemies and LoadEnemies do nothing in other modes.
 *
 * Enemies[MAXENEMIES] is a pool with used/free lists (FirstEnemyUsed) and a
 * per-group list (EnemyGroups[]); it is per level. PreLoadEnemies reads the
 * level .NME to register enemy models in ModelNames[]; after the models load,
 * LoadEnemies reads the .NME again and spawns each record through
 * InitOneEnemy. A .NME type that is out of range or has no model is replaced
 * by the first populated type rather than skipped. ProcessEnemies runs once
 * per frame: it calls the ControlType handler, turns the guns, advances
 * component animation and copies the result into Models[]. KillUsedEnemy
 * drops the held pickup, fires the enemy's trigger mod and frees its guns,
 * model and components.
 *
 * Each GUNOBJECT has GunNum = 2 * gun index; Object.UserContComps[GunNum] is
 * the gun's yaw component and [GunNum + 1] its pitch component. When neither
 * is set the gun fires along the body matrix. EnableEnemy (trigger-driven)
 * indexes Enemies[] directly by the enemy's position in the .NME file.
 */

#include "game/main.h"
#include "world/node.h"
#include "game/triggers.h"
#include "game/camera.h"

/*===================================================================
	Defines
===================================================================*/
constexpr int MAXGUNSPERENEMY = 5;


/*===================================================================
	Structures
===================================================================*/
/* a gun's muzzles; FirePosCount and a bullet's FirePoint number them */
constexpr int MAXFIREPOINTS = 6;

struct FIREPOS {
	int16_t	NumPoints;
	VECTOR	Points[ MAXFIREPOINTS ];
	VECTOR	Dir[ MAXFIREPOINTS ];
};

constexpr auto ENEMY_TAUNT_PAUSE = 600.0F;

struct ENEMY {
	bool	Used;
	bool	Alive;			// Am I Alive or dead
	bool	CompCollision;
	OBJECT	Object;
	u_int16_t	Type;
	u_int32_t	AIMoveFlags;
	u_int32_t	AIFlags;
	VECTOR	AI_Angle;
	float	Timer;
	float	ThinkTimer;			// Is It Time for me to have a bit of a think???
	float	AIMoveRestrictClearTime; // how long before I Clear my movement restrictions???
	float	IveBeenHitTimer;	// if this is non zero then I can go for the player even if im out of range...

	void *	TShip;
	void *	TNode;

	void *	NextTNode;		// What node Im Trying to get nearest to....after my current TNode...
	void *	LastTNode;		// What node I was nearest to before my Next Target Node...

	float	LastDistance;
	BYTE	LastPrimaryFiredAtMe;
	BYTE	LastSecondaryFiredAtMe;
	float	Viewcone;
	u_int16_t	PickupHeld;				// When I Die do I Release a Pickup???

	VECTOR	TargetingPos;
	VECTOR	TargetingDir;

	VECTOR	MinePos;
	float	MineDistance;
	u_int16_t	MineNum;

	float	AvoidTimer;
	u_int16_t	AvoidType;

	u_int16_t	Status;				// Status
	u_int16_t	GenType;			// Generation Type
	u_int16_t	BulletID;			// ID
	u_int16_t	ModelNum;			// ModelNum
	u_int16_t	ModelIndex;			// Model Array Index
	u_int16_t	TriggerMod;			// Trigger
	float	Delay;

	TRIGGERMOD * TriggerModPtr;	// Trigger Mod Ptr

	struct	ENEMY	*	PrevUsed;
	struct	ENEMY	*	NextUsed;
	struct	ENEMY	*	PrevFree;
	struct	ENEMY	*	NextFree;

	struct	ENEMY	*	NextInGroup;// Next in same group ....
	struct	ENEMY	*	PrevInGroup;// Previous in same group ....
	u_int16_t	Index;

	float	PrimaryFireTimer;
	float	SecondaryFireTimer;
	bool	ImInNodeTransition;
	bool	PickNewNodeNow;
	float	DistanceToPointOnSlope;

	struct ENEMY * FormationLink;
	VECTOR	FormationOffset;

	void * SplineNode1;
	void * SplineNode2;
	void * SplineNode3;
	void * SplineNode4;
	NODE	TempSplineNode;


	VECTOR	LastDamagePos;
	VECTOR	LastDamageImpactPos;
	VECTOR	LastDamageDir;
	float	LastDamage;
	float	LastDamageSpeed;

	float	CloakTimer;

	float	GenerationDelay;
	float	MasterGenerationDelay;

	float	SmokeTime;

	int16_t				FirePosCount;	// if I have more than 1 firing position then cycle between them..

#ifdef DEBUG_ON
	// used for finding out where an enemy is killed from...
	const char *	EnemyInFile;
	int		EnemyInLine;
#endif

	float TauntPause;

#ifdef EDITION_REMASTER
	/* Jump AI state (Boss_Ramqan only). Inactive/zero on every other
	 * enemy — see aijump.cpp for the parametric-arc hop logic. */
	float	JumpT;			/* tick counter, 0..JUMP_DURATION_TICKS */
	bool	JumpInAir;
	VECTOR	JumpStart;
	VECTOR	JumpTarget;
	float	JumpApexY;		/* parabola apex world Y (= target node->Pos.y) */

	/* Boss_DreadNaught only (aidreadnaught.cpp): set at spawn when the
	 * nearest node is disabled, cleared once the target node is enabled.
	 * While set and the target node is disabled the boss holds where it is
	 * (KEX kexForsakenAIBrainFly byte 0xdd, Init @0x5e3fc0). */
	bool	HoldAtDisabledNode;
#endif
};

struct AI_BEHAVIOUR{
	u_int32_t	Flags;								// flags to show what stuff I can Do..
	float	Anticipate_Move;					// when targeting the player how far ahead can I predict where he will be....
	float	NetworkRange;						// how far from my net work do I Wander...
	float	Avoid_Primary;						// if player fires at me and I can see it check to see if I should avoid...
	float	Avoid_Secondary;					//
	float	Avoid_Mines;						// If I move towards a mine should I try to avoid it...
	float	IdleTime;							// How long do I Stay Idle...
	float	ScanTime;							// How long do I Scan For...
	float	ThinkTime;							// How often do I Update my Think Status...
	float	ThinkRange;							// How far away does a valid player target have to be before I go To Sleep...
	float	HearRange;							// How far away does a valid player target have to be before I can hear him..
	float	BlindSearchTime;					// If I lose my Target how long will I persue him...
	float	RetreatTime;					// If I lose my Target how long will I persue him...
};


struct ENEMY_TYPES {

	const char *	ModelFilename;		// Model Filename or Component Filename ( .MX/.MXA or .COB )
	bool	StealthMode;		// Can use Stealth
	bool	LevelSpecific;		// Level Specific
	bool	CompCollision;		// Component collision
	int16_t	ModelNumber;		// -1 None ( Not used so far )
	ANIM_SEQ * AnimSeqs;		// Animation Sequences ( NULL if none )
	FIREPOS * FirePoints;
	VECTOR * AimPos;
	u_int16_t	ControlType;
	u_int16_t	AiMode;				// what initial Ai mode I Have...

	u_int16_t	NumOfGuns;			// How many Guns do I Have???
	u_int16_t	GunType[MAXGUNSPERENEMY];			// What type of gun???
	FIREPOS * GunFirePoints[MAXGUNSPERENEMY];
	VECTOR * GunAimPos[MAXGUNSPERENEMY];

	float	TurnRateAccell;
	float	TurnRateDecell;
	float	MaxTurnRate;
	float	MoveRateAccell;
	float	MoveRateDecell;
	float	MaxMoveRate;
	float	Viewcone;
	float	MinRange;			// minimum range I can dogfight at...
	float	MaxRange;			// maximum range I can dogfight at...
	int16_t	Shield;
	float	MoveRestrictClearTime;
	float	Radius;
	float	PrimaryFireRate;
	float	SecondaryFireRate;

	int16_t	PowerLevel;
	BYTE	PrimaryWeaponType;			// which Primaryt weapon do I Fire...
	BYTE	SecondaryWeaponType;		// which Primaryt weapon do I Fire...

	//	bool	DoIBank;					// When Turning Left and Right Do I Bank???

	struct	AI_BEHAVIOUR Behave;

#ifdef EDITION_REMASTER
	/* Entries in AnimSeqs, for the level trigger event that sets an
	 * enemy's sequence (EVENT_SetEnemyAnimSeq); 0 = the event is ignored. */
	int16_t	NumAnimSeqs;
#endif
};


/*===================================================================
	Defines
===================================================================*/
enum
{
	ENEMY_BeamTurret,			// 0
	ENEMY_DuelTurret,			// 1
	ENEMY_PulseTurret,			// 2
	ENEMY_MissileTurret,		// 3
	ENEMY_SnubTurret,			// 4
	ENEMY_LazerBot,				// 5
	ENEMY_SnubBot,				// 6
	ENEMY_AirMoble,				// 7
	ENEMY_AmmoDump,				// 8
	ENEMY_LeviTank,				// 9
	ENEMY_Max,					// 10
	ENEMY_Mekton,				// 11
	ENEMY_Boss_Nukecrane,		// 12
	ENEMY_Supressor,			// 13
	ENEMY_MineSweeper,			// 14
	ENEMY_Swarm,				// 15
	ENEMY_Shade,				// 16
	ENEMY_MineLayer,			// 17
	ENEMY_Hunter,				// 18
	ENEMY_Legz,					// 19
	ENEMY_GuardBot,				// 20
	ENEMY_Boss_Metatank,		// 21
	ENEMY_Boss_BigGeek,			// 22
	ENEMY_Boss_Avatar,			// 23
	ENEMY_Boss_FleshMorph,		// 24
	ENEMY_Boss_Exogenon,		// 25
	ENEMY_Bike_Lokasenna,  		// 26
	ENEMY_Bike_Beard,       	// 27
	ENEMY_Bike_LAJay,    		// 28
	ENEMY_Bike_ExCop,     		// 29
	ENEMY_Bike_RexHardy,  		// 30
	ENEMY_Bike_Foetoid,    		// 31
	ENEMY_Bike_NimSoo,    		// 32
	ENEMY_Bike_Nutta,      		// 33
	ENEMY_Bike_Sceptre,    		// 34
	ENEMY_Bike_Jo,         		// 35
	ENEMY_Bike_CuvelClark,		// 36
	ENEMY_Bike_HK5,       		// 37
	ENEMY_Bike_Nubia,      		// 38
	ENEMY_Bike_Mofisto,    		// 39
	ENEMY_Bike_Cerbero,    		// 40
	ENEMY_Bike_Slick,      		// 41
	ENEMY_LEADER_Swarm,			// 42
	ENEMY_LEADER_Hunter,		// 43
	ENEMY_LEADER_Mekton,		// 44
	ENEMY_LEADER_SnubBot,		// 45
	ENEMY_LEADER_Legz,			// 46
	ENEMY_LEADER_Shade,			// 47
	ENEMY_LEADER_Supressor,		// 48
	ENEMY_LEADER_LeviTank,		// 49
	ENEMY_LEADER_LazerBot,		// 50
	ENEMY_LEADER_Max,			// 51
	ENEMY_LEADER_AirMoble,		// 52
	ENEMY_Fodder1,				// 53
	ENEMY_Boss_LittleGeek,		// 54
	ENEMY_Bike_FlyGirl,			// 55

	/* N64 enemy IDs imported from Forsaken Remastered. The Remaster's
	 * .nme files reference these IDs in the 100-108 range, beyond the
	 * original 1998 enemy roster. PreLoadEnemies fills slots 100-108 on
	 * every level load by copying a similar 1998 enemy type (its brain
	 * and behaviour) and pointing ModelFilename at the Remaster mesh
	 * under n64\, plus a few per-type overrides. */
	ENEMY_Boss_Manmech     = 100,	// 100
	ENEMY_CargoDrone       = 101,	// 101
	ENEMY_Boss_Ramqan      = 102,	// 102
	ENEMY_ShieldTurret     = 103,	// 103
	ENEMY_Boss_Maldroid    = 104,	// 104
	ENEMY_Enforcer         = 105,	// 105
	ENEMY_Boss_DreadNaught2= 106,	// 106 (not referenced by any imported level — defined for completeness)
	ENEMY_Boss_DreadNaught = 107,	// 107
	ENEMY_Ghost            = 108,	// 108

	ENEMY_LAST,					//	This one should allways be last!!!

};

enum
{
	GUN_Beam,				// 0
	GUN_Duel,				// 1
	GUN_Pulse,				// 2	// this is used for gun...Sunb turret
	GUN_Missile,			// 3
	GUN_Snub,				// 4	// Snub Bot...
	GUN_Levi,				// 5
	GUN_Sec,				// 6
	GUN_Legz,				// 7
	GUN_Pulse_Turret,		// 8
	GUN_Mekton,				// 9
	GUN_MetaTank,			// 10
	GUN_MetaTankMain,		// 11
	GUN_Avatar,				// 12
	GUN_Avatar2,			// 13
#ifdef EDITION_REMASTER
	GUN_Ramqan,				// 14 — Boss_Ramqan L cannon: Solaris rockets
	GUN_RamqanBody,			// 15 — Boss_Ramqan body: Pulsar
	GUN_RamqanScatter,		// 16 — Boss_Ramqan R cannon: Scatter
	GUN_ShieldTurretGun,	// 17 — ShieldTurret: Pulsar_Enemy_Blue
	GUN_MaldroidCannon,		// 18 — Boss_Maldroid arm cannons: MaldroidMissile
	GUN_MaldroidRockets,	// 19 — Boss_Maldroid rocket pod: EnemyMultiMissile
	GUN_DreadNaughtTopPulsar,	// 20 — Boss_DreadNaught gun_1 (top cannon): Pulsar_Enemy_Blue
	GUN_DreadNaughtSide2,	// 21 — Boss_DreadNaught gun_2 (left cannon): Pulsar_Enemy_Blue
	GUN_DreadNaughtSide1,	// 22 — Boss_DreadNaught gun_3 (right cannon): EnemyBullet1
	GUN_Manmech,			// 23 — Boss_Manmech arm: lightning straight at the target (KEX Gun_Manmech)
	GUN_ManmechCannon,		// 24 — Boss_Manmech top cannon: Solaris missiles (KEX Gun_ManmechCannon)
	GUN_LazerBot,			// 25 — Lazer Bot + Leader: Solaris missiles (KEX Gun_LazerBot)
#endif
	NUM_GUN_TYPES				/* count of gun types; keeps GunTypes[] honest */
};


enum {

	ENEMY_GENTYPE_Initialised,	// Initialised immediatly
	ENEMY_GENTYPE_Time,			// Initialised after time
	ENEMY_GENTYPE_Trigger,		// Initialised by trigger
};


enum {
	ENEMY_CONTROLTYPE_NONE,			// Not Controlled At all...
	ENEMY_CONTROLTYPE_FLY_PLAYER,	// Controlled By Player input..
	ENEMY_CONTROLTYPE_FLY_AI,		// Controlled By Ai input..
	ENEMY_CONTROLTYPE_CRAWL_PLAYER,	// Controlled By Player input..
	ENEMY_CONTROLTYPE_CRAWL_AI,		// Controlled By Ai input..
	ENEMY_CONTROLTYPE_TURRET_PLAYER,// Controlled By Player input..
	ENEMY_CONTROLTYPE_TURRET_AI,	// Controlled By Ai input..
	ENEMY_CONTROLTYPE_SPLINE,		// Controlled By Spline Movement...
	ENEMY_CONTROLTYPE_EXOGENON,		// Boss Specifics for Exogenon...
	ENEMY_CONTROLTYPE_LITTLEGEEK,	// Boss Specifics for LittleGeek...
	ENEMY_CONTROLTYPE_FLESHMORPH,	// Boss Specifics for FleshMorph...
	ENEMY_CONTROLTYPE_JUMP_AI,		// Remaster: parametric-arc hopping (Boss_Ramqan)
};

enum {

	TURRETSEQ_Closed,			// Closed
	TURRETSEQ_Opening,			// Opening
	TURRETSEQ_Open,				// Open
	TURRETSEQ_Closing,			// Closing
	TURRETSEQ_Fire,				// Fire
};

enum
{
	TURRETCOMP_Base,
	TURRETCOMP_Gun,
};


enum
{
	EXOGENONSEQ_Move_Down,
	EXOGENONSEQ_Idle,
	EXOGENONSEQ_Fire,
	EXOGENONSEQ_Move_Up,
	EXOGENONSEQ_Stop_Up,
};
enum
{
	LITTLEGEEKSEQ_Stop,
	LITTLEGEEKSEQ_Open,
};
enum
{
	FLESHMORPHSEQ_Stop,
	FLESHMORPHSEQ_Pulsate,
	FLESHMORPHSEQ_Attack,
};


constexpr int ENEMY_STATUS_Nothing = 0;
constexpr int ENEMY_STATUS_Enable = 1;
constexpr int ENEMY_STATUS_Generating = 2;

constexpr int MAXENEMIES = 256;
/* Bumped 56 -> 128 to fit Remaster N64 enemy IDs at slots 100-108
 * (Boss_Manmech .. Ghost). Slots 56-99 and 109-127 stay zero-initialised;
 * a .NME record that names one is substituted at load. Cost: 72 extra
 * ENEMY_TYPES entries in static data. */
constexpr int MAX_ENEMY_TYPES = 128;

constexpr auto YES_STEALTH_MODE = true;
constexpr auto NO_STEALTH_MODE = false;

constexpr auto COMPONENTCOLLISION = true;
constexpr auto SPHERECOLLISION = false;

/*===================================================================
	Prototypes
===================================================================*/
void InitEnemies( void );
ENEMY * FindFreeEnemy( void );


#ifdef DEBUG_ON
void KillUsedEnemyDebugOn( ENEMY * Object, const char *in_file, int in_line );
#undef KillUsedEnemy
#define KillUsedEnemy( S )		KillUsedEnemyDebugOn( (S), __FILE__, __LINE__ )
#else
void KillUsedEnemy( ENEMY * Object );
#endif


bool PreLoadEnemies( void );
bool LoadEnemies( void );
ENEMY * InitOneEnemy( u_int16_t GenType, VECTOR * Pos, VECTOR * Dir, VECTOR * Up, u_int16_t Group, u_int16_t ModelNum, u_int16_t TriggerMod , u_int16_t EnemyType , u_int32_t Network , int32_t PickupHeld , u_int16_t FormationLink , float GenerationDelay);
void ProcessEnemies( void );
void EnableEnemy( u_int16_t EnemyIndex );
ENEMY * CheckHitEnemy( u_int16_t OwnerType, u_int16_t Owner, VECTOR * Pos, u_int16_t Group, VECTOR * Dir, VECTOR * UpDir, float DirLength, VECTOR * Int_Point,
						VECTOR * Int_Point2, float * Dist, float WeaponRadius, u_int16_t ColType );
void SetCurAnimSeq( int16_t Seq, OBJECT * Object );
bool GetLastCompDispMatrix( OBJECT * Object, MATRIX * Matrix, MATRIX * TMatrix, VECTOR * FirePos, int16_t BaseIndex );
void SetTurretVector( OBJECT * Object, VECTOR * Vector, int16_t BaseIndex );
bool Ship2EnemyCollide( u_int16_t i , VECTOR * Move_Off );
void SetupEnemyGroups( void );
void AddEnemyToGroup( ENEMY * Enemy, u_int16_t Group );
void RemoveEnemyFromGroup( ENEMY * Enemy, u_int16_t Group );
void MoveEnemyToGroup( ENEMY * Enemy, u_int16_t OldGroup, u_int16_t NewGroup );
bool ReadEnemyTxtFile( const char * Filename );
void ObjectForceExternalOneOff( OBJECT * Object, VECTOR *force );
BYTE BodgePrimaryWeapon( BYTE Weapon, u_int16_t Pickup );
u_int16_t FindDuplicateModel( int8_t * Filename, int16_t NumModels );
bool DamageEnemy( ENEMY * Enemy , float Damage , VECTOR * ImpactPoint , VECTOR * Dir, float Speed ,u_int16_t Owner , u_int16_t OwnerType);
#ifdef EDITION_REMASTER
bool EnemyNoDeathClamp( ENEMY * Enemy );
#endif
void ObjectRotateExternal( OBJECT * Object, VECTOR *Pos, VECTOR *point, VECTOR *dir, float force , float Radius );
void ReleaseAllEnemies( void );
void DispUntriggeredNMEs( void );
void AccellDecell(  float *  value ,  float  Decell );

bool Enemy_Load( FILE * fp );
bool Enemy_Save( FILE * fp );
bool Object_Save( FILE * fp , OBJECT * Obj );
bool Object_Load( FILE * fp , OBJECT * Obj );
bool Gun_Save( BYTE HowManyGuns , GUNOBJECT * GO , FILE * fp );
bool Gun_Load( BYTE HowManyGuns , GUNOBJECT * GO , FILE * fp );

/* Defined in enemies.cpp; shared with the modules that use it. */
extern FIREPOS BigGeekFirePos2;
extern FIREPOS BigGeekFirePos3;
extern ENEMY_TYPES EnemyTypes[ MAX_ENEMY_TYPES ];
extern ENEMY * FirstEnemyUsed;
extern float Difficulty;
extern float DifficlutyTab[ 4 ];
extern ENEMY Enemies[ MAXENEMIES ];
extern ENEMY * EnemyGroups[ MAXGROUPS ];
void UpdateEnemiesClipGroup( CAMERA * Camera );

/* The Enemies[] pool's bookkeeping and the level's enemy tallies (one
 * instance, EnemyState):
 * - the per-group counts and the free-list head, reset with the level and
 *   changed as enemies are made, die and move between groups;
 * - how many enemies the level's .NME placed and how many have been killed,
 *   which the end-of-level text and the saved-game header show;
 * - the Exogenon's start positions (it moves between them) and the
 *   Fleshmorph's wake-up delay, both set as the .NME loads.
 * All of it is saved and restored with the game. Other files use the intent
 * members below; the C API forwards to the rest. Enemies[], FirstEnemyUsed
 * and EnemyGroups[] stay global (the AI, weapons, models and collision walk
 * them). */
class EnemyPool {
	public:
	/* The intent members are always_inline so each caller compiles as the
	 * raw global access did.
	 *
	 * The level's tally: enemies placed by the .NME and enemies killed (the
	 * end-of-level text, and the saved game's header for the load menu). */
	[[gnu::always_inline]] int16_t enemies_in_level() const { return NumInitEnemies; }
	[[gnu::always_inline]] int16_t enemies_killed() const { return NumKilledEnemies; }
	[[gnu::always_inline]] void write_kill_tally( FILE * fp )
	{
		fwrite( &NumInitEnemies, sizeof( NumInitEnemies ), 1, fp );
		fwrite( &NumKilledEnemies, sizeof( NumKilledEnemies ), 1, fp );
	}

	/* The Exogenon's start positions (it jumps between them). */
	[[gnu::always_inline]] int exogenon_starts() const { return Exogenon_Num_StartPos; }
	[[gnu::always_inline]] const VECTOR & exogenon_start( int i ) const { return Exogenon_StartPos[ i ]; }

	/* The Fleshmorph stays dormant until this delay runs out. */
	[[gnu::always_inline]] bool fleshmorph_dormant() const { return FleshMorphTimer > 0.0F; }
	[[gnu::always_inline]] void count_down_fleshmorph( float Frames ) { FleshMorphTimer -= Frames; }

	/* The C API (InitEnemies, LoadEnemies and the rest) forwards to these,
	 * one forwarder each, and other files call the C API. They are
	 * always_inline so each forwarder keeps the body, with no this pointer,
	 * as when the class was private to enemies.cpp. */
	[[gnu::always_inline]] inline void init();
	[[gnu::always_inline]] inline ENEMY * find_free();
#ifdef DEBUG_ON
	[[gnu::always_inline]] inline void kill_used( ENEMY * Object, const char *in_file, int in_line );
#else
	[[gnu::always_inline]] inline void kill_used( ENEMY * Object );
#endif
	[[gnu::always_inline]] inline void release_all();
	[[gnu::always_inline]] inline bool preload();
	[[gnu::always_inline]] inline bool load();
	[[gnu::always_inline]] inline void setup_groups();
	[[gnu::always_inline]] inline void add_to_group( ENEMY * Enemy, u_int16_t Group );
	[[gnu::always_inline]] inline void remove_from_group( ENEMY * Enemy, u_int16_t Group );
	[[gnu::always_inline]] inline bool save( FILE * fp );
	[[gnu::always_inline]] inline bool restore( FILE * fp );

	private:
	/* The per-group counts come first, so a group index stays an unoffset
	 * access in the per-move group changes; the free-list head follows. */
	u_int16_t NumEnemiesPerGroup[ MAXGROUPS ] = {};
	ENEMY *   FirstEnemyFree = nullptr;
	float     FleshMorphTimer = 0.0F;
	int16_t   NumInitEnemies = 0;
	int16_t   NumKilledEnemies = 0;
	/* Static, so they stay their own symbols: as instance members (past
	 * +260) the Exogenon's per-frame idle placement and its jump loop need
	 * an add from the object's base for every start position they read, and
	 * the count's u_int16_t cast loses its ldrh to an ldr and a uxth. */
	static int    Exogenon_Num_StartPos;
	static VECTOR Exogenon_StartPos[ 6 ];
};

extern EnemyPool EnemyState;
