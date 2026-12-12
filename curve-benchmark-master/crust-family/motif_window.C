// motif window for displaying graphics (source code)
// $Id: motif_window.C,v 1.20 2005/11/07 18:01:01 wenger Exp $

#include "motif_window.h"

//**************************************
// MOTIF_WINDOW
//**************************************

String default_fallbackResources[] = 
{
  "*title: Motif Window"  ,
  "*glxarea*width: 500 ", 
  "*glxarea*height: 500 ",
  NULL
};

// Define the GL constants. Note on some terminal you can use the
// double buffer. We usually use the single buffer option because
// the double buffer does not work correctly.

static int double_buffer1[] = {
    GLX_DOUBLEBUFFER, GLX_RGBA, GLX_DEPTH_SIZE, 24,
    GLX_RED_SIZE, 8, GLX_GREEN_SIZE, 8, GLX_BLUE_SIZE, 8,
    None
};

static int double_buffer2[] = {
  GLX_DOUBLEBUFFER, GLX_RGBA, GLX_DEPTH_SIZE, 16,
  GLX_RED_SIZE, 2, GLX_GREEN_SIZE, 2, GLX_BLUE_SIZE, 2,
  None
};

static int double_buffer3[] = {
  GLX_DOUBLEBUFFER, GLX_RGBA, GLX_DEPTH_SIZE, 16,
  None
};

// single buffer
static int *single_buffer1 = &double_buffer1[1];
static int *single_buffer2 = &double_buffer2[1];
static int *single_buffer3 = &double_buffer3[1];

MOTIF_WINDOW::MOTIF_WINDOW(const char *title,
			   const int width, const int height)
// width, height = initial width/height of X-window
{
  doubleBuffer = GL_FALSE;

  Init_Win(title, width, height, default_fallbackResources);
  Init_Callbacks();
};

MOTIF_WINDOW::MOTIF_WINDOW(const char *title,
			   const int width, const int height,
			   String * fallbackResources)
// width, height = initial width/height of X-window
{
  doubleBuffer = GL_FALSE;

  Init_Win(title, width, height, fallbackResources);
  Init_Callbacks();
};

void MOTIF_WINDOW::Init_Win(const char *title,
			    const int width, const int height,
			    String * fallbackResources)
// initialize X-windows, Motif and OpenGL
// title = window title
// width, height = initial width/height of X-window
{
  int argc = 1;        // to avoid segmentation fault in XtVaAppInitialize
  char *argv[] = {""}; // to avoid segmentation fault in XtVaAppInitialize

  toplevel = XtVaAppInitialize(&app, "toplevel", NULL, 0, &argc, argv,
			       fallbackResources, 
			       XtNtitle, title,
			       NULL);
  if (toplevel == NULL)
    throw(ERROR("Unable to create top level widget for application.",
		"", 10));
  dpy = XtDisplay(toplevel);

  /* check that X server supports OpenGL */
  if (!glXQueryExtension(dpy, NULL, NULL))
    ErrorMsg("X Server has no OpenGL GLX extension.");

  /* find an OpenGL-capable RGB visual with depth buffer */
  
  vi = glXChooseVisual(dpy, DefaultScreen(dpy), single_buffer1);
  if (vi == NULL)       // try different settings for the RGB visual
    vi = glXChooseVisual(dpy, DefaultScreen(dpy), single_buffer2);
  if (vi == NULL)       // try yet another setting for the RGB visual
    vi = glXChooseVisual(dpy, DefaultScreen(dpy), single_buffer3);

  // If the program cannot open a suitable RGB visual let the user know. This
  // will usually happen if you are using a double buffer or possibly too
  // many bits for the colors...
  if (vi == NULL)
    ErrorMsg("Unable to open RGB visual.  Check buffer settings in glXChooseVisual.");
  doubleBuffer = GL_FALSE;

  /* create an OpenGL rendering context */
  cx = glXCreateContext(dpy, vi, /* no display list sharing */ None,
			/* favor direct */ GL_TRUE);
  if (cx == NULL)
    ErrorMsg("Could not create rendering context");

  mainw = XmCreateMainWindow(toplevel, "mainw", NULL, 0);
  XtManageChild(mainw);

  // create menubar but do not manage it until there are some menus
  menubar = XmCreateMenuBar(mainw, "menubar", NULL, 0);

  // create form for work area
  form = XtVaCreateManagedWidget("form", xmFormWidgetClass, mainw, NULL);

  // create framed drawing area for OpenGL rendering
  glxarea_frame = 
    XtVaCreateManagedWidget("glxarea_frame", xmFrameWidgetClass, form,
			    XmNleftAttachment, XmATTACH_FORM,
			    XmNbottomAttachment, XmATTACH_FORM,
			    XmNrightAttachment, XmATTACH_FORM,
			    XmNtopAttachment, XmATTACH_FORM,
			    NULL);

  // create OpenGL drawing area
  glxarea = XtVaCreateManagedWidget("glxarea", 
				    glwDrawingAreaWidgetClass, glxarea_frame, 
				    GLwNvisualInfo, vi, 
				    XtNwidth, width,
				    XtNheight, height,
				    NULL);

  // initially, no message area
  msgw = NULL;

  // set up main window layout
  XmMainWindowSetAreas(mainw, menubar, NULL, NULL, NULL, form);
}

void MOTIF_WINDOW::Init_Callbacks()
// add initial callbacks
{
  // set buttonpressCB[] and buttonreleaseCB[] to default
  for (int i = 0; i < NumButtons(); i++) {
    buttonpressCB[i] = MOTIF_WINDOW_Default_BpressCB;
    buttonreleaseCB[i] = MOTIF_WINDOW_Default_BreleaseCB;
  };

  // set keypressCB and keyreleaseCB to default
  keypressCB = MOTIF_WINDOW_Default_KpressCB;
  keyreleaseCB = MOTIF_WINDOW_Default_KreleaseCB;

  // set resizeCB to default
  resizeCB = MOTIF_WINDOW_Default_ResizeCB;

  AddCallback(XmNinputCallback, MOTIF_WINDOW_InputCB, this);
  AddCallback(XmNresizeCallback, MOTIF_WINDOW_ResizeCB_wrapper, this);
}

void MOTIF_WINDOW::Realize()
// realize (display) the window
{
  if (!XtIsRealized(toplevel))
    XtRealizeWidget(toplevel);

  // bind OpenGL rendering contex to the window
  if (!glXMakeCurrent(dpy, XtWindow(glxarea), cx))
    ErrorMsg("Unable to bind OpenGL rendering context to the window.");
}

void MOTIF_WINDOW::Loop()
{
  Realize();                 // realize window, if not already realized
  XtAppMainLoop(app);
}

void MOTIF_WINDOW::AddCallback(String callback_name, 
			       XtCallbackProc callback, XtPointer data)
// add callback to the graphics area
{
  XtAddCallback(glxarea, callback_name, callback, data);
}

void MOTIF_WINDOW::AddCallback(String callback_name, 
			       SIMPLE_FUNC_PTR callback)
// add callback to the graphics area
{
  XtAddCallback(glxarea, callback_name, (XtCallbackProc) callback, NULL);
}

Widget MOTIF_WINDOW::AddMenu(MOTIF_MENU & menu, char * menu_name)
// add a new menu to the menubar
// return cascade button
{
  if (menubar == NULL)
    ErrorMsg("Menubar widget is missing.");

  // create and manage a new menu pane
  menu.pane = XmCreatePulldownMenu(menubar, "menupane", NULL, 0);
  menu.button = XtVaCreateManagedWidget(menu_name,
					xmCascadeButtonWidgetClass, menubar,
					XmNsubMenuId, menu.pane,
					NULL);

  // ensure that menubar is managed
  XtManageChild(menubar);

  return(menu.button);
}

Widget MOTIF_WINDOW::AddMenu(MOTIF_RADIOBOX & radiobox, char * radiobox_name)
// add a new menu of type radiobox to the menubar
// return cascade button
{
  if (menubar == NULL)
    ErrorMsg("Menubar widget is missing.");

  // create and manage a new menu pane
  radiobox.widget = XmCreatePulldownMenu(menubar, "radioboxpane", NULL, 0);
  XtVaSetValues(radiobox.widget,
		XmNradioBehavior, True,
		XmNradioAlwaysOne, True,
		NULL);
  radiobox.button = 
    XtVaCreateManagedWidget(radiobox_name,
			    xmCascadeButtonWidgetClass, menubar,
			    XmNsubMenuId, radiobox.widget,
			    NULL);

  // ensure that menubar is managed
  XtManageChild(menubar);

  return(radiobox.button);
}

Widget MOTIF_WINDOW::AddTearOffMenu(MOTIF_MENU & menu, char * menu_name)
// add a new menu to the menubar
// return cascade button
{
  Widget button = AddMenu(menu, menu_name);
  XtVaSetValues(menu.pane, XmNtearOffModel, XmTEAR_OFF_ENABLED, NULL);
  return(button);
}

Widget MOTIF_WINDOW::AddTearOffMenu
  (MOTIF_RADIOBOX & radiobox, char * radiobox_name)
// add a new tear off menu of type radiobox to the menubar
// return cascade button
{
  Widget button = AddMenu(radiobox, radiobox_name);
  XtVaSetValues(radiobox.widget, XmNtearOffModel, XmTEAR_OFF_ENABLED, NULL);
  return(button);
}

Widget MOTIF_WINDOW::AddDialog(MOTIF_DIALOG & dialog, char * dialog_name,
			       WidgetClass control_area_class)
// add a dialog window
// return dialog shell
{
  if (dialog.shell != NULL || dialog.pane != NULL || 
      dialog.control_area != NULL || dialog.action_area != NULL)
    throw(MOTIF_WINDOW::ERROR("MOTIF_DIALOG is already defined.",
			      "Add dialog only once to MOTIF_WINDOW.",
			      20));

  dialog.shell = 
    XmCreateDialogShell(toplevel, dialog_name, NULL, 0);

  dialog.pane = 
    XtVaCreateWidget("dialog_pane", 
		     xmPanedWindowWidgetClass, dialog.shell,
		     XmNsashWidth, 1,
		     XmNsashHeight, 1,
		     NULL);

  dialog.InitControlArea(control_area_class);
  dialog.InitActionArea();

  // set dialog title
  XtVaSetValues(dialog.shell, XmNtitle, dialog_name, NULL);

  return(dialog.shell);
}

Widget MOTIF_WINDOW::AddDialog(MOTIF_FILE_DIALOG & dialog, char * dialog_name)
// add a file selection dialog window
// return dialog shell
{
  dialog.dialogw = 
    XmCreateFileSelectionDialog (toplevel, dialog_name, NULL, 0);

  // set dialog title
  XtVaSetValues(XtParent(dialog.dialogw), XmNtitle, dialog_name, NULL);

  return(dialog.Shell());
}

Widget MOTIF_WINDOW::AddMsg(const int num_rows)
// add an output message area
// num_lines = number of lines in output message area
// return text widget
{
  Widget scrolled_w = 
    XtVaCreateManagedWidget("scrolled_w", 
			    xmScrolledWindowWidgetClass, form,
			    XmNscrollingPolicy, XmAPPLICATION_DEFINED,
			    XmNvisualPolicy, XmVARIABLE,
			    XmNscrollBarDisplayPolicy, XmSTATIC,
			    XmNleftAttachment, XmATTACH_FORM,
			    XmNbottomAttachment, XmATTACH_FORM,
			    XmNrightAttachment, XmATTACH_FORM,
			    NULL);

  XtVaSetValues(glxarea_frame, 
		XmNbottomAttachment, XmATTACH_WIDGET,
		XmNbottomWidget, scrolled_w,
		NULL);

  msgw = XtVaCreateManagedWidget("messages", 
				 xmTextWidgetClass, scrolled_w,
				 XmNrows, num_rows,
				 XmNeditable, False,
				 XmNeditMode, XmMULTI_LINE_EDIT,
				 XmNwordWrap, True,
				 XmNcursorPositionVisible, False,
				 XmNscrollHorizontal, False,
				 XmNtraversalOn, False,
				 NULL);

  XtManageChild(msgw);

  msgw_position = 0;

  return(msgw);
}

void MOTIF_WINDOW::OutMsg(char * msg)
// output a message to the message window
{
  if (msgw == NULL) {
    WarningMsg("Text widget for output is missing.");
    return; };

  if (msgw_position != 0) {
    XmTextInsert(msgw, msgw_position, "\n");
    msgw_position++;
  };

  XmTextInsert(msgw, msgw_position, msg);
  msgw_position = msgw_position + strlen(msg);
  XmTextShowPosition(msgw, msgw_position);
}

void MOTIF_WINDOW::SetButtonPressCB(const int button_index,
				    void (*callback)(int, int))
// set button press callback
{
  buttonpressCB[button_index] = callback;
}

void MOTIF_WINDOW::SetButtonReleaseCB(const int button_index,
				    void (*callback)(int, int))
// set button release callback
{
  buttonreleaseCB[button_index] = callback;
}

void MOTIF_WINDOW::SetKeyPressCB(void (*callback)(KeySym key))
// set key press callback
{
  keypressCB = callback;
}

void MOTIF_WINDOW::SetKeyReleaseCB(void (*callback)(KeySym key))
// set key release callback
{
  keyreleaseCB = callback;
}

void MOTIF_WINDOW::SetResizeCB(void (*callback)(int, int))
// set resize callback
{
  resizeCB = callback;
}

void MOTIF_WINDOW::PressButton(int button_index, int x, int y)
// call button press callback
{
  if (button_index < 0 || button_index >= NumButtons()) {
    WarningMsg("MOTIF_WINDOW::ButtonPressCB: Illegal button index"); 
    return; }

  buttonpressCB[button_index](x, y);
}

void MOTIF_WINDOW::ReleaseButton(int button_index, int x, int y)
// call button release callback
{
  if (button_index < 0 || button_index >= NumButtons()) {
    WarningMsg("MOTIF_WINDOW::ButtonReleaseCB: Illegal button index"); 
    return; }

  buttonreleaseCB[button_index](x, y);
}

void MOTIF_WINDOW::PressKey(KeySym key)
// call key press callback
{ keypressCB(key); }

void MOTIF_WINDOW::ReleaseKey(KeySym key)
// call key release callback
{ keyreleaseCB(key); }

void MOTIF_WINDOW::Resize(int width, int height)
// call resize callback
{
  resizeCB(width, height);

  // recall glViewPort to ensure mapping from OpenGL to X-window is correct
  GLint viewport[4];
  glGetIntegerv(GL_VIEWPORT, viewport);
  glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);
}

int MOTIF_WINDOW::Width() const
{
  Dimension width;

  XtVaGetValues(glxarea, XmNwidth, &width, NULL);

  return (width);
}

int MOTIF_WINDOW::Height() const
{
  Dimension height;

  XtVaGetValues(glxarea, XmNheight, &height, NULL);

  return (height);
}

void MOTIF_WINDOW::GLwin2Obj(const int x_GLwin, const int y_GLwin,
			     double & x_obj, double & y_obj) const
// map GL window coordinates to object coordinates
{
  GLdouble modelMatrix[16];
  GLdouble projMatrix[16];
  GLint viewport[4];
  GLdouble z_obj;


  glGetDoublev(GL_MODELVIEW_MATRIX, modelMatrix);
  glGetDoublev(GL_PROJECTION_MATRIX, projMatrix);
  glGetIntegerv(GL_VIEWPORT, viewport);

  gluUnProject(x_GLwin, y_GLwin, 0, modelMatrix, projMatrix, viewport,
	       &x_obj, &y_obj, &z_obj);
}

void MOTIF_WINDOW::ErrorMsg(char *error_msg) const
// output error message & halt
{ 
  XtAppError(app, error_msg); 
}

void MOTIF_WINDOW::WarningMsg(char *error_msg) const
// output warning message
{ 
  XtAppWarning(app, error_msg); 
}

// destructor
MOTIF_WINDOW::~MOTIF_WINDOW()
// destroy window
{
  XtDestroyWidget(toplevel);
}

//**************************************
// MOTIF_MENU
//**************************************

Widget MOTIF_MENU::Add(char * btn_name, 
		       XtCallbackProc callback, XtPointer data)
// add push button and callback to menu
// return push button widget
{
  if (pane == NULL) 
    throw(MOTIF_WINDOW::ERROR("MOTIF_MENU widget is missing.",
			      "Add menu to window before adding buttons to menu.",
			      110));

  // Create a new menu push button
  Widget btn = XmCreatePushButton(pane, btn_name, NULL, 0);
  XtAddCallback(btn, XmNactivateCallback, callback, data);
  XtManageChild(btn);

  return(btn);
}

Widget MOTIF_MENU::Add(char * btn_name, SIMPLE_FUNC_PTR callback)
// add push button and callback to menu
// return push button widget
{
  return(Add(btn_name, (XtCallbackProc) callback, NULL));
}

Widget MOTIF_MENU::AddToggle(char * btn_name, bool state)
// add toggle button to menu
// return toggle button widget
{
  if (pane == NULL) 
    throw(MOTIF_WINDOW::ERROR("MOTIF_MENU widget is missing.",
			      "Add menu to window before adding buttons to menu.",
			      120));

  // Create a new menu push button
  Widget btn = XtVaCreateManagedWidget(btn_name, xmToggleButtonWidgetClass,
				       pane, 
				       XmNvisibleWhenOff, True,
				       XmNset, state,
				       NULL);

  XtManageChild(btn);

  return(btn);
};

Widget MOTIF_MENU::AddToggle(char * btn_name, 
			     XtCallbackProc callback, XtPointer data,
			     bool state)
// add toggle button and callback to menu
// return toggle button widget
{
  Widget btn = AddToggle(btn_name, state);
  XtAddCallback(btn, XmNvalueChangedCallback, callback, data);
  return(btn);
}

Widget MOTIF_MENU::AddToggle(char * btn_name, WIDGET_FUNC_PTR callback,
			     bool state)
// add toggle button and callback to menu
// return toggle button widget
{
  return(AddToggle(btn_name, (XtCallbackProc) callback, NULL, state));
}

Widget MOTIF_MENU::AddToggle(char * btn_name, XtCallbackProc callback,
			     bool state)
// add push button and callback to menu
// return toggle button widget
{
  return(AddToggle(btn_name, callback, NULL, state));
}

Widget MOTIF_MENU::AddMenu(MOTIF_MENU & submenu, char * submenu_name)
// add a (cascading) menu to this menu
// return cascade button
{
  if (pane == NULL) 
    throw(MOTIF_WINDOW::ERROR("MOTIF_MENU widget is missing.",
			      "Add menu to window before adding submenu to menu.",
			      140));

  // create and manage a new menu pane
  submenu.pane = XmCreatePulldownMenu(pane, "menupane", NULL, 0);
  submenu.button = 
    XtVaCreateManagedWidget(submenu_name,
			    xmCascadeButtonWidgetClass, pane,
			    XmNsubMenuId, submenu.pane,
			    NULL);

  return(submenu.button);
}

Widget MOTIF_MENU::AddMenu(MOTIF_RADIOBOX & radiobox, char * radiobox_name)
// add a radio box as a (cascading) submenu of this menu
// return cascade button
{
  if (pane == NULL) 
    throw(MOTIF_WINDOW::ERROR("MOTIF_MENU widget is missing.",
			      "Add menu to window before adding submenu to menu.",
			      150));

  // create and manage a new menu pane
  radiobox.widget = XmCreatePulldownMenu(pane, "menupane", NULL, 0);
  XtVaSetValues(radiobox.widget,
		XmNradioBehavior, True,
		XmNradioAlwaysOne, True,
		NULL);
  radiobox.button = 
    XtVaCreateManagedWidget(radiobox_name,
			    xmCascadeButtonWidgetClass, pane,
			    XmNsubMenuId, radiobox.widget,
			    NULL);

  return(radiobox.button);
}

Widget MOTIF_MENU::AddTearOffMenu(MOTIF_MENU & submenu, char * submenu_name)
// add a (cascading) tear off submenu to this menu
// return cascade button
{
  Widget button = AddMenu(submenu, submenu_name);
  XtVaSetValues(submenu.pane, XmNtearOffModel, XmTEAR_OFF_ENABLED, NULL);
  return(button);
}

Widget MOTIF_MENU::AddTearOffMenu
  (MOTIF_RADIOBOX & radiobox, char * radiobox_name)
// add a tear off radio box as a (cascading) submenu of this menu
// return cascade button
{
  Widget button = AddMenu(radiobox, radiobox_name);
  XtVaSetValues(radiobox.widget, XmNtearOffModel, XmTEAR_OFF_ENABLED, NULL);
  return(button);
}

Widget MOTIF_MENU::Add(MOTIF_DIALOG & dialog, char * btn_name)
// add button to popup motif dialog
// return push button widget
{
  if (dialog.Shell() == NULL)
    throw(MOTIF_WINDOW::ERROR("MOTIF_DIALOG widget is missing.",
			      "Add dialog to window before adding dialog button to menu.",
			      160));

  return(Add(btn_name, MOTIF_DIALOG_PopupCB, &dialog));
}

Widget MOTIF_MENU::Add(MOTIF_FILE_DIALOG & dialog, char * btn_name)
// add button to popup motif dialog
// return push button widget
{
  if (dialog.Dialog() == NULL)
    throw(MOTIF_WINDOW::ERROR("MOTIF_FILE_DIALOG widget is missing.",
			      "Add dialog to window before adding dialog button to menu.",
			      170));

  return(Add(btn_name, MOTIF_FILE_DIALOG_PopupCB, &dialog));
}

void MOTIF_MENU::SetSensitive(bool state) 
// set sensitive
{
  XtSetSensitive(button, state);
}

void MOTIF_MENU::ErrorMsg(char *error_msg) const
{
  XtAppError(XtWidgetToApplicationContext(pane), error_msg); 
}

void MOTIF_MENU::WarningMsg(char *error_msg) const
{
  XtAppWarning(XtWidgetToApplicationContext(pane), error_msg); 
}

//**************************************
// MOTIF_RADIOBOX
//**************************************

Widget MOTIF_RADIOBOX::AddToggle(char * btn_name, bool state)
// add toggle button to menu
{
  if (widget == NULL) 
    throw(MOTIF_WINDOW::ERROR("MOTIF_RADIOBOX widget is missing.",
			      "Add radio box to window before adding buttons to radio box.",
			      210));

  // Create a new menu push button
  Widget btn = XtVaCreateManagedWidget(btn_name, xmToggleButtonWidgetClass,
				       widget, 
				       XmNvisibleWhenOff, True,
				       XmNset, state,
				       NULL);
  XtManageChild(btn);

  return(btn);
}

Widget MOTIF_RADIOBOX::AddToggle(char * btn_name, 
				 XtCallbackProc callback, XtPointer data,
				 bool state)
// add toggle button and callback to radio box
// return toggle button widget
{
  Widget btn = AddToggle(btn_name, state);
  XtAddCallback(btn, XmNvalueChangedCallback, callback, data);
  return(btn);
};

Widget MOTIF_RADIOBOX::AddToggle(char * btn_name, WIDGET_FUNC_PTR callback,
				 bool state)
// add toggle button and callback to radio box
// return toggle button widget
{
  return(AddToggle(btn_name, (XtCallbackProc) callback, NULL, state));
}

Widget MOTIF_RADIOBOX::AddToggle(char * btn_name, XtCallbackProc callback,
				 bool state)
// add toggle button and callback to radio box
// return toggle button widget
{
  return(AddToggle(btn_name, callback, NULL, state));
}

void MOTIF_RADIOBOX::SetSensitive(bool state) 
// set sensitive
{
  if (button == NULL)
    XtSetSensitive(widget, state);
  else
    XtSetSensitive(button, state);
}

void MOTIF_RADIOBOX::ErrorMsg(char *error_msg) const
{
  XtAppError(XtWidgetToApplicationContext(widget), error_msg); 
}

void MOTIF_RADIOBOX::WarningMsg(char *error_msg) const
{
  XtAppWarning(XtWidgetToApplicationContext(widget), error_msg); 
}


//**************************************
// MOTIF_DIALOG
//**************************************

MOTIF_DIALOG::MOTIF_DIALOG()
// constructor
{
  shell = NULL;
  pane = NULL;
  control_area = NULL;
  action_area = NULL;
}

void MOTIF_DIALOG::InitControlArea(WidgetClass control_area_class)
// create and initialize control area
{
  if (pane == NULL) 
    throw(MOTIF_WINDOW::ERROR("Dialog pane not defined.",
			      "Create dialog pane before calling InitControlArea().",
			      360));

  if (control_area != NULL) 
    throw(MOTIF_WINDOW::ERROR("MOTIF_DIALOG control_area is already defined.",
			      "Call InitActionArea() only once for each dialog.",
			      365));

  control_area = 
    XtVaCreateWidget("control_area", control_area_class, 
		     pane, NULL);
}

void MOTIF_DIALOG::InitActionArea()
// create and initialize action area
{
  if (pane == NULL) 
    throw(MOTIF_WINDOW::ERROR("Dialog pane not defined.",
			      "Create dialog pane before calling InitActionArea().",
			      370));

  if (action_area != NULL) 
    throw(MOTIF_WINDOW::ERROR("MOTIF_DIALOG action_area is already defined.",
			      "Call InitActionArea() only once for each dialog.",
			      375));

  action_area = 
    XtVaCreateWidget("action_area", xmRowColumnWidgetClass, pane, 
		     XmNorientation, XmHORIZONTAL,
		     XmNnumColumns, 1,
		     XmNpacking, XmPACK_COLUMN,
		     XmNentryAlignment, XmALIGNMENT_CENTER,
		     NULL);
}

Widget MOTIF_DIALOG::AddAction(char * action_name, 
			       XtCallbackProc callback, XtPointer data)
// add action button and callback to dialog
// return action button widget
{
  if (action_area == NULL) 
    throw(MOTIF_WINDOW::ERROR("MOTIF_DIALOG action area widget is missing.",
			      "Add dialog to window before adding action buttons to dialog.",
			      310));

  // Create a new dialog action button
  Widget btn = XmCreatePushButton(action_area, action_name, NULL, 0);
  XtAddCallback(btn, XmNactivateCallback, callback, data);
  XtManageChild(btn);

  return(btn);
}

Widget MOTIF_DIALOG::AddAction(char * action_name, SIMPLE_FUNC_PTR callback)
// add action button and callback to dialog
// return action button widget
{
  return(AddAction(action_name, (XtCallbackProc) callback, NULL));
}

Widget MOTIF_DIALOG::AddPopdownAction(char * action_name)
// add action button and pop down callback to dialog
// return action button widget
{
  return(AddAction(action_name, MOTIF_DIALOG_PopdownCB, this));
}

void MOTIF_DIALOG::Popup()
// pop up dialog box
{
  XtWidgetGeometry size;

  if (shell == NULL) 
    throw(MOTIF_WINDOW::ERROR("MOTIF_DIALOG widget is missing.",
			      "Add dialog to window before popping up dialog.",
			      320));

  XtManageChild(control_area);
  XtManageChild(action_area);

  // fix action area pane to its current height -- never let it resize */
  size.request_mode = CWHeight;
  XtQueryGeometry(action_area, NULL, &size);
  XtVaSetValues(action_area, XmNpaneMinimum, size.height, 
		XmNpaneMaximum, size.height, NULL);

  XtManageChild(pane);

  XtPopup(shell, XtGrabNone);
}

Widget MOTIF_DIALOG::AddLabel(char * label)
// add a label to the motif dialog control area
{
  if (control_area == NULL) 
    throw(MOTIF_WINDOW::ERROR("MOTIF_DIALOG control area widget is missing.",
			      "Add dialog to window before adding labels to dialog.",
			      330));

  XmString xstr = XmStringCreateLocalized(label);

  Widget label_widget =
    XtVaCreateManagedWidget(label, xmLabelWidgetClass, control_area,
			    XmNlabelString, xstr, NULL);

  XmStringFree(xstr);

  return(label_widget);
}

Widget MOTIF_DIALOG::AddHScale
  (char * label, int min, int max, int value, int decimal)
// add a horizontal scale to the motif dialog control area
{
  if (control_area == NULL) 
    throw(MOTIF_WINDOW::ERROR("MOTIF_DIALOG control area widget is missing.",
			      "Add dialog to window before adding scale to dialog.",
			      330));

  Widget scale_widget =
    XtVaCreateManagedWidget("hscale", xmScaleWidgetClass, control_area,
			    XtVaTypedArg, XmNtitleString, XmRString, 
			    label, strlen(label) + 1,
			    XmNorientation, XmHORIZONTAL,
			    XmNminimum, min,
			    XmNmaximum, max,
			    XmNvalue, value,
			    XmNdecimalPoints, decimal,
			    XmNshowValue, True,
			    NULL);

  return(scale_widget);
}

Widget MOTIF_DIALOG::Add(MOTIF_RADIOBOX & radio_box)
// add a (horizontal) radio box
{
  if (control_area == NULL) 
    throw(MOTIF_WINDOW::ERROR("MOTIF_DIALOG control area widget is missing.",
			      "Add dialog to window before adding radiobox to dialog.",
			      340));

  // create radiobox
  radio_box.widget =
    XmCreateRadioBox(control_area, "radiobox", NULL, 0);
  XtVaSetValues(radio_box.widget,
		XmNorientation, XmHORIZONTAL,      // horizontal orientation
		NULL);

  XtManageChild(radio_box.widget);

  return(radio_box.widget);
}

void MOTIF_DIALOG::ErrorMsg(char *error_msg) const
{
  XtAppError(XtWidgetToApplicationContext(shell), error_msg); 
}

void MOTIF_DIALOG::WarningMsg(char *error_msg) const
{
  XtAppWarning(XtWidgetToApplicationContext(shell), error_msg); 
}


//**************************************
// MOTIF_FILE_DIALOG
//**************************************

void MOTIF_FILE_DIALOG::AddCallback(char * action_name, 
				      XtCallbackProc callback, 
				      XtPointer data)
// add callback to action button
{
  if (dialogw == NULL) 
    throw(MOTIF_WINDOW::ERROR("MOTIF_FILE_DIALOG widget is missing.",
			      "Add dialog to window before adding callbacks to dialog.",
			      410));

  XtAddCallback(dialogw, action_name, callback, data);
}

void MOTIF_FILE_DIALOG::AddCallback(char * action_name, 
				      FILE_FUNC_PTR callback)
// add callback to action button
// wrap callback in function to extract file name
{
  AddCallback(action_name, 
	      MOTIF_FILE_DIALOG_CB_wrapper, (XtPointer) callback);
}

void MOTIF_FILE_DIALOG::AddPopdownCallback(char * action_name)
// add pop down callback to action button
{
  AddCallback(action_name, MOTIF_FILE_DIALOG_PopdownCB, this);
}

void MOTIF_FILE_DIALOG::Popup()
// pop up dialog box
{
  if (dialogw == NULL) 
    throw(MOTIF_WINDOW::ERROR("MOTIF_FILE_DIALOG widget is missing.",
			      "Add dialog to window before popping up dialog.",
			      420));

  XtManageChild(dialogw);
  XtPopup(Shell(), XtGrabNone);
}

void MOTIF_FILE_DIALOG::ErrorMsg(char *error_msg) const
{
  XtAppError(XtWidgetToApplicationContext(dialogw), error_msg); 
}

void MOTIF_FILE_DIALOG::WarningMsg(char *error_msg) const
{
  XtAppWarning(XtWidgetToApplicationContext(dialogw), error_msg); 
}


//**************************************
// Callbacks
//**************************************

void MOTIF_WINDOW_InputCB(Widget w, XtPointer data, XtPointer callData)
// user input (button press, keyboard)
{
  XmDrawingAreaCallbackStruct *cd = (XmDrawingAreaCallbackStruct *) callData;
  MOTIF_WINDOW_PTR mwindow = (MOTIF_WINDOW_PTR) data;

  XButtonPressedEvent *bpe;
  XButtonReleasedEvent *bre;
  XKeyPressedEvent *kpe;
  XKeyReleasedEvent *kre;
  int button_index;
  int x,y;
  const int maxbuf = 1;
  char buf[maxbuf];
  KeySym key;

  switch(cd->event->type) 
  {
    case ButtonPress:
      bpe = (XButtonPressedEvent *)cd->event;
      button_index = bpe->button - 1;
// change from X-windows upper-left origin to OpenGL lower right origin
      mwindow->Xwin2GLwin(bpe->x, bpe->y, x, y);

      // Call the function currently associated with button press action
      mwindow->PressButton(button_index, x, y);	
      
      break;

    case ButtonRelease:
      bre = (XButtonReleasedEvent *)cd->event;
      button_index = bre->button - 1;
// change from X-windows upper-left origin to OpenGL lower right origin
      mwindow->Xwin2GLwin(bre->x, bre->y, x, y);

      // Call the function currently associated with button release action
      mwindow->ReleaseButton(button_index, x, y);
      
      break;

    case KeyPress:
      kpe = (XKeyPressedEvent *)cd->event;
      XLookupString(kpe, buf, maxbuf, &key, NULL);

      // Call the function currently associated with key press action
      mwindow->PressKey(key);

      break;

    case KeyRelease:
      kre = (XKeyReleasedEvent *)cd->event;
      XLookupString(kre, buf, maxbuf, &key, NULL);

      // Call the function currently associated with key release action
      mwindow->ReleaseKey(key);

      break;
  }
}

void MOTIF_WINDOW_ResizeCB_wrapper(Widget w, 
				   XtPointer data, XtPointer callData)
// wrapper for resize callback
{
  MOTIF_WINDOW_PTR mwindow = (MOTIF_WINDOW_PTR) data;
  int width, height;

  width = mwindow->Width();
  height = mwindow->Height();

  mwindow->Resize(width, height);
}

void MOTIF_DIALOG_PopupCB(Widget w, XtPointer data, XtPointer callData)
// popup dialog callback
// data must point to MOTIF_DIALOG
{
  MOTIF_DIALOG_PTR dialog = (MOTIF_DIALOG_PTR) data;

  dialog->Popup();
}

void MOTIF_DIALOG_PopdownCB(Widget w, XtPointer data, XtPointer callData)
// pop down dialog callback
// data must point to MOTIF_DIALOG
{
  MOTIF_DIALOG_PTR dialog = (MOTIF_DIALOG_PTR) data;

  dialog->Popdown();
}

void MOTIF_FILE_DIALOG_PopupCB(Widget w, XtPointer data, XtPointer callData)
// popup file dialog callback
// data must point to MOTIF_FILE_DIALOG
{
  MOTIF_FILE_DIALOG_PTR dialog = (MOTIF_FILE_DIALOG_PTR) data;

  dialog->Popup();
}

void MOTIF_FILE_DIALOG_PopdownCB(Widget w, XtPointer data, XtPointer callData)
// pop down file dialog callback
// data must point to MOTIF_FILE_DIALOG
{
  MOTIF_FILE_DIALOG_PTR dialog = (MOTIF_FILE_DIALOG_PTR) data;

  dialog->Popdown();
}

void MOTIF_WINDOW_Default_BpressCB(int x, int y)
// default button press CB
// do nothing
{};

void MOTIF_WINDOW_Default_BreleaseCB(int x, int y)
// default button release CB
// do nothing
{};

void MOTIF_WINDOW_Default_KpressCB(KeySym key)
// default key press CB
// do nothing
{};

void MOTIF_WINDOW_Default_KreleaseCB(KeySym key)
// default key release CB
// do nothing
{};

void MOTIF_WINDOW_Default_ResizeCB(int width, int height)
// default resize CB
// do nothing
{};


void MOTIF_FILE_DIALOG_CB_wrapper(Widget w, 
				  XtPointer data, XtPointer callData)
// wrapper for file dialog callback
{
  FILE_FUNC_PTR callback = (FILE_FUNC_PTR) data;
  char *filename;

  XmFileSelectionBoxCallbackStruct *cbs = 
    (XmFileSelectionBoxCallbackStruct *) callData;
  
  XmStringGetLtoR (cbs->value, XmFONTLIST_DEFAULT_TAG, &filename);

  (*callback)(filename);
  XFree(filename);
}

//***************************************************
// Convenience utilities for creating widgets/fonts
//***************************************************

Widget create_vscale(Widget parent, char * label, 
		     int min, int max, int value, int decimal)
// create vertical scale
{
  Widget scale_widget =
    XtVaCreateManagedWidget("vscale", xmScaleWidgetClass, parent,
			    XtVaTypedArg, XmNtitleString, XmRString, 
			    label, strlen(label) + 1,
			    XmNorientation, XmVERTICAL,
			    XmNminimum, min,
			    XmNmaximum, max,
			    XmNvalue, value,
			    XmNdecimalPoints, decimal,
			    XmNshowValue, True,
			    NULL);

  return(scale_widget);
};

Widget create_hscale(Widget parent, char * label,
		     int min, int max, int value, int decimal)
// create horizontal scale
{
  Widget scale_widget =
    XtVaCreateManagedWidget("hscale", xmScaleWidgetClass, parent,
			    XtVaTypedArg, XmNtitleString, XmRString, 
			    label, strlen(label) + 1,
			    XmNorientation, XmHORIZONTAL,
			    XmNminimum, min,
			    XmNmaximum, max,
			    XmNvalue, value,
			    XmNdecimalPoints, decimal,
			    XmNshowValue, True,
			    NULL);

  return(scale_widget);
};

void set_label(Widget label_widget, char * label)
// set label
{
  XmString str = XmStringCreateLocalized(label);
  XtVaSetValues(label_widget, XmNlabelString, str, NULL);
  XmStringFree(str);
}

void set_accelerator(Widget button_widget, char * accelerator,
		     char * accelerator_text)
// set menu accelerator
{
  if (button_widget == NULL) {
    throw(MOTIF_WINDOW::ERROR("Error in set_accelerator: Missing widget.",
			      "Create widget before setting accelerator.", 
			      ERROR_MISSING_WIDGET));

  };

  XmString str = XmStringCreateLocalized(accelerator_text);
  XtVaSetValues(button_widget, 
		XmNaccelerator, accelerator, 
		XmNacceleratorText, str, 
		NULL);
  XmStringFree(str);

}

void load_Xfont(Display * display, char * font_name, int & font_base, 
		XFontStruct * & fontInfo)
// load X font font_name
// return OpenGL font_base and X font information
{
  font_base = 0;              // initialize

  fontInfo = XLoadQueryFont(display, font_name);

  if (fontInfo == NULL)
    throw(MOTIF_WINDOW::ERROR("Error in load_Xfont: Unable to find X font.", 
			      "", ERROR_XFONT_NOT_FOUND));

  Font id = fontInfo->fid;
  unsigned int first = fontInfo->min_char_or_byte2;
  unsigned int last = fontInfo->max_char_or_byte2;

  font_base = glGenLists(last+1);

  if (font_base == 0)
    throw(MOTIF_WINDOW::ERROR("Error in load_Xfont: Unable to allocate display list.",
			      "", ERROR_NO_DISPLAY_LIST));

  glXUseXFont(id, first, last-first+1, font_base+first);
}

void load_Xfont(Display * display, char * font_name, int & font_base)
// load X font font_name
// return OpenGL font_base
{
  XFontStruct * fontInfo;

  load_Xfont(display, font_name, font_base, fontInfo);
}
