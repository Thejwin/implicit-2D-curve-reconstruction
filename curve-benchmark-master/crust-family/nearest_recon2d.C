// nearest neighbor curve reconstruction algorithm
// ("A simple provable algorithm for curve reconstruction" by Dey and Kumar,
//  Proc. ACM-SIAM Sympos. Discr. Algorithms, 1999, pp. 893-894.)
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
void nearest_recon2d(const REAL * pointcoord, const int num_points, 
		     const struct triangulateio & deltri, 
		     int * & edgelist, int & num_edges);
REAL nearest_recon2d_compare(const REAL * pointcoord,
			     const int ip0, const int ip1, const int ip2);
void nearest_recon2d_free_edges(struct triangulateio & t);


//************************** Main Algorithm ************************

void nearest_recon2d(const REAL * pointcoord, const int num_points, 
		     int * & edgelist, int & num_edges)
// 2d nearest neighbor curve reconstruction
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

  assert(edgelist == NULL);
  num_edges = 0;
  if (num_points < 3) return;

  points.numberofpoints = num_points;
  points.numberofpointattributes = 0;
  points.pointlist = (REAL *) pointcoord;  // cast to remove constant

  // construct the Delaunay triangulation of the sample points
  triangulate("-Q -z -e -N -B -E", &points, &deltri, NULL);
 
  nearest_recon2d(pointcoord, num_points, deltri, edgelist, num_edges);

  nearest_recon2d_free_edges(deltri);
  // Note: Do not free points or you will be deallocate your input pointcoord.
}

void nearest_recon2d(const REAL * pointcoord, const int num_points, 
		     const struct triangulateio & deltri, 
		     int * & edgelist, int & num_edges)
// 2d nearest neighbor curve reconstruction
// returns edgelist and num_edges
// pointcoord   = array of point coordinates.
//   Point i has coordinate (pointcoord[2*i], pointcoord[2*i+1]).
// num_points   = number of points.
// deltri = Delaunay triangulation created by Schewchuk's triangle program
// edgelist = array of edges in the reconstruction. returned value. 
//   Edge j has endpoints (*edgelist_ptr[2*j], *edgelist_ptr[2*j+1])
//   edgelist should initially be NULL.
// num_edges = number of reconstruction edges. returned value.
{
  const int UNDEFINED = -1;

  assert(edgelist == NULL);
  num_edges = 0;
  if (num_points < 3) return;

  int * nearest = new int[num_points];
  int * second_neighbor = new int[num_points];

  for (int ip = 0; ip < num_points; ip++)
    nearest[ip] = second_neighbor[ip] = UNDEFINED;

  // find nearest neighbor for each point
  for (int ie = 0; ie < deltri.numberofedges; ie++)
    for (int j = 0; j < 2; j++) {
      int ip0 = deltri.edgelist[2*ie+j];
      int ip1 = deltri.edgelist[2*ie+1-j];

      if (nearest[ip0] == UNDEFINED ||
	  nearest_recon2d_compare(pointcoord, ip0, ip1, nearest[ip0]) < 0)
	nearest[ip0] = ip1;
    };

  // find second neighbor for each point
  for (int ie = 0; ie < deltri.numberofedges; ie++)
    for (int j = 0; j < 2; j++) {
      int ip0 = deltri.edgelist[2*ie+j];
      int ip1 = deltri.edgelist[2*ie+1-j];

      // every point has some neighbor in the Delaunay triangulation
      assert(nearest[ip0] != UNDEFINED);

      int ip_nearest = nearest[ip0];
      REAL nx = pointcoord[2*ip_nearest] - pointcoord[2*ip0];
      REAL ny = pointcoord[2*ip_nearest+1] - pointcoord[2*ip0+1];
      REAL vx = pointcoord[2*ip1] - pointcoord[2*ip0];
      REAL vy = pointcoord[2*ip1+1] - pointcoord[2*ip0+1];

      if (nx*vx + ny*vy < 0) {
	// direction (vx,vy) is at least 90 degrees from directin (nv,ny)
	if (second_neighbor[ip0] == UNDEFINED ||
	    nearest_recon2d_compare(pointcoord, ip0, ip1, 
				    second_neighbor[ip0]) < 0)
	  second_neighbor[ip0] = ip1;
      };
    };

  // flag reconstruction edges
  bool * edge_flag = new bool[deltri.numberofedges];

  for (int ie = 0; ie < deltri.numberofedges; ie++) {
    edge_flag[ie] = false;
    for (int j = 0; j < 2; j++) {
      int ip0 = deltri.edgelist[2*ie+j];
      int ip1 = deltri.edgelist[2*ie+1-j];

      if (ip1 == nearest[ip0] || ip1 == second_neighbor[ip0])
	edge_flag[ie] = true;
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

  delete [] nearest;
  delete [] second_neighbor;
  delete [] edge_flag;
}

REAL nearest_recon2d_compare(const REAL * pointcoord,
			     const int ip0, const int ip1, const int ip2)
// return negative number if distance(ip0,ip1) < dist(ip0, ip2)
// return positive number if distance(ip0,ip1) > dist(ip0, ip2)
// return zero if distance(ip0,ip1) == dist(ip1, ip2)
{
  REAL dx1 = pointcoord[2*ip1] - pointcoord[2*ip0];
  REAL dy1 = pointcoord[2*ip1+1] - pointcoord[2*ip0+1];
  REAL dx2 = pointcoord[2*ip2] - pointcoord[2*ip0];
  REAL dy2 = pointcoord[2*ip2+1] - pointcoord[2*ip0+1];

  REAL result = dx1*dx1 + dy1*dy1 - (dx2*dx2 + dy2*dy2);
  return(result);
}

void nearest_recon2d_free_edges(struct triangulateio & t)
// free (and clear) edgelists in triangulatio structure t
{
  if (t.edgelist != NULL) free(t.edgelist);
  t.edgelist = NULL;
  if (t.edgemarkerlist != NULL) free(t.edgemarkerlist);
  t.edgemarkerlist = NULL;
  if (t.normlist != NULL) free(t.normlist);
  t.normlist = NULL;
  t.numberofedges = 0;
}

