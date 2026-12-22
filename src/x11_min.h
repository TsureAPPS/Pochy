#ifndef POCHY_X11_MIN_H
#define POCHY_X11_MIN_H

#include <stdint.h>

typedef struct _XDisplay Display;
typedef struct _Visual   Visual;
typedef struct _XGC     *GC;
typedef struct _XImage   XImage;

typedef unsigned long XID;
typedef XID Window;
typedef XID Drawable;
typedef XID Pixmap;
typedef XID Colormap;
typedef XID Cursor;
typedef XID KeySym;
typedef XID XserverRegion;
typedef unsigned long VisualID;
typedef unsigned long Atom;
typedef unsigned long Time;
typedef int Bool;
typedef int Status;

#define None            0L
#define True            1
#define False           0
#define CurrentTime     0L

#define InputOutput     1
#define AllocNone       0
#define TrueColor       4
#define ZPixmap         2
#define PropModeReplace 0
#define XA_ATOM         ((Atom)4)
#define XA_CARDINAL     ((Atom)6)

/* Window attribute masks */
#define CWBackPixmap       (1L << 0)
#define CWBackPixel        (1L << 1)
#define CWBorderPixel      (1L << 3)
#define CWOverrideRedirect (1L << 9)
#define CWEventMask        (1L << 11)
#define CWColormap         (1L << 13)
#define CWCursor           (1L << 14)

/* Event masks */
#define KeyPressMask             (1L << 0)
#define KeyReleaseMask           (1L << 1)
#define ButtonPressMask          (1L << 2)
#define ButtonReleaseMask        (1L << 3)
#define EnterWindowMask          (1L << 4)
#define LeaveWindowMask          (1L << 5)
#define PointerMotionMask        (1L << 6)
#define ExposureMask             (1L << 15)
#define StructureNotifyMask      (1L << 17)
#define SubstructureRedirectMask (1L << 20)
#define SubstructureNotifyMask   (1L << 19)

/* Modifier masks */
#define ControlMask              (1 << 2)

/* Focus revert modes */
#define RevertToPointerRoot      1

/* Event types */
#define KeyPress        2
#define KeyRelease      3
#define ButtonPress     4
#define ButtonRelease   5
#define MotionNotify    6
#define EnterNotify     7
#define LeaveNotify     8
#define Expose          12
#define ConfigureNotify 22
#define ClientMessage   33

/* Crossing notify modes */
#define NotifyNormal    0

/* Mouse buttons */
#define Button1 1
#define Button2 2
#define Button3 3
#define Button4 4
#define Button5 5

/* Standard KeySyms */
#define XK_Escape 0xff1b
#define XK_c      0x0063
#define XK_C      0x0043
#define XK_o      0x006f
#define XK_O      0x004f
#define XK_q      0x0071
#define XK_Q      0x0051
#define XK_w      0x0077
#define XK_W      0x0057
#define XK_r      0x0072
#define XK_R      0x0052
#define XK_x      0x0078
#define XK_X      0x0058
#define XK_plus   0x002b
#define XK_equal  0x003d
#define XK_minus  0x002d
#define XK_KP_Add      0xffab
#define XK_KP_Subtract 0xffad
#define XK_Control_L   0xffe3
#define XK_Control_R   0xffe4

/* Shape kinds */
#define ShapeBounding 0
#define ShapeClip     1
#define ShapeInput    2

/* Standard font cursors */
#define XC_bottom_left_corner  12
#define XC_bottom_right_corner 14
#define XC_fleur               52
#define XC_hand2               60
#define XC_sb_h_double_arrow   108
#define XC_sb_v_double_arrow   116
#define XC_sizing              120
#define XC_top_left_corner     134
#define XC_top_right_corner    136

/* _NET_WM_MOVERESIZE direction */
#define _NET_WM_MOVERESIZE_MOVE 8
#define _NET_WM_STATE_ADD       1

typedef struct {
    Visual       *visual;
    VisualID      visualid;
    int           screen;
    int           depth;
    int           c_class;
    unsigned long red_mask;
    unsigned long green_mask;
    unsigned long blue_mask;
    int           colormap_size;
    int           bits_per_rgb;
} XVisualInfo;

typedef struct {
    Pixmap        background_pixmap;
    unsigned long background_pixel;
    Pixmap        border_pixmap;
    unsigned long border_pixel;
    int           bit_gravity;
    int           win_gravity;
    int           backing_store;
    unsigned long backing_planes;
    unsigned long backing_pixel;
    Bool          save_under;
    long          event_mask;
    long          do_not_propagate_mask;
    Bool          override_redirect;
    Colormap      colormap;
    Cursor        cursor;
} XSetWindowAttributes;

typedef struct {
    short x, y;
    unsigned short width, height;
} XRectangle;

typedef struct {
    char *res_name;
    char *res_class;
} XClassHint;

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display *display;
    Window window;
    Window root;
    Window subwindow;
    Time time;
    int x, y;
    int x_root, y_root;
    unsigned int state;
    unsigned int keycode;
    Bool same_screen;
} XKeyEvent;

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display *display;
    Window window;
    Window root;
    Window subwindow;
    Time time;
    int x, y;
    int x_root, y_root;
    unsigned int state;
    unsigned int button;
    Bool same_screen;
} XButtonEvent;

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display *display;
    Window window;
    Window root;
    Window subwindow;
    Time time;
    int x, y;
    int x_root, y_root;
    unsigned int state;
    char is_hint;
    Bool same_screen;
} XMotionEvent;

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display *display;
    Window window;
    Window root;
    Window subwindow;
    Time time;
    int x, y;
    int x_root, y_root;
    int mode;
    int detail;
    Bool same_screen;
    Bool focus;
    unsigned int state;
} XCrossingEvent;

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display *display;
    Window event;
    Window window;
    int x, y;
    int width, height;
    int border_width;
    Window above;
    Bool override_redirect;
} XConfigureEvent;

typedef struct {
    int type;
    unsigned long serial;
    Bool send_event;
    Display *display;
    Window window;
    Atom message_type;
    int format;
    union {
        char b[20];
        short s[10];
        long l[5];
    } data;
} XClientMessageEvent;

typedef union {
    int type;
    XKeyEvent xkey;
    XButtonEvent xbutton;
    XMotionEvent xmotion;
    XCrossingEvent xcrossing;
    XConfigureEvent xconfigure;
    XClientMessageEvent xclient;
    long pad[24];
} XEvent;

typedef struct {
    short red;
    short redMask;
    short green;
    short greenMask;
    short blue;
    short blueMask;
    short alpha;
    short alphaMask;
} XRenderDirectFormat;

typedef struct {
    unsigned long id;
    int type;
    int depth;
    XRenderDirectFormat direct;
    Colormap colormap;
} XRenderPictFormat;

typedef struct {
    Atom name;
    Bool primary;
    Bool automatic;
    int noutput;
    int x;
    int y;
    int width;
    int height;
    int mwidth;
    int mheight;
    XID *outputs;
} XRRMonitorInfo;

#endif /* POCHY_X11_MIN_H */
