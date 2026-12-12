#include "Gathan1Wrapper.h"

void Gathan1Wrapper::reconstruct(std::vector<CBPoint> &cbpoints, std::list<CBEdge> &cbedges, float max_pv_angle, float min_vd_ratio)
{
	int i;
	REAL pointcoords[cbpoints.size()*2];
	int edgecount, *edgelist = NULL;

	for (i = 0; i < (int)cbpoints.size(); i++)
	{
		pointcoords[i*2] = cbpoints[i].x;
		pointcoords[i*2 + 1] = cbpoints[i].y;
	}

	gathan1(pointcoords, cbpoints.size(), max_pv_angle, min_vd_ratio, edgelist, edgecount);
	
	for (i = 0; i < edgecount; i++)
	{
		CBEdge cbedge;
		cbedge.v[0] = edgelist[i*2];
		cbedge.v[1] = edgelist[i*2 + 1];
		cbedges.push_back(cbedge);
	}
}

