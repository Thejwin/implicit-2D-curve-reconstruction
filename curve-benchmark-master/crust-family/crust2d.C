// crust curve reconstruction algorithm 
// ("The Crust and the $\beta$-Skeleton: Combinatorial Curve Reconstruction"
//  by Amenta, Eppstein and Bern, Graphical Models and Image Processing, 
//  Vol. 60, 1998, pp. 123-135.)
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
void crust2d(const REAL * pointcoord, const int num_points, 
	     const struct triangulateio & deltri, 
	     const struct triangulateio & vor,
	     int * & edgelist, int & num_edges);
void crust2d_free_points_edges(struct triangulateio & t);


//************************** Main Algorithm ************************

void crust2d(const REAL * pointcoord, const int num_points, 
	     int * & edgelist, int & num_edges)
// 2d crust reconstruction algorithm
// returns edgelist and num_edges
// pointcoord   = array of point coordinates.
//   Point i has coordinate (pointcoord[2*i], pointcoord[2*i+1]).
// num_points   = number of points.
// edgelist = array of edges in the reconstruction. returned value. 
//   Edge j has endpoints (*edgelist_ptr[2*j], *edgelist_ptr[2*j+1])
//   edgelist should initially be NULL.
// num_edges = number of reconstruction edges. returned value.
{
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
  crust2d(pointcoord, num_points, deltri, vor, edgelist, num_edges);

  crust2d_free_points_edges(deltri);
  crust2d_free_points_edges(vor);
  // Note: Do not free points or you will be deallocate your input pointcoord.
}

void crust2d(const REAL * pointcoord, const int num_points, 
	     const struct triangulateio & deltri, 
	     const struct triangulateio & vor,
	     int * & edgelist, int & num_edges)
// 2d crust reconstruction algorithm
// returns edgelist and num_edges
// pointcoord   = array of point coordinates.
//   Point i has coordinate (pointcoord[2*i], pointcoord[2*i+1]).
// num_points   = number of points.
// deltri = Delaunay triangulation created by Schewchuk's triangle program
// vor = Voronoi diagram created by Schewchuk's triangle program
// edgelist = array of edges in the reconstruction. returned value. 
//   Edge j has endpoints (*edgelist_ptr[2*j], *edgelist_ptr[2*j+1])
//   edgelist should initially be NULL.
// num_edges = number of reconstruction edges. returned value.
{
  struct triangulateio empty_triangulateio = 
    {NULL, NULL, NULL, 0, 0, NULL, NULL, NULL, NULL, 0, 0, 0,
     NULL, NULL, 0, NULL, 0, NULL, 0, NULL, NULL, NULL, 0};

  struct triangulateio crust_points = empty_triangulateio;
  struct triangulateio crust_deltri = empty_triangulateio;

  assert(edgelist == NULL);
  num_edges = 0;
  if (num_points < 3) return;

  // allocate and create array crust_points.pointlist
  crust_points.numberofpoints = num_points + vor.numberofpoints;
  crust_points.pointlist = new REAL[2*crust_points.numberofpoints];

  for (int ip = 0; ip < num_points; ip++) {
    crust_points.pointlist[2*ip] = pointcoord[2*ip];
    crust_points.pointlist[2*ip+1] = pointcoord[2*ip+1];
  };

  for (int ip = 0; ip < vor.numberofpoints; ip++) {
    crust_points.pointlist[2*ip + 2*num_points] = vor.pointlist[2*ip];
    crust_points.pointlist[2*ip+1 + 2*num_points] = vor.pointlist[2*ip+1];
  };

  // construct Delaunay triangulation of sample points and voronoi vertices
  triangulate("-Q -z -e -N -B -E", &crust_points, &crust_deltri, NULL);

  // count crust edges
  num_edges = 0;
  for (int ie = 0; ie < crust_deltri.numberofedges; ie++) {
    if (crust_deltri.edgelist[2*ie] < num_points &&
	crust_deltri.edgelist[2*ie+1] < num_points)
      // both endpoints of edge ie are sample points
      // therefore, edge ie is in the crust
      num_edges++;
  };

  // store crust edges in edgelist
  if (num_edges > 0) {
    edgelist = new int[2*num_edges];
    if (edgelist == NULL) return;
    int k = 0;
    for (int ie = 0; ie < crust_deltri.numberofedges; ie++)
      if (crust_deltri.edgelist[2*ie] < num_points &&
	  crust_deltri.edgelist[2*ie+1] < num_points) {
	// both endpoints of edge ie are sample points
	// therefore, edge ie is in the crust
	assert (k < num_edges);
	edgelist[2*k] = crust_deltri.edgelist[2*ie];
	edgelist[2*k+1] = crust_deltri.edgelist[2*ie+1];
	k++;
      };
    assert (k == num_edges);
  };


  // use delete (not free) to deallocate crust_points.pointlist
  delete [] crust_points.pointlist;
  crust_points.pointlist = NULL;

  crust2d_free_points_edges(crust_deltri);
}

void crust2d_free_points_edges(struct triangulateio & t)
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
