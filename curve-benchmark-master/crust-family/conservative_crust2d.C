// conservative crust curve reconstruction algorithm
// ("Curve reconstruction: connecting dots with good reason" 
//  by Dey, Mehlhorn and Ramos, Proc. 15th ACM Sympos. Comput. Geom., 
//  (1999), pp. 197-206.)
// Implementation by R. Wenger: 12/11/00

#include <assert.h>
#include <stdlib.h>
#include <values.h>

//***********************************************************
// if REAL is undefined, then #define REAL for triangle.h

#ifndef REAL
#ifdef SINGLE
#define REAL float
#else /* not SINGLE */
#define REAL double
#endif /* not SINGLE */
#endif
//***********************************************************

#include "triangle.h"

extern "C" void triangulate(char *,
			    struct triangulateio *,
			    struct triangulateio *,
			    struct triangulateio *);

// subroutines
void conservative_crust2d
  (const REAL * pointcoord, const int num_points, const float cc_parameter,
   const struct triangulateio & deltri, const struct triangulateio & vor, 
   int * & edgelist, int & num_edges);
void conservative_crust2d_free_points_edges(struct triangulateio & t);
REAL conservative_crust2d_orient
  (const REAL x0, const REAL y0, const REAL x1, const REAL y1,
   const REAL x2, const REAL y2);


//************************** Main Algorithm ************************

void conservative_crust2d
  (const REAL * pointcoord, const int num_points, const float cc_parameter,
   int * & edgelist, int & num_edges)
// 2d conservative crust curve reconstruction
// returns edgelist and num_edges
// pointcoord   = array of point coordinates.
//   Point i has coordinate (pointcoord[2*i], pointcoord[2*i+1]).
// num_points   = number of points.
// cc_parameter = conservative crust parameter. Suggested range [1.25,1.75].
//   Must be > 0.
// edgelist = array of edges in the reconstruction. returned value. 
//   Edge j has endpoints (*edgelist_ptr[2*j], *edgelist_ptr[2*j+1])
//   edgelist should initially be NULL.
// num_edges = number of reconstruction edges. returned value.
{
  assert (cc_parameter > 0);

  struct triangulateio empty_triangulateio = 
    {NULL, NULL, NULL, 0, 0, NULL, NULL, NULL, NULL, 0, 0, 0,
     NULL, NULL, 0, NULL, 0, NULL, 0, NULL, NULL, NULL, 0};

  struct triangulateio points = empty_triangulateio;
  struct triangulateio deltri = empty_triangulateio;
  struct triangulateio vor = empty_triangulateio;

  assert(edgelist == NULL);
  num_edges = 0;
  if (num_points < 3) return;

  points.numberofpoints = num_points;
  points.numberofpointattributes = 0;
  points.pointlist = (REAL *) pointcoord;  // cast to remove constant

  // construct Delaunay triangulation and Voronoi diagram of sample points
  triangulate("-Q -v -z -e -N -B -E", &points, &deltri, &vor);

  // construct crust
  conservative_crust2d(pointcoord, num_points, cc_parameter, deltri, vor, 
		       edgelist, num_edges);

  conservative_crust2d_free_points_edges(deltri);
  conservative_crust2d_free_points_edges(vor);
  // Note: Do not free points or you will be deallocate your input pointcoord.

}

void conservative_crust2d
  (const REAL * pointcoord, const int num_points, float cc_parameter,
   const struct triangulateio & deltri, const struct triangulateio & vor,
   int * & edgelist, int & num_edges)
// 2d conservative crust curve reconstruction
// returns edgelist and num_edges
// pointcoord   = array of point coordinates.
//   Point i has coordinate (pointcoord[2*i], pointcoord[2*i+1]).
// num_points   = number of points.
// cc_parameter = conservative crust parameter. Suggested range [1.25,1.75].
//   Must be > 0.
// deltri = Delaunay triangulation created by Schewchuk's triangle program
// vor = Voronoi diagram created by Schewchuk's triangle program
// edgelist = array of edges in the reconstruction. returned value. 
//   Edge j has endpoints (*edgelist_ptr[2*j], *edgelist_ptr[2*j+1])
//   edgelist should initially be NULL.
// num_edges = number of reconstruction edges. returned value.
{
  assert (cc_parameter > 0);

  assert(edgelist == NULL);
  num_edges = 0;
  if (num_points < 3) return;

  float cc_parameter_squared = cc_parameter * cc_parameter;

  // flag reconstruction edges
  bool * edge_flag = new bool[deltri.numberofedges];

  for (int ie = 0; ie < deltri.numberofedges; ie++) {
    edge_flag[ie] = true;

    // check that the edge is in Gabriel graph
    for (int j = 0; j < 2; j++) {
      if (vor.edgelist[2*ie+j] >= 0) {
	int del_ip0 = deltri.edgelist[2*ie+j];
	int del_ip1 = deltri.edgelist[2*ie+1-j];
	int vor_ip = vor.edgelist[2*ie+j];
	REAL del_x0 = pointcoord[2*del_ip0];
	REAL del_y0 = pointcoord[2*del_ip0+1];
	REAL del_x1 = pointcoord[2*del_ip1];
	REAL del_y1 = pointcoord[2*del_ip1+1];
	REAL vor_x = vor.pointlist[2*vor_ip];
	REAL vor_y = vor.pointlist[2*vor_ip+1];
	if (conservative_crust2d_orient
	    (del_x0, del_y0, del_x1, del_y1, vor_x, vor_y) < 0)
	  edge_flag[ie] = false;
      };
    };

    if (edge_flag[ie] == true) {
      int ip0 = deltri.edgelist[2*ie];
      int ip1 = deltri.edgelist[2*ie+1];
      REAL cx = (pointcoord[2*ip0] + pointcoord[2*ip1])/2.0;
      REAL cy = (pointcoord[2*ip0+1] + pointcoord[2*ip1+1])/2.0;
      REAL dx = pointcoord[2*ip1] - pointcoord[2*ip0];
      REAL dy = pointcoord[2*ip1+1] - pointcoord[2*ip0+1];
      REAL edge_length_squared = dx*dx + dy*dy;
      REAL ball_radius_squared = edge_length_squared/cc_parameter_squared;

      // O(n^2) algorithm but...
      for (int iv = 0; iv < vor.numberofpoints; iv++) {
	REAL vor_dx = vor.pointlist[2*iv] - cx;
	REAL vor_dy = vor.pointlist[2*iv+1] - cy;
	if (vor_dx*vor_dx + vor_dy*vor_dy < ball_radius_squared) {
	  edge_flag[ie] = false;
	  break;
	};
      };
    };
  };

  // count reconstruction edges
  num_edges = 0;
  for (int ie = 0; ie < deltri.numberofedges; ie++)
    if (edge_flag[ie] == true)
      num_edges++;

  // store reconstruction edges in edgelist
  if (num_edges > 0) {
    edgelist = new int[2*num_edges];
    if (edgelist == NULL) return;
    int k = 0;
    for (int ie = 0; ie < deltri.numberofedges; ie++)
      if (edge_flag[ie] == true) {
	assert (k < num_edges);
	edgelist[2*k] = deltri.edgelist[2*ie];
	edgelist[2*k+1] = deltri.edgelist[2*ie+1];
	k++;
      };
    assert (k == num_edges);
  };

  delete [] edge_flag;
}

REAL conservative_crust2d_orient
  (const REAL x0, const REAL y0, const REAL x1, const REAL y1,
   const REAL x2, const REAL y2)
// compute the orientation of points (x0,y0), (x1,y1), (x2,y2)
// return negative number if ((x0,y0), (x1,y1), (x2,y2)) make a right turn
// return positive number if ((x0,y0), (x1,y1), (x2,y2)) make a left turn
// return zero if ((x0,y0), (x1,y1), (x2,y2)) are collinear
{
  REAL dx0 = x1 - x0;
  REAL dy0 = y1 - y0;
  REAL dx1 = x2 - x1;
  REAL dy1 = y2 - y1;

  return(dx0 * dy1 - dy0 * dx1);
}

void conservative_crust2d_free_points_edges(struct triangulateio & t)
// free (and clear) pointlists and edgelists in triangulatio structure t
{
  if (t.pointlist != NULL) free(t.pointlist);
  t.pointlist = NULL;
  if (t.pointattributelist != NULL) free(t.pointattributelist);
  t.pointattributelist = NULL;
  if (t.pointmarkerlist != NULL) free (t.pointmarkerlist);
  t.pointmarkerlist = NULL;
  t.numberofpoints = 0;
  t.numberofpointattributes = 0;

  if (t.edgelist != NULL) free(t.edgelist);
  t.edgelist = NULL;
  if (t.edgemarkerlist != NULL) free(t.edgemarkerlist);
  t.edgemarkerlist = NULL;
  if (t.normlist != NULL) free(t.normlist);
  t.normlist = NULL;
  t.numberofedges = 0;
}
