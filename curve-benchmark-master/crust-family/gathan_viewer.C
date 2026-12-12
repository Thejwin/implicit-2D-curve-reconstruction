// gathan viewer
// Created by R. Wenger: 12/11/00

// standard libraries
#include <assert.h>
#include <iostream>
#include <fstream>
#include <sstream>
#include <stdlib.h>
#include <math.h>

// standard template libraries
#include <limits>
#include <vector>

// motif window routines
#include "motif_window.h"
#include <Xm/ArrowB.h>

// curve reconstruction algorithms
#include "recon2d.h"

// Schewchuk's Delaunay triangulation algorithm
extern "C" void triangulate(char *,
			    struct triangulateio *,
			    struct triangulateio *,
			    struct triangulateio *);

using namespace std;

// Motif window data structures
const int WWIDTH = 500;
const int WHEIGHT = 400;


MOTIF_WINDOW win("Gathan Viewer", WWIDTH, WHEIGHT);
MOTIF_MENU file_menu;
MOTIF_MENU edit_menu, edit_sample_menu, edit_curve_menu;
MOTIF_MENU display_menu, display_more_menu, parameters_menu;
MOTIF_FILE_DIALOG load_file_dialog, save_file_dialog, save_xfig_dialog;
MOTIF_FILE_DIALOG load_LEDA_file_dialog;
MOTIF_DIALOG display_dialog, curve_dialog;
MOTIF_DIALOG gathan1_parameters_dialog, gathanG_parameters_dialog;
MOTIF_DIALOG conservative_crust_parameters_dialog;
MOTIF_DIALOG add_polyline_dialog, add_star_dialog;

Widget display_voronoi_toggle, display_deltri_toggle; 
Widget display_pole_dir_toggle;
Widget display_curve_toggle;
Widget display_point_labels_toggle;
Widget display_edge_labels_toggle;
Widget remove_polyline_widget;
Widget snap_toggle;
Widget display_color_toggle, display_stipple_toggle;
Widget max_pv_angle_widget, min_vd_ratio_widget;
Widget star_arms_widget, star_radii_widget;
Widget gathanG_min_corner_angle_widget;
Widget gathanG_more_parameters_toggle, gathanG_parameters_manager;
Widget gathanG_max_iter_widget;
Widget cc_parameter_widget;
int viewwin_x = 0, viewwin_y = 0;    // x/y coord of lower left of view window

void init_gathan_viewer(int argc, char **argv);
void create_dialogs(), create_menus();
void quitCB(), exposeCB(), resizeCB(int width, int height);
void keypressCB(KeySym key);
void redraw();

void no_actionCB(int x, int y);
void popdown_add_polylineCB(Widget w, XtPointer data, XtPointer callData);
void choose_edit_points_mode();
void choose_edit_polyline_mode();
void choose_remove_polyline_mode();
void add_point(int x, int y), remove_point(int x, int y), 
  remove_all_points();
void add_poly_vertex(int x, int y), add_last_poly_vertex(int x, int y);
void add_star(const int num_arms, const float radii_ratio,
	      const float cx, const float cy);
void remove_polyline(int x, int y);
void remove_all();
void center_viewwin(const int width, const int height);
void toggle_display(Widget w);
void apply_gathan1_parameters(), apply_gathanG_parameters();
void apply_cc_parameters();
bool load_file(char* filename);
bool load_LEDA_file(char* filename);
void save_fileCB(char * file_name), load_fileCB(char * file_name);
void load_LEDA_fileCB(char * file_name);
void save_xfigCB(char * file_name);
void set_displayCB();
void add_polylineCB(), remove_polylineCB();
void add_starCB();
void gathanG_more_parametersCB();

void gathan1_recon_func(const REAL * pointcoord, const int num_points, 
			int * & edgelist, int & num_edges);
void gathanG_recon_func(const REAL * pointcoord, const int num_points, 
			int * & edgelist, int & num_edges);
void conservative_crust_recon_func
  (const REAL * pointcoord, const int num_points, 
   int * & edgelist, int & num_edges);

//********************* data structures ****************************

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

typedef vector<REAL> COORD_ARRAY;

class EDGE_LIST {

  protected :
    int * e;                 // array of edges
                             // edge j has endpoints (e[2*j], e[2*j+1])
    int nume;                // number of edges

  public :
    EDGE_LIST()              // allocator
      { nume = 0; e = NULL; };
    int EndP(const int j, const int index) const
      // return endpoint of edge j.  index = 0 or 1.
      { return(e[2*j + index]); };
    int NumE() const         // return number of edges
      { return(nume); };
    void Clear()             // set number of edges to 0.
      { if (e != NULL) delete [] e;
        e = NULL; nume = 0; };
    int Set(int * edgelist, const int numberofedges)
                             // set edge array to edgelist
      { Clear(); e = edgelist; nume = numberofedges; };
};

typedef void (*RECON_FUNCTION_PTR)
  (const REAL * pointcoord, const int num_points,
   int * & edgelist, int & num_edges);

class RECON_ALG {

  protected :
    Widget toggle_button;
    char * toggle_label;
    RECON_FUNCTION_PTR ReconFunc;
    COORD_ARRAY * p_ptr;
    EDGE_LIST elist;
    bool elist_valid;
    void SetP(COORD_ARRAY & p);

  public :
    RECON_ALG(const RECON_FUNCTION_PTR recon_function, 
	      char * recon_toggle_label, COORD_ARRAY & p);
    bool EdgeListValid() const
      { return(elist_valid); };
    void Recon();
    int EndP(const int j, const int index) const
      // return endpoint of edge j.  index = 0 or 1.
      { return(elist.EndP(j, index)); };
    int NumE() const         // return number of edges
      { return(elist.NumE()); };
    void InvalidateEdgeList()
      { elist_valid = false; };
    void AddToggle(MOTIF_MENU & menu);
    void AddToggle(MOTIF_MENU & menu, const bool state);
    bool ToggleState() const;
    const EDGE_LIST & EdgeList() const
    { return(elist); };
    void SetEdgeColor(const float recon_edge_color[3]);

    float color[3];

    friend class CURVE_RECON;
};

typedef RECON_ALG * RECON_ALG_PTR;

const int NUM_RECON_ALG = 5;

class CURVE_RECON {

  public :
    CURVE_RECON();           // constructor
  
    COORD_ARRAY p;           // array of sample point coordinates
                             // point i has coordinates (p[2*i], p[2*i+1])
    REAL * pole_dir;         // array of pole directions
      // point i has pole direction (pole_dir[2*i], pole_dir[2*i+1])


    struct triangulateio deltri;    // Delaunay edges
    struct triangulateio vor;       // Voronoi edges

    RECON_ALG_PTR recon_alg[NUM_RECON_ALG]; // reconstruction algorithms

    bool vor_valid;            // true if Voronoi diagram & Del tri is valid
    bool pole_dir_valid;        // true if pole directions are valid

    // routines for inserting/deleting/reporting sample points
    int NumP() const
      { return(p.size()/2); };
    REAL X(const int i) const
    { return(p[2*i]); };
    REAL Y(const int i) const
    { return(p[2*i+1]); };
    REAL MinX() const;            // return min x-coord
    REAL MinY() const;            // return min y-coord
    REAL MaxX() const;            // return max x-coord
    REAL MaxY() const;            // return max y-coord
    bool Contains(const REAL x, const REAL y) const;
    void Add(const REAL x, const REAL y);
    bool Remove(const REAL x, const REAL y, const float distance);
    void RemoveAll();
    const COORD_ARRAY & CoordArray() const
    { return(p); };

    void BuildVor();              // build Vor diagram & Del triangulation
    void ComputePoleDir();        // compute pole directions
    void InvalidateAll();         // invalidate all data structures
};

//************** Curve data structures ****************

class POLYLINE {

  protected :
    COORD_ARRAY c;             // array of polygon coordinates
    bool closed;               // true = closed (polygon)
                               // false = open (polyline)
  public :
    POLYLINE(bool flag_closed)
    { closed = flag_closed; };
    int NumV() const           // number of polygon vertices
    { return(c.size()/2); };
    REAL X(const int i) const
    { return(c[2*i]); };
    REAL Y(const int i) const
    { return(c[2*i+1]); };
    void Add(const int x, const int y);
    bool Remove(const REAL x, const REAL y, const float distance);
    void RemoveAll();
    bool Closed() const
      { return(closed); };
    void Closest(const REAL x, const REAL y, 
		 REAL & x1, REAL & y1, float & sq_dist);
};

typedef vector<POLYLINE> POLYLINE_ARRAY;

//********************* values for xfig drawing **********************
class XFIG_DATA {

  public :
    ofstream * file;
    REAL scale;
    REAL xmargin, ymargin;
    int min_x, min_y, max_x, max_y; // min/max coord of viewport
    float viewscale;                // viewport scale
    int line_style;
    int thickness;

    typedef enum LINE_STYLE
      { SOLID = 0, DASHED = 1, DOTTED = 2, DASH_DOTTED = 3 };

    XFIG_DATA(const REAL s, const REAL xm, const REAL ym,
	      const int width, const int height) :
      scale(s), xmargin(xm), ymargin(ym), max_x(width), max_y(height)
    { file = NULL; min_x = 0; min_y = 0; line_style = SOLID; 
      thickness = 1; viewscale = 1.0; };
    REAL FigXCoord(const REAL x) const
    { return(scale*viewscale*(x - min_x) + xmargin); };
    REAL FigYCoord(const REAL y) const
    { return(scale*viewscale*(max_y - y) + ymargin); };
    bool Contains(const REAL x, const REAL y);
    // return true if (x,y) lies within (min_x,min_y), (max_x,max_y)
};

//**************** Data Structures ********************

CURVE_RECON recon;
POLYLINE_ARRAY curve_poly;
float star_outer_radius = 200.0;
float select_dist = 10.0;
float snap_dist = 10.0;
float point_size = 5.0;
float coordscale = 1.0;
XFIG_DATA xfig_data(1200.0/80.0, 1200, 1200, WWIDTH, WHEIGHT);
int font_base = 0;
struct triangulateio empty_triangulateio = 
  {NULL, NULL, NULL, 0, 0, NULL, NULL, NULL, NULL, 0, 0, 0,
   NULL, NULL, 0, NULL, 0, NULL, 0, NULL, NULL, NULL, 0};
bool flag_polyline_incomplete = false;
int display_pole_dir_length = 20;
float max_pv_angle = 60;
float min_vd_ratio = 2.0;
float gathanG_min_corner_angle = 10.0;
int gathanG_max_iter = 4;
float cc_parameter = 1.5;

//**************** Draw Functions ********************

typedef void (*DRAW_FUNC)(const REAL, const REAL, const REAL, const REAL);

void draw_voronoi(DRAW_FUNC draw_func, const struct triangulateio & vor_out);
void draw_deltri(DRAW_FUNC draw_func, const REAL * pointlist,
		 const struct triangulateio & deltri);
void draw_pole_dirs(DRAW_FUNC draw_func,
		    const COORD_ARRAY & p, const REAL * pole_dir);
void draw_recon_edges(DRAW_FUNC draw_func);
void draw_edge_list(DRAW_FUNC draw_func, 
		    const COORD_ARRAY & pcoord, const EDGE_LIST & elist, 
		    const float color[3], const int offset);
void draw_edge(DRAW_FUNC draw_func, const REAL * pointlist, 
	       const int ip0, const int ip1, const int offset);
void draw_edge(DRAW_FUNC draw_func,
	       const REAL * pointlist, const int * edgelist,
	       const int ie, const int offset);
void draw_point_labels(const REAL * pointlist, const int num_points);
void draw_edge_labels(const REAL * pointlist,
		      const int * edgelist, const int num_edges);
void gl_draw_line(const REAL x0, const REAL x1, 
		  const REAL y0, const REAL y1);
void output_xfig_line(const REAL x0, const REAL y0,
		      const REAL x1, const REAL y1);
void draw_curve_poly(const POLYLINE_ARRAY & poly_array);
void normalize(REAL & vx, REAL & vy);
bool clip_ray(const REAL x, const REAL y, const REAL dx, const REAL dy,
	      const int min_x, const int min_y, 
	      const int max_x, const int max_y,
	      REAL & x0, REAL & y0, REAL & x1, REAL & y1);
bool clip_line(const REAL x[2], const REAL y[2],
	       const int min_x, const int min_y, 
	       const int max_x, const int max_y,
	       REAL new_x[2], REAL new_y[2]);

//***************** Display Colors *****************
const float BACKGROUND_COLOR[] = {1.0, 1.0, 1.0};
const float SAMPLE_POINT_COLOR[] = {0.0, 0.0, 0.0};
const float GATHANG_COLOR[] = {0.0, 0.0, 0.0};
const float GATHAN1_COLOR[] = {1.0, 0.7, 0.0};
const float CRUST_COLOR[] = {1.0, 0.0, 0.0};
const float CONSERVATIVE_CRUST_COLOR[] = {0.3, 0.6, 1.0};
const float GABRIEL_COLOR[] = {0.6, 0.3, 1.0};
const float NEAREST_NEIGHBOR_COLOR[] = {0.0, 0.7, 0.0};
const float VOR_COLOR[] = {0.0, 0.8, 0.8};
const float DEL_TRI_COLOR[] = {0.0, 0.8, 0.8};
const float POLE_COLOR[] = {0.0, 0.8, 0.8};
const float CURVE_COLOR[] = {0.0, 0.8, 0.8};


int main(int argc, char **argv)
{
  init_gathan_viewer(argc, argv);

  try {
    win.AddCallback(XmNexposeCallback, exposeCB);
    win.SetResizeCB(resizeCB);
    win.SetKeyPressCB(keypressCB);
    choose_edit_points_mode();

    create_dialogs();
    create_menus();

    win.Realize();

    // initialize label font
    XFontStruct * fontInfo;
    load_Xfont(XtDisplay(win.Toplevel()), "5x8", font_base, fontInfo);

    // center view window around points
    center_viewwin(win.Width(), win.Height());

    win.Loop();
  }
  catch (MOTIF_WINDOW::ERROR error) {
    cout << endl << error.msg1 << endl << error.msg2 << endl;
    exit(error.num);
  }
}

void init_gathan_viewer(int argc, char **argv)
// initialize gathan viewer
// parse argument list
// load sample points, if necessary
{
  if (argc > 2) {
    cerr << "Usage: gathan_viewer [filename]" << endl;
    exit(10);
  };

  if (argc == 2) {
    load_file(argv[1]);
  };
}

void create_dialogs()
// create dialog boxes
{

  //**************** File Dialogs *****************

  win.AddDialog(load_file_dialog, "Load File");
  load_file_dialog.AddCallback(XmNokCallback, load_fileCB);
  load_file_dialog.AddPopdownCallback();  
                                // popdown CB added to XmNcancelCallback

  win.AddDialog(load_LEDA_file_dialog, "Load LEDA File");
  load_LEDA_file_dialog.AddCallback(XmNokCallback, load_LEDA_fileCB);
  load_LEDA_file_dialog.AddPopdownCallback();  
                                // popdown CB added to XmNcancelCallback

  win.AddDialog(save_file_dialog, "Save File");
  save_file_dialog.AddCallback(XmNokCallback, save_fileCB);
  save_file_dialog.AddPopdownCallback();  
                                // popdown CB added to XmNcancelCallback

  win.AddDialog(save_xfig_dialog, "Save File (XFig)");
  save_xfig_dialog.AddCallback(XmNokCallback, save_xfigCB);
  save_xfig_dialog.AddPopdownCallback();  
                                // popdown CB added to XmNcancelCallback

  //**************** Display Dialog *****************

  win.AddDialog(display_dialog, "Display Parameters");

  display_dialog.AddAction("OK", set_displayCB);
  display_dialog.AddPopdownAction("Cancel");

  display_color_toggle =
    XtVaCreateManagedWidget("Color", xmToggleButtonWidgetClass, 
			    display_dialog.ControlArea(),
			    XmNset, TRUE,
			    NULL);

  display_stipple_toggle =
    XtVaCreateManagedWidget("Enable Stippling", xmToggleButtonWidgetClass, 
			    display_dialog.ControlArea(),
			    XmNset, TRUE,
			    NULL);

  //**************** Add Polygonal Curves Dialog *****************
  win.AddDialog(add_polyline_dialog, "Add Polygonal Curves");
  add_polyline_dialog.AddLabel("Left button: Add polyon vertex.");
  add_polyline_dialog.AddLabel("Middle button: Add last polygon vertex.");
  add_polyline_dialog.AddPopdownAction("Done");
  XtAddCallback(add_polyline_dialog.Shell(),
		XmNpopdownCallback, popdown_add_polylineCB, NULL);

  //**************** Add Star Dialog *****************
  win.AddDialog(add_star_dialog, "Add Star");
  star_arms_widget = 
    add_star_dialog.AddHScale("Number of arms", 3, 30, 10, 0);
  star_radii_widget = add_star_dialog.AddHScale("Radii ratio", 1, 10, 2, 0);
  add_star_dialog.AddAction("Add", add_starCB);
  add_star_dialog.AddPopdownAction("Cancel");

  //**************** Gathan1 Parameters Dialog *****************

  win.AddDialog(gathan1_parameters_dialog, "Gathan1 Parameters");
  gathan1_parameters_dialog.AddAction("Apply", apply_gathan1_parameters);
  gathan1_parameters_dialog.AddPopdownAction("Close");

  int imax_pv_angle = (int) max_pv_angle;
  max_pv_angle_widget =
    create_hscale(gathan1_parameters_dialog.ControlArea(), 
		  "Max Angle (Pole dir, Vor edge, degrees)",
		  1, 90, imax_pv_angle, 0);

  int imin_vd_ratio = (int) (10*min_vd_ratio);
  min_vd_ratio_widget =
    create_hscale(gathan1_parameters_dialog.ControlArea(), 
		  "Min Ratio (Voronoi/Del edge lengths)", 
		  0, 100, imin_vd_ratio, 1);

  //**************** GathanG Parameters Dialog *****************

  win.AddDialog(gathanG_parameters_dialog, "GathanG Parameters",
		xmPanedWindowWidgetClass);
  gathanG_parameters_dialog.AddAction("Apply", apply_gathanG_parameters);
  gathanG_parameters_dialog.AddPopdownAction("Close");

  XtVaSetValues(gathanG_parameters_dialog.ControlArea(),
		XmNsashWidth, 1,
		XmNsashHeight, 1,
		NULL);

  Widget controlarea1 = 
    XtVaCreateWidget("rowcol", xmRowColumnWidgetClass,
		     gathanG_parameters_dialog.ControlArea(),
		     NULL);

  int imin_corner_angle = (int) gathanG_min_corner_angle;
  gathanG_min_corner_angle_widget = 
    create_hscale(controlarea1, "Min Corner Angle (degrees)", 
		  1, 90, imin_corner_angle, 0);

  Widget controlarea2 = 
    XtVaCreateWidget("rowcol", xmRowColumnWidgetClass,
		     gathanG_parameters_dialog.ControlArea(),
		     NULL);

  gathanG_more_parameters_toggle = 
    XtVaCreateManagedWidget("More Parameters:", xmLabelWidgetClass,
			    controlarea2, 
			    NULL);

  gathanG_max_iter_widget =
    create_hscale(controlarea2,
		  "Max # iterations", 1, 5, gathanG_max_iter, 0);

  XtManageChild(controlarea1);
  XtManageChild(controlarea2);

  //**************** Conservative Crust Parameters Dialog *****************
  win.AddDialog(conservative_crust_parameters_dialog, 
		"Conservative Crust Parameters");
  conservative_crust_parameters_dialog.AddAction
    ("Apply", apply_cc_parameters);
  conservative_crust_parameters_dialog.AddPopdownAction("Close");

  int ival = (int) (cc_parameter * 10);
  cc_parameter_widget =
    create_hscale(conservative_crust_parameters_dialog.ControlArea(), 
		  "Conservative Crust Parameter",
		  1, 50, ival, 1);
}

void create_menus()
{
  win.AddMenu(file_menu, "File");
  file_menu.Add(load_file_dialog, "Load");
  file_menu.Add(load_LEDA_file_dialog, "Load LEDA");
  file_menu.Add(save_file_dialog, "Save");
  file_menu.Add(save_xfig_dialog, "Save (XFig)");
  file_menu.Add("Quit", quitCB);

  win.AddMenu(edit_menu, "Edit");
  edit_menu.AddMenu(edit_sample_menu, "Sample Points");
  edit_menu.AddMenu(edit_curve_menu, "Curve");
  edit_menu.Add("Remove All", remove_all);

  snap_toggle = 
    edit_sample_menu.AddToggle("Snap", false);
  XtSetSensitive(snap_toggle, false);
  edit_sample_menu.Add("Remove All", remove_all_points);

  edit_curve_menu.Add("Add Polyline", add_polylineCB);
  edit_curve_menu.Add(add_star_dialog, "Add Star");
  remove_polyline_widget =
    edit_curve_menu.Add("Remove Polyline", remove_polylineCB);
  XtSetSensitive(remove_polyline_widget, false);

  win.AddMenu(display_menu, "Display");
  display_voronoi_toggle = 
    display_menu.AddToggle("Voronoi", toggle_display, true);
  display_deltri_toggle = 
    display_menu.AddToggle("Delaunay Triangulation", toggle_display, true);
  display_pole_dir_toggle = 
    display_menu.AddToggle("Pole Directions", toggle_display, true);
  display_curve_toggle =
    display_menu.AddToggle("Curve", toggle_display, true);
  display_point_labels_toggle =
    display_menu.AddToggle("Point Labels", toggle_display, false);
  display_edge_labels_toggle =
    display_menu.AddToggle("Edge Labels", toggle_display, false);

  recon.recon_alg[1]->AddToggle(display_menu, true);
  for (int i = 2; i < NUM_RECON_ALG; i++)
    recon.recon_alg[i]->AddToggle(display_menu, false);

  display_menu.AddMenu(display_more_menu, "More...");

  display_menu.Add(display_dialog, "Parameters");

  recon.recon_alg[0]->AddToggle(display_more_menu, false);

  win.AddMenu(parameters_menu, "Parameters");
  parameters_menu.Add(gathan1_parameters_dialog, "Gathan1");
  parameters_menu.Add(gathanG_parameters_dialog, "GathanG");
  parameters_menu.Add(conservative_crust_parameters_dialog, 
		      "Conservative Crust");
}

void quitCB()
{
  exit(0);
}

void exposeCB()
// expose call back
{
  redraw();
}

void resizeCB(int width, int height)
// resize call back
{
  center_viewwin(width, height);
}

void redraw()
// redraw the screen
{
  glMatrixMode (GL_PROJECTION);
  glLoadIdentity ();
  gluOrtho2D (viewwin_x, viewwin_x+win.Width()/coordscale, 
	      viewwin_y, viewwin_y+win.Height()/coordscale);
  glViewport(0, 0, (GLint) win.Width(), (GLint) win.Height());

  glClearColor(BACKGROUND_COLOR[0], BACKGROUND_COLOR[1], BACKGROUND_COLOR[2],
	       1.0);
  glColor3f(0.0, 0.0, 0.0);

  glHint(GL_POINT_SMOOTH, GL_NICEST);
  glEnable(GL_POINT_SMOOTH);

  glClear(GL_COLOR_BUFFER_BIT);
  glColor3f(0.0, 0.0, 0.0);

  if (XmToggleButtonGetState(display_color_toggle))
    glColor3f(SAMPLE_POINT_COLOR[0], SAMPLE_POINT_COLOR[1], 
	      SAMPLE_POINT_COLOR[2]);
  glPointSize(point_size);
  glBegin(GL_POINTS);
  for (int i = 0; i < recon.NumP(); i++) {
    glVertex2f(recon.X(i), recon.Y(i));
  };
  glEnd();

  if (XmToggleButtonGetState(display_point_labels_toggle))
    draw_point_labels(&recon.p[0], recon.NumP());

  if (XmToggleButtonGetState(display_curve_toggle))
    draw_curve_poly(curve_poly);

  if (recon.NumP() > 2) {

    if (XmToggleButtonGetState(display_voronoi_toggle)) {
      recon.BuildVor();
      draw_voronoi(gl_draw_line, recon.vor);
    };

    if (XmToggleButtonGetState(display_deltri_toggle)) {
      recon.BuildVor();
      draw_deltri(gl_draw_line, &recon.p[0], recon.deltri);
    };

    if (XmToggleButtonGetState(display_pole_dir_toggle)) {
      recon.ComputePoleDir();
      draw_pole_dirs(gl_draw_line, recon.CoordArray(), recon.pole_dir);
    };

    draw_recon_edges(gl_draw_line);

    if (XmToggleButtonGetState(display_deltri_toggle)) {
      // execute after all other drawing commands because
      // of bug in gl draw color
      recon.BuildVor();
      if (XmToggleButtonGetState(display_edge_labels_toggle))
	  draw_edge_labels(&(recon.p[0]), recon.deltri.edgelist,
			   recon.deltri.numberofedges);
    };
  };

  glFlush();
}

void keypressCB(KeySym key)
{
  switch(key) 
  {

    case XK_Z:
      // zoom in
      coordscale = 2*coordscale;
      center_viewwin(win.Width(), win.Height());
      redraw();
      break;

    case XK_z:
      // zoom out;
      coordscale = coordscale/2.0;
      center_viewwin(win.Width(), win.Height());
      redraw();
      break;

    case XK_n:
      // normal scale
      if (coordscale != 1.0) {
	coordscale = 1.0;
	center_viewwin(win.Width(), win.Height());
	redraw();
      };
      break;
  };
}


void center_viewwin(const int width, const int height)
// center viewwin around points
// width, height = window width/height
{
  if (recon.NumP() == 0) {
    viewwin_x = 0;
    viewwin_y = 0;
  }
  else {
    int minx = (int) recon.MinX();
    int miny = (int) recon.MinY();
    int maxx = (int) recon.MaxX();
    int maxy = (int) recon.MaxY();

    int centerx = (minx+maxx)/2;
    int centery = (miny+maxy)/2;

    viewwin_x = (int) (centerx - width/(2.0*coordscale));
    viewwin_y = (int) (centery - height/(2.0*coordscale));
  };
}

void remove_all_points()
// remove all points
{
  if (recon.NumP() > 0) {
    recon.RemoveAll();
    redraw();
  }
  else
    win.Bell();
}

void remove_all()
// remove curve and all sample points
{
  if (recon.NumP() > 0 || curve_poly.size() > 0) {
    curve_poly.erase(curve_poly.begin(), curve_poly.end());
    recon.RemoveAll();

    XtVaSetValues(snap_toggle, XmNset, false, NULL);
    XtSetSensitive(snap_toggle, false);
    XtSetSensitive(remove_polyline_widget, false);

    redraw();
  }
  else
    win.Bell();
}

bool load_file(char * file_name)
{
  FILE * file = fopen(file_name, "r");

  if (file == NULL) {
    cerr << "Unable to read to file " << file_name << endl;
    return(false);
  };

  int nump;
  int dimens;
  int num_attributes;
  int num_boundary;

  fscanf(file, "%d %d %d %d", &nump, &dimens, 
	 &num_attributes, &num_boundary);

  if (nump < 0 ||
      dimens != 2 || num_attributes != 0 || num_boundary != 0) {
    cerr << "File " << file_name << " has wrong format." << endl;
    cerr << "Format should be:" << endl;
    cerr << "  First line: <# of points> 2 0 0" << endl;
    cerr << "  Remaining lines: <point #> <x> <y>" << endl;
    fclose(file);
    return(false);
  };

  recon.RemoveAll();

  bool flag_warning = false;

  for (int ip = 0; ip < nump; ip++) {
    int index; 
    float x, y;

    fscanf(file, "%d %f %f", &index, &x, &y);

    if (recon.Contains(x, y)) {
      cerr << "Warning: Ignoring duplicate points in input file." << endl;
    }
    else {
      if (index != ip && flag_warning == false) {
	flag_warning = true;
	cerr << "Warning: Renumbering sample points." << endl;
      };

      recon.Add(x, y);
    };

  };

  fclose(file);
  return(true);
}

void skip_comment_lines(ifstream & file)
// skip lines starting with #
{
  while (file.peek() == '#') {
    while (file.get() != '\n' && !file.eof())
      {};
  };
}

bool load_LEDA_file(char * file_name)
{
  ifstream file(file_name, ios::in);
  int nump;

  if (!file) {
    cerr << "Unable to read to file " << file_name << endl;
    return(false);
  };

  const int buffer_size = 100;
  char buffer[buffer_size];

  skip_comment_lines(file);
  file.getline(buffer, buffer_size);
  if (strcmp(buffer, "LEDA.GRAPH") != 0) {
    cerr << "Input file is not a LEDA.GRAPH file." << endl;
    return(false);
  }

  // ignore next two lines
  skip_comment_lines(file);
  file.getline(buffer, buffer_size);
  skip_comment_lines(file);
  file.getline(buffer, buffer_size);

  skip_comment_lines(file);
  file >> nump;

  if (nump < 0) {
    cerr << "File " << file_name << " has wrong format." << endl;
    cerr << "Error reading number of points from file " << file_name << "." 
	 << endl;
    return(false);
  };

  // get end of line
  file.getline(buffer, buffer_size);
  for (int j = 0; j < nump; j++) {
    skip_comment_lines(file);

    file.getline(buffer, buffer_size);
    if (strcmp(buffer, "|{}|") != 0) {
      cerr << "File " << file_name << " has wrong format." << endl;
      cerr << "Expecting string |{}|." << endl;
      return(false);
    }

  };

  // get (and ignore) edges
  int nume = 0;
  skip_comment_lines(file);
  file >> nume;
  // get end of line
  file.getline(buffer,buffer_size);
  for (int j = 0; j < nume; j++) {
    skip_comment_lines(file);
    int ip0, ip1;
    file >> ip0 >> ip1;
    // get end of line
    file.getline(buffer,buffer_size);
  };

  // version string
  skip_comment_lines(file);
  file.getline(buffer,buffer_size);
  // scaling  wxmin  wymin  wxmax  wymax
  skip_comment_lines(file);
  file.getline(buffer,buffer_size);
  // node label font and size
  skip_comment_lines(file);
  file.getline(buffer,buffer_size);
  // edge label font and size
  skip_comment_lines(file);
  file.getline(buffer,buffer_size);
  // node index format
  skip_comment_lines(file);
  file.getline(buffer,buffer_size);
  // edge index format
  skip_comment_lines(file);
  file.getline(buffer,buffer_size);
  // multi-edge distance
  skip_comment_lines(file);
  file.getline(buffer,buffer_size);

  // start reading in points
  recon.RemoveAll();

  // node information
  for (int j = 0; j < nump; j++) {
    skip_comment_lines(file);

    float x, y, shape, bclr, bwidth, r1, r2, clr, ltype, lclr, lpos;

    if (file.eof()) {
      cerr << "Premature end of file. Read " << recon.NumP()
	   << " points." << endl;
      return(true);
    };

    file >> x >> y >> shape >> bclr >> bwidth >> r1 >> r2 >> clr >> ltype
	 >> lclr >> lpos;

    // read to end of line (ignore string)
    file.getline(buffer,buffer_size);

    if (recon.Contains(x, y)) {
      cerr << "Warning: Ignoring duplicate points ( "
	   << x << "," << y << ") in input file." << endl;
    }
    else {
      recon.Add(x, y);
    };

  };

  return(true);
}

void load_fileCB(char * file_name)
{
  if (load_file(file_name)) {
    load_file_dialog.Popdown();
    center_viewwin(win.Width(), win.Height());
    redraw();
  }
}

void load_LEDA_fileCB(char * file_name)
{
  if (load_LEDA_file(file_name)) {
    load_LEDA_file_dialog.Popdown();
    center_viewwin(win.Width(), win.Height());
    redraw();
  }
}

void save_fileCB(char * file_name)
{
  FILE * file = fopen(file_name, "w");

  if (file == NULL) {
    cerr << "Unable to write to file " << file_name << endl;
    return;
  };

  fprintf(file, "%d 2 0 0\n", recon.NumP());

  for (int ip = 0; ip < recon.NumP(); ip++)
    fprintf(file, "%d %f %f\n", ip, recon.X(ip), recon.Y(ip));

  fclose(file);

  save_file_dialog.Popdown();
}

void save_xfigCB(char * file_name)
{
  int point_radius = 35;
  REAL scale = xfig_data.scale;
  float xmargin = xfig_data.xmargin;
  float ymargin = xfig_data.ymargin;

  ofstream file(file_name, ios::out);

  if (!file) {
    cerr << "Unable to write to file " << file_name << endl;
    return;
  };

  file << "#FIG 3.2" << endl;
  file << "#GATHAN OUTPUT" << endl;
  file << "Portrait" << endl;
  file << "Center" << endl;
  file << "Inches" << endl;
  file << "Letter " << endl;
  file << "100.00" << endl;             // magnification
  file << "Single" << endl;             // single page
  file << "-2" << endl;                 // transparent color.  -2 = none.
  file << "1200  2" << endl;            // resolution (1200). 
                                        // 2 = Upper/right coord. system

  if (recon.NumP() == 0) {
    file.close();
    save_xfig_dialog.Popdown();
    return;
  };

  xfig_data.min_x = viewwin_x;
  xfig_data.min_y = viewwin_y;
  xfig_data.max_x = (int) (viewwin_x+win.Width()/coordscale);
  xfig_data.max_y = (int) (viewwin_y+win.Height()/coordscale);
  xfig_data.viewscale = coordscale;

  for (int ip = 0; ip < recon.NumP(); ip++) {

    float x = recon.X(ip);
    float y = recon.Y(ip);

    if (xfig_data.Contains(x, y)) {

      int xf = (int) xfig_data.FigXCoord(x);
      int yf = (int) xfig_data.FigYCoord(y);

      file << "1 3 0 1 0 0 100 0 20 0.000 1 0.000 ";
      file << xf << " " << yf << " ";
      file << point_radius << " " << point_radius << " ";
      file << xf << " " << yf << " ";
      file << xf + point_radius << " " << yf;
      file << endl;
    };
  };

  xfig_data.file = &file;

  if (recon.NumP() > 2) {

    if (XmToggleButtonGetState(display_voronoi_toggle)) {
      recon.BuildVor();
      xfig_data.line_style = XFIG_DATA::DASHED;
      xfig_data.thickness = 1;
      draw_voronoi(output_xfig_line, recon.vor);
    };

    if (XmToggleButtonGetState(display_pole_dir_toggle)) {
      recon.ComputePoleDir();
      xfig_data.line_style = XFIG_DATA::SOLID;
      xfig_data.thickness = 1;
      draw_pole_dirs(output_xfig_line, recon.CoordArray(), recon.pole_dir);
    };

    xfig_data.line_style = XFIG_DATA::SOLID;
    xfig_data.thickness = 2;
    draw_recon_edges(output_xfig_line);
    xfig_data.thickness = 1;
  };

  file.close();
  save_xfig_dialog.Popdown();
}

void output_xfig_line(const REAL x0, const REAL y0,
		      const REAL x1, const REAL y1)
// output xfig specification of a line segment
// uses global parameter xfig_data for xfig specification
// (x0, y0), (x1, y1) = edge endpoints
{
  REAL x[2], y[2];
  REAL clip_x[2], clip_y[2];

  x[0] = x0;
  y[0] = y0;
  x[1] = x1;
  y[1] = y1;

  if (!clip_line(x, y,
		 xfig_data.min_x, xfig_data.min_y,
		 xfig_data.max_x, xfig_data.max_y,
		 clip_x, clip_y))
    return;

  REAL xf0 = xfig_data.FigXCoord(clip_x[0]);
  REAL yf0 = xfig_data.FigYCoord(clip_y[0]);
  REAL xf1 = xfig_data.FigXCoord(clip_x[1]);
  REAL yf1 = xfig_data.FigYCoord(clip_y[1]);

  ofstream * outfile = xfig_data.file;

  *outfile << "2 1 " << xfig_data.line_style << " " << xfig_data.thickness
	   << " 0 7 100 0 -1 4.0 0 0 -1 0 0 2" << endl;
  *outfile << "   " << (int) xf0 << " " << (int) yf0 << " ";
  *outfile << (int) xf1 << " " << (int) yf1 << endl;
}

void set_displayCB()
{
  redraw();
  display_dialog.Popdown();
}

void add_polylineCB()
{
  if (!XmToggleButtonGetState(display_curve_toggle)) {
    // turn on curve display
    XtVaSetValues(display_curve_toggle, XmNset, true, NULL);
    if (curve_poly.size() > 0)
      redraw();
  };

  flag_polyline_incomplete = false;

  choose_edit_polyline_mode();
  add_polyline_dialog.Popup();
}

void add_starCB()
{
  int num_arms;
  XtVaGetValues(star_arms_widget, XmNvalue, &num_arms, NULL);
  if (num_arms < 3) {
    cerr << "Number of star arms must be at least 3." << endl;
    win.Bell();
    return;
  };

  int iradii;
  XtVaGetValues(star_radii_widget, XmNvalue, &iradii, NULL);
  float radii_ratio = iradii;

  float cx = viewwin_x + win.Width()/2;
  float cy = viewwin_y + win.Height()/2;

  add_star(num_arms, radii_ratio, cx, cy);

  add_star_dialog.Popdown();
  XtSetSensitive(snap_toggle, true);
  XtSetSensitive(remove_polyline_widget, true);

  redraw();
}

void add_star(const int num_arms, const float radii_ratio,
	      const float cx, const float cy)
{
  assert(num_arms > 2);

  // start a closed polyline
  POLYLINE new_poly(true);
  curve_poly.push_back(new_poly);

  float star_inner_radius = star_outer_radius / radii_ratio;
  float star_angle = 2*M_PI/num_arms;
  float star_half_angle = star_angle/2.0;

  for (int iarm = 0; iarm < num_arms; iarm++) {
    int x = int(star_inner_radius*cos(iarm*star_angle) + cx);
    int y = int(star_inner_radius*sin(iarm*star_angle) + cy);
    curve_poly.back().Add(x,y);
    x = int(star_outer_radius*cos(iarm*star_angle+star_half_angle) + cx);
    y = int(star_outer_radius*sin(iarm*star_angle+star_half_angle) + cy);
    curve_poly.back().Add(x,y);
  };

  flag_polyline_incomplete = false;
}


void remove_polylineCB()
{
  add_polyline_dialog.Popdown();
  choose_remove_polyline_mode();
};

void normalize(REAL & vx, REAL & vy)
// normalize vectors vx, vy
// Precondition: vx != 0 or vy != 0
{
  REAL norm = sqrt(vx*vx + vy*vy);
  vx = vx/norm;
  vy = vy/norm;
}

bool clip_ray(const REAL x, const REAL y, const REAL dx, const REAL dy,
	      const int min_x, const int min_y, 
	      const int max_x, const int max_y,
	      REAL & x0, REAL & y0, REAL & x1, REAL & y1)
// clip ray from (x,y) in direction (dx,dy) to rectangle
// (dx,dy) = directions.  must be normalized to 1 (i.e. dx*dx + dy*dy == 1)
// min_x, min_y, max_x, max_y = min/max rectangle coord.
{

  // initialize
  x0 = x1 = x;
  y0 = y1 = y;

  if (x0 < min_x) {
    if (dx > 0) {
      x0 = min_x;
      y0 = y + dy*(min_x - x)/dx;
    }
    else
      return(false);
  };

  if (y0 < min_y) {
    if (dy > 0) {
      x0 = x + dx*(min_y - y)/dy;
      y0 = min_y;
    }
    else
      return(false);
  };

  if (x0 > max_x) {
    if (dx < 0) {
      x0 = max_x;
      y0 = y + dy*(max_x - x)/dx;
    }
    else
      return(false);
  };

  if (y0 > max_y) {
    if (dy < 0) {
      x0 = x + dx*(max_y - y)/dy;
      y0 = max_y;
    }
    else
      return(false);
  };


  float t = numeric_limits<float>::max();

  if (dx < 0) {
    t = (min_x-x)/dx;
    x1 = min_x;
    y1 = y + t*dy;
  }
  else if (dx > 0 ) {
    t = (max_x - x)/dx;
    x1 = max_x;
    y1 = y + t*dy;
  };

  if (dy < 0 && (min_y-y)/dy < t) {
    t = (min_y-y)/dy;
    x1 = x + t*dx;
    y1 = min_y;
  }
  else if (dy > 0 && (max_y - y)/dy < t) {
    t = (max_y - y)/dy;
    x1 = x + t*dx;
    y1 = max_y;
  };
}

bool clip_line(const REAL x[2], const REAL y[2],
	       const int min_x, const int min_y, 
	       const int max_x, const int max_y,
	       REAL new_x[2], REAL new_y[2])
// clip line segment (x[0],y[0]),(x[1],y[1])
// min_x, min_y, max_x, max_y = min/max rectangle coord.
{

  // initialize
  for (int i = 0; i < 2; i++) {
    new_x[i] = x[i];
    new_y[i] = y[i];
  };

  float dx = x[1] - x[0];
  float dy = y[1] - y[0];

  if ((dx == 0) && (x[0] < min_x || x[0] > max_x)) return(false);
  if ((dy == 0) && (y[0] < min_y || y[0] > max_y)) return(false);

  float u0 = 0;
  float u1 = 1;
  if (dx > 0) {
    float t0 = (min_x - x[0])/dx;
    float t1 = (max_x - x[0])/dx;
    if (u0 < t0) u0 = t0;
    if (u1 > t1) u1 = t1;
  }
  else if (dx < 0) {
    float t0 = (min_x - x[0])/dx;
    float t1 = (max_x - x[0])/dx;
    if (u0 < t1) u0 = t1;
    if (u1 > t0) u1 = t0;
  };

  if (dy > 0) {
    float t0 = (min_y - y[0])/dy;
    float t1 = (max_y - y[0])/dy;
    if (u0 < t0) u0 = t0;
    if (u1 > t1) u1 = t1;
  }
  else if (dy < 0) {
    float t0 = (min_y - y[0])/dy;
    float t1 = (max_y - y[0])/dy;
    if (u0 < t1) u0 = t1;
    if (u1 > t0) u1 = t0;
  };

  if (u0 <= u1) {
    new_x[0] = x[0] + u0 * dx;
    new_y[0] = y[0] + u0 * dy;
    new_x[1] = x[0] + u1 * dx;
    new_y[1] = y[0] + u1 * dy;

    return(true);
  }
  else
    return(false);
}


void draw_voronoi(DRAW_FUNC draw_func, const struct triangulateio & vor_out)
// draw the voronoi diagram
{
  if (XmToggleButtonGetState(display_color_toggle))
    glColor3f(VOR_COLOR[0], VOR_COLOR[1], VOR_COLOR[2]);

  if (XmToggleButtonGetState(display_stipple_toggle)) {
    glLineStipple(4, 0xAAAA);
    glEnable(GL_LINE_STIPPLE);
  };

  int min_x = viewwin_x;
  int min_y = viewwin_y;
  int max_x = (int) (viewwin_x + win.Width()/coordscale);
  int max_y = (int) (viewwin_y + win.Height()/coordscale);

  for (int i = 0; i < vor_out.numberofedges; i++) {
    if (vor_out.edgelist[2*i] >= 0 && vor_out.edgelist[2*i+1] >= 0) {

      draw_edge(draw_func, vor_out.pointlist, vor_out.edgelist, i, 0);
    }
    else {
      REAL x[2], y[2];
      REAL clip_x[2], clip_y[2];

      // voronoi edge is an unbounded ray
      int ip0 = vor_out.edgelist[2*i];
      x[0] = vor_out.pointlist[2*ip0];
      y[0] = vor_out.pointlist[2*ip0+1];
      REAL dx = vor_out.normlist[2*i];
      REAL dy = vor_out.normlist[2*i+1];

      assert (dx != 0 || dy != 0);

      normalize(dx, dy);

      if (clip_ray(x[0], y[0], dx, dy, min_x, min_y, max_x, max_y, 
		   clip_x[0], clip_y[0], clip_x[1], clip_y[1]))
	draw_func(clip_x[0], clip_y[0], clip_x[1], clip_y[1]);
    };
  };

  glDisable(GL_LINE_STIPPLE);
}

void draw_deltri(DRAW_FUNC draw_func, const REAL * pointlist,
		 const struct triangulateio & deltri)
// draw the Delaunay triangulation
{
  if (XmToggleButtonGetState(display_color_toggle))
    glColor3f(DEL_TRI_COLOR[0], DEL_TRI_COLOR[1], DEL_TRI_COLOR[2]);

  if (XmToggleButtonGetState(display_stipple_toggle)) {
    glLineStipple(4, 0xAAAA);
    glEnable(GL_LINE_STIPPLE);
  };

  for (int j = 0; j < deltri.numberofedges; j++)
    draw_edge(draw_func, pointlist, deltri.edgelist, j, 0);

  glDisable(GL_LINE_STIPPLE);
}

void draw_pole_dirs(DRAW_FUNC draw_func,
		    const COORD_ARRAY & p, const REAL * pole_dir)
// draw normals to sample points
{
  assert(p.size()%2 == 0);

  if (XmToggleButtonGetState(display_color_toggle))
    glColor3f(POLE_COLOR[0], POLE_COLOR[1], POLE_COLOR[2]);

  for (int i = 0; i < p.size()/2; i++) {

    float pdx = pole_dir[2*i];
    float pdy = pole_dir[2*i+1];

    REAL x0 = p[2*i];
    REAL y0 = p[2*i+1];
    REAL x1 = x0 + (display_pole_dir_length/coordscale)*pdx;
    REAL y1 = y0 + (display_pole_dir_length/coordscale)*pdy;

    // draw the normal vector
    draw_func(x0, y0, x1, y1);
  }
}

void draw_recon_edges(DRAW_FUNC draw_func)
// draw edges of all reconfigurations & Gabriel graph
{

  if (recon.NumP() > 2) {

    // compute offsets for drawing the different reconstructions
    int num_parallel_edges = 0;
    int base_offset = 0;

    for (int i = 0; i < NUM_RECON_ALG; i++) 
      if (recon.recon_alg[i]->ToggleState())
	num_parallel_edges++;

    if (num_parallel_edges > 2)
      base_offset = -3;

    int current_offset = base_offset;

    for (int i = 0; i < NUM_RECON_ALG; i++)
      if (recon.recon_alg[i]->ToggleState()) {
	recon.recon_alg[i]->Recon();
	draw_edge_list(draw_func, recon.p, recon.recon_alg[i]->EdgeList(), 
		       recon.recon_alg[i]->color, current_offset);
	current_offset += 3;
      };
  };
}


void draw_edge_list(DRAW_FUNC draw_func, 
		    const COORD_ARRAY & pcoord, const EDGE_LIST & elist, 
		    const float color[3], const int offset)
// draw list of edges
{
  glColor3f(color[0], color[1], color[2]);
  for (int j = 0; j < elist.NumE(); j++) {
    draw_edge(draw_func, &pcoord[0], 
	      elist.EndP(j, 0), elist.EndP(j, 1), offset);
  };
}

void draw_edge(DRAW_FUNC draw_func, const REAL * pointlist, 
	       const int ip0, const int ip1, const int offset)
// draw an edge with the given offset
// pointlist = list of point coordinates.
//   Point i has coordinates (pointlist[2*i], pointlist[2*i+1]).
// ip0 = index of first endpoint
// ip1 = index of second endpoint
// offset = drawing offset. 
//   edge is translated by offset in either x or y direction.
{
  REAL dx = pointlist[2*ip0] - pointlist[2*ip1];
  REAL dy = pointlist[2*ip0+1] - pointlist[2*ip1+1];

  // take absolute value of dx and dy
  if (dx < 0) dx = -dx;
  if (dy < 0) dy = -dy;

  float x_offset = 0.0;
  float y_offset = 0.0;

  if (dy/dx >= 1)
    x_offset = offset;
  else
    y_offset = offset;

  draw_func(pointlist[2*ip0] + x_offset, pointlist[2*ip0+1] + y_offset,
	    pointlist[2*ip1] + x_offset, pointlist[2*ip1+1] + y_offset);
}

void draw_edge(DRAW_FUNC draw_func,
	       const REAL * pointlist, const int * edgelist,
	       const int ie, const int offset)
// draw an edge with the given offset
// pointlist = list of point coordinates.
//   Point i has coordinates (pointlist[2*i], pointlist[2*i+1]).
// pointlist[2*i] = x coordinate of point i
// pointlist[2*i+1] = y coordinate of point i
// edgelist = list of edge endpoints.
//   Edge j has endpoints (edgelist[2*j], edgelist[2*j+1]).
// ie = edge index
// offset = drawing offset. 
//   edge is translated by offset in either x or y direction.
{
  int ip0 = edgelist[2*ie];
  int ip1 = edgelist[2*ie+1];

  draw_edge(draw_func, pointlist, ip0, ip1, offset);
}

void draw_point_labels(const REAL * pointlist, const int num_points)
{
  ostringstream label;

  if (num_points == 0) return;

  assert(pointlist != NULL);

  int xoffset = 2;
  int yoffset = 2;

  glListBase(font_base);

  for (int ip = 0; ip < num_points; ip++) {
    label.seekp(ios::beg);
    label << ip << ends;

    glRasterPos2f(pointlist[2*ip]+xoffset, pointlist[2*ip+1]+yoffset);
    glCallLists(label.str().length(), GL_UNSIGNED_BYTE, label.str().c_str());
  };
}

void draw_edge_labels(const REAL * pointlist, 
		      const int * edgelist, const int num_edges)
{
  ostringstream label;

  if (num_edges == 0) return;

  assert(pointlist != NULL);

  int xoffset = 2;
  int yoffset = 2;

  if (XmToggleButtonGetState(display_color_toggle))
    glColor3f(DEL_TRI_COLOR[0], DEL_TRI_COLOR[1], DEL_TRI_COLOR[2]);

  glListBase(font_base);

  for (int ie = 0; ie < num_edges; ie++) {
    label.seekp(ios::beg);
    label << ie << ends;

    int ip0 = edgelist[2*ie];
    int ip1 = edgelist[2*ie+1];

    REAL x = (pointlist[2*ip0] + pointlist[2*ip1])/2.0;
    REAL y = (pointlist[2*ip0+1] + pointlist[2*ip1+1])/2.0;

    glRasterPos2f(x+xoffset, y+yoffset);
    glCallLists(label.str().size(), GL_UNSIGNED_BYTE, label.str().c_str());
  };
}

void gl_draw_line(const REAL x0, const REAL y0,
		  const REAL x1, const REAL y1)
{
  glBegin(GL_LINES);
  glVertex2f(x0, y0);
  glVertex2f(x1, y1);
  glEnd();
}

void draw_curve_poly(const POLYLINE_ARRAY & poly_array)
{
  if (XmToggleButtonGetState(display_color_toggle))
    glColor3f(CURVE_COLOR[0], CURVE_COLOR[1], CURVE_COLOR[2]);

  for (int ip = 0; ip < poly_array.size(); ip++) {

    if (poly_array[ip].NumV() > 1) {

      glBegin(GL_LINE_STRIP);

      for (int iv = 0; iv < poly_array[ip].NumV(); iv++)
	glVertex2f(poly_array[ip].X(iv), poly_array[ip].Y(iv));

      if (poly_array[ip].Closed())
	glVertex2f(poly_array[ip].X(0), poly_array[ip].Y(0));

      glEnd();
    };
  }

  if (flag_polyline_incomplete &&  poly_array.size() > 0) {

    glBegin(GL_POINTS);

    // draw points in incomplete polygonal curve
    for (int iv = 0; iv < poly_array.back().NumV(); iv++)
      glVertex2f(poly_array.back().X(iv), poly_array.back().Y(iv));

    glEnd();
  }
}

void toggle_display(Widget w)
// toggle display causes redraw
{
  redraw();
}

void apply_gathan1_parameters()
// apply gathan1 parameters
{
  int imax;
  XtVaGetValues(max_pv_angle_widget, XmNvalue, 
		&imax, NULL);
  max_pv_angle = imax;
  
  int imin;
  XtVaGetValues(min_vd_ratio_widget, XmNvalue, 
		&imin, NULL);
  min_vd_ratio = imin/10.0;

  // should really only invalidate gathan1, but...
  recon.InvalidateAll();
  redraw();
}

void apply_gathanG_parameters()
// apply gathanG parameters
{
  int imin;
  XtVaGetValues(gathanG_min_corner_angle_widget, XmNvalue, 
		&imin, NULL);
  gathanG_min_corner_angle = imin;

  XtVaGetValues(gathanG_max_iter_widget, XmNvalue, 
		&gathanG_max_iter, NULL);
  
  // should really only invalidate gathanG, but...
  recon.InvalidateAll();
  redraw();
}

void apply_cc_parameters()
// apply conservative crust parameters
{
  int ival;
  XtVaGetValues(cc_parameter_widget, XmNvalue, &ival, NULL);
  cc_parameter = ((float) ival) / 10.0;

  if (cc_parameter < 0.1)
    cc_parameter = 0.1;
  
  // should really only invalidate conservative_crust, but...
  recon.InvalidateAll();
  redraw();
}

void gathanG_more_parametersCB()
// manage/unmanage more gathanG parameters
{
  if (XmToggleButtonGetState(gathanG_more_parameters_toggle)) {
    XtSetSensitive(gathanG_parameters_manager, true);
  }
  else {
    XtSetSensitive(gathanG_parameters_manager, false);
  };
}


void gathan_viewer_free_points_edges(struct triangulateio & t)
// free (and clear) points and edges in triangulatio structure t
// Note: This routine frees holelist and regionlist.
//   triangle sometimes copies holelist and regionlist pointers 
//   from input to output.  Be sure you don't free these pointers twice.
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

//************** Edit Modes ****************************

void choose_edit_points_mode()
// choose edit sample points mode
{
  win.SetButtonPressCB(0, add_point);
  win.SetButtonPressCB(1, remove_point);
  win.SetButtonPressCB(2, no_actionCB);
  win.SetButtonReleaseCB(0, no_actionCB);
  win.SetButtonReleaseCB(1, no_actionCB);
  win.SetButtonReleaseCB(2, no_actionCB);
}

void choose_edit_polyline_mode()
{
  win.SetButtonPressCB(0, add_poly_vertex); 
  win.SetButtonPressCB(1, add_last_poly_vertex); 
  win.SetButtonPressCB(2, no_actionCB);
  win.SetButtonReleaseCB(0, no_actionCB);
  win.SetButtonReleaseCB(1, no_actionCB);
  win.SetButtonReleaseCB(2, no_actionCB);
}

void choose_remove_polyline_mode()
{
  win.SetButtonPressCB(0, remove_polyline); 
  win.SetButtonPressCB(1, remove_polyline); 
  win.SetButtonPressCB(2, no_actionCB);
  win.SetButtonReleaseCB(0, no_actionCB);
  win.SetButtonReleaseCB(1, no_actionCB);
  win.SetButtonReleaseCB(2, no_actionCB);
}

//****************** Button Press callbacks *********************

void no_actionCB(int x, int y)
// no action
{}

void add_point(int view_x, int view_y)
{
  REAL new_x, new_y;
  float sq_snap_dist = snap_dist*snap_dist;

  // convert to world space coordinates;
  REAL x = (view_x/coordscale) + viewwin_x;
  REAL y = (view_y/coordscale) + viewwin_y;

  if (XmToggleButtonGetState(snap_toggle)) {
    if (curve_poly.size() == 0) {
      win.Bell();
      cout << "Can't snap points to non-existent curve." << endl;
      return;
    };

    int ip = 0;
    float sq_dist = sq_snap_dist + 1;
    REAL xclose, yclose;
    while (ip < curve_poly.size() && sq_dist > sq_snap_dist) {
      curve_poly[ip].Closest(x, y, xclose, yclose, sq_dist);
      ip++;
    };

    if (sq_dist > sq_snap_dist) {
      win.Bell();
      return;
    };

    new_x = xclose;
    new_y = yclose;
  }
  else {
    new_x = x;
    new_y = y;
  };

  if (recon.Contains(new_x, new_y)) {
    win.Bell();
    cout << "Point (" << new_x << "," << new_y 
	 << ") already exists." << endl;
  }
  else {
    recon.Add(new_x, new_y);
    redraw();
  };
}

void remove_point(int view_x, int view_y)
{
  // convert to world space coordinates;
  REAL x = (view_x/coordscale) + viewwin_x;
  REAL y = (view_y/coordscale) + viewwin_y;

  if (recon.Remove(x,y,select_dist))
    redraw();
  else
    win.Bell();
}

void popdown_add_polylineCB(Widget w, XtPointer data, XtPointer callData)
// popdown add polyline dialog
// remove last polyline if it contains zero or one vertices
// change to edit points mode
{
  if (curve_poly.size() > 0) {
    if (curve_poly.back().NumV() < 2) {
      curve_poly.pop_back();
    };
  };

  if (curve_poly.size() > 0) {
    XtSetSensitive(snap_toggle, true);
    XtSetSensitive(remove_polyline_widget, true);
  };

  flag_polyline_incomplete = false;
  choose_edit_points_mode();

  redraw();
}

void add_poly_vertex(int view_x, int view_y)
{
  // convert to world space coordinates;
  int x = int((view_x/coordscale) + viewwin_x);
  int y = int((view_y/coordscale) + viewwin_y);

  if (curve_poly.size() == 0 || flag_polyline_incomplete == false) {
    // start another polyline
    POLYLINE new_poly(false);
    curve_poly.push_back(new_poly);
  };

  flag_polyline_incomplete = true;
  curve_poly.back().Add(x, y);

  glColor3f(CURVE_COLOR[0], CURVE_COLOR[1], CURVE_COLOR[2]);

  glBegin(GL_POINTS);
  glVertex2f(x, y);
  glEnd();

  if (curve_poly.back().NumV() > 1) {
    int numv = curve_poly.back().NumV();

    glBegin(GL_LINES);
    glVertex2f(x,y);
    glVertex2f(curve_poly.back().X(numv-2), curve_poly.back().Y(numv-2));
    glEnd();
  };

  glFlush();
}

void add_last_poly_vertex(int view_x, int view_y)
{
  // convert to world space coordinates;
  int x = int((view_x/coordscale) + viewwin_x);
  int y = int((view_y/coordscale) + viewwin_y);

  if (curve_poly.size() == 0 || flag_polyline_incomplete == false) {
    // single vertex. do not add.
    win.Bell();
    return;
  };

  flag_polyline_incomplete = false;

  // add last vertex to polygonal curve
  curve_poly.back().Add(x, y);

  if (curve_poly.size() > 0) {
    XtSetSensitive(snap_toggle, true);
    XtSetSensitive(remove_polyline_widget, true);
  };

  redraw();
}

void remove_polyline(int view_x, int view_y)
{
  // convert to world space coordinates;
  REAL x = (view_x/coordscale) + viewwin_x;
  REAL y = (view_y/coordscale) + viewwin_y;

  REAL xclose, yclose;
  float sq_select_dist = select_dist * select_dist;
  float sq_dist;

  for (int ip = 0; ip < curve_poly.size(); ip++) {
    curve_poly[ip].Closest(x, y, xclose, yclose, sq_dist);
    if (sq_dist <= sq_select_dist) {
      curve_poly.erase(curve_poly.begin() + ip);
      redraw();

      // if all polylines are deleted, then
      // should set the snap widget to false and desensitize it here
      if (curve_poly.size() == 0) {
	XtVaSetValues(snap_toggle, XmNset, false, NULL);
	XtSetSensitive(snap_toggle, false);
	XtSetSensitive(remove_polyline_widget, false);
      };

      win.SetButtonPressCB(0, add_point); 
      win.SetButtonPressCB(1, remove_point); 

      return;
    };
  };

  // no polyline within select_dist found
  win.Bell();
}

//************** RECON_ALG *****************************

RECON_ALG::RECON_ALG(const RECON_FUNCTION_PTR recon_function,
		     char * recon_toggle_label,
		     COORD_ARRAY & p)
// constructor
{
  ReconFunc = recon_function;
  toggle_label = recon_toggle_label;
  toggle_button = NULL;
  p_ptr = &p;
  for (int i = 0; i < 3; i++)
    color[i] = 0.0;
}

void RECON_ALG::Recon()
// if current elist is invalid, then apply reconstruction algorithm 
//   to reconstruct curve
{
  assert(p_ptr != NULL);

  if (elist_valid)
    return;

  int * edgelist = NULL;
  int nume = 0;
  int nump = p_ptr->size()/2;

  ReconFunc(&((*p_ptr)[0]), nump, edgelist, nume);

  elist.Set(edgelist, nume);

  elist_valid = true;
}

void RECON_ALG::AddToggle(MOTIF_MENU & menu)
// add toggle button to menu
{
  assert(toggle_button == NULL);
  toggle_button = menu.AddToggle(toggle_label, toggle_display);
}

void RECON_ALG::AddToggle(MOTIF_MENU & menu, const bool state)
// add toggle button to menu
{
  assert(toggle_button == NULL);
  toggle_button = menu.AddToggle(toggle_label, toggle_display, state);
}

void RECON_ALG::SetP(COORD_ARRAY & p)
// set pointer to coord_array p
{
  assert(p_ptr == NULL);
  p_ptr = &p;
}

bool RECON_ALG::ToggleState() const
// return state of toggle widget
{
  assert(toggle_button != NULL);
  if (XmToggleButtonGetState(toggle_button))
    return(true);
  else
    return(false);
}

void RECON_ALG::SetEdgeColor(const float recon_edge_color[3])
// set reconstruction edge color
{
  for (int i = 0; i < 3; i++)
    color[i] = recon_edge_color[i];
}

//************** RECON_FUNCTION's ***************************

void gathan1_recon_func(const REAL * pointcoord, const int num_points, 
			int * & edgelist, int & num_edges)
{
  gathan1(pointcoord, num_points, max_pv_angle, min_vd_ratio,
	  edgelist, num_edges);
}

void gathanG_recon_func(const REAL * pointcoord, const int num_points, 
			int * & edgelist, int & num_edges)
{
  gathanG(pointcoord, num_points, gathanG_min_corner_angle, gathanG_max_iter,
	  edgelist, num_edges);
}

void conservative_crust_recon_func
  (const REAL * pointcoord, const int num_points, 
   int * & edgelist, int & num_edges)
{
  conservative_crust2d(pointcoord, num_points, cc_parameter,
		       edgelist, num_edges);
}

//************** CURVE_RECON ***************************

CURVE_RECON::CURVE_RECON()
// constructor
{
  assert(p.size() == 0);

  pole_dir = NULL;

  vor = empty_triangulateio;
  deltri = empty_triangulateio;

  recon_alg[0] = new RECON_ALG(gathan1_recon_func, "Gathan1 (original)", p);
  recon_alg[0]->SetEdgeColor(GATHAN1_COLOR);
  recon_alg[1] = new RECON_ALG(gathanG_recon_func, "GathanG", p);
  recon_alg[1]->SetEdgeColor(GATHANG_COLOR);
  recon_alg[2] = new RECON_ALG(crust2d, "Crust", p);
  recon_alg[2]->SetEdgeColor(CRUST_COLOR);
  recon_alg[3] = new RECON_ALG(crust2d, "Nearest Neighbor Recon", p);
  recon_alg[3]->SetEdgeColor(NEAREST_NEIGHBOR_COLOR);
  recon_alg[4] = new RECON_ALG(conservative_crust_recon_func, 
			       "Conservative Crust", p);
  recon_alg[4]->SetEdgeColor(CONSERVATIVE_CRUST_COLOR);

  InvalidateAll();
}

void CURVE_RECON::InvalidateAll()
// set all _valid flags to false
{
  vor_valid = false;
  pole_dir_valid = false;

  for (int i = 0; i < NUM_RECON_ALG; i++)
    recon.recon_alg[i]->InvalidateEdgeList();
}

REAL CURVE_RECON::MinX() const
// return minimum x-coordinate
// Precondition: NumP() > 0
{
  assert(NumP() > 0);

  REAL min_x = X(0);

  for (int ip = 1; ip < NumP(); ip++)
    if (X(ip) < min_x)
      min_x = X(ip);

  return(min_x);
}

REAL CURVE_RECON::MinY() const
// return minimum y-coordinate
// Precondition: NumP() > 0
{
  assert(NumP() > 0);

  REAL min_y = Y(0);

  for (int ip = 1; ip < NumP(); ip++)
    if (Y(ip) < min_y)
      min_y = Y(ip);

  return(min_y);
}

REAL CURVE_RECON::MaxX() const
// return maximum x-coordinate
// Precondition: NumP() > 0
{
  assert(NumP() > 0);

  REAL max_x = X(0);

  for (int ip = 1; ip < NumP(); ip++)
    if (X(ip) > max_x)
      max_x = X(ip);

  return(max_x);
}

REAL CURVE_RECON::MaxY() const
// return maximum y-coordinate
// Precondition: NumP() > 0
{
  assert(NumP() > 0);

  REAL max_y = Y(0);

  for (int ip = 1; ip < NumP(); ip++)
    if (Y(ip) > max_y)
      max_y = Y(ip);

  return(max_y);
}

bool CURVE_RECON::Contains(const REAL x, const REAL y) const
  // return true if coordinate array p contains point (x,y)
{
  assert(p.size()%2 == 0);

  for (COORD_ARRAY::const_iterator piter = p.begin(); 
       piter != p.end(); piter += 2) {
    if (*piter == x && *(piter+1) == y)
      return(true);
  };

  return(false);
}

void CURVE_RECON::Add(const REAL x, const REAL y)
// add point (x,y) to array
// (does not check for duplicate points)
{
  p.push_back(x);
  p.push_back(y);

  InvalidateAll();
}

bool CURVE_RECON::Remove(const REAL x, const REAL y, const float distance)
// remove some point within given distance of (x,y) from array
// return true if point is found and removed
{
  assert(p.size()%2 == 0);

  float dist_squared = distance * distance;

  COORD_ARRAY::iterator p_remove = p.end();
  float p_dist_sq = numeric_limits<float>::max();

  for (COORD_ARRAY::iterator piter = p.begin(); 
       piter != p.end(); piter += 2) {

    float dx = x - *piter;
    float dy = y - *(piter+1);
    float new_dist_sq = dx*dx + dy*dy;
    if (new_dist_sq <= dist_squared && new_dist_sq < p_dist_sq) {
      p_remove = piter;
      p_dist_sq = new_dist_sq;
    };
  };

  if (p_remove != p.end()) {
    *p_remove = *(p.end()-2);
    *(p_remove+1) = *(p.end()-1);
    p.pop_back();
    p.pop_back();

    InvalidateAll();

    return(true);
  };

  return(false);
}

void CURVE_RECON::RemoveAll()
{
  InvalidateAll();

  p.erase(p.begin(), p.end());
}

void CURVE_RECON::BuildVor()
// build Voronoi diagram and Delaunay triangulation of sample points
{
  struct triangulateio points;

  if (vor_valid)
    return;

  if (NumP() < 3) {
    cout << "Program triangle will not build the Voronoi diagram of fewer than 3 points." << endl;
    return;
  };

  points = empty_triangulateio;
  gathan_viewer_free_points_edges(deltri);
  gathan_viewer_free_points_edges(vor);

  points.numberofpoints = NumP();
  points.numberofpointattributes = 0;
  points.pointlist = &(p[0]);

  assert(deltri.edgelist == NULL);
  assert(vor.pointlist == NULL && vor.normlist == NULL && 
	 vor.edgelist == NULL);
  triangulate("-Q -v -z -e -N -B -E", &points, &deltri, &vor);

  vor_valid = true;
}

void CURVE_RECON::ComputePoleDir()
// compute pole directions
{
  if (pole_dir_valid)
    return;

  // reallocate storage for pole directions
  if (pole_dir != NULL)
    delete [] pole_dir;

  pole_dir = new REAL[2*NumP()];

  BuildVor();

  compute_pole_dir2d(&(p[0]), NumP(), deltri, vor, pole_dir);

  pole_dir_valid = true;
}

//************** POLYLINE ***************************

void POLYLINE::Add(const int x, const int y)
// add a vertex to the end of the polyline
{
  c.push_back(x);
  c.push_back(y);
}

bool POLYLINE::Remove(const REAL x, const REAL y, const float distance)
// remove some vertex within given distance of (x,y) from polyline
// return true if point is found and removed
{
  assert(c.size()%2 == 0);

  float dist_squared = distance * distance;

  for (int iv = 0; iv < NumV(); iv++) {

    float dx = x - X(iv);
    float dy = y - Y(iv);

    if (dx*dx + dy*dy <= dist_squared) {
      c.erase(c.begin()+2*iv);
      c.erase(c.begin()+2*iv);
      return(true);
    };
  };

  return(false);
}

void POLYLINE::RemoveAll()
// remove all vertices from polyline
{
  c.erase(c.begin(), c.end());
}

void POLYLINE::Closest(const REAL x, const REAL y, 
		       REAL & xclose, REAL & yclose, float & sq_dist)
// return the point on the polyline which is closest to (x,y)
{
  assert(NumV() > 0);

  xclose = X(0);
  yclose = Y(0);
  sq_dist = (xclose-x)*(xclose-x) + (yclose-y)*(yclose-y);

  for (int iv = 0; iv < NumV(); iv++) {

    if (iv < NumV()-1 || Closed()) {

      float sq_dist2 = (X(iv) - x)*(X(iv)-x) + (Y(iv)-y)*(Y(iv)-y);
      if (sq_dist2 < sq_dist) {
	xclose = X(iv);
	yclose = Y(iv);
      };

      REAL dx = X((iv+1) % NumV()) - X(iv);
      REAL dy = Y((iv+1) % NumV()) - Y(iv);

      if (dx != 0 || dy != 0) {

	normalize(dx, dy);
	REAL c = Y(iv) * dx - X(iv) * dy;
	REAL d = x * dy - y * dx + c;

	float x2 = x - d*dy;
	float y2 = y + d*dx;

	if (d*d < sq_dist)
	  if (fabs(dx) > fabs(dy)) {
	    if (x2 >= min(X((iv+1)%NumV()), X(iv)) &&
		x2 <= max(X((iv+1)%NumV()), X(iv))) {
	      xclose = x2;
	      yclose = y2;
	      sq_dist = d*d;
	    }
	  }
	  else {
	    if (y2 >= min(Y(iv), Y((iv+1)%NumV())) &&
		y2 <= max(Y(iv), Y((iv+1)%NumV()))) {
	    xclose = x2;
	    yclose = y2;
	    sq_dist = d*d;
	    };
	  };
      };
    };
  };
}

//************** XFIG_DATA ***************************

bool XFIG_DATA::Contains(const REAL x, const REAL y)
// return true if (x,y) lies within (min_x, min_y), (max_x, max_y)
{
  if (min_x <= x && x <= max_x && min_y <= y && y <= max_y)
    return(true);
  else
    return(false);
}
