#pragma once

/* object.h -- shared motion and animation state for ships and enemies, plus enemy guns
 *
 * OBJECT is embedded by value in each ship (Ships[].Object) and enemy
 * (ENEMY.Object); ID points back to the owner and Type says which kind.
 * Angle (a per-tick turn rate, applied as Angle * framelag) and Bank are
 * degrees. Mat/InvMat/Quat are the unbanked orientation; Final* include Bank.
 * Time/OverallTime are animation ticks advanced by framelag * AnimSpeed.
 * Each enemy's GUNOBJECTs are one malloc'd array (enemies.cpp), also chained
 * by Next. GUNOBJECT.Dir holds pitch/yaw angles in degrees, not a direction
 * vector, clamped by the GUNTYPE XRot/YRot limits. The GUNTYPE table is
 * GunTypes[] in enemies.cpp, retuned from enemies.txt by PreLoadEnemies.
 */

#include "game/main.h"
#include "math/quat.h"
#include "game/compobjects.h"

enum {
	OBJECT_TYPE_SHIP,
	OBJECT_TYPE_ENEMY,
};

struct OBJECT
{
	u_int32_t				Flags;		// Various Flags....
	u_int16_t				Type;		// Ship....Enemy....
	void *				ID;			// Which ship...enemy...
	u_int16_t				AI_Mode;	// What My AI Thinks It is doing....
	BYTE				Mode;		// What Im Currently doing....flying around...dying...exploding a bit.......
	u_int16_t				ControlType; // Who is controling me

	VECTOR				Pos;		// x , y , z position
	QUAT				Quat;		// what my current viewing angles are...
	float				Bank;		// How much Am I banked....
	MATRIX				Mat;		// view matrix...............befor banking..
	MATRIX				InvMat;		// view matrix...............befor banking..

	MATRIX				FinalMat;	// Final view matrix...............after banking..
	MATRIX				FinalInvMat;// Final inverse view matrix.......after banking..
	QUAT				FinalQuat;	// what my current viewing angles are with the banking...

	VECTOR				DirVector;			// Direction Vector
	//	VECTOR				UpVector; 			// Up Vector
	//	VECTOR				LeftVector; 		// Left Vector
	u_int16_t				Group;		// Group the Object...
	VECTOR				Speed;		// Speed...x , y , z...Ship relative...
	VECTOR				Angle;		// what my current Step Turn Angles Are...

	int16_t				CruiseControl; // 0 = off, +1 = full ahead, -1 = full reverse, +2 = nitro ahead

	float				Shield;		// how much Shield ....
	float				Hull;		// how much Hull integrity ....

	int16_t				Energy;		// how much weapon energy....
	int16_t				PowerLevel;	// Power Level of weapon....
	VECTOR				ExternalForce; // external force impulse (global ie relative to world)
	VECTOR				InternalForce; // internal force impulse (local ie relative to ship)
	QUAT				RotationForce; // rotation force (local ie relative to ship)
	float				Autolevel;	// how much autolevel is in effect
	float				BobCount;	// where we are in the bob cycle
	VECTOR				LastBob;	// last bob movement (framelagged, in world coords)
	u_int16_t				light;
	float				Noise;		// says how much noise an object is making....

	u_int32_t				NodeNetwork;	// What node network im attached to....
	void *				NearestNode;	// What node Im nearest to....
	void *				LastNearestNode;	// A node that Was on my network that I was closest to...

	BYTE				HowManyGuns;	// How many guns there are...
	struct GUNOBJECT * FirstGun;		// the first gun...

	float				Time;
	float				OverallTime;
	float				AnimSpeed;
	VECTOR				TopLeft;		// Bounding Box TL
	VECTOR				BottomRight;	// Bounding Box BR
	ANIM_SEQ	*		AnimSeqs;
	int16_t				CurAnimSeq;		// Animation Sequence
	bool				Animating;
	COMP_OBJ	*		Components;
	COMP_OBJ	*		UserContComps[ MAX_USER_CONT_COMPS ];

	float		Red;
	float		Green;
	float		Blue;

	//struct	COLTYPE	*		ColType;	//
};


struct GUNOBJECT
{
	u_int16_t				Type;			// Type of gun
	struct OBJECT	*	ParentObject;	// Which ship...enemy...Owns Me..
	u_int32_t				AIMoveFlags;
	VECTOR				AI_Angle;
	MATRIX				Mat;			// view matrix
	MATRIX				InvMat;			// inv view matrix
	VECTOR				Dir;			// Direction Vector
	VECTOR				FirePos;		// Fire Pos
	int16_t				FirePosCount;	// if I have more than 1 firing position then cycle between them..
	VECTOR				Angle;			// what my current Step Turn Angles Are...
	struct GUNOBJECT * Next;	// the next gun in this list...
	float				BurstTime;			// How long between each burst
	int					BurstCount;			// How Many left in current burst
	float				ReloadTime;			// how long before I am able to fire..
	float				BurstStartSign;		// did I start this on the left or right side....
	int16_t				GunNum;
};

#ifdef EDITION_REMASTER
/* KEX steps the world 60 times a second and takes the 1998 per-tick numbers
 * as written; one framelag unit is 1/71 s. A KEX rate times this is the same
 * rate per framelag unit. */
constexpr float KEX_TICK = 60.0F / 71.0F;
#endif

struct GUNTYPE
{
	float				gtMaxTurnSpeed;
	float				gtTurnAccell;
	float				gtTurnDecell;
	float				ReloadTime;			// How long between each reload
	float				BurstMasterTime;	// How long between each burst
	int					BurstMasterCount;	// How many shots a burst should have
	float				BurstAngle;			// How much angle between each Shot in a burst
	float				XRotMin;			// How far in the X can I Rotate..
	float				XRotMax;
	float				YRotMin;			// How far in the Y can I Rotate..
	float				YRotMax;
	float				Range;
	int16_t				PowerLevel;			// Power Level of weapon....
	bool				PrimarySecondary;	// False for Primary True for Secondary...
	BYTE				WeaponType;			// which weapon do I Fire...
	bool				PreciseRotation;	// How Precies should I rotate...
#ifdef EDITION_REMASTER
	/* Forsaken Remastered gun options (defs/enemyGuns.txt); false in every
	 * 1998 entry, which leaves them unset. */
	bool				AutoAim;			// bAutoAim: each shot leaves the muzzle straight at the target
	bool				FireAlongFirePosDir;	// the shot leaves along the FIREPOS direction (KEX always does), not the gun's forward
	bool				HomeOnTarget;		// its homing missiles steer at the target from launch, with no view cone (KEX enemy projectiles)
	bool				KexFlight;			// its missiles fly in real time as KEX's do (FireGunSecondary, LaunchKexMissile)
#endif
};
