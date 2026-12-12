// gathanG curve reconstruction algorithm 
// guaranteed reconstruction
// $Id: gathanG.C,v 1.4 2007/05/30 16:16:29 wenger Exp wenger $

#include <assert.h>
#include <math.h>
#include <stdlib.h>
#include <values.h>

// Standard Template Library
#include <algorithm>
#include <vector>

#ifdef DEBUG
#include <iostream>
#endif /* DEBUG */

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

class GATHANG_GRAPH;
class GATHANG_POINT_STACK;

using namespace std;

// subroutines
void gathanG(const REAL * pointcoord, const int num_points, 
	     const float min_corner_angle, int * & edgelist, int & num_edges);
void gathanG(const REAL * pointcoord, const int num_points, 
	     const float min_corner_angle, const int max_iter,
	     int * & edgelist, int & num_edges);
void gathanG
  (const REAL * pointcoord, const int num_points, const float min_corner_angle,
   const struct triangulateio & deltri, const struct triangulateio & vor,
   int * & edgelist, int & num_edges);
void gathanG
  (const REAL * pointcoord, const int num_points, 
   const float min_corner_angle, const int max_iter,
   const struct triangulateio & deltri, const struct triangulateio & vor,
   int * & edgelist, int & num_edges);
void gathanG
  (const REAL * pointcoord, const int num_points, 
   const float min_corner_angle, const float max_pole_pole_deviation, 
   const float min_vor_del_ratio, const int max_iter,
   int * & edgelist, int & num_edges);
void gathanG
  (const REAL * pointcoord, const int num_points, 
   const float min_corner_angle, const float max_pole_pole_deviation, 
   const float min_vor_del_ratio, const int max_iter,
   const struct triangulateio & deltri, const struct triangulateio & vor,
   int * & edgelist, int & num_edges);
void gathanG_base
  (GATHANG_GRAPH & graph, const float min_corner_angle, 
   const float max_pole_pole_deviation, const float min_vor_del_ratio,
   const REAL * vor_del_ratio, const REAL * pole_dir,
   const REAL * pole_pole_inner_product, const REAL * pole_edge_inner_product);
void gathanG_free_points_edges(struct triangulateio & t);
void compute_pole_dir2d(const REAL * pointcoord, const int num_points, 
			const struct triangulateio & deltri, 
			const struct triangulateio & vor,
			REAL * pole_dir_coord);
void gathanG_compute_vor_del_ratios
  (const REAL * pointcoord, 
   const struct triangulateio & deltri, const struct triangulateio & vor,
   REAL * vor_del_ratio);
void gathanG_compute_pole_pole_inner_products
  (const struct triangulateio & deltri, const REAL * pole_dir,
   REAL * pole_pole_inner_product);
void gathanG_compute_pole_edge_inner_products
  (const REAL * pointcoord, const struct triangulateio & deltri, 
   const REAL * pole_dir, REAL * pole_pole_inner_product);
void gathanG_connect_nearest
  (GATHANG_GRAPH & graph, const REAL * vor_del_ratio, 
   const REAL * pole_pole_inner_product, const REAL * pole_edge_inner_product,
   const float min_corner_vor_del_ratio,
   const float max_pole_pole_deviation, const float min_pole_edge_angle);
void gathanG_connect_close
  (GATHANG_GRAPH & graph, const REAL * vor_del_ratio, 
   const REAL * pole_pole_inner_product, const REAL * pole_edge_inner_product,
   const float min_corner_vor_del_ratio,
   const float max_pole_pole_deviation, const float min_pole_edge_angle,
   const float length_factor);
void gathanG_simple_connect_nearest
  (GATHANG_GRAPH & graph, 
   const REAL * pole_edge_inner_product, const float min_pole_edge_angle);
void gathanG_extend_pole_pole
  (GATHANG_GRAPH & graph, const REAL * vor_del_ratio, const REAL * pole_dir, 
   const REAL * pole_pole_inner_product, const float min_corner_vor_del_ratio,
   const float min_curve_angle, const float max_pole_pole_angle);
void gathanG_add_corner_edges
  (GATHANG_GRAPH & graph, const REAL * vor_del_ratio, const REAL * pole_dir,
   const float min_corner_vor_del_ratio, const float min_curve_angle);
void gathanG_extend_smooth
  (GATHANG_GRAPH & graph, const float min_free_angle,
   const float min_curve_angle);
bool gathanG_flag_long_nonrecon
  (GATHANG_GRAPH & graph, const REAL endpoint_sqlength_factor,
   const REAL corner_angle, const REAL separation_angle, 
   const REAL corner_sqlength_factor, const REAL adj_sqlength_factor);
void gathanG_identify_adjacent_nonrecon
  (GATHANG_GRAPH & graph, const int ie, const REAL * vor_del_ratio,
   const REAL * pole_dir, const float min_corner_vor_del_ratio);
void gathanG_identify_nonrecon
  (GATHANG_GRAPH & graph, const REAL * vor_del_ratio,
   const REAL * pole_dir, const float min_corner_vor_del_ratio);
bool gathanG_verify_edge
  (const GATHANG_GRAPH & graph, const int ih_recon, const int ih,
   const REAL * vor_del_ratio, const REAL * pole_dir, 
   const REAL * pole_pole_inner_product, const float cos_min_curve_angle, 
   const float cos_max_pole_pole_angle);
bool gathanG_check_potential_corner_edge
  (const GATHANG_GRAPH & graph, const int ie, const REAL cos_corner_angle,
   const REAL cos_separation_angle, const REAL sqlength_factor);
bool gathanG_check_corner_edge
  (const GATHANG_GRAPH & graph, const int ih, const int ih0, const int ih1,
   const REAL cos_separation_angle, const REAL sqlength_factor);
			 
void gathanG_normalize(REAL & vx, REAL & vy);
REAL gathanG_sqdist(const REAL * pointcoord, const int ip0, const int ip1);
REAL gathanG_orient(const REAL vx0, const REAL vy0, 
		    const REAL vx1, const REAL vy1);
REAL gathanG_orient(const REAL x0, const REAL y0, const REAL x1, const REAL y1,
		    const REAL x2, const REAL y2);
inline REAL gathanG_inner_product
  (const REAL * pole_dir, const int ip0, const int ip1)
// compute the inner product of two pole directions
{
  return(pole_dir[2*ip0]*pole_dir[2*ip1] + 
	 pole_dir[2*ip0+1]*pole_dir[2*ip1+1]);
};
REAL gathanG_max_adj_sqlength(const GATHANG_GRAPH & graph, const int ie);


//***************** Graph Adjacency Lists **************************

const int UNDEFINED = -1;

class GATHANG_GRAPH {

public :
  enum RECON_FLAG {RECON, POTENTIAL, NOT_RECON};

protected :

  struct VERTEX_DATA {
    int first;         // index of first half-edge in adjacency list
    int first_recon;   // index of first reconstruction half-edge in adj list
    int nearest;       // index of nearest neighbor vertex
    int second_nearest; // index of second nearest neighbor vertex
    int recon_degree;  // # incident recon edges
    REAL cos_recon_angle;  // cos reconstruction angle at vertex
  };

  struct EDGE_DATA {
    RECON_FLAG recon_edge_flag;  // reconstruction edge flag
    bool long_nonrecon_flag;     // long non-reconstruction edge flag
  };

  // vertex structures
  int nump;                  // # of points.  Points are indexed 0 to nump-1.
  const REAL * pointcoord;   // array of point coordinates
    // point ip has (x,y) coordinates (pointcoord[2*ip], pointcoord[2*ip+1])
  VERTEX_DATA * vdata;       // array of vertex data

  // edge structures
  int nume;                  // # of edges.  Edges are indexed 0 to nume-1.
  const int * edgelist;      // array of edge endpoints
    // Edge j has endpoints (edgelist[2*j], edgelist[2*j+1])
  EDGE_DATA * edata;         // array of edge data

  // half-edge adjacency lists
  int * adj_next;      
    // adj_next[ih] = index of next half-edge in adjacency list 
    //                for edgelist[ih]
    // Note: edgelist[ih] = origin of half-edge ih
  int * adj_next_recon;
    // adj_next_recon[i] = index of next half_edge in reconstruction adjacency 
    //                     list for edgelist[ih]


public :
  GATHANG_GRAPH(const REAL * graph_pointcoord, const int graph_nump, 
		const int * graph_edgelist, const int graph_nume);
    // constructor
  ~GATHANG_GRAPH();   // destructor

  // graph information
  int NumP() const
  { return(nump); };
  int NumE() const
  { return(nume); };
  int First(const int ip) const
  { return(vdata[ip].first); };
  int FirstRecon(const int ip) const
  { return(vdata[ip].first_recon); };
  int AdjNext(const int ih) const 
  { return(adj_next[ih]); };
  int AdjNextRecon(const int ih) const
  { return(adj_next_recon[ih]); };
  int Original(const int ih) const  // index of original edge
  { return(ih/2); };
  int Twin(const int ih) const      // index of twin half-edge
  { if (ih % 2 == 0) return(ih+1); else return(ih-1); };
  int Origin(const int ih) const    // index of origin of ih
  { return(EdgeList(ih)); };
  int Dest(const int ih) const      // index of destination of ih
  { return(Origin(Twin(ih))); };
  REAL X(const int index) const
  { return(pointcoord[2*index]); };
  REAL Y(const int index) const
  { return(pointcoord[2*index+1]); };
  REAL Dx(const int ih) const
  { return(X(Dest(ih)) - X(Origin(ih))); };
  REAL Dy(const int ih) const
  { return(Y(Dest(ih)) - Y(Origin(ih))); };
  int EdgeList(const int index) const
  { return(edgelist[index]); };
  const int * EdgeList() const
  { return(edgelist); };
  RECON_FLAG ReconEdgeFlag(const int ie) const
  { return(edata[ie].recon_edge_flag); };
  bool LongNonReconFlag(const int ie) const
  { return(edata[ie].long_nonrecon_flag); };
  void MarkReconEdge(const int ie);
  void MarkNotReconEdge(const int ie);
  void MarkPotential(const int ie);
  void MarkAllPotential();
  void ChangeAllNotReconToPotential();
  void SetLongNonReconFlag(const int ie, const bool flag)
  { edata[ie].long_nonrecon_flag = flag; };
  int ReconDegree(const int ip) const
  { return(vdata[ip].recon_degree); };

  // functions for returning shortest edges/nearest neighbors
  int ShortestPotential(const int ip0) const;
    // return index of shortest potential half-edge with origin ip or UNDEFINED
  int ShortestFree(const int ip0) const;
    // return index of shortest half-edge incident on ip0
    //   which is not a reconstruction edge and
    //   whose endpoints have reconstruction degree < 2
  int ShortestFree(const int ip0, const int not_ih) const;
    // return index of shortest half-edge incident on ip0 other than not_ih
    //   which is not a reconstruction edge and
    //   whose endpoints have reconstruction degree < 2
  int ShortestFree(const int ip0, const int ip1, const float cos_angle) const;
    // return index of shortest free half-edge (ip1,ip2) incident on ip1 
    //   s.t. cos angle(ip0,ip1,ip2) < cos_angle
    // return UNDEFINED if there is no such edge
  int Shortest
    (const int ip1, const int ip0, const float cos_angle) const;
    // return index of shortest half-edge (ip1,ip2) incident on ip1 
    //   s.t. cos angle(ip0,ip1,ip2) < cos_angle
    // return UNDEFINED if there is no such edge
  int Nearest(const int ip) const    // return nearest neighbor of ip
    { return(vdata[ip].nearest); };
  int SecondNearest(const int ip) const // return second nearest neighbor
    { return(vdata[ip].second_nearest); }; 

  // measurements
  REAL CosReconAngle(const int ip) const
  { return(vdata[ip].cos_recon_angle); };
  REAL CosAngle(const int ip0, const int ip1, const int ip2) const;
  REAL SqDist(const int ip0, const int ip1) const;
    // return distance from ip0 to ip1 squared
  REAL SqLength(const int ie) const;
    // return length of ie squared
  REAL PointLineSqDist(const int ip, const int ie) const;
    // return squared distance from point ip to line through ie
  REAL POrient(const int ip0, const int ip1, const int ip2) const;
    // return orientation of ip0, ip1, ip2
  REAL EOrient(const int ih1, const int ih2) const;
    // return orientation of directed half-edges ih1 and ih2
  REAL EOrient(const int ih, const REAL vx, const REAL vy) const;
    // return orientation of directed half-edge ih and vector (vx,vy)
  REAL EOrient3(const int ih0, const int ih1, 
		const REAL vx, const REAL vy) const;
    // return orientation of directed half-edges ih0, ih1 and vector (vx,vy)
  REAL CompareDist(const int ip0, const int ip1, const int ip2) const;
    // return positive number if dist(ip0,ip1) > dist(ip0,ip2) 
  REAL CompareELengths(const int ie0, const int ie1) const;
    // return positive number if length(ie0) > length(ie1)
  REAL VorDelRatio(const int ih0, const int ih1,
		   const REAL * poledir, const REAL *vor_del_ratio) const;
    // return Voronoi-Delaunay ratio of edge ih1
    // (on side determined by pole direction of origin(ih1))
  void Normal(const int ih0, const int ih1, const REAL * poledir, 
	      REAL & nx, REAL & ny) const;
    // return edge normal of edge ih1
    // (on side determined by pole direction of origin(ih1))
};

class GATHANG_POINT_STACK {

protected :
  int * stack;
  bool * flag_instack;
  int max_size;
  int size;

public :
  GATHANG_POINT_STACK(const int max_stack_size);
  void Push(const int ip);
  void PushNeighbors(const GATHANG_GRAPH & graph, const int ip);
  int Pop();
  bool InStack(const int ip) const;
  bool IsEmpty();
  ~GATHANG_POINT_STACK();
};

// algorithm parameters
const float min_pole_edge_angle = 45;
const float test1_angle = 135;
const float test2_angle = 30;
const float test2_min_pole_pole_angle = 90;
const float test_sqdist_factor = 6;
const float test_sqdist_factor2 = 6;
const float test_sqdist_factor3 = 2;
const float test4_angle = 150;
const float test5_angle = 20;
const float sharp_angle = 100;
const float min_potential_vd_ratio = 0.0;

// compute other constants
const float cos_min_pole_edge_angle = cos(M_PI * min_pole_edge_angle / 180.0);
const float cos_test1_angle = cos(M_PI * test1_angle / 180.0);
const float cos_test2_angle = cos(M_PI * test2_angle / 180.0);
const float cos_test2_min_pole_pole_angle = 
  cos(M_PI * test2_min_pole_pole_angle / 180.0);
const float cos_test4_angle = cos(M_PI * test4_angle / 180.0);
const float cos_test5_angle = cos(M_PI * test5_angle / 180.0);
const float cos_sharp_angle = cos(M_PI * sharp_angle / 180.0);

//************************** Main Algorithm ************************

void gathanG(const REAL * pointcoord, const int num_points, 
	     const float min_corner_angle, int * & edgelist, int & num_edges)
// gathan 3 curve reconstruction.  
// guarantees correct reconstruction under appropriate sampling.
// returns edgelist and num_edges
// pointcoord   = array of point coordinates.
//   Point i has coordinate (pointcoord[2*i], pointcoord[2*i+1]).
// num_points   = number of points.
// min_corner_angle = lower bounds on any corner angle in curve
// edgelist = array of edges in the reconstruction. returned value. 
//   Edge j has endpoints (*edgelist_ptr[2*j], *edgelist_ptr[2*j+1])
//   edgelist should initially be NULL.
// num_edges = number of reconstruction edges. returned value.
{
  // use default parameters
  const float max_pole_pole_deviation = 60;
  const float min_smooth_vor_del_ratio = 1.0;
  const int max_iter = 4;

  gathanG(pointcoord, num_points, min_corner_angle, 
	  max_pole_pole_deviation, min_smooth_vor_del_ratio,
	  max_iter, edgelist, num_edges);
}

void gathanG(const REAL * pointcoord, const int num_points, 
	     const float min_corner_angle, const int max_iter,
	     int * & edgelist, int & num_edges)
// gathan 3 curve reconstruction.  
// max_iter = max # iterations for detecting long nonreconstruction edges
{
  // default parameters
  const float max_pole_pole_deviation = 60;
  const float min_smooth_vor_del_ratio = 1.0;

  gathanG(pointcoord, num_points, min_corner_angle, 
	  max_pole_pole_deviation, min_smooth_vor_del_ratio,
	  max_iter, edgelist, num_edges);
}

void gathanG
  (const REAL * pointcoord, const int num_points, 
   const float min_corner_angle, const float max_pole_pole_deviation,
   const float min_vor_del_ratio, const int max_iter,
   int * & edgelist, int & num_edges)
// gathan 3 curve reconstruction.  
// max_pole_pole_deviation = max deviation of angle between poles
//  and angle between normals
// min_vor_del_ratio = min Vor-Del ratio for smooth portions of curve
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

  // reconstruct curve
  gathanG(pointcoord, num_points, min_corner_angle, max_pole_pole_deviation,
	  min_vor_del_ratio, max_iter,
	  deltri, vor, edgelist, num_edges);

  gathanG_free_points_edges(deltri);
  gathanG_free_points_edges(vor);
  // Note: Do not free points or you will be deallocate your input pointcoord.
}

void gathanG
  (const REAL * pointcoord, const int num_points, 
   const float min_corner_angle, const int max_iter,
   const struct triangulateio & deltri, const struct triangulateio & vor,
   int * & edgelist, int & num_edges)
// gathan 3 curve reconstruction.  
// deltri = Delaunay triangulation created by Schewchuk's triangle program
// vor = Voronoi diagram created by Schewchuk's triangle program
{
  // default parameters
  const float max_pole_pole_deviation = 60;
  const float min_smooth_vor_del_ratio = 1.0;

  gathanG(pointcoord, num_points, min_corner_angle, 
	  max_pole_pole_deviation, min_smooth_vor_del_ratio,
	  max_iter, deltri, vor, edgelist, num_edges);
}

//****** gathanG: Main Version.  All parameters ***********

void gathanG
  (const REAL * pointcoord, const int num_points, 
   const float min_corner_angle, const float max_pole_pole_deviation,
   const float min_vor_del_ratio, const int max_iter,
   const struct triangulateio & deltri, const struct triangulateio & vor,
   int * & edgelist, int & num_edges)
// gathan 3 curve reconstruction.  
// guarantees correct reconstruction under appropriate sampling.
// returns edgelist and num_edges
// pointcoord   = array of point coordinates.
//   Point i has coordinate (pointcoord[2*i], pointcoord[2*i+1]).
// num_points   = number of points.
// min_corner_angle = lower bounds on any corner angle in curve
//   Must be positive.
// max_pole_pole_deviation = max deviation of angle between poles
//  and angle between normals
// min_vor_del_ratio = min Vor-Del ratio for smooth portions of curve
// max_iter = max # iterations in attempting to eliminate long edges
// deltri = Delaunay triangulation created by Schewchuk's triangle program
// vor = Voronoi diagram created by Schewchuk's triangle program
// edgelist = array of edges in the reconstruction. returned value. 
//   Edge j has endpoints (*edgelist_ptr[2*j], *edgelist_ptr[2*j+1])
//   edgelist should initially be NULL.
// num_edges = number of reconstruction edges. returned value.
{
  assert(deltri.numberofedges == vor.numberofedges);
  assert(0 < min_corner_angle && min_corner_angle <= 180);
  assert(0 <= max_pole_pole_deviation <= 180);
  assert(max_iter > 0);

#ifdef DEBUG
  cerr << "gathanG curve reconstruction algorithm:" << endl;
  cerr << "  Min corner angle = " << min_corner_angle
       << ".  Max pole-pole deviation = " << max_pole_pole_deviation 
       << "." << endl;
  cerr << "  Min Vor-Del ratio " << min_vor_del_ratio 
       << ".  Max # iterations = " << max_iter
       << "." << endl;
#endif /* DEBUG */


  // allocate temporary arrays
  REAL * vor_del_ratio = new REAL[2*deltri.numberofedges];
  REAL * pole_pole_inner_product = new REAL[deltri.numberofedges];
  REAL * pole_edge_inner_product = new REAL[2*deltri.numberofedges];
  REAL * pole_dir = new REAL[2*num_points];

  // compute pole directions
  compute_pole_dir2d(pointcoord, num_points, deltri, vor, pole_dir);

  // compute Voronoi-Delaunay ratios
  gathanG_compute_vor_del_ratios(pointcoord, deltri, vor, vor_del_ratio);

  // compute inner products of pole directions of endpoints of each Del edge
  gathanG_compute_pole_pole_inner_products
    (deltri, pole_dir, pole_pole_inner_product);

  // compute inner products of pole directions and directed Delaunay edges
  gathanG_compute_pole_edge_inner_products
    (pointcoord, deltri, pole_dir, pole_edge_inner_product);

  GATHANG_GRAPH graph(pointcoord, num_points, 
		      deltri.edgelist, deltri.numberofedges);

  gathanG_base(graph, min_corner_angle, max_pole_pole_deviation,
	       min_vor_del_ratio, vor_del_ratio, pole_dir, 
	       pole_pole_inner_product, pole_edge_inner_product);

  int i = 1;
  while (i < max_iter && 
	 gathanG_flag_long_nonrecon(graph, 6.0, 105, 60, 2.0, 4.0)) {

#ifdef DEBUG
    cerr << "Restarting curve reconstruction." << endl;
#endif /* DEBUG */

    graph.MarkAllPotential();
    gathanG_base(graph, min_corner_angle, max_pole_pole_deviation,
		 min_vor_del_ratio, vor_del_ratio, pole_dir, 
		 pole_pole_inner_product, pole_edge_inner_product);
    i++;
  };

#ifdef DEBUG
  cerr << "Completed reconstruction in " << i << " iterations." << endl;
  cerr << endl;
#endif /* DEBUG */

  // count reconstruction edges
  num_edges = 0;
  for (int ie = 0; ie < graph.NumE(); ie++) {
    if (graph.ReconEdgeFlag(ie) == GATHANG_GRAPH::RECON)
      num_edges++;
  };

  // store crust edges in edgelist
  if (num_edges > 0) {
    edgelist = new int[2*num_edges];
    if (edgelist == NULL) return;
    int k = 0;
    for (int ie = 0; ie < graph.NumE(); ie++)
      if (graph.ReconEdgeFlag(ie) == GATHANG_GRAPH::RECON) {
	assert (k < num_edges);
	edgelist[2*k] = graph.EdgeList(2*ie);
	edgelist[2*k+1] = graph.EdgeList(2*ie+1);
	k++;
      };
    assert (k == num_edges);
  };

  delete [] pole_dir;
  delete [] vor_del_ratio;
  delete [] pole_pole_inner_product;
  delete [] pole_edge_inner_product;
}

void gathanG_base
  (GATHANG_GRAPH & graph, const float min_corner_angle, 
   const float max_pole_pole_deviation, const float min_vor_del_ratio,
   const REAL * vor_del_ratio, const REAL * pole_dir,
   const REAL * pole_pole_inner_product, const REAL * pole_edge_inner_product)
{
  assert(min_corner_angle > 0);

  // compute Vor-Del ratio for test1
  float temp_f = 1.0 / (2*sin(M_PI * min_corner_angle / 180.0));
  float min_corner_vor_del_ratio = temp_f * temp_f;
  if (min_corner_vor_del_ratio < min_vor_del_ratio)
    min_corner_vor_del_ratio = min_vor_del_ratio;

  // connect nearest neighbors passing pole-pole test
  gathanG_connect_nearest
    (graph, vor_del_ratio, pole_pole_inner_product, 
     pole_edge_inner_product, min_corner_vor_del_ratio, 
     max_pole_pole_deviation, min_pole_edge_angle);

  // connect close neighbors passing pole-pole test
  gathanG_connect_close
    (graph, vor_del_ratio, pole_pole_inner_product, 
     pole_edge_inner_product, min_corner_vor_del_ratio, 
     max_pole_pole_deviation, min_pole_edge_angle, 4.0);

  // add shortest potential edges passing pole-pole test
  // use corner Vor-Del ratio test
  gathanG_identify_nonrecon(graph, vor_del_ratio, pole_dir,
			    min_corner_vor_del_ratio);
  gathanG_extend_pole_pole
    (graph, vor_del_ratio, pole_dir, pole_pole_inner_product, 
     min_corner_vor_del_ratio, 150, 45);

  // add corner edges
  gathanG_add_corner_edges(graph, vor_del_ratio, pole_dir, 
			   min_corner_vor_del_ratio, 70);

  // relax corner Vor-Del ratio test and recompute nonreconstruction edges
  gathanG_identify_nonrecon(graph, vor_del_ratio, pole_dir,
			    min_vor_del_ratio);

  // replace 45 degree pole test with 60 degree pole test
  gathanG_extend_pole_pole
    (graph, vor_del_ratio, pole_dir, pole_pole_inner_product, 
     min_vor_del_ratio, 150, 60);

  // add corner edges
  gathanG_add_corner_edges(graph, vor_del_ratio, pole_dir, 
			   min_vor_del_ratio, 70);

  // connect any nearest neighbors which are still unconnected
  gathanG_simple_connect_nearest(graph, pole_edge_inner_product, 45);

  // extend to smooth portions of curve
  gathanG_extend_smooth(graph, 120, 150);
}

void gathanG_free_points_edges(struct triangulateio & t)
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


void gathanG_compute_vor_del_ratios
  (const REAL * pointcoord, 
   const struct triangulateio & deltri, const struct triangulateio & vor,
   REAL * vor_del_ratio)
// compute Voronoi-Delaunay ratios for each Voronoi vertex
// if the Voronoi edge does not intersect the dual Delaunay edge,
//   the Voronoi vertex closest to the Delaunay edge has a negative ratio
// return vor_del_ratio
// pointcoord   = array of point coordinates.
//   Point i has coordinate (pointcoord[2*i], pointcoord[2*i+1]).
// deltri = Delaunay triangulation created by Schewchuk's triangle program
// vor = Voronoi diagram created by Schewchuk's triangle program
// vor_del_ratio = array of Voronoi-Delaunay ratios.
// vor_del_ratio[2*i+j] = sign(orient(a,b,c)) * (||c-a||^2) / (||b-a||^2)
//   where (a,b,c) = (deltri.edgelist[2*i+j], deltri.edgelist[2*i+1-j],
//                    vor.edgelist[2*i+j])
//   Must be preallocated to length 2*vor.numberofedges
{
  assert(deltri.numberofedges == vor.numberofedges);

  int nume = deltri.numberofedges;

  for (int ie = 0; ie < nume; ie++) {

    REAL edge_length_squared = 
      gathanG_sqdist(pointcoord, 
		     deltri.edgelist[2*ie], deltri.edgelist[2*ie+1]);

    for (int j = 0; j < 2; j++) {

      int vor_index = vor.edgelist[2*ie+j];

      if (vor_index < 0) {
	// unbounded Voronoi edge
	vor_del_ratio[2*ie+j] = MAXFLOAT;
      }
      else {
	REAL vor_x = vor.pointlist[2*vor_index];
	REAL vor_y = vor.pointlist[2*vor_index+1];

	int del_index0 = deltri.edgelist[2*ie+j];
	REAL del_x0 = pointcoord[2*del_index0];
	REAL del_y0 = pointcoord[2*del_index0+1];

	REAL dx = vor_x - del_x0;
	REAL dy = vor_y - del_y0;

	REAL vor_dist_squared = dx*dx + dy*dy;

	int del_index1 = deltri.edgelist[2*ie+1-j];
	REAL del_x1 = pointcoord[2*del_index1];
	REAL del_y1 = pointcoord[2*del_index1+1];

	if (gathanG_orient(del_x0, del_y0, del_x1, del_y1, vor_x, vor_y) > 0)
	  vor_del_ratio[2*ie+j] = vor_dist_squared/edge_length_squared;
	else
	  vor_del_ratio[2*ie+j] = -vor_dist_squared/edge_length_squared;
      };
    };
  };
}

void gathanG_compute_pole_pole_inner_products
  (const struct triangulateio & deltri, const REAL * pole_dir,
   REAL * pole_pole_inner_product)
// compute inner products of pole directions of endpoints of each Delaunay edge
// deltri = Delaunay triangulation created by Schewchuk's triangle program
// pole_dir = array of pole directions
//   Point ip has pole direction (pole_dir[2*ip], pole_dir[2*ip+1]).
// pole_pole_inner_product = array of inner products of poles
// pole_pole_inner_product[ie] = 
//   inner product of pole directions of endpoints of Delaunay edge ie
//   Must be preallocated to length deltri.numberofedges
{
  for (int ie = 0; ie < deltri.numberofedges; ie++) {
    int ip0 = deltri.edgelist[2*ie];
    int ip1 = deltri.edgelist[2*ie+1];
    pole_pole_inner_product[ie] = 
      gathanG_inner_product(pole_dir, ip0, ip1);
  };
}

void gathanG_compute_pole_edge_inner_products
  (const REAL * pointcoord, const struct triangulateio & deltri, 
   const REAL * pole_dir, REAL * pole_edge_inner_product)
// compute inner products of pole directions and directed Delaunay edges
// deltri = Delaunay triangulation created by Schewchuk's triangle program
// pole_dir = array of pole directions
//   Point ip has pole direction (pole_dir[2*ip], pole_dir[2*ip+1]).
// pole_edge_inner_product = array of inner products of poles
// pole_pole_inner_product[2*ie+j] = 
//   inner product of pole direction of deltri.edgelist[2*ie+j] and
//     direction from deltri.edgelist[2*ie+j] to deltri.edgelist[2*ie+1-j]
//   Must be preallocated to length 2*deltri.numberofedges
{
  for (int ie = 0; ie < deltri.numberofedges; ie++)
    for (int j = 0; j < 2; j++) {
      int ip0 = deltri.edgelist[2*ie+j];
      int ip1 = deltri.edgelist[2*ie+1-j];

      REAL dx = pointcoord[2*ip1] - pointcoord[2*ip0];
      REAL dy = pointcoord[2*ip1+1] - pointcoord[2*ip0+1];

      if (dx == 0 && dy == 0)
	pole_edge_inner_product[2*ie+j] = 0;
      else {
	gathanG_normalize(dx, dy);
	pole_edge_inner_product[2*ie+j] = 
	  dx * pole_dir[2*ip0] + dy * pole_dir[2*ip0+1];
      };
    };
}


void gathanG_connect_nearest
  (GATHANG_GRAPH & graph, const REAL * vor_del_ratio, 
   const REAL * pole_pole_inner_product, const REAL * pole_edge_inner_product,
   const float min_corner_vor_del_ratio,
   const float max_pole_pole_deviation, const float min_pole_edge_angle)
// mark edges connecting nearest neighbors as reconstruction edges
// if they pass the Voronoi-Delaunay and pole-edge ratio tests
// max_pole_pole_deviation = max deviation between pole direction angles
//   and curve normal angles
// min_corner_vor_del_ratio = min Vor-Del ratio at edges adjacent to corners
//   Must be at least 0.
// min_pole_edge_angle = min angle between pole directions and directed edge
//   Must be between 0 and 90 degrees, inclusive.
//   max angle between pole directions and directed edge = 
//     180-min_pole_edge_angle
{
  assert(0 <= min_pole_edge_angle && min_pole_edge_angle <= 90);
  assert(0 <= max_pole_pole_deviation <= 90);
  assert(0 <= min_corner_vor_del_ratio);

#ifdef DEBUG
  cerr << "Connecting nearest neighbors:" << endl;
#endif /* DEBUG */

  const float max_small_angle = 90 - max_pole_pole_deviation;
  const float max_mid_angle = 150 - max_pole_pole_deviation;
  const float cos_max_small_angle = cos(M_PI * max_small_angle / 180.0);
  const float cos_max_mid_angle = cos(M_PI * max_mid_angle / 180.0);
  float mid_vor_del_ratio = 1.0;

  if (mid_vor_del_ratio > min_corner_vor_del_ratio)
    mid_vor_del_ratio = min_corner_vor_del_ratio;

  for (int ie = 0; ie < graph.NumE(); ie++) {
    int ip0 = graph.EdgeList(2*ie);
    int ip1 = graph.EdgeList(2*ie+1);

    if (graph.ReconDegree(ip0) < 2 && graph.ReconDegree(ip1) < 2 &&
	graph.LongNonReconFlag(ie) == false) {
      if (graph.Nearest(ip0) == ip1 || graph.Nearest(ip1) == ip0) {

	float min_vor_del_ratio = 0.0;
	if (pole_pole_inner_product[ie] < cos_max_mid_angle)
	  min_vor_del_ratio = min_corner_vor_del_ratio;
	else if (pole_pole_inner_product[ie] < cos_max_small_angle)
	  min_vor_del_ratio = mid_vor_del_ratio;

	if (vor_del_ratio[2*ie] >= min_vor_del_ratio &&
	    vor_del_ratio[2*ie+1] >= min_vor_del_ratio) {
	  if ((pole_edge_inner_product[2*ie] < cos_min_pole_edge_angle &&
	       pole_edge_inner_product[2*ie] > -cos_min_pole_edge_angle &&
	       pole_edge_inner_product[2*ie+1] < cos_min_pole_edge_angle &&
	       pole_edge_inner_product[2*ie+1] > -cos_min_pole_edge_angle) ||
	      cos_min_pole_edge_angle == 0) {

	    graph.MarkReconEdge(ie);

#ifdef DEBUG
	    cerr << "  Adding nearest neighbor edge " << ie << " = ("
		 << graph.EdgeList(2*ie) << "," << graph.EdgeList(2*ie+1)
		 << ")." << endl;
#endif /* DEBUG */

	  };
	};
      };
    };
  };
}


void gathanG_connect_close
  (GATHANG_GRAPH & graph, const REAL * vor_del_ratio, 
   const REAL * pole_pole_inner_product, const REAL * pole_edge_inner_product,
   const float min_corner_vor_del_ratio,
   const float max_pole_pole_deviation, const float min_pole_edge_angle,
   const float length_factor)
// mark shortest edges forming angle >= 90 with nearest neighbor edges
// if edge length squared < length_factor * nearest neighbor dist squared
// if they pass the Voronoi-Delaunay and pole-edge ratio tests
// max_pole_pole_deviation = max deviation between pole direction angles
//   and curve normal angles
// min_corner_vor_del_ratio = min Vor-Del ratio at edges adjacent to corners
//   Must be at least 0.
// min_pole_edge_angle = min angle between pole directions and directed edge
//   Must be between 0 and 90 degrees, inclusive.
//   max angle between pole directions and directed edge = 
//     180-min_pole_edge_angle
// length_factor = factor for comparing edge lengths squared
{
  assert(0 <= min_pole_edge_angle && min_pole_edge_angle <= 90);
  assert(0 <= max_pole_pole_deviation <= 90);
  assert(0 <= min_corner_vor_del_ratio);

#ifdef DEBUG
  cerr << "Connecting close neighbors:" << endl;
#endif /* DEBUG */

  const float max_small_angle = 90 - max_pole_pole_deviation;
  const float max_mid_angle = 150 - max_pole_pole_deviation;
  const float cos_max_small_angle = cos(M_PI * max_small_angle / 180.0);
  const float cos_max_mid_angle = cos(M_PI * max_mid_angle / 180.0);
  float mid_vor_del_ratio = 1.0;

  if (mid_vor_del_ratio > min_corner_vor_del_ratio)
    mid_vor_del_ratio = min_corner_vor_del_ratio;

  for (int ie = 0; ie < graph.NumE(); ie++) {
    int ip0 = graph.EdgeList(2*ie);
    int ip1 = graph.EdgeList(2*ie+1);
    int ip0_nearest = graph.Nearest(ip0);
    int ip1_nearest = graph.Nearest(ip1);
    int iq0 = graph.Dest(graph.Shortest(ip0, ip0_nearest, 0));
    int iq1 = graph.Dest(graph.Shortest(ip1, ip1_nearest, 0));

    if (graph.ReconDegree(ip0) < 2 && graph.ReconDegree(ip1) < 2 &&
	graph.LongNonReconFlag(ie) == false) {
      if ((iq0 == ip1 && 
	   graph.SqDist(ip0,iq0) < length_factor*graph.SqDist(ip0, ip0_nearest)) ||
	  (iq1 == ip0 && 
	   graph.SqDist(ip1,iq1) < length_factor*graph.SqDist(ip1, ip1_nearest))) {
	float min_vor_del_ratio = 0.0;
	if (pole_pole_inner_product[ie] < cos_max_mid_angle)
	  min_vor_del_ratio = min_corner_vor_del_ratio;
	else if (pole_pole_inner_product[ie] < cos_max_small_angle)
	  min_vor_del_ratio = mid_vor_del_ratio;

	if (vor_del_ratio[2*ie] >= min_vor_del_ratio &&
	    vor_del_ratio[2*ie+1] >= min_vor_del_ratio) {
	  if ((pole_edge_inner_product[2*ie] < cos_min_pole_edge_angle &&
	       pole_edge_inner_product[2*ie] > -cos_min_pole_edge_angle &&
	       pole_edge_inner_product[2*ie+1] < cos_min_pole_edge_angle &&
	       pole_edge_inner_product[2*ie+1] > -cos_min_pole_edge_angle) ||
	      cos_min_pole_edge_angle == 0) {

	    graph.MarkReconEdge(ie);

#ifdef DEBUG
	    cerr << "  Adding close neighbor edge " << ie << " = ("
		 << graph.EdgeList(2*ie) << "," << graph.EdgeList(2*ie+1)
		 << ")." << endl;
#endif /* DEBUG */

	  };
	};
      };
    };
  };
}

void gathanG_simple_connect_nearest
  (GATHANG_GRAPH & graph, 
   const REAL * pole_edge_inner_product, const float min_pole_edge_angle)
// connect any nearest neighbors
// apply pole-edge test.
{
  const float cos_min_pole_edge_angle = cos(M_PI * min_pole_edge_angle/180.0);

#ifdef DEBUG
  cerr << "Simply connecting nearest neighbors. (No pole tests):" << endl;
#endif /* DEBUG */

  for (int ie = 0; ie < graph.NumE(); ie++) {
    int ip0 = graph.EdgeList(2*ie);
    int ip1 = graph.EdgeList(2*ie+1);

    if (ip0 == graph.Nearest(ip1) || ip1 == graph.Nearest(ip0))
      if (graph.ReconDegree(ip0) == 0 && graph.ReconDegree(ip1) == 0 &&
	  graph.ReconEdgeFlag(ie) != GATHANG_GRAPH::RECON &&
	  graph.LongNonReconFlag(ie) == false) {

	if (fabs(pole_edge_inner_product[2*ie]) <= cos_min_pole_edge_angle &&
	    fabs(pole_edge_inner_product[2*ie+1]) <= cos_min_pole_edge_angle) {

	  graph.MarkReconEdge(ie);

#ifdef DEBUG
	  cerr << "  Adding nearest neighbor edge " << ie << " = ("
	       << graph.EdgeList(2*ie) << "," << graph.EdgeList(2*ie+1)
	       << ")." << endl;
#endif /* DEBUG */

	};
      };
  };
}

void gathanG_extend_pole_pole
  (GATHANG_GRAPH & graph, const REAL * vor_del_ratio, const REAL * pole_dir, 
   const REAL * pole_pole_inner_product, const float min_corner_vor_del_ratio,
   const float min_curve_angle, const float max_pole_pole_angle)
// extend reconstruction curve
// add shortest potential edges passing the pole-pole and curve angle tests
// min_corner_vor_del_ratio = min Vor-Del ratio of edges adjacent to corner
// min_curve_angle = minimum angle between existing edge and extension edge
// max_pole_pole_angle = maximum angle between two pole directions
//                       of endpoints of edge
{
  const float cos_min_curve_angle =  cos(M_PI * min_curve_angle / 180.0);
  const float cos_max_pole_pole_angle =  
    cos(M_PI * max_pole_pole_angle / 180.0);

#ifdef DEBUG
  cerr << "Extending reconstruction using pole-pole tests:" << endl;
#endif /* DEBUG */

  GATHANG_POINT_STACK pstack(graph.NumP());

  for (int ip = 0; ip < graph.NumP(); ip++) 
    pstack.Push(ip);

  while (!pstack.IsEmpty()) {
    int ip1 = pstack.Pop();
    if (graph.ReconDegree(ip1) == 1) {
      int ih_shortest = graph.ShortestPotential(ip1);
      if (ih_shortest != UNDEFINED) {
	int ie_shortest = graph.Original(ih_shortest);
	int ih_recon = graph.FirstRecon(ip1);
	int ip0 = graph.Dest(ih_recon);
	int ip2 = graph.Dest(ih_shortest);
	if (graph.LongNonReconFlag(ie_shortest) == false) {

	  if (gathanG_verify_edge
	      (graph, ih_recon, ih_shortest, vor_del_ratio, pole_dir, 
	       pole_pole_inner_product, cos_min_curve_angle,
	       cos_max_pole_pole_angle)) {

	    graph.MarkReconEdge(ie_shortest);

#ifdef DEBUG
	    cerr << "  Extending to edge " << ie_shortest << " = ("
		 << graph.EdgeList(2*ie_shortest) << "," 
		 << graph.EdgeList(2*ie_shortest+1)
		 << ") using pole-pole test." << endl;
#endif /* DEBUG */

	    gathanG_identify_adjacent_nonrecon
	      (graph, ie_shortest, vor_del_ratio, 
	       pole_dir, min_corner_vor_del_ratio);

	    // add ip2 and neighbors of (ip1,ip2) to stack
	    pstack.Push(ip2);
	    pstack.PushNeighbors(graph, ip1);
	    pstack.PushNeighbors(graph, ip2);
	  };
	};
      };
    };
  };
}


void gathanG_add_corner_edges
  (GATHANG_GRAPH & graph, const REAL * vor_del_ratio, const REAL * pole_dir,
   const float min_vor_del_ratio, const float min_curve_angle)
{
  const float cos_min_curve_angle =  cos(M_PI * min_curve_angle / 180.0);

#ifdef DEBUG
  cerr << "Adding corner edges:" << endl;
#endif /* DEBUG */

  for (int ip1 = 0; ip1 < graph.NumP(); ip1++) {
    if (graph.ReconDegree(ip1) == 1) {
      int ih_shortest = graph.ShortestPotential(ip1);
      if (ih_shortest != UNDEFINED) {
	int ie_shortest = graph.Original(ih_shortest);
	int ih_recon = graph.FirstRecon(ip1);
	int ip0 = graph.Dest(ih_recon);
	int ip2 = graph.Dest(ih_shortest);
	if (graph.LongNonReconFlag(ie_shortest) == false) {

	  REAL ie_ratio = 
	    graph.VorDelRatio(ih_recon, ih_shortest, pole_dir, vor_del_ratio);

	  if (graph.CosAngle(ip0, ip1, ip2) < cos_min_curve_angle &&
	      ie_ratio > min_vor_del_ratio) {

	    REAL cos_corner_angle = cos(M_PI * 120.0 / 180.0);
	    REAL cos_separation_angle = cos(M_PI * 70.0 / 180.0);
	    if (gathanG_check_potential_corner_edge
		(graph, ie_shortest, 
		 cos_corner_angle, cos_separation_angle, 4.0)) {

	      graph.MarkReconEdge(ie_shortest);

#ifdef DEBUG
	      cerr << "  Adding corner edge " << ie_shortest << " = ("
		   << graph.EdgeList(2*ie_shortest) << "," 
		   << graph.EdgeList(2*ie_shortest+1)
		   << ")." << endl;
#endif /* DEBUG */

	      gathanG_identify_adjacent_nonrecon
		(graph, ie_shortest, vor_del_ratio, 
		 pole_dir, min_vor_del_ratio);
	    };
	  };
	};
      };
    };
  };
}


void gathanG_extend_smooth(GATHANG_GRAPH & graph, 
			 const float min_free_angle, 
			 const float min_curve_angle)
// extend reconstruction curve in smooth portions of curve
// apply angle test to shortest free edge making angle >= min_free_angle
// (p_1,p_2) <- shortest free edge s.t. angle(p_0,p_1,p_2) >= min_free_angle
// if angle(p_0,p_1,p_2) >= min_curve_angle, add (p_1,p_2)
{
  const float cos_min_curve_angle =  cos(M_PI * min_curve_angle / 180.0);
  const float cos_min_free_angle = cos(M_PI * min_free_angle / 180.0);

  GATHANG_POINT_STACK pstack(graph.NumP());

#ifdef DEBUG
  cerr << "Extending reconstruction to smooth portions of curve:" << endl;
#endif /* DEBUG */

  for (int ip = 0; ip < graph.NumP(); ip++) 
    pstack.Push(ip);

  while (!pstack.IsEmpty()) {
    int ip1 = pstack.Pop();
    if (graph.ReconDegree(ip1) == 1) {
      int ih_recon = graph.FirstRecon(ip1);
      int ip0 = graph.Dest(ih_recon);
      int ih_shortest = graph.ShortestFree(ip1, ip0, cos_min_free_angle);
      if (ih_shortest != UNDEFINED) {
	int ie_shortest = graph.Original(ih_shortest);
	int ip2 = graph.Dest(ih_shortest);
	if (graph.ReconEdgeFlag(ie_shortest) != GATHANG_GRAPH::RECON &&
	    graph.LongNonReconFlag(ie_shortest) == false &&
	    graph.ReconDegree(ip2) < 2 &&
	    graph.CosAngle(ip2, ip1, ip0) < cos_min_curve_angle) {

	  graph.MarkReconEdge(ie_shortest);

	  // push endpoints of reconstruction edge & neighbors onto stack
	  pstack.Push(ip1);
	  pstack.PushNeighbors(graph, ip1);
	  pstack.Push(ip2);
	  pstack.PushNeighbors(graph, ip2);

#ifdef DEBUG
	  cerr << "  Extending to edge " << ie_shortest << " = ("
	       << ip1 << "," << ip2
	       << ") using angle & nearest free neighbor tests." << endl;
#endif /* DEBUG */
	};
      };
    };
  };
}


void gathanG_identify_adjacent_nonrecon
  (GATHANG_GRAPH & graph, const int ie, const REAL * vor_del_ratio, 
   const REAL * pole_dir, const float min_corner_vor_del_ratio)
// identify edges adjacent to ie which are not reconstruction edges
// min_corner_vor_del_ratio = min Vor-Del ratio for edges adjacent to corner
{
  assert(ie < graph.NumE());
  assert(vor_del_ratio != NULL && pole_dir != NULL);

  for (int j = 0; j < 2; j++) {
    int ih = 2*ie+j;
    int ip0 = graph.Dest(ih);
    int ip1 = graph.Origin(ih);
    int ih2 = graph.First(ip1);

    do {
      int ie2 = graph.Original(ih2);

      if (graph.ReconEdgeFlag(ie2) == GATHANG_GRAPH::POTENTIAL) {

	int ip2 = graph.Dest(ih2);
	bool flag_potential = true;

	REAL cos_angle = graph.CosAngle(ip0, ip1, ip2);
	if (graph.ReconDegree(ip1) == 2) {
	  // vertex ip1 already has 2 reconstruction edges
	  flag_potential = false;
	}
	else if (cos_angle > cos_test2_angle &&
		 gathanG_inner_product(pole_dir, ip0, ip2) > 
		 cos_test2_min_pole_pole_angle) {
	  // sharp angle && ip0 and ip2 have similar pole directions
	  flag_potential = false;
	}
	else {

	  REAL e2_ratio = graph.VorDelRatio(ih, ih2, pole_dir, vor_del_ratio);

	  REAL nx, ny;
	  graph.Normal(ih, ih2, pole_dir, nx, ny);

	  REAL pole_normal_inner_product = 
	    nx*pole_dir[2*ip2] + ny*pole_dir[2*ip2+1];

	  REAL cos_angle2 = -1;
	  if (graph.ReconDegree(ip2) == 1) {
	    int ip3 = graph.Dest(graph.FirstRecon(ip2));
	    REAL porient1 = graph.POrient(ip0, ip1, ip2);
	    REAL porient2 = graph.POrient(ip1, ip2, ip3);

	    if ((porient1 < 0 && porient2 < 0) ||
		(porient1 > 0 && porient2 > 0)) {
	      // bend at p1 and p2 is in the same direction
	      cos_angle2 = graph.CosAngle(ip1,ip2,ip3);
	    };
	  }

	  if (cos_angle > 0.0 ||
	      (cos_angle > cos_test1_angle && cos_angle2 > cos_test1_angle)) {

	    if (gathanG_inner_product(pole_dir, ip1, ip2) >= -0.5 &&
		pole_normal_inner_product >= -0.5) {
	      // angle between pole directions at ip1 and ip2 <= 120
	      // angle between pole direction at ip2 and edge normal <= 120
	      // corner angle will be at least 30 degrees
	      // non-reconstruction cross edges will fail ratio 1.0 test
	      if (e2_ratio < 1.0) {
		// fails Voronoi-Delaunay 1.0 ratio test
		flag_potential = false;
	      };
	    }
	    else if (cos_angle < -0.5) {
	      // angle at ip1 is at least 120 degrees
	      // non-reconstruction cross edges will fail ratio 1.0 test
	      if (e2_ratio < 1.0) {
		// fails Voronoi-Delaunay 1.0 ratio test
		flag_potential = false;
	      };
	    }
	    else {
	      // corner angle may be less than 30 degrees
	      // stricter ratio test required

	      if (e2_ratio < min_corner_vor_del_ratio) {
		// fails Voronoi-Delaunay corner ratio test
		flag_potential = false;
	      };
	    };
	  };

	  const float cos135 = cos(M_PI * 135 / 180.0);
	  if (cos_angle > cos135 && e2_ratio < 0.5) {
	    // fails weak ratio test
	    flag_potential = false;
	  };
	};

	if (!flag_potential) {
	  graph.MarkNotReconEdge(ie2);
	};
      };

      ih2 = graph.AdjNext(ih2);
    } while (ih2 != graph.First(ip1));
  };
}

void gathanG_identify_nonrecon
  (GATHANG_GRAPH & graph, const REAL * vor_del_ratio,
   const REAL * pole_dir, const float min_corner_vor_del_ratio)
// identify edges which are not reconstruction edges
{
  // relax corner Vor-Del ratio test and recompute nonreconstruction edges
  graph.ChangeAllNotReconToPotential();

  for (int ie = 0; ie < graph.NumE(); ie++)
    if (graph.ReconEdgeFlag(ie) == GATHANG_GRAPH::RECON)
      gathanG_identify_adjacent_nonrecon
	(graph, ie, vor_del_ratio, pole_dir, min_corner_vor_del_ratio);
}


bool gathanG_verify_edge
  (const GATHANG_GRAPH & graph, const int ih_recon, const int ih,
   const REAL * vor_del_ratio, const REAL * pole_dir, 
   const REAL * pole_pole_inner_product, const float cos_min_curve_angle, 
   const float cos_max_pole_pole_angle)
// return true if edge ih is verified as a reconstruction edge
// ih_recon = reconstruction edge with same origin as ih
// Precondition: Origin(ih_recon) = Origin(ih)
{
  const int ie_recon = graph.Original(ih_recon);
  const int ie = graph.Original(ih);

  assert(graph.Origin(ih_recon) == graph.Origin(ih));
  assert(graph.ReconEdgeFlag(ie_recon) == GATHANG_GRAPH::RECON);

  const int ip0 = graph.Dest(ih_recon);
  const int ip1 = graph.Origin(ih_recon);
  const int ip2 = graph.Dest(ih);

  if (graph.CosAngle(ip0, ip1, ip2) < cos_min_curve_angle) {

    if (pole_pole_inner_product[ie] > cos_max_pole_pole_angle)
      return(true);

    REAL nx, ny;
    graph.Normal(ih_recon, ih, pole_dir, nx, ny);

    REAL pole_normal_inner_product = 
      nx*pole_dir[2*ip2] + ny*pole_dir[2*ip2+1];

    REAL ie_ratio = graph.VorDelRatio(ih_recon, ih, pole_dir, vor_del_ratio);

    if (pole_pole_inner_product[ie] > -0.5 && 
	pole_normal_inner_product > -0.5 &&
	ie_ratio > 1.0)
      // angle between pole directions <= 120
      // angle between pole direction at p2 and edge normal <= 120
      // if angle between pole directions <= 120, then corner angle <= 150
      //   and we can use 1.0 for the Vor-Del ratio test
      return(true);
  };

  return(false);
}


bool gathanG_check_potential_corner_edge
  (const GATHANG_GRAPH & graph, const int ie, const REAL cos_corner_angle,
   const REAL cos_separation_angle, const REAL sqlength_factor)
// return true if length of ie is short compared to other nearby
//   nearby non-reconstruction edges
// cos_corner_angle = only check if ie makes angle < corner_angle
//   with a current reconstruction edge
// cos_separation_angle = only compare with edges which make angle >
//   separation_angle with ie and the current reconstruction edge
// sqlength_factor = squared length factor
//   if (ie length sq) * sqlength_factor > (length sq of nearby edge),
//   then return false
// Precondition: There is at most one reconstruction edge incident on
//   each endpoint of ie
{
  REAL ie_sqdist = graph.SqLength(ie);

  int ih_check[2];
  int ip[2];

  ih_check[0] = 2*ie;
  ih_check[1] = 2*ie+1;
  ip[0] = graph.Origin(ih_check[0]);
  ip[1] = graph.Origin(ih_check[1]);

  assert(graph.ReconDegree(ip[0]) < 2 && graph.ReconDegree(ip[1]) < 2);

  for (int j = 0; j < 2; j++) {
    if (graph.ReconDegree(ip[j]) == 1) {

      int ih0 = graph.FirstRecon(ip[j]);

      if (graph.CosAngle(graph.Dest(ih0),ip[j],ip[1-j]) > cos_corner_angle) {

	// determine half-edge defining leg of curve
	int ih1;

	if (graph.ReconDegree(ip[1-j]) == 0) 
	  ih1 = ih_check[j];
	else
	  ih1 = graph.FirstRecon(ip[1-j]);

	if (!gathanG_check_corner_edge
	    (graph, ih_check[j], ih0, ih1, 
	     cos_separation_angle, sqlength_factor))
	  return(false);
      };
    };
  };

  return(true);
}


bool gathanG_check_corner_edge
  (const GATHANG_GRAPH & graph, const int ih, const int ih0, const int ih1,
   const REAL cos_separation_angle, const REAL sqlength_factor)
// return true if length of ih is short compared to other
//   non-reconstruction edges incident on Origin(ih)
// ih = check edge ih
// ih0, ih1 = directed half-edges defining legs of curve
// cos_separation_angle = only compare with edges which make angle >
//   separation_angle with ih0 and ih1
// sqlength_factor = squared length factor
//   if (ie length sq) * sqlength_factor > (length sq of nearby edge),
//   then return false
{
  REAL ih_sqlength = graph.SqLength(graph.Original(ih));

  int ih_origin[2], ih_dest[2];

  ih_origin[0] = graph.Origin(ih0);
  ih_origin[1] = graph.Origin(ih1);
  ih_dest[0] = graph.Dest(ih0);
  ih_dest[1] = graph.Dest(ih1);

  int ih_nonrecon = graph.First(graph.Origin(ih));
  do {
    int iq = graph.Dest(ih_nonrecon);
    REAL cos_angle0 = graph.CosAngle(iq, ih_origin[0], ih_dest[0]);
    REAL cos_angle1 = graph.CosAngle(iq, ih_origin[1], ih_dest[1]);

    if (cos_angle0 < cos_separation_angle && 
	cos_angle1 < cos_separation_angle) {
      // point iq is not near either leg of the curve

      REAL ih_nonrecon_sqlength = graph.SqLength(graph.Original(ih_nonrecon));
      if (ih_sqlength * sqlength_factor > ih_nonrecon_sqlength) {
	  return(false);
      };
    };

    ih_nonrecon = graph.AdjNext(ih_nonrecon); 
  } while (ih_nonrecon != graph.First(graph.Origin(ih)));

  return(true);
}


bool gathanG_flag_long_nonrecon
  (GATHANG_GRAPH & graph, const REAL endpoint_sqlength_factor,
   const REAL corner_angle, const REAL separation_angle, 
   const REAL corner_sqlength_factor, const REAL adj_sqlength_factor)
// detect and flag erroneous long edges in the reconstruction
// sets graph.LongNonReconFlag(ie) to true if ie is an 
//   erroneous long recon edge
// return true if erroneous edge is found
// graph = Delaunay & reconstruction graph
// endpoint_sqlength_factor = endpoint length factor
// corner_angle = corner angle
// separation_angle = only compare with edges which make angle >
//   separation_angle with edges defining curve leg
// corner_sqlength_factor = corner length factor
// adj_length_factor = adjacent length factor.
//   Only flag edges whose length is more than adj_length_factor times
//   the length of (both) adjacent reconstruction edges.
{
  bool flag_found_long_nonrecon = false;
  const float cos_corner_angle = cos(M_PI * corner_angle / 180.0);
  const float cos_separation_angle = cos(M_PI * separation_angle / 180.0);

#ifdef DEBUG
  cerr << "Checking for long non-reconstruction edges: " << endl;
#endif /* DEBUG */

  for (int ih0 = 0; ih0 < 2*graph.NumE(); ih0++) {
    int ie0 = graph.Original(ih0);
    if (graph.ReconEdgeFlag(ie0) == GATHANG_GRAPH::RECON) {
      REAL ie0_sqlength = graph.SqLength(ie0);

      REAL max_adj_sqlength = gathanG_max_adj_sqlength(graph, ie0);
      if (max_adj_sqlength * adj_sqlength_factor < ie0_sqlength) {

      int ip0 = graph.Origin(ih0);
      int ih1 = graph.First(ip0);
      do {
	int ip1 = graph.Dest(ih1);
	if (graph.ReconDegree(ip1) < 2) {
	  int ie1 = graph.Original(ih1);
	  if (graph.ReconEdgeFlag(ie1) != GATHANG_GRAPH::RECON) {
	    REAL ie1_sqlength = graph.SqLength(ie1);
	    if (ie0_sqlength > endpoint_sqlength_factor * ie1_sqlength) {

	      graph.SetLongNonReconFlag(ie0, true);
	      flag_found_long_nonrecon = true;

#ifdef DEBUG
	      cerr << "**Flagging edge " << ie0 << " = ("
		   << graph.EdgeList(2*ie0) << "," << graph.EdgeList(2*ie0+1)
		   << ") as long nonreconstruction edge (endpoint test.)" << endl;
#endif /* DEBUG */
	      break;
	    };

	    REAL point_line_sqdist = graph.PointLineSqDist(ip1, ie0);
	    REAL cos_point_edge_angle1 = 
	      graph.CosAngle(ip0, graph.Dest(ih0), ip1);
	    REAL cos_point_edge_angle2 = 
	      graph.CosAngle(graph.Dest(ih0), ip0, ip1);

	    if (ie0_sqlength > test_sqdist_factor2*point_line_sqdist &&
	        cos_point_edge_angle1 > 0.5 && cos_point_edge_angle2 > 0.5) {
	      graph.SetLongNonReconFlag(ie0, true);
	      flag_found_long_nonrecon = true;

	      break;
	    };

	  };
	};
	ih1 = graph.AdjNext(ih1);
      } while (ih1 != graph.First(ip0));
      };
    };
  };


  // flag erroneous long edges adjacent to corners
  for (int ih0 = 0; ih0 < 2*graph.NumE(); ih0++) {
    int ie0 = graph.Original(ih0);
    if (graph.ReconEdgeFlag(ie0) == GATHANG_GRAPH::RECON) {

      REAL ie0_sqlength = graph.SqLength(ie0);
      REAL max_adj_sqlength = gathanG_max_adj_sqlength(graph, ie0);
      if (max_adj_sqlength * adj_sqlength_factor < ie0_sqlength) {

      int ip0 = graph.Origin(ih0);
      if (graph.ReconDegree(ip0) == 2) {
	int ih1 = graph.AdjNextRecon(ih0);
	if (graph.CosReconAngle(ip0) > cos_corner_angle) {

	  int ip1 = graph.Dest(ih0);
	  int ih2;
	  if (graph.ReconDegree(ip1) == 2)
	    ih2 = graph.AdjNextRecon(graph.Twin(ih0));
	  else
	    ih2 = ih0;

	  if (!gathanG_check_corner_edge
	      (graph, ih0, ih1, ih2, cos_separation_angle, 
	       corner_sqlength_factor)) {

	      graph.SetLongNonReconFlag(ie0, true);
	      flag_found_long_nonrecon = true;

#ifdef DEBUG
	      cerr << "**Flagging edge " << ie0 << " = ("
		   << graph.EdgeList(2*ie0) << "," << graph.EdgeList(2*ie0+1)
		   << ") as long nonreconstruction edge (corner test.)" << endl;
#endif /* DEBUG */
	  };
	};
      };
      };
    };
  };

  return(flag_found_long_nonrecon);
}

REAL gathanG_sqdist(const REAL * pointcoord, const int ip0, const int ip1)
// return squared distance from point ip0 to point ip1
// pointcoord   = array of point coordinates.
//   Point i has coordinate (pointcoord[2*i], pointcoord[2*i+1]).
// ip0, ip1 = point indices
{
  REAL dx = pointcoord[2*ip0] - pointcoord[2*ip1];
  REAL dy = pointcoord[2*ip0+1] - pointcoord[2*ip1+1];

  return(dx*dx + dy*dy);
}

REAL gathanG_orient(const REAL vx0, const REAL vy0, 
		    const REAL vx1, const REAL vy1)
// compute the orientation of vectors (vx0, vy0) and (vx1, vy1)
// return negative number if (vx0,vy0), (vx1,vy1) make a right turn
// return positive number if (vx0,vy0), (vx1,vy1) make a left turn
// return zero if (vx0,vy0), (vx1,vy1) are collinear
{
  return(vx0 * vy1 - vy0 * vx1);
}

REAL gathanG_orient(const REAL x0, const REAL y0, const REAL x1, const REAL y1,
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

void gathanG_normalize(REAL & vx, REAL & vy)
// normalize vectors vx, vy
// Precondition: vx != 0 or vy != 0
{
  REAL norm = sqrt(vx*vx + vy*vy);
  vx = vx/norm;
  vy = vy/norm;
}

void gathanG_edge_normal(const REAL * pointcoord, const int * edgelist,
			 const int ie, const REAL vx, const REAL vy,
			 REAL & nx, REAL & ny)
// compute normal to edge ie
// choose normal which is closest to (vx,vy)
{
  int ip0 = edgelist[2*ie];
  int ip1 = edgelist[2*ie+1];
  REAL dx = pointcoord[2*ip0] - pointcoord[2*ip1];
  REAL dy = pointcoord[2*ip0+1] - pointcoord[2*ip1+1];

  nx = dy;
  ny = -dx;

  REAL norm = sqrt(nx*nx + ny*ny);
  nx = nx/norm;
  ny = ny/norm;

  if (nx*vx + ny*vy < 0) {
    nx = -nx;
    ny = -ny;
  };
}

REAL gathanG_max_adj_sqlength(const GATHANG_GRAPH & graph, const int ie)
// return max length squared of reconstruction edges adjacent to ie
// return 0 if there are no adjacent edges
{
  REAL sqlength = 0.0;
  for (int j = 0; j < 2; j++) {
    int ih = 2*ie+j;
    int ip = graph.Origin(ih);
    if (graph.ReconDegree(ip) == 2) {
      int ih2 = graph.AdjNextRecon(ih);
      REAL new_sqlength = graph.SqLength(graph.Original(ih2));
      if (new_sqlength > sqlength) {
	sqlength = new_sqlength;
      };
    };
  };

  return(sqlength);
}


//***************** Member Functions for Class GATHANG_GRAPH ******

GATHANG_GRAPH::GATHANG_GRAPH
  (const REAL * graph_pointcoord, const int graph_nump,
   const int * graph_edgelist, const int graph_nume)
// constructor
{
  assert(graph_nump >= 0 && graph_nume >= 0);
  assert(graph_nump > 0 || graph_nume == 0);

  // initialize vertex structures
  nump = graph_nump;
  pointcoord = graph_pointcoord;
  vdata = NULL;

  // initialize edge structures
  nume = graph_nume;
  edgelist = graph_edgelist;
  edata = NULL;

  // initialize half-edge adjacency list structures
  adj_next = NULL;
  adj_next_recon = NULL;

  if (graph_nump == 0)
    return;

  // allocate vertex/edge structures
  vdata = new VERTEX_DATA[nump];
  edata = new EDGE_DATA[nume];
  adj_next = new int[2*nume];
  adj_next_recon = new int[2*nume];

  // initialize first and first_recon
  for (int ip = 0; ip < nump; ip++) {
    vdata[ip].first = UNDEFINED;
    vdata[ip].first_recon = UNDEFINED;
  };

  // create half_edge_list
  for (int ie = 0; ie < nume; ie++) {
    for (int j = 0; j < 2; j++) {
      int ip0 = edgelist[2*ie+j];
      adj_next_recon[2*ie+j] = UNDEFINED;
      if (vdata[ip0].first == UNDEFINED) {
	adj_next[2*ie+j] = 2*ie+j;
	vdata[ip0].first = 2*ie+j;
      }
      else {
	// insert edge ie after first[ip0] in adjacency list for ip0
	adj_next[2*ie+j] = adj_next[vdata[ip0].first];
	adj_next[vdata[ip0].first] = 2*ie+j;
      };
    };
  };

  // initialize recon_edge_flag, long_nonrecon_flag
  for (int ie = 0; ie < nume; ie++) {
    edata[ie].recon_edge_flag = POTENTIAL;
    edata[ie].long_nonrecon_flag = false;
  }

  // initialize recon_degree
  for (int ip = 0; ip < nump; ip++)
    vdata[ip].recon_degree = 0;

  // initialize cos_recon_angle
  for (int ip = 0; ip < nump; ip++)
    vdata[ip].cos_recon_angle = 1;

  // initialize nearest
  for (int ip = 0; ip < nump; ip++) {
    vdata[ip].nearest = UNDEFINED;
    vdata[ip].second_nearest = UNDEFINED;
  };

  // set nearest, second_nearest
  for (int ih = 0; ih < 2*nume; ih++) {
    int ip0 = Origin(ih);
    int ip1 = Dest(ih);

    if (vdata[ip0].nearest == UNDEFINED || 
	CompareDist(ip0, ip1, vdata[ip0].nearest) < 0) {
      vdata[ip0].second_nearest = vdata[ip0].nearest;
      vdata[ip0].nearest = ip1;
    }
    else if (vdata[ip0].second_nearest == UNDEFINED ||
	     CompareDist(ip0, ip1, vdata[ip0].second_nearest) < 0) {
      vdata[ip0].second_nearest = ip1;
    };
  };

}

void GATHANG_GRAPH::MarkReconEdge(const int ie)
// mark ie as a reconstruction edge
{ 
  assert(ie < NumE());

  if (ReconEdgeFlag(ie) == RECON)
    return;       // no change

  for (int j = 0; j < 2; j++) {

    int ip1 = edgelist[2*ie+j];

    if (vdata[ip1].first_recon == UNDEFINED) {
      adj_next_recon[2*ie+j] = 2*ie+j;
      vdata[ip1].first_recon = 2*ie+j;
    }
    else {
      // insert edge ie after vdata[ip1].first_recon
      //   in reconstruction adjacency list for ip1
      adj_next_recon[2*ie+j] = adj_next_recon[vdata[ip1].first_recon];
      adj_next_recon[vdata[ip1].first_recon] = 2*ie+j;

      // compute cos recon angle
      int ip2 = edgelist[2*ie+1-j];
      int ip0 = Dest(vdata[ip1].first_recon);
      vdata[ip1].cos_recon_angle = CosAngle(ip0, ip1, ip2);
    };

    vdata[ip1].recon_degree++;
  };

  edata[ie].recon_edge_flag = RECON;
};

void GATHANG_GRAPH::MarkNotReconEdge(const int ie)
// mark ie as not a reconstruction edge
{
  assert(ie < NumE());

  if (ReconEdgeFlag(ie) == RECON) {
    // delete edge from adjacency lists

    for (int j = 0; j < 2; j++) {
      int ih0 = 2*ie+j;
      int ip0 = Origin(ih0);

      assert(ReconDegree(ip0) > 0);

      if (ReconDegree(ip0) == 1) {
	vdata[ip0].first_recon = UNDEFINED;
      }
      else {
	if (vdata[ip0].first_recon == ih0) {
	  // change vdata[ip0].first_recon
	  vdata[ip0].first_recon = adj_next_recon[ih0];
	};

	int ih1 = ih0;
	do {
	  ih1 = AdjNextRecon(ih1);
	} while (AdjNextRecon(ih1) != ih0);
	adj_next_recon[ih1] = adj_next_recon[ih0];
      };

      adj_next_recon[ih0] = UNDEFINED;
      vdata[ip0].recon_degree--;
    };
  };

  edata[ie].recon_edge_flag = NOT_RECON;
};

void GATHANG_GRAPH::MarkPotential(const int ie)
// mark ie as not a potential edge
{
  assert(ie < NumE());

  if (ReconEdgeFlag(ie) == RECON) {
    // delete edge from adjacency lists

    for (int j = 0; j < 2; j++) {
      int ih0 = 2*ie+j;
      int ip0 = Origin(ih0);

      assert(ReconDegree(ip0) > 0);

      if (ReconDegree(ip0) == 1) {
	vdata[ip0].first_recon = UNDEFINED;
      }
      else {
	if (vdata[ip0].first_recon == ih0) {
	  // change vdata[ip0].first_recon
	  vdata[ip0].first_recon = adj_next_recon[ih0];
	};

	int ih1 = ih0;
	do {
	  ih1 = AdjNextRecon(ih1);
	} while (AdjNextRecon(ih1) != ih0);
	adj_next_recon[ih1] = adj_next_recon[ih0];
      };

      adj_next_recon[ih0] = UNDEFINED;
      vdata[ip0].recon_degree--;
    };
  };

  edata[ie].recon_edge_flag = POTENTIAL;
};

void GATHANG_GRAPH::MarkAllPotential()
// mark all edges as potential edges
// reinitialize first_recon[], adj_next_recon[]
{
  for (int ie = 0; ie < NumE(); ie++) {
    edata[ie].recon_edge_flag = POTENTIAL;

    for (int j = 0; j < 2; j++)
      adj_next_recon[2*ie+j] = UNDEFINED;
  };

  for (int ip = 0; ip < NumP(); ip++) {
    vdata[ip].first_recon = UNDEFINED;
    vdata[ip].recon_degree = 0;
    vdata[ip].cos_recon_angle = 1;
  };
}

void GATHANG_GRAPH::ChangeAllNotReconToPotential()
// change all NOT_RECON edges to POTENTIAL
{
  for (int ie = 0; ie < NumE(); ie++) {
    if (edata[ie].recon_edge_flag == NOT_RECON)
      edata[ie].recon_edge_flag = POTENTIAL;
  };
}

int GATHANG_GRAPH::ShortestPotential(const int ip0) const
// return index of shortest potential half-edge with origin ip0 or UNDEFINED
{
  if (First(ip0) == UNDEFINED)
    return(UNDEFINED);

  int ih_shortest = UNDEFINED;
  int ih = First(ip0);
  do {
    if (ReconEdgeFlag(Original(ih)) == POTENTIAL) {
      if (ih_shortest == UNDEFINED ||
	  CompareELengths(Original(ih), Original(ih_shortest)) < 0)
	ih_shortest = ih;
    };
    ih = AdjNext(ih);
  } while(ih != First(ip0));

  return(ih_shortest);
}

int GATHANG_GRAPH::ShortestFree(const int ip0) const
// return index of shortest half-edge incident on ip0
//   which is not a reconstruction edge and
//   whose endpoints have reconstruction degree < 2
// return UNDEFINED if no such edge
{
  int ih_shortest = UNDEFINED;

  if (ReconDegree(ip0) >= 2)
    return(UNDEFINED);

  int ih = First(ip0);
  do {
    int ip1 = Dest(ih);
    if (ReconDegree(ip1) < 2 && ReconEdgeFlag(Original(ih)) != RECON) {
      if (ih_shortest == UNDEFINED ||
	  CompareELengths(Original(ih), Original(ih_shortest)) < 0)
	ih_shortest = ih;
    };
    ih = AdjNext(ih);
  } while(ih != First(ip0));

  return(ih_shortest);
}

int GATHANG_GRAPH::ShortestFree(const int ip0, const int not_ih) const
// return index of shortest half-edge incident on ip0 other than not_ih
//   which is not a reconstruction edge and
//   whose endpoints have reconstruction degree < 2
// return UNDEFINED if no such edge
{
  int ih_shortest = UNDEFINED;

  if (ReconDegree(ip0) >= 2)
    return(UNDEFINED);

  int ih = First(ip0);
  do {
    int ip1 = Dest(ih);
    if (ReconDegree(ip1) < 2 && ih != not_ih && 
	ReconEdgeFlag(Original(ih)) != RECON) {
      if (ih_shortest == UNDEFINED ||
	  CompareELengths(Original(ih), Original(ih_shortest)) < 0)
	ih_shortest = ih;
    };
    ih = AdjNext(ih);
  } while(ih != First(ip0));

  return(ih_shortest);
}

int GATHANG_GRAPH::ShortestFree
  (const int ip1, const int ip0, const float cos_angle) const
// return index of shortest free half-edge (ip1, ip2) with origin ip1 
//   s.t. cos_angle(ip0,ip1,ip2) < cos_angle
// return UNDEFINED if there is no such edge
// ip1 = point
// ip0 = point for angle test
// cos_angle = angle(ip0,ip1,ip2) < cos_angle
{
  if (First(ip1) == UNDEFINED)
    return(UNDEFINED);

  int ih_shortest = UNDEFINED;
  int ih = First(ip1);
  do {
    int ip2 = Dest(ih);
    if (ReconDegree(ip2) < 2) {
      if (CosAngle(ip0, ip1, ip2) < cos_angle) {
	if (ih_shortest == UNDEFINED ||
	    CompareELengths(Original(ih), Original(ih_shortest)) < 0)
	  ih_shortest = ih;
      };
    };
    ih = AdjNext(ih);
  } while(ih != First(ip1));

  return(ih_shortest);
}

int GATHANG_GRAPH::Shortest
  (const int ip1, const int ip0, const float cos_angle) const
// return index of shortest half-edge (ip1, ip2) with origin ip1 
//   s.t. cos_angle(ip0,ip1,ip2) < cos_angle
// return UNDEFINED if there is no such edge
// ip1 = point
// ip0 = point for angle test
// cos_angle = angle(ip0,ip1,ip2) < cos_angle
{
  if (First(ip1) == UNDEFINED)
    return(UNDEFINED);

  int ih_shortest = UNDEFINED;
  int ih = First(ip1);
  do {
    if (CosAngle(ip0, ip1, Dest(ih)) < cos_angle) {
      if (ih_shortest == UNDEFINED ||
	  CompareELengths(Original(ih), Original(ih_shortest)) < 0)
	ih_shortest = ih;
    };
    ih = AdjNext(ih);
  } while(ih != First(ip1));

  return(ih_shortest);
}

REAL GATHANG_GRAPH::SqDist(const int ip0, const int ip1) const
// return distance from ip0 to ip1 squared
{
  REAL dx = X(ip0) - X(ip1);
  REAL dy = Y(ip0) - Y(ip1);

  return(dx*dx + dy*dy);
}

REAL GATHANG_GRAPH::SqLength(const int ie) const
// return length of ie squared
{
  return(SqDist(edgelist[2*ie], edgelist[2*ie+1]));
}

REAL GATHANG_GRAPH::PointLineSqDist(const int ip0, const int ie) const
// return distance from point ip0 to line through ie
{
  int ip1 = EdgeList(2*ie);
  int ip2 = EdgeList(2*ie+1);

  REAL dx = X(ip2) - X(ip1);
  REAL dy = Y(ip2) - Y(ip1);
  REAL c = dy*X(ip1) - dx*Y(ip1);
  REAL sqlength = dx*dx + dy*dy;

  // edge lengths should be positive but just in case
  if (sqlength == 0)
    return(SqDist(ip0, ip1));

  REAL t0 = -dy*X(ip0) + dx*Y(ip0) + c;
  REAL sqdist = t0*t0/sqlength;

  return(sqdist);
}

REAL GATHANG_GRAPH::CompareDist
  (const int ip0, const int ip1, const int ip2) const
// return positive if dist(ip0,ip1) > dist(ip0,ip2)
// return negative if dist(ip0,ip1) < dist(ip0,ip2)
// return 0 if dist(ip0,ip1) = dist(ip0,ip2)
{
  return(SqDist(ip0,ip1) - SqDist(ip0,ip2));
}

REAL GATHANG_GRAPH::CompareELengths(const int ie0, const int ie1) const
// return positive if length(ie0) > length(ie1)
// return negative if length(ie0) < length(ie1)
// return 0 if length(ie0) = length(ie1)
{
  return(SqLength(ie0) - SqLength(ie1));
}

REAL GATHANG_GRAPH::VorDelRatio 
  (const int ih0, const int ih1,
   const REAL * pole_dir, const REAL *vor_del_ratio) const
// return Voronoi-Delaunay ratio of edge ih1
// (on side determined by pole direction of Origin(ih1))
// Precondition: Origin(ih0) = Origin(ih1)
{
  assert(Origin(ih0) == Origin(ih1));

  int ip1 = Origin(ih0);

  if (EOrient3(ih0, ih1, pole_dir[2*ip1], pole_dir[2*ip1+1]) > 0)
    return(vor_del_ratio[ih1]);
  else
    return(vor_del_ratio[Twin(ih1)]);
}

void GATHANG_GRAPH::Normal
  (const int ih0, const int ih1, const REAL * pole_dir, 
   REAL & nx, REAL & ny) const
// return edge normal of edge ih1
// (on side determined by pole direction of origin(ih1))
{
  assert(Origin(ih0) == Origin(ih1));

  nx = -Dy(ih1);
  ny = Dx(ih1);

  int ip1 = Origin(ih0);

  if (EOrient3(ih0, ih1, pole_dir[2*ip1], pole_dir[2*ip1+1]) < 0) {
    nx = -nx;
    ny = -ny;
  };

  if (nx != 0 || ny != 0)
    gathanG_normalize(nx, ny);
}

REAL GATHANG_GRAPH::CosAngle
  (const int ip0, const int ip1, const int ip2) const
// compute the cosine of the angle (ip0,ip1, ip2)
{
  REAL vx[2];
  REAL vy[2];

  vx[0] = X(ip0) - X(ip1);
  vx[1] = X(ip2) - X(ip1);
  vy[0] = Y(ip0) - Y(ip1);
  vy[1] = Y(ip2) - Y(ip1);

  gathanG_normalize(vx[0], vy[0]);
  gathanG_normalize(vx[1], vy[1]);

  REAL result = vx[0]*vx[1] + vy[0]*vy[1];
  return(result);
}

REAL GATHANG_GRAPH::POrient(const int ip0, const int ip1, const int ip2) const
// compute the orientation of points ip0, ip1, ip2
// return negative number if (ip0, ip1, ip2) make a right turn
// return positive number if (ip0, ip1, ip2) make a left turn
// return zero if (ip0, ip1, ip2) are collinear
{
  REAL dx0 = X(ip1) - X(ip0);
  REAL dx1 = X(ip2) - X(ip1);
  REAL dy0 = Y(ip1) - Y(ip0);
  REAL dy1 = Y(ip2) - Y(ip1);

  return(dx0 * dy1 - dy0 * dx1);
}

REAL GATHANG_GRAPH::EOrient(const int ih1, const int ih2) const
// compute the orientation of directed half-edges ih1 and ih2
// return negative number if ih2 points to the right of ih1
// return positive number if ih2 points to the left of ih1
// return zero if ih2 points in the same or opposite direction of ih1
{
  return(Dx(ih1) * Dy(ih2) - Dy(ih1) * Dx(ih2));
}

REAL GATHANG_GRAPH::EOrient(const int ih, const REAL vx, const REAL vy) const
// compute the orientation of directed half-edge ih and vector (vx,vy)
// return negative number if (vx,vy) points to the right of ih
// return positive number if (vx,vy) points to the left of ih
// return zero if (vx,vy) points in the same or opposite direction of ih
{
  int ip0 = EdgeList(ih);
  int ip1 = EdgeList(Twin(ih));
  REAL dx = X(ip1) - X(ip0);
  REAL dy = Y(ip1) - Y(ip0);

  return(dx * vy - dy * vx);
}

REAL GATHANG_GRAPH::EOrient3
  (const int ih0, const int ih1, const REAL vx, const REAL vy) const
// return orientation of directed half-edges ih0, ih1 and vector (vx,vy)
// return negative number if directions ih0, ih1 and (vx,vy) are clockwise
// return positive number if ih0, ih1 and (vx,vy) are counter-clockwise
// return zero if (vx,vy) lies in direction ih0 or ih1
// Precondition: Origin(ih0) = Origin(ih1)
{
  assert(Origin(ih0) == Origin(ih1));

  int ip0 = Dest(ih0);
  int ip1 = Origin(ih0);
  int ip2 = Dest(ih1);

  REAL edge_orient = EOrient(ih0, ih1);
  REAL dir_orient = EOrient(ih0, vx, vy);

  if (dir_orient == 0)
    return(0);

  if ((edge_orient < 0 && dir_orient > 0) ||
      (edge_orient > 0 && dir_orient < 0)) {
    return(edge_orient);
  }
  else {
    REAL dir_orient2 = EOrient(ih1, vx, vy);
    return(dir_orient2);
  };
}

GATHANG_GRAPH::~GATHANG_GRAPH()
// destructor
{
  nump = 0;
  nume = 0;

  if (vdata != NULL) delete [] vdata;
  vdata = NULL;
  if (edata != NULL) delete [] edata;
  edata = NULL;
  if (adj_next != NULL) delete [] adj_next;
  adj_next = NULL;
  if (adj_next_recon != NULL) delete [] adj_next_recon;
  adj_next_recon = NULL;

  edgelist = NULL;
  pointcoord = NULL;
  // DO NOT free pointcoord or edgelist since you did not allocate it.
}

//*********** Member Functions for Class GATHANG_POINT_STACK ******

GATHANG_POINT_STACK::GATHANG_POINT_STACK(const int max_stack_size)
// constructor
{
  size = 0;
  max_size = max_stack_size;
  stack = NULL; 
  flag_instack = NULL;

  stack = new int[max_size];
  flag_instack = new bool[max_size];

  for (int ip = 0; ip < max_stack_size; ip++)
    flag_instack[ip] = false;
}

void GATHANG_POINT_STACK::Push(const int ip)
// push ip onto the stack if ip is not already in stack
{
  if (!InStack(ip)) {
    assert(size < max_size);

    stack[size] = ip;
    size++;
    flag_instack[ip] = true; 
  };
}

void GATHANG_POINT_STACK::PushNeighbors
  (const GATHANG_GRAPH & graph, const int ip)
// push neighbors of point ip onto the stack
{
  int ih = graph.First(ip);
  if (ih != UNDEFINED) {
    do {
      Push(graph.Dest(ih));
      ih = graph.AdjNext(ih);
    } while (ih != graph.First(ip));
  };
}

int GATHANG_POINT_STACK::Pop()
// pop top element of stack
{
  assert(size > 0);

  size--;
  int ip = stack[size];
  assert(ip < max_size);
  flag_instack[ip] = false;

  return(ip);
}

bool GATHANG_POINT_STACK::InStack(const int ip) const
{
  return(flag_instack[ip]);
}

bool GATHANG_POINT_STACK::IsEmpty()
{
  if (size == 0)
    return(true);
  else
    return(false);
}

GATHANG_POINT_STACK::~GATHANG_POINT_STACK()
// destructor
{
  delete [] stack;
  delete [] flag_instack;
  size = 0;
  max_size = 0;
  stack = NULL;
  flag_instack = NULL;
}
