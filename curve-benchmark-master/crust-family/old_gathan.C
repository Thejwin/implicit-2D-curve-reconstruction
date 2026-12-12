// original gathan curve reconstruction algorithm 
// ("Reconstructing curves with sharp corners" by Dey and Wenger,
//  Proc. 16th Annual Symp. Comput. Geom., 2000, pp. 233-241)
// Implementation by R. Wenger: 12/11/00

#include <assert.h>
#include <math.h>
#include <stdlib.h>
#include <values.h>

// Standard Template Library
#include <algorithm>
#include <vector>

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
void gathan1(const REAL * pointcoord, const int num_points, 
	     const float max_pv_angle, const float min_vd_ratio,
	     const struct triangulateio & deltri, 
	     const struct triangulateio & vor,
	     const REAL * pole_dir,
	     int * & edgelist, int & num_edges);
void gathan1_free_points_edges(struct triangulateio & t);
REAL gathan1_compare_edges(const REAL * pointlist,
			   const int * edgelist,
			   const int e0, const int e1);
void compute_pole_dir2d(const REAL * pointcoord, const int num_points, 
			const struct triangulateio & deltri, 
			const struct triangulateio & vor,
			REAL * pole_dir_coord);

class gathan1_compare_edges_func{

protected:
  const REAL * pointlist;
  const int * edgelist;

public:
  gathan1_compare_edges_func(const REAL * p, const int * e) : 
    pointlist(p), edgelist(e) {};

  int operator()(int e0, int e1) const{
    REAL tmp_result = gathan1_compare_edges(pointlist, edgelist, e0, e1);
    if (tmp_result < 0)
      return(1);
    else
      return(0);
  }
};

//************************** Main Algorithm ************************

void gathan1(const REAL * pointcoord, const int num_points, 
	     const float max_pv_angle, const float min_vd_ratio,
	     int * & edgelist, int & num_edges)
// original gathan curve reconstruction
// returns edgelist and num_edges
// pointcoord   = array of point coordinates.
//   Point i has coordinate (pointcoord[2*i], pointcoord[2*i+1]).
// num_points   = number of points.
// max_pv_angle = max angle between pole and Vor edge
// min_vd_ratio = min ratio between Vor edge and Delaunay edge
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

  // compute pole directions
  REAL * pole_dir = new REAL[2*num_points];
  compute_pole_dir2d(pointcoord, num_points, deltri, vor, pole_dir);

  // reconstruct curve
  gathan1(pointcoord, num_points, max_pv_angle, min_vd_ratio,
	  deltri, vor, pole_dir, edgelist, num_edges);

  gathan1_free_points_edges(deltri);
  gathan1_free_points_edges(vor);
  delete [] pole_dir;
  // Note: Do not free points or you will be deallocate your input pointcoord.
}

void gathan1(const REAL * pointcoord, const int num_points, 
	     const float max_pv_angle, const float min_vd_ratio,
	     const struct triangulateio & deltri, 
	     const struct triangulateio & vor,
	     const REAL * pole_dir,
	     int * & edgelist, int & num_edges)
// original gathan curve reconstruction
// returns edgelist and num_edges
// pointcoord   = array of point coordinates.
//   Point i has coordinate (pointcoord[2*i], pointcoord[2*i+1]).
// num_points   = number of points.
// max_pv_angle = max angle between pole and Vor edge
// min_vd_ratio = min ratio between Vor edge and Delaunay edge
// deltri = Delaunay triangulation created by Schewchuk's triangle program
// vor = Voronoi diagram created by Schewchuk's triangle program
// pole_dir = pole directions
//   Point i has pole direction (pole_dir[2*i], pole_dir[2*i+1]).
// edgelist = array of edges in the reconstruction. returned value. 
//   Edge j has endpoints (*edgelist_ptr[2*j], *edgelist_ptr[2*j+1])
//   edgelist should initially be NULL.
// num_edges = number of reconstruction edges. returned value.
{
  const int UNDEFINED = -1;

  class POINT_DATA {
  public:
    int e[2];
    int degree;
  };

  class EDGE_DATA {
  public:
    EDGE_DATA()
    { recon = false; };
    bool recon;
  };

  assert(edgelist == NULL);
  num_edges = 0;
  if (num_points < 3) return;

  POINT_DATA * pdata = new POINT_DATA[num_points];
  EDGE_DATA * edata = new EDGE_DATA[deltri.numberofedges];

  // initialize pdata
  for (int ip = 0; ip < num_points; ip++) {
    pdata[ip].e[0] = pdata[ip].e[1] = UNDEFINED;
    pdata[ip].degree = 0;
  };

  double cos_pv = cos(M_PI * max_pv_angle / 180.0);
  double sq_min_vd_ratio = min_vd_ratio * min_vd_ratio;
  for (int i = 0; i < vor.numberofedges; i++)
    for (int j = 0; j < 2; j++) {

      int ip0 = deltri.edgelist[2*i+j];
      int ip1 = deltri.edgelist[2*i+1-j];
      int iv0 = vor.edgelist[2*i+j];
      int iv1 = vor.edgelist[2*i+1-j];

      assert(0 <= ip0 && 0 <= ip1 && ip0 < num_points && ip1 < num_points);

      REAL dx = pointcoord[2*ip1] - pointcoord[2*ip0];
      REAL dy = pointcoord[2*ip1+1] - pointcoord[2*ip0+1];

      double sq_del_edge_length = dx*dx + dy*dy;
      double sq_ratio;

      if (iv0 < 0 || iv1 < 0 || sq_del_edge_length == 0)
	sq_ratio = MAXDOUBLE;
      else {
	REAL vdx = vor.pointlist[2*iv1] - vor.pointlist[2*iv0];
	REAL vdy = vor.pointlist[2*iv1+1] - vor.pointlist[2*iv0+1];
	double sq_vor_edge_length = vdx*vdx + vdy*vdy;

	sq_ratio = sq_vor_edge_length/sq_del_edge_length;
      };

      if (sq_del_edge_length > 0) {

	double norm = sqrt(sq_del_edge_length);
	dx = dx/norm;
	dy = dy/norm;

	// sin_pd = sin of pole direction and delaunay edge direction
	double sin_pd = pole_dir[2*ip0] * dy - pole_dir[2*ip0+1] * dx;

	if (sin_pd >= cos_pv && sq_ratio >= sq_min_vd_ratio) {
	  if (pdata[ip0].e[0] < 0 || 
	      gathan1_compare_edges(pointcoord, deltri.edgelist, 
				    pdata[ip0].e[0], i) > 0)
	    pdata[ip0].e[0] = i;
	}
	else if (-sin_pd >= cos_pv && sq_ratio >= sq_min_vd_ratio) {
	  if (pdata[ip0].e[1] < 0 || 
	      gathan1_compare_edges(pointcoord, deltri.edgelist, 
				    pdata[ip0].e[1], i) > 0)
	    pdata[ip0].e[1] = i;
	};
      };
    };

  for (int i = 0; i < deltri.numberofedges; i++)
    edata[i].recon = false;

  // flag potential reconfiguration edges
  for (int i = 0; i < num_points; i++) 
    for (int j = 0; j < 2; j++) {
      int ie = pdata[i].e[j];
      if (ie >= 0)
	edata[ie].recon = true;
    };

  // sort edges by increasing length
  std::vector<int> edge_array;
  for (int i = 0; i < deltri.numberofedges; i++)
    if (edata[i].recon == true)
      edge_array.push_back(i);

  sort(edge_array.begin(), edge_array.end(), 
       gathan1_compare_edges_func(pointcoord, deltri.edgelist));

  for (int i = 0; i < num_points; i++)
    pdata[i].degree = 0;

  for (int i = 0; i < edge_array.size(); i++) {
    int ie = edge_array[i];
    int ip[2];

    for (int j = 0; j < 2; j++)
      ip[j] = deltri.edgelist[2*ie + j];

    if (pdata[ip[0]].degree >= 2 || pdata[ip[1]].degree >= 2) {
      edata[ie].recon = false;
    }
    else {
      pdata[ip[0]].degree++;
      pdata[ip[1]].degree++;
    };
  };

  // count reconstruction edges
  num_edges = 0;
  for (int ie = 0; ie < deltri.numberofedges; ie++)
    if (edata[ie].recon)
      num_edges++;

  // store crust edges in edgelist
  if (num_edges > 0) {
    edgelist = new int[2*num_edges];
    if (edgelist == NULL) return;
    int k = 0;
    for (int ie = 0; ie < deltri.numberofedges; ie++)
      if (edata[ie].recon) {
	assert (k < num_edges);
	edgelist[2*k] = deltri.edgelist[2*ie];
	edgelist[2*k+1] = deltri.edgelist[2*ie+1];
	k++;
      };
    assert (k == num_edges);
  };

  delete [] pdata;
  delete [] edata;
}

void gathan1_free_points_edges(struct triangulateio & t)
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

REAL gathan1_compare_edges(const REAL * pointlist,
			   const int * edgelist,
			   const int e0, const int e1)
{
  int e[2];
  REAL sq_length[2];

  e[0] = e0;
  e[1] = e1;

  for (int j = 0; j < 2; j++) {

    int ip0 = edgelist[2*e[j]];
    int ip1 = edgelist[2*e[j]+1];

    REAL dx = pointlist[2*ip0] - pointlist[2*ip1];
    REAL dy = pointlist[2*ip0+1] - pointlist[2*ip1+1];

    sq_length[j] = dx*dx + dy*dy;
  };

  REAL diff = sq_length[0] - sq_length[1];
  return(diff);
}
