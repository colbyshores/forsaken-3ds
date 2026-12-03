
/*
.NOD file
	int32_t Num of nodes...
	{NODE
		int16_t Group
		VECTOR Pos
		float Radius
		u_int32_t NetMask...Which networks im in...
		int16_t numoflinks..
		{LINK
			int Link num inside this network....
		}
	}
 */

/*===================================================================
		Include File...
===================================================================*/
#include <stdio.h>
#include "game/main.h"
#include "math/new3d.h"
#include "math/quat.h"
#include "game/compobjects.h"
#include "game/bgobjects.h"
#include "game/object.h"
#include "world/node.h"
#include "net/networking.h"
#include "data/file.h"
#include "game/triggers.h"
#include "game/models.h"
#include "game/enemies.h"
#include "data/mload.h"
#include "rendering/render.h"
#include "ai/ai.h"
#include "rendering/lines.h"

#include "world/collision.h"
#include "game/oct2.h"
#include "util/file_reader.h"

/*===================================================================
		Defines
===================================================================*/
constexpr int MAXNODES = 768;
constexpr int NOD_VERSION_NUMBER = 1;

/*===================================================================
		Globals...
===================================================================*/

NODENETWORKHEADER	NodeNetworkHeader;

namespace {

/* The level's node routing tables (one instance, g_nodes): each group's
 * chain of nodes, the N x N shortest-path distance table, and the source
 * node and table cursor of the load-time distance recursion. Built by
 * Nodeload (the chains while reading nodes, the table by
 * set_network_distance) and freed by NodeRelease; read by the AI as it
 * routes (WhichNode, WhichRetreatNode) and as objects move between groups
 * (UpdateNearestNodeSpecial). NodeNetworkHeader stays global (the AI,
 * triggers and enemies use it). */
class NodeRoutes {
	public:
	bool load( char * Filename );
	void release();
	NODE * which_node( u_int32_t Network , NODE * NodeFrom , NODE * NodeTo );
	NODE * which_retreat_node( u_int32_t Network , NODE * NodeFrom , NODE * NodeTo );
	void update_nearest_special( OBJECT * Object );
#ifdef EDITION_REMASTER
	NODE * toward_target( u_int32_t Network, NODE * NodeFrom, u_int16_t Group, u_int16_t TargetGroup, VECTOR * TargetPos, NODE * Current );
#endif

	private:
	void recurse( NODE * NodeFrom , NODE * NodeTo , float Distance );
	void set_network_distance();

	NODE *	NodeInGroup[MAXGROUPS] = {};
	float	* NodeArray = nullptr;
	NODE * Source = nullptr;
	float * NA = nullptr;
};

} // namespace

/*===================================================================
	Procedure	:		Load .Nod File
	Input		:		char	*	Filename
	Output		:		Nothing
===================================================================*/
bool NodeRoutes::load( char * Filename )
{
	char		*	Buffer;
	char		*	OrgBuffer;
	int			e,o,i;
	long			File_Size;
	long			Read_Size;
	NODE		*	NodePnt;
	u_int32_t		MagicNumber;
	u_int32_t		VersionNumber;
	u_int16_t		TempGroup;
	NORMAL		TempNormal;
	VECTOR		TempPos_New;
	VECTOR		Move_Off = { 0.0F , -MaxColDistance , 0.0F };
	bool		LegalGroup;


	for( i = 0 ; i < MAXGROUPS ; i ++ )
	{
		NodeInGroup[i] = nullptr;
	}

	NodeNetworkHeader.State = false;


	File_Size = Get_File_Size( Filename );

	if( !File_Size )
	{
		// Doesnt Matter.....
		return true;
	}
	Buffer = (char*)calloc( 1, File_Size );
	OrgBuffer = Buffer;

	if( !Buffer )
	{
		Msg( "Nodeload failed to Allocate buffer for %s failed\n", Filename );
		return false;
	}

	Read_Size = Read_File( Filename, Buffer, File_Size );

	if( Read_Size != File_Size )
	{
		Msg( "Nodeload Error reading file %s\n", Filename );
		return false;
	}

	FileReader in( Buffer );
	MagicNumber = in.u32();
	VersionNumber = in.u32();

	if( ( MagicNumber != MAGIC_NUMBER ) || ( VersionNumber != NOD_VERSION_NUMBER  ) )
	{
		Msg( "NodeLoad() Incompatible node( .NOD ) file %s", Filename );
		return( false );
	}

	NodeNetworkHeader.NumOfNodes = in.i32();

	if( NodeNetworkHeader.NumOfNodes >= MAXNODES )
	{
		Msg( "You have to many Nodes!!! %d is far to many... \n", NodeNetworkHeader.NumOfNodes);
		return false;
	}

	NodeArray = (float*) malloc( NodeNetworkHeader.NumOfNodes * NodeNetworkHeader.NumOfNodes * sizeof(float) );

	if(!NodeArray)
	{
		Msg( "Nodeload failed NodeArray malloc in %s \n", Filename );
		return false;

	}

	NodeNetworkHeader.FirstNode = (NODE*) calloc( NodeNetworkHeader.NumOfNodes, sizeof(NODE) );


	NodePnt = NodeNetworkHeader.FirstNode;
	if( !NodePnt )
	{
		Msg( "Nodeload failed allocate Node Pointer in %s \n", Filename );
		return false;
	}

	for( e = 0 ; e < NodeNetworkHeader.NumOfNodes ; e++ )
	{
		NodePnt->Group = in.i16();
		NodePnt->NodeNum = e;
		NodePnt->Pos = in.vec();
		NodePnt->Radius = in.f32();
		NodePnt->NetMask = in.u32();				// which networks this node is in...
		NodePnt->Flags = (u_int16_t) in.i16();
		NodePnt->NumOfLinks = in.i16();

		if( NodePnt->NumOfLinks > MAXLINKSPERNODE )
		{
#ifdef EDITION_REMASTER
			/* Forsaken Remastered's .NOD files raise the per-node link
			 * cap above the 1998 engine's MAXLINKSPERNODE=16 (e.g.
			 * starship has nodes with 17–18 links). Proper port would
			 * bump MAXLINKSPERNODE in node.h and resize the NODE struct
			 * (including all NodeLink array uses + serialization paths);
			 * for the autotest sweep we keep the first 16 links and skip
			 * the rest so AI pathing is degraded rather than the level
			 * failing to load entirely. */
			int over = NodePnt->NumOfLinks - MAXLINKSPERNODE;
			NodePnt->NumOfLinks = MAXLINKSPERNODE;
			for( o = 0 ; o < MAXLINKSPERNODE ; o++ )
			{
				NodePnt->NodeLink[o] = NodeNetworkHeader.FirstNode + in.i32();
			}
			/* skip the extra link IDs in the file */
			in.skip( over * sizeof( int32_t ) );
			goto _skipped_extra_links;
#else
			Msg( "NoadLoad failed too many Nodelinks in network , Node %d \n", e );
			return false;
#endif
		}
		if( !NodePnt->NumOfLinks )
		{
			DebugPrintf("No Links for Node %d\n" , e );
		}
		for( o = 0 ; o < NodePnt->NumOfLinks ; o++ )
		{
			NodePnt->NodeLink[o] = NodeNetworkHeader.FirstNode + in.i32();
		}
#ifdef EDITION_REMASTER
		_skipped_extra_links: ;
#endif

		NodePnt->SolidPos = NodePnt->Pos;
		// we need a Point on the background that is below the Node...

		LegalGroup = false;

		if( !PointInsideSkin( &NodePnt->Pos, NodePnt->Group ) )
		{
			DebugPrintf( "NoadLoad failed Node %d is in WRONG Group (%s)\n", e, Mloadheader.Group[ NodePnt->Group ].name );
			for( i = 0 ; i < Mloadheader.num_groups ; i++ )
			{
				if( PointInsideSkin( &NodePnt->Pos, (u_int16_t) i ) )
				{
					NodePnt->Group = i;
					DebugPrintf( "Node %d Should be in %s, FIX IT NOW!\n", e, Mloadheader.Group[ i ].name );
					LegalGroup = true;
					break;
				}
			}
		}else{
			LegalGroup = true;
		}

		if( LegalGroup )
		{
			if(	BackgroundCollide( &MCloadheadert0, &Mloadheader, &NodePnt->Pos, NodePnt->Group, &Move_Off,
				&NodePnt->SolidPos , &TempGroup, &TempNormal, &TempPos_New, false, nullptr ) )
			{
#ifdef DEBUG_ON
				VECTOR move;
				float move_len;

				move.x = NodePnt->SolidPos.x - NodePnt->Pos.x;
				move.y = NodePnt->SolidPos.y - NodePnt->Pos.y;
				move.z = NodePnt->SolidPos.z - NodePnt->Pos.z;
				move_len = VectorLength( &move );
				if ( move_len > VectorLength( &Move_Off ) )
					DebugPrintf( "NodeLoad: move_len = %f , Node %d\n", move_len, e);
				if ( TempGroup != NodePnt->Group )
					DebugPrintf( "NodeLoad: ground group =%hd != node group = %hd, Node %d\n", TempGroup, NodePnt->Group, e );
#endif
				NodePnt->SolidPos.y += 75.0F;
			}else{
				DebugPrintf( "NodeLoad failed Couldnt find a Solid collide , Node %d in %s\n", e, Mloadheader.Group[ NodePnt->Group ].name );
			}
		}else{
			DebugPrintf( "Node %d Is not in any Legal Group..This is Very Bad...FIX IT!\n", e );
		}

		NodePnt->LegalGroup = LegalGroup;

		NodePnt->NextNodeInGroup = NodeInGroup[NodePnt->Group];
		NodeInGroup[NodePnt->Group] = NodePnt;

		NodePnt++;
	}

	// All Node Networks have been loaded...
	free(OrgBuffer);

	NodeNetworkHeader.State = true;

	set_network_distance();

	return true;
}

/*===================================================================
	Procedure	:		Release NodeHeader..
	Input		:		NOTHING
	Output		:		Nothing
===================================================================*/
void NodeRoutes::release()
{
	if( NodeNetworkHeader.State )
	{
		free( NodeNetworkHeader.FirstNode );
		NodeNetworkHeader.FirstNode = nullptr;
		NodeNetworkHeader.State = false;
	}
	if( NodeArray )
	{
		free( NodeArray );
		NodeArray = nullptr;
	}
}

/*===================================================================
	Procedure	:		draw lines for a Network
	Input		:		NOTHING
	Output		:		Nothing
===================================================================*/
void ShowNodeNetwork( u_int32_t NetMask )
{
	int o,i,e;
	NODE * NodePnt;
	NODE * NodeLink;
	u_int16_t	line;
	bool	Mutual;
	bool	CanSee;

	InitLines(); // kill all lines (hack hack hack)

	if( !NodeNetworkHeader.State )
		return;

	NodePnt = NodeNetworkHeader.FirstNode;

	for( o = 0 ; o < NodeNetworkHeader.NumOfNodes ; o++ )
	{

		if( (NodePnt->NetMask&NetMask) )
		{
			for( i = 0 ; i < NodePnt->NumOfLinks ; i++ )
			{
				NodeLink = NodePnt->NodeLink[i];
				if( NodeLink->NetMask & NetMask )
				{
					Mutual = false;

					for( e = 0 ; e < NodeLink->NumOfLinks ; e ++ )
					{
						if( NodePnt == NodeLink->NodeLink[e] )
							Mutual = true;
					}

					CanSee = AI_ClearLOSNonZeroNonObject( &NodePnt->Pos, NodePnt->Group, &NodeLink->Pos, SHIP_RADIUS );

					line = FindFreeLine();						// Line attached
					if( line != INDEX_NONE )
					{
						Lines[ line ].StartPos = NodePnt->Pos;
						Lines[ line ].EndPos = NodeLink->Pos;
						if( !CanSee )
						{
							Lines[ line ].StartCol.R = 0;
							Lines[ line ].StartCol.G = 255;
							Lines[ line ].StartCol.B = 0;
							Lines[ line ].EndCol.R = 0;
							Lines[ line ].EndCol.G = 255;
							Lines[ line ].EndCol.B = 0;

						}else if( Mutual )
						{

							Lines[ line ].StartCol.R = 255;
							Lines[ line ].StartCol.G = 255;
							Lines[ line ].StartCol.B = 255;
							Lines[ line ].EndCol.R = 255;
							Lines[ line ].EndCol.G = 64;
							Lines[ line ].EndCol.B = 64;
						}else{
							Lines[ line ].StartCol.R = 0;
							Lines[ line ].StartCol.G = 0;
							Lines[ line ].StartCol.B = 255;
							Lines[ line ].EndCol.R = 0;
							Lines[ line ].EndCol.G = 0;
							Lines[ line ].EndCol.B = 64;
						}
						Lines[ line ].StartTrans = 255;
						Lines[ line ].EndTrans = 255;
						Lines[ line ].Group = NodePnt->Group;
					}

				}
			}
		}
		NodePnt++;

	}
}

/*===================================================================
	Procedure	:		Recursive Node Dsistance Find.....
	Input		:		NODE * Node
				:		int32_t	Network
	Output		:		Nothing
===================================================================*/
void NodeRoutes::recurse( NODE * NodeFrom , NODE * NodeTo , float Distance )
{
	int i;

	if( NodeTo == Source )
		return;

	Distance += DistanceVector2Vector( &NodeFrom->Pos , &NodeTo->Pos );

	// Set the NA pointer to the place in the NodeArray we are interested in....
	NA = NodeArray;
	NA += ( Source->NodeNum * NodeNetworkHeader.NumOfNodes ) + NodeTo->NodeNum;

	if( ( *NA == -1.0F ) ||	( Distance < *NA ) )
	{
		*NA = Distance;
	}else{
		return;
	}
	for( i = 0 ; i < NodeTo->NumOfLinks ; i++ )
	{
		recurse( NodeTo , NodeTo->NodeLink[i] ,  Distance );
	}
}
/*===================================================================
	Procedure	:		Set Network weight form 1 Node...
	Input		:		NODE * Node
				:		int32_t	Network
	Output		:		Nothing
===================================================================*/
void NodeRoutes::set_network_distance()
{
	int e,o,v;
	NODE * NodeFrom;
	float  * na;

	if( !NodeNetworkHeader.State )
		return;

	NodeFrom = NodeNetworkHeader.FirstNode;

	for( e = 0 ; e < NodeNetworkHeader.NumOfNodes ; e++ )
	{
		for( o = 0 ; o < NodeNetworkHeader.NumOfNodes ; o++ )
		{

			na = NodeArray;
			na += ( e * NodeNetworkHeader.NumOfNodes ) + o;
			*na = -1.0F;
		}

		na = NodeArray;
		na += ( e * NodeNetworkHeader.NumOfNodes ) + e;
		*na = 0.0F;
	}


	for( e = 0 ; e < NodeNetworkHeader.NumOfNodes ; e++ )
	{
		Source =  NodeFrom;
		for( v = 0 ; v < NodeFrom->NumOfLinks ; v++ )
		{
			recurse( NodeFrom, NodeFrom->NodeLink[v], 0.0F );
		}
		NodeFrom++;
	}
}


/*===================================================================
	Procedure	:		Find the nearest node for an object using its network number..
	Input		:		OBJECT * Object
	Output		:		Nothing
===================================================================*/
void FindNearestNode( OBJECT * Object )
{
	float Distance;
	int i;
	float Temp;
	NODE * Node;

	if( !NodeNetworkHeader.State )
		return;

	Distance = -1.0F;

	Node = NodeNetworkHeader.FirstNode;

	for( i = 0 ; i < NodeNetworkHeader.NumOfNodes; i ++ )
	{
		Temp = DistanceVector2Vector( (VECTOR*) &Node->Pos , (VECTOR*) &Object->Pos );

		if( (Object->NodeNetwork & Node->NetMask) && AI_ClearLOS( &Object->Pos, Object->Group , &Node->Pos ) && ( (Distance == -1.0F) || (Temp < Distance) ) )
		{
			Distance = Temp;
			Object->NearestNode = (void*) Node;
		}
		Node++;
	}
}


/*===================================================================
	Procedure	:		Update the nearest node for an object using its network number..
	Input		:		OBJECT * Object
	Output		:		Nothing
===================================================================*/

void UpdateNearestNode( OBJECT * Object )
{
	float Distance;
	int i;
	float Temp;
	NODE * Node;
	NODE * NodeLink;

	if( !NodeNetworkHeader.State )
		return;

	if( !Object->NearestNode )
		return;
	Node = (NODE *) Object->NearestNode;

	Distance = DistanceVector2Vector( (VECTOR*) &Node->Pos , (VECTOR*) &Object->Pos );

	for( i = 0 ; i < Node->NumOfLinks ; i ++ )
	{

		NodeLink = Node->NodeLink[i];

		Temp = DistanceVector2Vector( (VECTOR*) &NodeLink->Pos , (VECTOR*) &Object->Pos );

		if( ( Temp < Distance ) && AI_ClearLOS( &Object->Pos ,Object->Group, &NodeLink->Pos ) )
		{
			Distance = Temp;

			if( !( Object->NodeNetwork & NodeLink->NetMask ) )
			{
				// uh oh im leaving my node network......
				if( ( Object->NodeNetwork & Node->NetMask ) )
				{
					// remember which was the closest node on my network
					Object->LastNearestNode = (void*) Node;
				}
			}

			Object->NearestNode = (void*) NodeLink;
		}
	}
}

#ifdef EDITION_REMASTER
/*===================================================================
	Procedure	:		Update the nearest node, skipping disabled ones
	Input		:		OBJECT * Object
	Output		:		Nothing
	Notes		:		UpdateNearestNode as Forsaken Remastered does it:
						kexForsakenObject::UpdateNearestNode (0x61a520) skips a
						link whose disabled bit (0x20, set and cleared by trigger
						events 26 / 25) is set (0x61a6a6 TEST [RDX+2],0x20).
						Used only for enemies whose follow path also honours
						that bit (Boss_DreadNaught); the 1998 follow path still
						targets disabled nodes and needs the plain update.
===================================================================*/
void UpdateNearestOpenNode( OBJECT * Object )
{
	float Distance;
	int i;
	float Temp;
	NODE * Node;
	NODE * NodeLink;

	if( !NodeNetworkHeader.State )
		return;

	if( !Object->NearestNode )
		return;
	Node = (NODE *) Object->NearestNode;

	Distance = DistanceVector2Vector( (VECTOR*) &Node->Pos , (VECTOR*) &Object->Pos );

	for( i = 0 ; i < Node->NumOfLinks ; i ++ )
	{
		NodeLink = Node->NodeLink[i];

		if( NodeLink->Flags & NODE_DISABLED )
			continue;

		Temp = DistanceVector2Vector( (VECTOR*) &NodeLink->Pos , (VECTOR*) &Object->Pos );

		if( ( Temp < Distance ) && AI_ClearLOS( &Object->Pos ,Object->Group, &NodeLink->Pos ) )
		{
			Distance = Temp;

			if( !( Object->NodeNetwork & NodeLink->NetMask ) )
			{
				if( ( Object->NodeNetwork & Node->NetMask ) )
				{
					Object->LastNearestNode = (void*) Node;
				}
			}

			Object->NearestNode = (void*) NodeLink;
		}
	}
}
/*===================================================================
	Procedure	:		Save the node flags
	Input		:		FILE * fp
	Output		:		FILE * fp
	Notes		:		Trigger events 25 / 26 clear and set the disabled bit
						(0x20) during play, and nothing else in the save
						records it. Forsaken Remastered saves every node's
						flags (operator<<= on kexForsakenNode, 0x698760).
						Written as the node count (i32), then each node's
						u16 Flags in array order.
===================================================================*/
FILE * SaveNodeFlags( FILE * fp )
{
	int32_t	Num;
	int32_t	i;

	if( fp )
	{
		Num = NodeNetworkHeader.State ? NodeNetworkHeader.NumOfNodes : 0;
		fwrite( &Num, sizeof( Num ), 1, fp );

		for( i = 0; i < Num; i++ )
			fwrite( &NodeNetworkHeader.FirstNode[ i ].Flags, sizeof( u_int16_t ), 1, fp );
	}

	return( fp );
}

/*===================================================================
	Procedure	:		Load the node flags
	Input		:		FILE * fp
	Output		:		FILE * fp (nullptr, closed, if the node count cannot
						be read or differs from the level's)
===================================================================*/
FILE * LoadNodeFlags( FILE * fp )
{
	int32_t	Num = -1;
	int32_t	i;

	if( fp )
	{
		file_read( &Num, sizeof( Num ), 1, fp );

		if( !file_read_ok( fp ) || ( Num != ( NodeNetworkHeader.State ? NodeNetworkHeader.NumOfNodes : 0 ) ) )
		{
			fclose( fp );
			return( nullptr );
		}

		for( i = 0; i < Num; i++ )
			file_read( &NodeNetworkHeader.FirstNode[ i ].Flags, sizeof( u_int16_t ), 1, fp );
	}

	return( fp );
}
#endif

/*===================================================================
	Procedure	:		Which Node to aim for to get to my target Node....
	Input		:		int16_t Network..Which Network...
				:		NODE * NodeFrom ...Which node im close to..
				:		NODE * NodeTo...Which node im trying to get to...
	Output		:		NODE * Which node to go to get to my destination quickly..
===================================================================*/
NODE * NodeRoutes::which_node( u_int32_t Network , NODE * NodeFrom , NODE * NodeTo )
{
	float Distance,Temp;
	int i;
	NODE * NodeLink;
	NODE * NodeReturn;
	float * na;

	if( !NodeNetworkHeader.State )
		return nullptr;

	if( (NodeFrom == NodeTo) || !NodeFrom || !NodeTo )
		return NodeFrom;

	Distance = -1.0F;
	NodeReturn = nullptr;

	for( i = 0 ; i < NodeFrom->NumOfLinks ; i ++ )
	{
		NodeLink = NodeFrom->NodeLink[i];

		na = NodeArray;
		na += ( NodeLink->NodeNum * NodeNetworkHeader.NumOfNodes ) + NodeTo->NodeNum;
		Temp = *na;
		if( (Temp != -1.0F ) && ( (Distance == -1.0F) || (Temp < Distance ) ) )
		{
			if( NodeLink->NetMask & Network )
			{
				NodeReturn = NodeLink;
				Distance = Temp;
			}
		}

	}
	return NodeReturn;
}
/*===================================================================
	Procedure	:		Which Node to aim for to get to get away from my target....
	Input		:		int16_t Network..Which Network...
				:		NODE * NodeFrom ...Which node im close to..
				:		NODE * NodeTo...Which node im trying to get to...
	Output		:		NODE * Which node to go to get to my destination quickly..
===================================================================*/
NODE * NodeRoutes::which_retreat_node( u_int32_t Network , NODE * NodeFrom , NODE * NodeTo )
{
	float Distance,Temp;
	int i;
	NODE * NodeLink;
	NODE * NodeReturn;
	float * na;


	if( !NodeNetworkHeader.State )
		return nullptr;

	if( (NodeFrom == NodeTo) || !NodeFrom || !NodeTo )
		return NodeFrom;

	Distance = -1.0F;
	NodeReturn = nullptr;

	for( i = 0 ; i < NodeFrom->NumOfLinks ; i ++ )
	{
		NodeLink = NodeFrom->NodeLink[i];

		na = NodeArray;
		na += ( NodeLink->NodeNum * NodeNetworkHeader.NumOfNodes ) + NodeTo->NodeNum;
		Temp = *na;
		if( (Distance == -1.0F) || (Temp > Distance ) )
		{
			if( NodeLink->NetMask & Network )
			{
				NodeReturn = NodeLink;
				Distance = Temp;
			}
			else
			{
				//if its not on my network but is closer then the one on my network is useless so dont use it..
				NodeReturn = nullptr;
				Distance = Temp;
			}
		}

	}
	return NodeReturn;
}

/*===================================================================
	Procedure	:		An Alternate root is needed so find a different node if possible..
	Input		:		int16_t Network..Which Network...
				:		NODE * NodeFrom ...Which node im close to..
				:		NODE * NodeTo...Which node im trying to get to...
	Output		:		NODE * Which node to go to for a different path..
===================================================================*/
NODE * ChooseAlternateNode( u_int32_t Network , NODE * NodeFrom , NODE * NodeTo )
{
	int i;
	NODE * NodeLink;

	if( !NodeNetworkHeader.State )
		return nullptr;

	for( i = 0 ; i < NodeFrom->NumOfLinks ; i ++ )
	{
		NodeLink = NodeFrom->NodeLink[i];

		if( (NodeLink != NodeTo) && (NodeLink->NetMask&Network) )
		{
			return NodeLink;
		}
	}
	return nullptr;
}

NODE * FindSuitableSplineNode( u_int32_t Network, NODE * NodeFrom , NODE *Node1 , NODE *Node2 , NODE *Node3 , NODE *Node4 )
{

	int i;
	NODE * NodeLink;

	if( !NodeNetworkHeader.State )
		return nullptr;

	for( i = 0 ; i < NodeFrom->NumOfLinks ; i ++ )
	{
		NodeLink = NodeFrom->NodeLink[i];
		if( (NodeLink->Flags & 0x20) ) continue;	/* KEX: skip 0x20 (disabled/shaft) nodes */
		if( (NodeLink != Node1 ) &&
			(NodeLink != Node2 ) &&
			(NodeLink != Node3 ) &&
			(NodeLink != Node4 ) &&
			(NodeLink->NetMask&Network) )
			return NodeLink;
	}
	for( i = 0 ; i < NodeFrom->NumOfLinks ; i ++ )
	{
		NodeLink = NodeFrom->NodeLink[i];
		if( (NodeLink->Flags & 0x20) ) continue;	/* KEX: skip 0x20 (disabled/shaft) nodes */
		if( NodeLink->NetMask&Network )
			return NodeLink;
	}
	/* Pass 3+4: drone is inside a shaft where every neighbor is 0x20 —
	 * allow 0x20 links as last resort so it can traverse the shaft chain. */
	for( i = 0 ; i < NodeFrom->NumOfLinks ; i ++ )
	{
		NodeLink = NodeFrom->NodeLink[i];
		if( (NodeLink != Node1 ) &&
			(NodeLink != Node2 ) &&
			(NodeLink != Node3 ) &&
			(NodeLink != Node4 ) &&
			(NodeLink->NetMask&Network) )
			return NodeLink;
	}
	for( i = 0 ; i < NodeFrom->NumOfLinks ; i ++ )
	{
		NodeLink = NodeFrom->NodeLink[i];
		if( NodeLink->NetMask&Network )
			return NodeLink;
	}
	return NodeFrom;
}
NODE * FindSuitableSplineNodeRandom( u_int32_t Network, NODE * NodeFrom , NODE *Node1 , NODE *Node2 , NODE *Node3 , NODE *Node4 )
{

	int i;
	NODE * NodeLink;

	if( !NodeNetworkHeader.State )
		return nullptr;

	for( i = 0 ; i < NodeFrom->NumOfLinks ; i ++ )
	{
		NodeLink = NodeFrom->NodeLink[i];
		if( (NodeLink != Node1 ) &&
			(NodeLink != Node2 ) &&
			(NodeLink != Node3 ) &&
			(NodeLink != Node4 ) &&
			(NodeLink->NetMask&Network) )
		{
			if( !Random_Range((u_int16_t) (NodeFrom->NumOfLinks / 2) ) )
				return NodeLink;
		}
	}
	for( i = 0 ; i < NodeFrom->NumOfLinks ; i ++ )
	{
		NodeLink = NodeFrom->NodeLink[i];
		if( (NodeLink != Node1 ) &&
			(NodeLink != Node2 ) &&
			(NodeLink != Node3 ) &&
			(NodeLink != Node4 ) &&
			(NodeLink->NetMask&Network) )
		{
			return NodeLink;
		}
	}
	for( i = 0 ; i < NodeFrom->NumOfLinks ; i ++ )
	{
		NodeLink = NodeFrom->NodeLink[i];
		if( NodeLink->NetMask&Network )
			return NodeLink;
	}
	return NodeFrom;
}

/*===================================================================
	Procedure	:		Special Update the nearest node for an object using its network number..
	Input		:		OBJECT * Object
	Output		:		Nothing
===================================================================*/

#define NODE_DIST(a,b)  DistanceVector2Vector( (VECTOR*)(a), (VECTOR*)(b) )

void NodeRoutes::update_nearest_special( OBJECT * Object )
{
	float Distance;
	int i;
	float Temp;
	NODE * Node;
	NODE * NodeLink;

	if( !NodeNetworkHeader.State )
		return;

	Node = (NODE *) Object->NearestNode;
	if( !Node )
		return;

	Distance = NODE_DIST( &Node->Pos , &Object->Pos );

	for( i = 0 ; i < Node->NumOfLinks ; i ++ )
	{
		NodeLink = Node->NodeLink[i];
		/* Integer gates first: strictly-less work, bit-identical
		 * short-circuit. Measured (wave-4f fishy): zero AI_ClearLOS
		 * rays fire here - the cost is the NodeInGroup traversal +
		 * sqrtf over the group's node list (memory-bound), inherent
		 * to the ported algorithm. Reorder kept, gains ~0. */
		if( ( Object->NodeNetwork & NodeLink->NetMask ) &&
			( Object->Group != NodeLink->Group ) )
		{
			Temp = NODE_DIST( &NodeLink->Pos , &Object->Pos );
			if( Temp < Distance )
			{
				bool _los;
				_los = AI_ClearLOS( &Object->Pos ,Object->Group, &NodeLink->Pos );
				if( _los )
				{
					Distance = Temp;
					Object->NearestNode = (void*) NodeLink;
				}
			}
		}
	}
	Node = (NODE *) NodeInGroup[Object->Group];
	while( Node )
	{
		if( (Object->NodeNetwork & Node->NetMask) && (Node != Object->NearestNode) )
		{
			Temp = NODE_DIST( &Node->Pos , &Object->Pos );
			if( Temp < Distance )
			{
				bool _los;
				_los = AI_ClearLOS( &Object->Pos ,Object->Group, &Node->Pos );
				if( _los )
				{
					Distance = Temp;
					Object->NearestNode = (void*) Node;
				}
			}
		}
		Node = Node->NextNodeInGroup;
	}
	Node = (NODE *) Object->NearestNode;

}

#ifdef EDITION_REMASTER
/*===================================================================
	Procedure	:		Next node toward a target (Remaster crawlers with
				:		AI_BEHAVIOUR_CRAWLFOLLOWTARGET).
	Input		:		u_int32_t	Network
				:		NODE	*	NodeFrom	the node the crawler has reached
				:		u_int16_t	Group		the crawler's group
				:		u_int16_t	TargetGroup
				:		VECTOR	*	TargetPos
				:		NODE	*	Current		the crawler's current next node
	Output		:		NODE	*	the link of NodeFrom to take; Current when a
				:					goal node exists but no link is usable;
				:					nullptr when no goal node exists (the caller
				:					falls back to FindSuitableSplineNode)

	Port of the ai.bCrawlFollowTarget branch of Forsaken Remastered's
	kexForsakenAIBrainCrawl::ChooseNextPathNode (ForsakenEx @0x5db7b0).
	The goal is the decision node of the network, in the crawler's group or
	the target's group and not disabled, whose SolidPos is nearest the
	target; the result is the usable link of NodeFrom whose SolidPos is
	nearest the goal. Distances are squared, as in the original, and there
	is no exclusion of the node just left.
===================================================================*/
NODE * NodeRoutes::toward_target( u_int32_t Network, NODE * NodeFrom, u_int16_t Group, u_int16_t TargetGroup, VECTOR * TargetPos, NODE * Current )
{
	NODE	*	Goal = nullptr;
	NODE	*	Node;
	NODE	*	NodeLink;
	NODE	*	Next;
	float		Best;
	float		Dist;
	VECTOR		Delta;
	u_int16_t	Groups[ 2 ] = { Group, TargetGroup };
	int			NumGroups = ( TargetGroup == Group ) ? 1 : 2;
	int			g;
	int			i;

	if( !NodeNetworkHeader.State || !NodeFrom )
		return nullptr;

	Best = 1e30F;
	for( g = 0; g < NumGroups; g++ )
	{
		for( Node = NodeInGroup[ Groups[ g ] ]; Node; Node = Node->NextNodeInGroup )
		{
			if( !( Node->Flags & NODE_DECISION ) || ( Node->Flags & NODE_DISABLED ) || !( Node->NetMask & Network ) )
				continue;
			Delta.x = Node->SolidPos.x - TargetPos->x;
			Delta.y = Node->SolidPos.y - TargetPos->y;
			Delta.z = Node->SolidPos.z - TargetPos->z;
			Dist = ( Delta.x * Delta.x ) + ( Delta.y * Delta.y ) + ( Delta.z * Delta.z );
			if( Dist < Best )
			{
				Best = Dist;
				Goal = Node;
			}
		}
	}

	if( !Goal )
		return nullptr;

	Next = Current;
	Best = 1e30F;
	for( i = 0; i < NodeFrom->NumOfLinks; i++ )
	{
		NodeLink = NodeFrom->NodeLink[ i ];
		if( ( NodeLink->Flags & NODE_DISABLED ) || !( NodeLink->NetMask & Network ) )
			continue;
		Delta.x = Goal->SolidPos.x - NodeLink->SolidPos.x;
		Delta.y = Goal->SolidPos.y - NodeLink->SolidPos.y;
		Delta.z = Goal->SolidPos.z - NodeLink->SolidPos.z;
		Dist = ( Delta.x * Delta.x ) + ( Delta.y * Delta.y ) + ( Delta.z * Delta.z );
		if( Dist < Best )
		{
			Best = Dist;
			Next = NodeLink;
		}
	}
	return Next;
}
#endif /* EDITION_REMASTER */

/*===================================================================
	Procedure	:		Return Pos of nearest node to a point
	Input		:		VECTOR	*	Pos
				:		u_int16_t	*	Group
				:		VECTOR	*	TopLeft
				:		VECTOR	*	BottomRight
	Output		:		float		Distance ( -1 None )
===================================================================*/
float ReturnClosestNode( VECTOR * Pos, VECTOR * NearestNodePos, u_int16_t * Group, VECTOR * TopLeft, VECTOR * BottomRight )
{
	int			i;
	float		Temp;
	NODE	*	Node;
	NODE	*	NearestNode = nullptr;
	float		Distance = -1.0F;

	if( !NodeNetworkHeader.State )
		return Distance;

	Node = NodeNetworkHeader.FirstNode;

	for( i = 0 ; i < NodeNetworkHeader.NumOfNodes; i ++ )
	{
		if( !( ( Node->Pos.x > TopLeft->x ) && ( Node->Pos.x < BottomRight->x ) &&
			   ( Node->Pos.y > TopLeft->y ) && ( Node->Pos.y < BottomRight->y ) &&
			   ( Node->Pos.z > TopLeft->z ) && ( Node->Pos.z < BottomRight->z ) ) )
		{
			Temp = DistanceVector2Vector( (VECTOR*) &Node->Pos , Pos );

			if( Distance < 0.0F )
			{
				Distance = Temp;
				NearestNode = Node;
			}
			else
			{
				if( Temp < Distance )
				{
					Distance = Temp;
					NearestNode = Node;
				}
			}
		}
		Node++;
	}

	if( NearestNode )
	{
		NearestNodePos->x = NearestNode->Pos.x;
		NearestNodePos->y = NearestNode->Pos.y;
		NearestNodePos->z = NearestNode->Pos.z;
		*Group = NearestNode->Group;
	}
	return( Distance );
}

#ifdef EDITION_REMASTER
/*===================================================================
	Procedure	:	Stand each lift-wait node on its lift
	Input		:	Nothing
	Output		:	Nothing
	Forsaken Remastered's node loader (kexForsakenLevel::LoadPathNodes,
	ForsakenEx 0x6971a0) traces every node 4000 down and stands it 75
	above what it hits, as Nodeload does. Nodes with flag 0x40 (lift waits)
	are traced against the BG objects as well (RayCast::Trace mode 2), and
	its level loader places the BG objects before the nodes, so a lift-wait
	node stands on its lift at the lift's start pose. Nodeload runs before
	the BG objects exist; this re-traces those nodes once LoadBGOFiles has
	placed them. A node the trace misses keeps its authored position, as in
	Remastered. Only defend2 has flag-0x40 nodes (its CargoDrone's lift
	waits); its other drone nodes keep Nodeload's floor snap, which is
	Remastered's mode-1 trace.
===================================================================*/
void NodeSnapLiftWaits( void )
{
	VECTOR		Move_Off = { 0.0F, -4000.0F, 0.0F };
	VECTOR		Hit;
	VECTOR		NewTarget;
	NORMAL		Normal;
	u_int16_t	HitGroup;
	NODE	*	NodePnt;
	int			e;

	if( !NodeNetworkHeader.State )
		return;

	NodePnt = NodeNetworkHeader.FirstNode;
	for( e = 0; e < NodeNetworkHeader.NumOfNodes; e++, NodePnt++ )
	{
		if( !( NodePnt->Flags & 0x40 ) || !NodePnt->LegalGroup )
			continue;
		if( BackgroundCollide( &MCloadheadert0, &Mloadheader, &NodePnt->Pos, NodePnt->Group, &Move_Off,
							   &Hit, &HitGroup, &Normal, &NewTarget, true, nullptr ) )
		{
			NodePnt->SolidPos = Hit;
			NodePnt->SolidPos.y += 75.0F;
		}
		else
		{
			NodePnt->SolidPos = NodePnt->Pos;
		}
	}
}
#endif

namespace { NodeRoutes g_nodes; }

bool Nodeload( char * Filename ) { return g_nodes.load( Filename ); }
void NodeRelease( void ) { g_nodes.release(); }
NODE * WhichNode( u_int32_t Network , NODE * NodeFrom , NODE * NodeTo ) { return g_nodes.which_node( Network, NodeFrom, NodeTo ); }
NODE * WhichRetreatNode( u_int32_t Network , NODE * NodeFrom , NODE * NodeTo ) { return g_nodes.which_retreat_node( Network, NodeFrom, NodeTo ); }
void UpdateNearestNodeSpecial( OBJECT * Object ) { g_nodes.update_nearest_special( Object ); }
#ifdef EDITION_REMASTER
NODE * ChooseNodeTowardTarget( u_int32_t Network, NODE * NodeFrom, u_int16_t Group, u_int16_t TargetGroup, VECTOR * TargetPos, NODE * Current ) { return g_nodes.toward_target( Network, NodeFrom, Group, TargetGroup, TargetPos, Current ); }
#endif
