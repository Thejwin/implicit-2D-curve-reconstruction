// compute poles from Voronoi diagram

#include <assert.h>
#include <math.h>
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

void compute_pole_dir2d_normalize(REAL & vx, REAL & vy);

void compute_pole_dir2d(const REAL * pointcoord, const int num_points, 
			const struct triangulateio & deltri, 
			const struct triangulateio & vor,
			REAL * pole_dir_coord)
// compute pole directions. returns pole_dir_coord.
// pointcoord   = array of point coordinates.
//   Point i has coordinate (pointcoord[2*i], pointcoord[2*i+1]).
// num_points   = number of points.
// deltri = Delaunay triangulation created by Schewchuk's triangle program
// vor = Voronoi diagram created by Schewchuk's triangle program
// pole_dir_coord = array of pole directions.
//   Pole direction for point i = (pole_dir_coord[2*i], pole_dir_coord[2*i+1]).
//   Must be preallocated to length 2*num_points.
{
  assert(pole_dir_coord != NULL);

  REAL * sqdist = new REAL[num_points];

  // initialize
  for (int ip = 0; ip < num_points; ip++) {
    pole_dir_coord[2*ip] = pole_dir_coord[2*ip+1] = 0;
    sqdist[ip] = 0;
  };


  for (int i = 0; i < vor.numberofedges; i++)
    for (int j = 0; j < 2; j++) {

      int iv = vor.edgelist[2*i + j];
      assert(iv < vor.numberofpoints);

      if (iv >= 0) {

	REAL vx = vor.pointlist[2*iv];
	REAL vy = vor.pointlist[2*iv+1];

	for (int k = 0; k < 2; k++) {
	  int ip = deltri.edgelist[2*i+k];

	  assert(0 <= ip && ip < num_points);

	  REAL px = pointcoord[2*ip];
	  REAL py = pointcoord[2*ip+1];
	  REAL dx = vx - px;
	  REAL dy = vy - py;
	  REAL current_sqdist = dx*dx + dy*dy;

	  if (current_sqdist > sqdist[ip]) {
	    compute_pole_dir2d_normalize(dx, dy);
	    pole_dir_coord[2*ip] = dx;
	    pole_dir_coord[2*ip+1] = dy;
	    sqdist[ip] = current_sqdist;
	  };
	};
      }
      else {

	for (int k = 0; k < 2; k++) {
	  int ip = deltri.edgelist[2*i+k];

	  assert(0 <= ip && ip < num_points);

	  if (sqdist[ip] < MAXFLOAT) {
	    pole_dir_coord[2*ip] = vor.normlist[2*i];
	    pole_dir_coord[2*ip+1] = vor.normlist[2*i+1];
	  }
	  else {
	    REAL vx = vor.normlist[2*i];
	    REAL vy = vor.normlist[2*i+1];
	    compute_pole_dir2d_normalize(vx,vy);
	    pole_dir_coord[2*ip] = (pole_dir_coord[2*ip] + vx) / 2.0;
	    pole_dir_coord[2*ip+1] = (pole_dir_coord[2*ip+1] + vy) / 2.0;
	  }
	  compute_pole_dir2d_normalize
	    (pole_dir_coord[2*ip], pole_dir_coord[2*ip+1]);
	  sqdist[ip] = MAXFLOAT;
	};
      };
    };
}

void compute_pole_dir2d_normalize(REAL & vx, REAL & vy)
// normalize vectors vx, vy
// Precondition: vx != 0 or vy != 0
{
  REAL norm = sqrt(vx*vx + vy*vy);
  vx = vx/norm;
  vy = vy/norm;
}
