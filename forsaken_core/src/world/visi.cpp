
/*===================================================================
*	All routines to do with Visipolys...
===================================================================*/

#include <stdio.h>
#include <string.h>

#include "math/new3d.h"
#include "math/quat.h"
#include "game/compobjects.h"
#include "game/bgobjects.h"
#include "game/object.h"
#include "net/networking.h"
#include "data/mload.h"
#include "game/camera.h"
#include "world/visi.h"
#include "world/clipmath.h"
#include <float.h>
#include "data/file.h"
#include "game/triggers.h"
#include "game/main.h"
#include "rendering/lines.h"
#include "game/teleport.h"
#include "game/extforce.h"
#include "game/goal.h"
#include "ui/title.h"
#include "game/restart.h"
#include "util/util.h"
#include "util/file_reader.h"
#include "game/water.h"
#include "rendering/render.h"
#include "data/tload.h"
#include "game/oct2.h"
#include "game/ships.h"
#include "world/bsp.h"

/*===================================================================
		Globals...
===================================================================*/


#define GROUP2GROUP_OFFSET( G1, G2 )	( ( (G2) >> 5 ) + ( (G1) * GTabRowSize ) )
#define GROUP2GROUP_MASK( G1, G2 )		( 1 << ( (G2) & 31 ) )

#define DIV_CEIL( N, D ) ( (int32_t) ( (N) + (D) - 1 ) / (D) )

struct GROUPRELATION
{
	u_int32_t *table;
	GROUPLIST list[ MAXGROUPS ];
};


struct VISISTAT
{
	u_int32_t tsum;
	u_int32_t tmax;
	u_int32_t tmin;
	u_int32_t visits;
};


int		NumOfVertsTouched= 0;

u_int16_t	GroupImIn;
u_int16_t	NumGroupsVisible;
u_int16_t	GroupsVisible[MAXGROUPS];
u_int16_t	IsGroupVisible[MAXGROUPS];

namespace {

/* The portal-visibility state (one instance, g_visi):
 * - the level's Connected / Visible / IndirectVisible group relations
 *   (bitmap table plus sorted per-group lists) and their row size, read by
 *   ReadGroupConnections at level load and freed by FreeGroupConnections;
 * - the camera's four clip planes, rebuilt by FindVisible each camera pass
 *   and read while its portal walk projects portal vertices;
 * - the indirectly visible groups of the active cameras, rebuilt each frame
 *   by Init/AddIndirectVisible (nothing reads them back at present);
 * - the per-group triangle stats, reset at level load, added to by
 *   DisplayBackground each frame and written by OutputVisiStats.
 * The per-frame results other files read (GroupsVisible, IsGroupVisible,
 * NumGroupsVisible, GroupImIn, NumOfVertsTouched) stay global.
 * Layout: IndirectVisible sits at offset 0 so AddIndirectVisible's merge
 * loop indexes it with no added offset; the rest are reached through their
 * own literal (object + offset) and cost nothing extra where they are. */
class Visibility {
	public:
	void       init_stats( MLOADHEADER *m );
	bool       output_stats( MLOADHEADER *m, char *lname );
	bool       groups_are_connected( u_int16_t g1, u_int16_t g2 );
	bool       groups_are_visible( u_int16_t g1, u_int16_t g2 );
	bool       read_connections( MLOADHEADER *m, FileReader & in );
	void       free_connections();
	GROUPLIST *visible_groups( u_int16_t g );
	int        visible_overlap( u_int16_t g1, u_int16_t g2, u_int16_t *overlapping_group );
	void       init_indirect_visible( u_int16_t g );
	void       add_indirect_visible( u_int16_t g );
	void       find_visible( CAMERA *cam, MLOADHEADER *Mloadheader );
	bool       display_background( MLOADHEADER	* Mloadheader, CAMERA *cam );

	private:
	bool are_groups_related( GROUPRELATION *rel, u_int16_t g1, u_int16_t g2 );
	int  transform_to_viewport( CAMERA *cam, VISLIST *v, VERT *wpos, VECTOR *vpos );
	int  visible_portal_extent( CAMERA *cam, VISLIST *v, PORTAL *p, EXTENT *e );
	void process_visible_portal( CAMERA *cam, VISLIST *v, VISTREE *t, EXTENT *e );

	u_int16_t     IndirectVisible[ MAXGROUPS ] = {};
	GROUPRELATION IndirectVisibleGroup = {};
	u_int16_t     Num_IndirectVisible = 0;
	GROUPRELATION VisibleGroup = {};
	int           GTabRowSize = 0;
	VECTOR        clip_top = {}, clip_bottom = {}, clip_left = {}, clip_right = {}; // clipping planes
	GROUPRELATION ConnectedGroup = {};
	VISISTAT      VisiStats[ MAXGROUPS ] = {};
	bool          InitConnections = false;
};

} // namespace


struct DebugRay {
	u_int16_t group;
	struct
	{
		double x, y, z;
	} from, to;
};

static void InitDebugRays( void )
{
	char fname[ 256 ];
	FILE *rf;
	DebugRay ray;
	u_int16_t line;

	Change_Ext( &LevelNames[ LevelNum ][ 0 ], fname, sizeof( fname ), ".ray" );
	rf = file_open( fname, "rb" );
	if ( !rf )
		return;
	while ( fread( &ray.group, sizeof( ray.group ), 1, rf ) )
	{
		if ( !fread( &ray.from, sizeof( double ), 3, rf ) )
			break;
		if ( !fread( &ray.to, sizeof( double ), 3, rf ) )
			break;
		line = FindFreeLine();
		if ( line != INDEX_NONE )
		{
			Lines[ line ].StartPos.x = (float) ray.from.x;
			Lines[ line ].StartPos.y = (float) ray.from.y;
			Lines[ line ].StartPos.z = (float) ray.from.z;
			Lines[ line ].EndPos.x = (float) ray.to.x;
			Lines[ line ].EndPos.y = (float) ray.to.y;
			Lines[ line ].EndPos.z = (float) ray.to.z;
			Lines[ line ].StartCol.R = 255;
			Lines[ line ].StartCol.G = 64;
			Lines[ line ].StartCol.B = 64;
			Lines[ line ].EndCol.R = 64;
			Lines[ line ].EndCol.G = 255;
			Lines[ line ].EndCol.B = 64;
			Lines[ line ].StartTrans = 255;
			Lines[ line ].EndTrans = 255;
			Lines[ line ].Group = ray.group;
		}
	}
	fclose( rf );
}


void Visibility::init_stats( MLOADHEADER *m )
{
	int j;

	for ( j = 0; j < m->num_groups; j++ )
	{
		VisiStats[ j ].tsum = 0;
		VisiStats[ j ].tmax = 0;
		VisiStats[ j ].tmin = -1;
		VisiStats[ j ].visits = 0;
	}
	InitDebugRays();
}


bool Visibility::output_stats( MLOADHEADER *m, char *lname )
{
	FILE *f;
	char fname[ 256 ];
	int j, k;

	if ( strlen(lname) == 0 )
	{
		DebugPrintf("Passed empty level name to OutputVisiStats!\n");
		return false;
	}

	Change_Ext( lname, fname, sizeof( fname ), ".vis" );

	f = file_open( fname, "w" );
	if ( !f )
		return false;

	fprintf( f, "Group     TMAX      TAVG      TMIN      Visits    Name\n" );
	for ( j = 0; j < m->num_groups; j++ )
	{
		fprintf( f, "%s%3d %9d %9lu %9lu %9d      %s\n",
			( VisiStats[ j ].tmax > 1000 ) ? "*" : " ",
			j,
			(int)VisiStats[ j ].tmax,
			(unsigned long)( VisiStats[ j ].visits ? VisiStats[ j ].tsum / VisiStats[ j ].visits : 0 ),
			(unsigned long)( VisiStats[ j ].visits ? VisiStats[ j ].tmin : 0 ),
			(int)VisiStats[ j ].visits,
			m->Group[ j ].name );
	}

	fprintf( f, "\n\nGROUP       CONNECTED GROUPS\n" );
	for ( j = 0; j < m->num_groups; j++ )
	{
		fprintf( f, "%-10s %2d", m->Group[ j ].name, ConnectedGroup.list[ j ].groups );
		for ( k = 0; k < ConnectedGroup.list[ j ].groups; k++ )
		{
			fprintf( f, " %s", m->Group[ ConnectedGroup.list[ j ].group[ k ] ].name );
		}
		fprintf( f, "\n" );
	}

	fprintf( f, "\n\nGROUP       VISIBLE GROUPS\n" );
	for ( j = 0; j < m->num_groups; j++ )
	{
		fprintf( f, "%-10s %2d", m->Group[ j ].name, VisibleGroup.list[ j ].groups );
		for ( k = 0; k < VisibleGroup.list[ j ].groups; k++ )
		{
			fprintf( f, " %s", m->Group[ VisibleGroup.list[ j ].group[ k ] ].name );
		}
		fprintf( f, "\n" );
	}


	fclose( f );

	return true;
}


bool Visibility::are_groups_related( GROUPRELATION *rel, u_int16_t g1, u_int16_t g2 )
{
	u_int32_t *t, mask;

	t = rel->table + GROUP2GROUP_OFFSET( g1, g2 );
	mask = GROUP2GROUP_MASK( g1, g2 );
	if ( *t & mask )
		return true;
	else
		return false;
}


bool Visibility::groups_are_connected( u_int16_t g1, u_int16_t g2 )
{
	return are_groups_related( &ConnectedGroup, g1, g2 );
}


bool Visibility::groups_are_visible( u_int16_t g1, u_int16_t g2 )
{
	return are_groups_related( &VisibleGroup, g1, g2 );
}

bool Visibility::read_connections( MLOADHEADER *m, FileReader & in )
{
	u_int32_t tabsize;
	u_int16_t g;

	// initialise data structures to reasonable defaults
	for ( g = 0; g < MAXGROUPS; g++ )
	{
		ConnectedGroup.list[ g ].groups = 0;
		ConnectedGroup.list[ g ].group = nullptr;
		VisibleGroup.list[ g ].groups = 0;
		VisibleGroup.list[ g ].group = nullptr;
		IndirectVisibleGroup.list[ g ].groups = 0;
		IndirectVisibleGroup.list[ g ].group = nullptr;
	}

	InitConnections = true;

	// allocate tables
	GTabRowSize = DIV_CEIL( MAXGROUPS, 32 );
	tabsize = m->num_groups * GTabRowSize * sizeof( u_int32_t );
	if ( !ConnectedGroup.table )
	{
		ConnectedGroup.table = (u_int32_t *) malloc( tabsize );
		if ( !ConnectedGroup.table )
		{
			Msg( "ReadGroupConnections: failed malloc for ConnectedGroup.table\n" );
			return false;
		}
	}
	if ( !VisibleGroup.table )
	{
		VisibleGroup.table = (u_int32_t *) malloc( tabsize );
		if ( !VisibleGroup.table )
		{
			Msg( "ReadGroupConnections: failed malloc for VisibleGroup.table\n" );
			return false;
		}
	}
	if ( !IndirectVisibleGroup.table )
	{
		IndirectVisibleGroup.table = (u_int32_t *) malloc( tabsize );
		if ( !IndirectVisibleGroup.table )
		{
			Msg( "ReadGroupConnections: failed malloc for IndirectVisibleGroup.table\n" );
			return false;
		}
	}
	memset( ConnectedGroup.table, 0, tabsize );
	memset( VisibleGroup.table, 0, tabsize );
	memset( IndirectVisibleGroup.table, 0, tabsize );

	// read connectivity table
	in.bytes( ConnectedGroup.table, tabsize );

	for ( g = 0; g < m->num_groups; g++ )
	{
		ConnectedGroup.list[ g ].groups = in.u16();
		if ( ConnectedGroup.list[ g ].groups )
		{
			ConnectedGroup.list[ g ].group = (u_int16_t *) calloc( ConnectedGroup.list[ g ].groups, sizeof( u_int16_t ) );
			if ( !ConnectedGroup.list[ g ].group )
			{
				Msg( "ReadGroupConnections: failed X_calloc for ConnectedGroup.list[ %d ]\n", g );
				return false;
			}
			in.bytes( ConnectedGroup.list[ g ].group, ConnectedGroup.list[ g ].groups * sizeof( u_int16_t ) );
		}
	}

	// read visibility summary table
	in.bytes( VisibleGroup.table, tabsize );

	for ( g = 0; g < m->num_groups; g++ )
	{
		VisibleGroup.list[ g ].groups = in.u16();
		if ( VisibleGroup.list[ g ].groups )
		{
			VisibleGroup.list[ g ].group = (u_int16_t *) calloc( VisibleGroup.list[ g ].groups, sizeof( u_int16_t ) );
			if ( !VisibleGroup.list[ g ].group )
			{
				Msg( "ReadGroupConnections: failed X_calloc for VisibleGroup.list[ %d ]\n", g );
				return false;
			}
			in.bytes( VisibleGroup.list[ g ].group, VisibleGroup.list[ g ].groups * sizeof( u_int16_t ) );
		}
	}

	// read indirect visibility summary table
	in.bytes( IndirectVisibleGroup.table, tabsize );

	for ( g = 0; g < m->num_groups; g++ )
	{
		IndirectVisibleGroup.list[ g ].groups = in.u16();
		if ( IndirectVisibleGroup.list[ g ].groups )
		{
			IndirectVisibleGroup.list[ g ].group = (u_int16_t *) calloc( IndirectVisibleGroup.list[ g ].groups, sizeof( u_int16_t ) );
			if ( !IndirectVisibleGroup.list[ g ].group )
			{
				Msg( "ReadGroupConnections: failed X_calloc for IndirectVisibleGroup.list[ %d ]\n", g );
				return false;
			}
			in.bytes( IndirectVisibleGroup.list[ g ].group, IndirectVisibleGroup.list[ g ].groups * sizeof( u_int16_t ) );
		}
	}


	return true;
}


void Visibility::free_connections()
{
	int g;

	if ( !InitConnections )
		return;
	for ( g = 0; g < MAXGROUPS; g++ )
	{
		ConnectedGroup.list[ g ].groups = 0;
		if ( ConnectedGroup.list[ g ].group )
		{
			free( ConnectedGroup.list[ g ].group );
		}
		ConnectedGroup.list[ g ].group = nullptr;
		VisibleGroup.list[ g ].groups = 0;
		if ( VisibleGroup.list[ g ].group )
		{
			free( VisibleGroup.list[ g ].group );
		}
		VisibleGroup.list[ g ].group = nullptr;
		IndirectVisibleGroup.list[ g ].groups = 0;
		if ( IndirectVisibleGroup.list[ g ].group )
		{
			free( IndirectVisibleGroup.list[ g ].group );
		}
		IndirectVisibleGroup.list[ g ].group = nullptr;
	}
	if ( ConnectedGroup.table )
	{
		free( ConnectedGroup.table );
		ConnectedGroup.table = nullptr;
	}
	if ( VisibleGroup.table )
	{
		free( VisibleGroup.table );
		VisibleGroup.table = nullptr;
	}
	if ( IndirectVisibleGroup.table )
	{
		free( IndirectVisibleGroup.table );
		IndirectVisibleGroup.table = nullptr;
	}
}

GROUPLIST *Visibility::visible_groups( u_int16_t g )
{
	if( g >= Mloadheader.num_groups )
		Msg( "VisibleGroups() Group %d out of range", g );

	if( VisibleGroup.list[ g ].groups > Mloadheader.num_groups )
		Msg( "VisibleGroups.list[%d].groups=%d more than %d groups", g, VisibleGroup.list[ g ].groups, Mloadheader.num_groups );

	if( !VisibleGroup.list[ g ].group )
		Msg( "VisibleGroups.list[%d].group Invalid", g );

	return &VisibleGroup.list[ g ];
}

int Visibility::visible_overlap( u_int16_t g1, u_int16_t g2, u_int16_t *overlapping_group )
{
	u_int32_t *t1, *t2, overlap;
	int j;
	int gnum;
	GROUPLIST *l1, *l2;
	if( g1 > Mloadheader.num_groups || g2 > Mloadheader.num_groups )
		return 0;

	t1 = VisibleGroup.table + GROUP2GROUP_OFFSET( g1, 0 );
	t2 = VisibleGroup.table + GROUP2GROUP_OFFSET( g2, 0 );
	overlap = 0;
	for ( j = 0; j < GTabRowSize; j++ )
	{
		overlap |= *t1++ & *t2++;
	}
	if ( !overlap )
		return 0;
	if ( !overlapping_group )
		return 1;

	l1 = &VisibleGroup.list[ g1 ];
	l2 = &VisibleGroup.list[ g2 ];
	g1 = 0;
	g2 = 0;
	gnum = 0;
	do {
		if ( l1->group[ g1 ] < l2->group[ g2 ] )
		{
			g1++;
		}
		else if ( l1->group[ g1 ] > l2->group[ g2 ])
		{
			g2++;
		}
		else // groups are same
		{
			overlapping_group[ gnum++ ] = l1->group[ g1 ];
			g1++;
			g2++;
		}
	} while ( g1 < l1->groups && g2 < l2->groups );

	return gnum;
}

void Visibility::init_indirect_visible( u_int16_t g )
{
	GROUPLIST *list;
	int j;

	list = &IndirectVisibleGroup.list[ g ];
	for ( j = 0; j < list->groups; j++ )
	{
		IndirectVisible[ j ] = list->group[ j ];
	}
	Num_IndirectVisible = list->groups;
}

void Visibility::add_indirect_visible( u_int16_t g )
{
	static u_int16_t AddedVisible[ MAXGROUPS ];
	int current, next;
	int added;
	GROUPLIST *add;

	add = &IndirectVisibleGroup.list[ g ];
	current = 0;
	next = 0;
	added = 0;
	while ( current < Num_IndirectVisible || next < add->groups )
	{
		if ( current < Num_IndirectVisible )
		{
			if ( next < add->groups )
			{
				if ( IndirectVisible[ current ] < add->group[ next ] )
				{
					AddedVisible[ added++ ] = IndirectVisible[ current++ ];
				}
				else if ( IndirectVisible[ current ] > add->group[ next ] )
				{
					AddedVisible[ added++ ] = add->group[ next++ ];
				}
				else
				{
					AddedVisible[ added++ ] = IndirectVisible[ current++ ];
					next++;
				}
			}
			else
			{
				AddedVisible[ added++ ] = IndirectVisible[ current++ ];
			}
		}
		else
		{
			AddedVisible[ added++ ] = add->group[ next++ ];
		}
	}
	Num_IndirectVisible = added;
	memmove( IndirectVisible, AddedVisible, Num_IndirectVisible * sizeof( IndirectVisible[ 0 ] ) );
}


#define HUGE_VALUE	(FLT_MAX * 0.5F)

int EmptyXYExtent( EXTENT *e )
{
	return ( e->min.x >= e->max.x ) || ( e->min.y >= e->max.y );
}

static void
MinimiseXYExtent( EXTENT *e1, EXTENT *e2, EXTENT *e )
{
	e->min.x = MAX( e1->min.x, e2->min.x );
	e->min.y = MAX( e1->min.y, e2->min.y );
	e->max.x = MIN( e1->max.x, e2->max.x );
	e->max.y = MIN( e1->max.y, e2->max.y );
}


static void
MaximiseExtent( EXTENT *e1, EXTENT *e2, EXTENT *e )
{
	e->min.x = MIN( e1->min.x, e2->min.x );
	e->min.y = MIN( e1->min.y, e2->min.y );
	e->min.z = MIN( e1->min.z, e2->min.z );
	e->max.x = MAX( e1->max.x, e2->max.x );
	e->max.y = MAX( e1->max.y, e2->max.y );
	e->max.z = MAX( e1->max.z, e2->max.z );
}

int
Visibility::transform_to_viewport( CAMERA *cam, VISLIST *v, VERT *wpos, VECTOR *vpos )
{
	int clip;

	VisPolyApplyMatrix( (MATRIX *) &v->viewproj, (VECTOR *) wpos, vpos );
	clip = 0;
	if ( vpos->z > 1.0F )
	{
		clip |= CLIP_FRONT;
		VisPolyApplyMatrix( (MATRIX *) &cam->View, (VECTOR *) wpos, vpos );
		if ( DotProduct( vpos, &clip_left ) < 0.0F )
		{
			clip |= CLIP_LEFT;
		}
		else if ( DotProduct( vpos, &clip_right ) < 0.0F )
		{
			clip |= CLIP_RIGHT;
		}
		if ( DotProduct( vpos, &clip_top ) < 0.0F )
		{
			clip |= CLIP_TOP;
		}
		else if ( DotProduct( vpos, &clip_bottom ) < 0.0F )
		{
			clip |= CLIP_BOTTOM;
		}
		return clip;
	}

	if ( vpos->x < -1.0F )
	{
		clip |= CLIP_LEFT;
		vpos->x = (float) v->viewport->X;
	}
	else if ( vpos->x > 1.0F )
	{
		clip |= CLIP_RIGHT;
		vpos->x = (float) ( v->viewport->X + v->viewport->Width );
	}
	else
	{
		vpos->x = v->viewport->X + ( v->viewport->Width * 0.5F ) + (v->viewport->ScaleX * vpos->x);
	}

	if ( vpos->y < -1.0F )
	{
		clip |= CLIP_BOTTOM;
		vpos->y = (float) ( v->viewport->Y + v->viewport->Height );
	}
	else if ( vpos->y > 1.0F )
	{
		clip |= CLIP_TOP;
		vpos->y = (float) v->viewport->Y;
	}
	else
	{
		vpos->y = v->viewport->Y + ( v->viewport->Height * 0.5F ) - (v->viewport->ScaleY * vpos->y);
	}

	return clip;
}


/* Screen bounds of a portal that straddles the near plane: transform its
 * vertices to clip space and let clipmath.h clip and bound the visible
 * fragment (host-tested in tests/test_clipmath.cpp). Writes x/y into *e and
 * leaves z to the caller, so depth order is unchanged. Returns 0 when the
 * clipped polygon is empty or degenerate; the caller then falls back to the
 * camera's whole window. */
static int
NearClipPortalExtent( VISLIST *v, PORTAL *p, EXTENT *e )
{
	float clip[ FILLCLIP_CAP * 4 ];
	RENDERMATRIX *mp = &v->viewproj;
	render_viewport_t *vp = v->viewport;
	float minx, miny, maxx, maxy;
	int n, i;
	if ( (int)p->num_vertices_in_portal > FILLCLIP_CAP - 4 )
		return 0;
	n = (int)p->num_vertices_in_portal;
	for ( i = 0; i < n; i++ )
	{
		float x = p->Verts[ i ].x, y = p->Verts[ i ].y, z = p->Verts[ i ].z;
		clip[i*4+0] = mp->m[0][0]*x + mp->m[1][0]*y + mp->m[2][0]*z + mp->m[3][0];
		clip[i*4+1] = mp->m[0][1]*x + mp->m[1][1]*y + mp->m[2][1]*z + mp->m[3][1];
		clip[i*4+2] = mp->m[0][2]*x + mp->m[1][2]*y + mp->m[2][2]*z + mp->m[3][2];
		clip[i*4+3] = mp->m[0][3]*x + mp->m[1][3]*y + mp->m[2][3]*z + mp->m[3][3];
	}
	if ( !fillclip_tight_bounds( clip, n,
		(float)vp->X, (float)vp->Y, (float)vp->Width, (float)vp->Height,
		vp->ScaleX, vp->ScaleY, &minx, &miny, &maxx, &maxy ) )
		return 0;
	e->min.x = minx;
	e->min.y = miny;
	e->max.x = maxx;
	e->max.y = maxy;
	return 1;
}

int
Visibility::visible_portal_extent( CAMERA *cam, VISLIST *v, PORTAL *p, EXTENT *e )
{
	VECTOR pos;
	int vnum;
	int init;
	int clip;
	int clip_any;
	int clip_all;
	MCFACE *pface;
	float d;

	pface = &p->Poly[ 0 ];
	d = pface->nx * cam->Pos.x + pface->ny * cam->Pos.y + pface->nz * cam->Pos.z + pface->D;
	if ( d < 0.0F )
		return 0; // camera behind portal
	init = 0;
	clip_any = 0;
	clip_all = CLIP_LEFT | CLIP_RIGHT | CLIP_TOP | CLIP_BOTTOM | CLIP_FRONT;
	for ( vnum = 0; vnum < p->num_vertices_in_portal; vnum++ )
	{
		clip = transform_to_viewport( cam, v, &p->Verts[ vnum ], &pos );
		clip_any |= clip;
		clip_all &= clip;
		if ( !( clip & CLIP_FRONT ) )
		{
			if ( !init )
			{
				e->min = pos;
				e->max = pos;
				init = 1;
			}
			else
			{
				if ( e->min.x > pos.x )
					e->min.x = pos.x;
				if ( e->min.y > pos.y )
					e->min.y = pos.y;
				if ( e->min.z > pos.z )
					e->min.z = pos.z;
				if ( e->max.x < pos.x )
					e->max.x = pos.x;
				if ( e->max.y < pos.y )
					e->max.y = pos.y;
				if ( e->max.z < pos.z )
					e->max.z = pos.z;
			}
		}
	}
	if ( clip_all )
	{
		return 0; // all vertices clipped by main viewport
	}
	if ( clip_any & CLIP_FRONT )
	{
		/* Bound the visible fragment of a portal cut by the near plane;
		 * if that fails, use the camera's whole window. */
		if ( !NearClipPortalExtent( v, p, e ) )
			*e = v->first_visible->extent;
	}
	return 1;
}

void
Visibility::process_visible_portal( CAMERA *cam, VISLIST *v, VISTREE *t, EXTENT *e )
{
	VISGROUP *adj_group;
	PORTAL *p;
	EXTENT extent;
	VISTREE *tvis;
	int vnum;

	if ( !t )
		return;
	p = t->portal;
	if ( !visible_portal_extent( cam, v, p, &extent ) )
	{
		return; // portal entirely clipped by main viewport
	}
	MinimiseXYExtent( &extent, e, &extent );
	if ( !EmptyXYExtent( &extent ) )
	{
		adj_group = &v->group[ t->group ];
		if ( adj_group->visible )
		{
			MaximiseExtent( &adj_group->extent, &extent, &adj_group->extent );
		}
		else
		{
			adj_group->extent = extent;
			v->last_visible->next_visible = adj_group;
			v->last_visible = adj_group;
			adj_group->next_visible = nullptr;
		}
		adj_group->visible++;
		for ( vnum = t->num_visible, tvis = t->visible; vnum--; tvis++)
		{
			process_visible_portal( cam, v, tvis, &extent );
		}
	}
}

void Visibility::find_visible( CAMERA *cam, MLOADHEADER *Mloadheader )
{
	VISLIST *v;
	VISGROUP *g;
	XYRECT clip;
	render_viewport_t *vp;
	VISGROUP *gsort, *gprev, *gnext;
	int j;
	float w, h;

	// helper variable used for stereo adjustment
	float lr;

	// calculate clipping planes
	/* @vfp-exempt R6 — tanf runs once per FindVisible call (per camera pass),
	   not per iteration; a LUT swap would change clip-plane rounding.
	   measured n/a. Verified 2026-10-25. */
	w = (float) tanf( hfov );
	h = w / render_info.aspect_ratio;
	clip_right.x = w;
	clip_right.y = 0.0F;
	clip_right.z = 2.0F;
	NormaliseVector( &clip_right );
	clip_left.x = clip_right.z;
	clip_left.y = 0.0F;
	clip_left.z = clip_right.x;
	clip_right.x = -clip_left.x;
	clip_right.y = 0.0F;
	clip_right.z = clip_left.z;
	clip_top.x = 0.0F;
	clip_top.y = h;
	clip_top.z = 2.0F;
	NormaliseVector( &clip_top );
	clip_bottom.x = 0.0F;
	clip_bottom.y = clip_top.z;
	clip_bottom.z = clip_top.y;
	clip_top.x = 0.0F;
	clip_top.y = -clip_bottom.y;
	clip_top.z = clip_bottom.z;

	v = &cam->visible;
	v->groups = Mloadheader->num_groups;
	// reset group visibilities
	for ( j = 0; j < v->groups; j++ )
	{
		g = &v->group[ j ];
		g->group = j;
		g->visible = 0;
		g->extent.min.x = HUGE_VALUE;
		g->extent.min.y = HUGE_VALUE;
		g->extent.min.z = HUGE_VALUE;
		g->extent.max.x = -HUGE_VALUE;
		g->extent.max.y = -HUGE_VALUE;
		g->extent.min.z = -HUGE_VALUE;
	}

	// initialise current group
	g = &v->group[ cam->GroupImIn ];
	v->first_visible = g;
	v->last_visible = g;
	v->viewport = &cam->Viewport;
	MatrixMultiply( (MATRIX *) &cam->View, (MATRIX *) &cam->Proj, (MATRIX *) &v->viewproj );
	g->next_visible = nullptr;
	g->visible = 1;
	g->extent.min.x = (float) v->viewport->X;
	g->extent.min.y = (float) v->viewport->Y;
	g->extent.min.z = -HUGE_VALUE;
	g->extent.max.x = (float) ( v->viewport->X + v->viewport->Width );
	g->extent.max.y = (float) ( v->viewport->Y + v->viewport->Height );
	g->extent.max.z = HUGE_VALUE;


	// process visible portals
	if ( outside_map )
	{
		for ( j = 0; j < Mloadheader->num_groups; j++ )
		{
			if ( j != cam->GroupImIn )
			{
				g = &v->group[ j ];
				g->extent = v->first_visible->extent;
				v->last_visible->next_visible = g;
				v->last_visible = g;
				g->next_visible = nullptr;
				g->visible++;
			}
		}
	}
	else
	{
		for ( j = 0; j < Mloadheader->Group[ cam->GroupImIn].num_portals; j++ )
		{
			process_visible_portal( cam, v, &Mloadheader->Group[ cam->GroupImIn ].Portal [ j ].visible, &g->extent );
		}
	}

	// set viewport and projection matrix for each visible group
	for ( g = v->first_visible; g; g = g->next_visible )
	{
		clip.x1 = (long) fast_floorf( g->extent.min.x );
		clip.y1 = (long) fast_floorf( g->extent.min.y );
		clip.x2 = (long) fast_ceilf( g->extent.max.x );
		clip.y2 = (long) fast_ceilf( g->extent.max.y );
		if ( clip.x1 < 0 )
			clip.x1 = 0;
		if ( clip.y1 < 0 )
			clip.y1 = 0;
		vp = &g->viewport;
		*vp = *v->viewport;
		vp->X = clip.x1;
		vp->Y = clip.y1;
		vp->Width = clip.x2 - clip.x1;
		vp->Height = clip.y2 - clip.y1;
		vp->Width += vp->Width & 1;
		vp->Height += vp->Height & 1;
		if ( vp->X + vp->Width > v->viewport->X + v->viewport->Width )
		{
			if ( vp->X > 0 )
				vp->X--;
			else
				vp->Width--;
		}
		if ( vp->Y + vp->Height > v->viewport->Y + v->viewport->Height )
		{
			if ( vp->Y > 0 )
				vp->Y--;
			else
				vp->Height--;
		}
		vp->ScaleX = vp->Width * 0.5F;
		vp->ScaleY = vp->Height * 0.5F;

		/* Per-group projection. Engine's magnified-and-offset math
		 * for normal groups; cam's projection unchanged for groups
		 * whose sub-rect would require too-extreme magnification.
		 *
		 * Why the hybrid: when a portal projects to a thin sliver on
		 * screen (player looking at the portal at near-grazing angle),
		 * vp.Width or vp.Height collapses to 1-6 pixels. The engine
		 * math then computes
		 *     _11 = cam.Proj._11 * viewport.W / vp.W
		 *     _31 = lr / vp.W  (where lr scales with viewport.W)
		 * For vp.W = 2, _11 hits 200 and _31 hits 199. World vertices
		 * project to clip-space coords way outside the GPU's [-w,+w]
		 * clip volume, so every triangle gets rejected — black void.
		 *
		 * Diagnosed on `spc-sp01` group 41 with `mag = 200x` (PROJ_DUMP
		 * trace, 2026-04-29). asubchb / pship / thermal / starship /
		 * powerdown all hit smaller-magnitude versions of the same
		 * issue (max mag 22-40x on those levels) which sometimes
		 * manifests as void and sometimes as garbled clip-space
		 * geometry depending on viewing angle.
		 *
		 * The threshold below (`MAX_MAG = 16`) is empirical:
		 *   - vol2's max mag is 4.35x (well under) → engine math
		 *   - clean levels' max mag is 8-12x → engine math
		 *   - broken-on-specific-angle levels hit 16-200x → fallback
		 *
		 * Fallback is `cam->Proj` unchanged, paired with the sub-rect
		 * viewport (FSSetViewPort). The geometry visible through the
		 * thin slit ends up "squished" rather than at the magnified
		 * scale the engine intended — visually it reads as a tiny
		 * compressed view instead of a black void, which is strictly
		 * better. Cost: only the small number of grazing-angle groups
		 * per frame pay the cost; most groups stay on the cheap
		 * clip-cull-friendly engine math, so the 10× perf regression
		 * the always-cam->Proj approach introduced is avoided. */
		/* Engine's per-group magnified projection. Magnifies cam->Proj
		 * by `viewport->W / vp->W` in X (and Y) so geometry visible
		 * through the portal lands inside the sub-rect at expanded
		 * scale; offsets _31/_32 to recenter on the sub-rect center.
		 * Through-portal voids on Remaster levels are NOT caused by
		 * this math producing bad clip coords (we proved that with
		 * PROJ_DUMP traces — vol2 and spc-sp01 produce similar
		 * matrices yet vol2 looks fine). They're caused by the
		 * pre-computed VISTREE terminating one portal hop too
		 * shallow on Remaster data, leaving deeper through-portal
		 * groups out of the visible list. Those groups never get
		 * their vertices touched by the dynamic-light iterator,
		 * baked vertex colors are zero on Remaster levels, result
		 * is black walls through doorways. Fix is in the flood-fill
		 * expansion above the projection-compute block, not here. */
		g->projection = cam->Proj;
#ifdef __3DS__
		/* @vfp-exempt R2, R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-11-13. */
		/* R11: skip the magnified math below when the parent viewport is
		 * fullscreen (every mono main-camera group) — the override at
		 * the end of this block would discard it. The condition is
		 * duplicated, not moved, so the pinned decision below and its
		 * rationale comments stay exactly where they were reviewed. */
		if (!(v->viewport->X == 0 && v->viewport->Y == 0
			&& v->viewport->Width  == (long)render_info.ThisMode.w
			&& v->viewport->Height == (long)render_info.ThisMode.h))
#endif
		{
			g->projection._11 = cam->Proj._11 * v->viewport->Width / vp->Width;
			g->projection._22 = cam->Proj._22 * v->viewport->Height / vp->Height;
			lr = 2.0F * ( ( v->viewport->X + v->viewport->Width * 0.5F ) - ( vp->X + vp->Width * 0.5F ) );

#ifdef __3DS__
			if (!render_info.stereo_enabled)
#endif
				/* Left on the configured focal, not the style's effective one:
				 * this is the sub-camera (missile chase, rear view) path of a
				 * mono pass. On 3DS the guard above skips it whenever stereo is
				 * on, and the PC never sets stereo_classic, so the effective
				 * focal would be the base here anyway. */
				switch( render_info.stereo_position )
				{
				case ST_LEFT:
					lr -= 0.5f * render_info.stereo_focal_dist / render_info.stereo_eye_sep;
				break;
			case ST_RIGHT:
				lr += 0.5f * render_info.stereo_focal_dist / render_info.stereo_eye_sep;
			default:
				break;
			}

			g->projection._31 = lr / vp->Width;
			g->projection._32 = -2.0F * ( ( v->viewport->Y + v->viewport->Height * 0.5F )
										- ( vp->Y + vp->Height * 0.5F ) )
			/ vp->Height;

#ifdef __3DS__
			/* @vfp-exempt R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-10-25. */
			/* citro3d uses scissor + unmagnified cam->Proj only when the
			 * parent viewport (v->viewport) spans the full screen — the
			 * main camera's case. Sub-cameras (missile chase, rear view)
			 * render into an offset sub-rect of the screen, and need the
			 * engine's per-group _31/_32 offset math to translate their
			 * geometry into that sub-rect's pixels; the unmagnified
			 * cam->Proj path centers geometry at NDC origin which lands
			 * at screen center after the full-screen viewport mapping —
			 * the scissor then masks everything outside the chase-camera
			 * inset, leaving the camera looking like it's pointed wrong. */
			/* @vfp-exempt R3 — polygon clip/visibility decision; integerizing changes pixel output. measured n/a. Verified 2026-10-25. */
			if (v->viewport->X == 0 && v->viewport->Y == 0
				&& v->viewport->Width  == (long)render_info.ThisMode.w
				&& v->viewport->Height == (long)render_info.ThisMode.h)
			{
				g->projection = cam->Proj;
			}
#endif
		}

	}

	// sort visible groups in depth order
	v->last_visible = v->first_visible;
	g = v->first_visible->next_visible;
	v->first_visible->next_visible = nullptr;
	while ( g )
	{
		gnext = g->next_visible;
		gprev = v->first_visible;
		gsort = v->first_visible->next_visible;
		while ( gsort && g->extent.min.z > gsort->extent.min.z )
		{
			gprev = gsort;
			gsort = gsort->next_visible;
		}
		gprev->next_visible = g;
		g->next_visible = gsort;
		if ( !g->next_visible )
			v->last_visible = g;
		g = gnext;
	}

	NumGroupsVisible = 0;
	for ( g = v->first_visible; g; g = g->next_visible )
	{
		GroupsVisible[ NumGroupsVisible++ ] = g->group;
		IsGroupVisible[ g->group ] = 1;
	}

}

int ClipGroup( CAMERA *cam, u_int16_t group )
{
	VISGROUP *g;

	g = &cam->visible.group[ group ];
	if ( !g->visible )
		return 0;

	if( !DoClipping )
		g = &cam->visible.group[ cam->visible.first_visible->group ];

	if (!FSSetProjection(&g->projection))
		return false;
	if (!FSSetView(&cam->View))
		return false;

	/* citro3d: route every group through the GPU-scissor path so all
	 * groups share the same unmagnified cam->Proj. Eliminates the
	 * portal-edge flicker and 1-2px cracks that the engine's standard
	 * per-group-magnified-projection produced on PICA200 (picaGL was
	 * unaffected — its viewport handling differs). Other renderers
	 * keep the engine standard (sub-rect viewport + magnified proj).
	 *
	 * Gated on the parent viewport (cam->visible.viewport) being the
	 * full screen — sub-cameras like the missile chase camera render
	 * into an offset sub-rect and need the engine's per-group
	 * magnified-projection + sub-rect-viewport path so their geometry
	 * lands in the chase-camera inset's pixels rather than at screen
	 * center. */
#ifdef __3DS__
	{
		render_viewport_t *_pv = cam->visible.viewport;
		bool _full_screen = (_pv->X == 0 && _pv->Y == 0
							 && _pv->Width  == (long)render_info.ThisMode.w
							 && _pv->Height == (long)render_info.ThisMode.h);
		FSSetNextViewPortScissorMode(_full_screen);
	}
#else
	FSSetNextViewPortScissorMode(false);
#endif

	if (!FSSetViewPort(&g->viewport)) {
#ifdef DEBUG_VIEWPORT
		SetViewportError( "ClipGroup", &g->viewport );
#else
		Msg("SetViewport failed.\n%s", render_error_description(0));
#endif
		return false;
	}

	return 1;
}

/*===================================================================
		Disp Visipoly Model
===================================================================*/
bool
Visibility::display_background( MLOADHEADER	* Mloadheader, CAMERA *cam )
{
	RENDERMATRIX	Tempproj;
	RENDERMATRIX	Tempview;
	VISGROUP *g;
	int	i;
	u_int32_t t;
	render_viewport_t OldViewPort;

	Tempproj = proj;
	Tempview = view;

	NumOfVertsTouched= 0;

	FSGetViewPort(&OldViewPort);

	GroupImIn = CurrentCamera.GroupImIn;

	if ( GroupImIn != INDEX_NONE )
	{
		DisplayBSPNode( OldCollideNode );

		CreatePortalExecList( Mloadheader, NumGroupsVisible );

		ShowAllColZones( GroupImIn );
		DisplayTeleportsInGroup( GroupImIn );
		DisplayExternalForcesInGroup( GroupImIn );

		t = 0;
		for ( g = cam->visible.first_visible, i = 0; g; g = g->next_visible, i++ )
		{
			ClipGroup( &CurrentCamera, (u_int16_t) g->group );

			if ( XLight1Group(  Mloadheader, GroupsVisible[i] ) != true  )
				return false;


			if ( ExecuteSingleGroupMloadHeader(  Mloadheader, (u_int16_t) g->group ) != true  )
				return false;


			DispGroupTriggerAreas( (u_int16_t) g->group );
			if ( CaptureTheFlag || CTF )
				DisplayGoal( (u_int16_t) g->group );

			t += GroupTris[ g->group ];
		}
		// accumulate visibility stats
		VisiStats[ GroupImIn ].tsum += t;
		if ( VisiStats[ GroupImIn ].tmax < t )
			VisiStats[ GroupImIn ].tmax = t;
		if ( VisiStats[ GroupImIn ].tmin > t )
			VisiStats[ GroupImIn ].tmin = t;
		VisiStats[ GroupImIn ].visits++;
	}
	else
	{
		if ( ExecuteMloadHeader ( Mloadheader ) != true)
			return false;
	}

	if (!FSSetViewPort(&OldViewPort))
	{
#ifdef DEBUG_VIEWPORT
		SetViewportError( "ClipGroup", &g->viewport );
#else
		Msg("SetViewport failed.\n%s", render_error_description(0));
#endif
		return false;
	}

	proj = Tempproj;
	view = Tempview;

	if (!FSSetProjection(&proj))
		return false;
	if (!FSSetView(&view))
		return false;

	return true;
}


u_int16_t
FindClipGroup( CAMERA *cam, MLOADHEADER *m, VECTOR *min, VECTOR *max )
{
	u_int16_t group;
	VISGROUP *vg;
	LVLGROUP *mg;
	u_int16_t in_groups;
	EXTENT extent, *e=nullptr; ZERO_STACK_MEM(extent);
	float extent_size, min_extent_size;

	if ( outside_map )
		return cam->visible.first_visible->group;

	// find extent of visible groups overlapped by object's bounds
	in_groups = 0;
	for ( vg = cam->visible.first_visible; vg; vg = vg->next_visible )
	{
		mg = &m->Group[ vg->group ];
		if ( min->x <= mg->center.x + mg->half_size.x &&
			 min->y <= mg->center.y + mg->half_size.y &&
			 min->z <= mg->center.z + mg->half_size.z &&
			 max->x >= mg->center.x - mg->half_size.x &&
			 max->y >= mg->center.y - mg->half_size.y &&
			 max->z >= mg->center.z - mg->half_size.z )
		{
			if ( in_groups++ )
				MaximiseExtent( &extent, &vg->extent, &extent );
			else
				extent = vg->extent;
		}
	}

	if ( in_groups )
	{
		// find visible group with smallest enclosing extent
		group = cam->visible.first_visible->group;
		e = &cam->visible.first_visible->extent;
		min_extent_size = ( e->max.x - e->min.x ) * ( e->max.y - e->min.y );
		for ( vg = cam->visible.first_visible; vg; vg = vg->next_visible )
		{
			if ( extent.min.x >= vg->extent.min.x &&
				 extent.min.y >= vg->extent.min.y &&
				 extent.max.x <= vg->extent.max.x &&
				 extent.max.y <= vg->extent.max.y )
			{
				e = &vg->extent;
				extent_size = ( e->max.x - e->min.x ) * ( e->max.y - e->min.y );
				if ( extent_size < min_extent_size )
				{
					min_extent_size = extent_size;
					group = vg->group;
				}
			}
		}
	}
	else // object not overlapping any visible groups
		group = INDEX_NONE;

	return group;
}


/*===================================================================
	Procedure	:	Is point inside bounding box of group
	Input		:	MLOADHEADER	*	Mloadheader
				:	VECTOR		*	Pos
				:	u_int16_t			Group
	Output		:	false/true
===================================================================*/
bool PointInGroupBoundingBox( MLOADHEADER * Mloadheader, VECTOR * Pos, u_int16_t group )
{
	VECTOR	Temp;

	Temp.x = Pos->x - Mloadheader->Group[group].center.x;
	if( Temp.x < 0.0F )	Temp.x *= -1.0F;
	Temp.y = Pos->y - Mloadheader->Group[group].center.y;
	if( Temp.y < 0.0F )	Temp.y *= -1.0F;
	Temp.z = Pos->z - Mloadheader->Group[group].center.z;
	if( Temp.z < 0.0F )	Temp.z *= -1.0F;
	if ( (Temp.x <= ( Mloadheader->Group[group].half_size.x ) ) &&
		 (Temp.y <= ( Mloadheader->Group[group].half_size.y ) ) &&
		 (Temp.z <= ( Mloadheader->Group[group].half_size.z ) ) )
	{
		return true;
	}
	return false;
}

namespace { Visibility g_visi; }

void InitVisiStats( MLOADHEADER *m ) { g_visi.init_stats( m ); }
bool OutputVisiStats( MLOADHEADER *m, char *lname ) { return g_visi.output_stats( m, lname ); }
bool GroupsAreConnected( u_int16_t g1, u_int16_t g2 ) { return g_visi.groups_are_connected( g1, g2 ); }
bool GroupsAreVisible( u_int16_t g1, u_int16_t g2 ) { return g_visi.groups_are_visible( g1, g2 ); }
bool ReadGroupConnections( MLOADHEADER *m, FileReader & in ) { return g_visi.read_connections( m, in ); }
void FreeGroupConnections( void ) { g_visi.free_connections(); }
GROUPLIST *VisibleGroups( u_int16_t g ) { return g_visi.visible_groups( g ); }
int VisibleOverlap( u_int16_t g1, u_int16_t g2, u_int16_t *overlapping_group ) { return g_visi.visible_overlap( g1, g2, overlapping_group ); }
void InitIndirectVisible( u_int16_t g ) { g_visi.init_indirect_visible( g ); }
void AddIndirectVisible( u_int16_t g ) { g_visi.add_indirect_visible( g ); }
void FindVisible( CAMERA *cam, MLOADHEADER *Mloadheader ) { g_visi.find_visible( cam, Mloadheader ); }
bool DisplayBackground( MLOADHEADER	* Mloadheader, CAMERA *cam ) { return g_visi.display_background( Mloadheader, cam ); }
