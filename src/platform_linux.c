#define _POSIX_C_SOURCE 200809L

#include "pochy_core.h"
#include "x11_min.h"

#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

/* Function pointer table loaded from libX11 / libXrender / libXfixes */
typedef struct {
    void *lib_x11;
    void *lib_xrender;
    void *lib_xfixes;
    void *lib_xrandr;

    Display *(*XOpenDisplay)(const char *);
    int (*XCloseDisplay)(Display *);
    int (*XDefaultScreen)(Display *);
    Window (*XRootWindow)(Display *, int);
    int (*XDisplayWidth)(Display *, int);
    int (*XDisplayHeight)(Display *, int);
    int (*XConnectionNumber)(Display *);
    Status (*XMatchVisualInfo)(Display *, int, int, int, XVisualInfo *);
    XVisualInfo *(*XGetVisualInfo)(Display *, long, XVisualInfo *, int *);
    Colormap (*XCreateColormap)(Display *, Window, Visual *, int);
    Window (*XCreateWindow)(Display *, Window, int, int, unsigned int, unsigned int,
                            unsigned int, int, unsigned int, Visual *, unsigned long,
                            XSetWindowAttributes *);
    int (*XDestroyWindow)(Display *, Window);
    int (*XMapWindow)(Display *, Window);
    int (*XMoveWindow)(Display *, Window, int, int);
    int (*XResizeWindow)(Display *, Window, unsigned int, unsigned int);
    int (*XMoveResizeWindow)(Display *, Window, int, int, unsigned int, unsigned int);
    int (*XStoreName)(Display *, Window, const char *);
    XClassHint *(*XAllocClassHint)(void);
    int (*XSetClassHint)(Display *, Window, XClassHint *);
    Atom (*XInternAtom)(Display *, const char *, Bool);
    int (*XChangeProperty)(Display *, Window, Atom, Atom, int, int, const unsigned char *, int);
    Status (*XSetWMProtocols)(Display *, Window, Atom *, int);
    Status (*XSendEvent)(Display *, Window, Bool, long, XEvent *);
    int (*XUngrabPointer)(Display *, Time);
    Cursor (*XCreateFontCursor)(Display *, unsigned int);
    int (*XDefineCursor)(Display *, Window, Cursor);
    GC (*XCreateGC)(Display *, Drawable, unsigned long, void *);
    int (*XFreeGC)(Display *, GC);
    XImage *(*XCreateImage)(Display *, Visual *, unsigned int, int, int, char *,
                            unsigned int, unsigned int, int, int);
    int (*XDestroyImage)(XImage *);
    int (*XPutImage)(Display *, Drawable, GC, XImage *, int, int, int, int,
                     unsigned int, unsigned int);
    int (*XPending)(Display *);
    int (*XNextEvent)(Display *, XEvent *);
    int (*XPeekEvent)(Display *, XEvent *);
    KeySym (*XLookupKeysym)(XKeyEvent *, int);
    Bool (*XQueryPointer)(Display *, Window, Window *, Window *, int *, int *, int *, int *, unsigned int *);
    Bool (*XTranslateCoordinates)(Display *, Window, Window, int, int, int *, int *, Window *);
    int (*XSetInputFocus)(Display *, Window, int, Time);
    int (*XGetInputFocus)(Display *, Window *, int *);
    void *(*XSetErrorHandler)(int (*)(Display *, void *));
    int (*XFlush)(Display *);
    int (*XSync)(Display *, Bool);
    int (*XFree)(void *);

    /* Optional XRender */
    XRenderPictFormat *(*XRenderFindVisualFormat)(Display *, const Visual *);

    /* Optional XFixes */
    XserverRegion (*XFixesCreateRegion)(Display *, XRectangle *, int);
    void (*XFixesDestroyRegion)(Display *, XserverRegion);
    void (*XFixesSetWindowShapeRegion)(Display *, Window, int, int, int, XserverRegion);

    /* Optional XRandR (real multi-monitor bounds) */
    XRRMonitorInfo *(*XRRGetMonitors)(Display *, Window, Bool, int *);
    void (*XRRFreeMonitors)(XRRMonitorInfo *);
} X11Api;

static volatile sig_atomic_t g_quit_signal = 0;

static void handle_signal(int sig) {
    (void)sig;
    g_quit_signal = 1;
}

static int ignore_x11_error(Display *dpy, void *ev) {
    (void)dpy;
    (void)ev;
    return 0;
}

static bool load_x11_api(X11Api *x) {
    memset(x, 0, sizeof(*x));
    x->lib_x11 = dlopen("libX11.so.6", RTLD_LAZY);
    if (!x->lib_x11) x->lib_x11 = dlopen("libX11.so", RTLD_LAZY);
    if (!x->lib_x11) {
        fprintf(stderr, "Pochy: No se pudo cargar libX11.so.6 (%s)\n", dlerror());
        return false;
    }

#define LOAD_SYM(handle, name) \
    do { \
        *(void **)(&x->name) = dlsym(handle, #name); \
        if (!x->name) { \
            fprintf(stderr, "Pochy: Símbolo faltante: %s\n", #name); \
            return false; \
        } \
    } while (0)

    LOAD_SYM(x->lib_x11, XOpenDisplay);
    LOAD_SYM(x->lib_x11, XCloseDisplay);
    LOAD_SYM(x->lib_x11, XDefaultScreen);
    LOAD_SYM(x->lib_x11, XRootWindow);
    LOAD_SYM(x->lib_x11, XDisplayWidth);
    LOAD_SYM(x->lib_x11, XDisplayHeight);
    LOAD_SYM(x->lib_x11, XConnectionNumber);
    LOAD_SYM(x->lib_x11, XMatchVisualInfo);
    LOAD_SYM(x->lib_x11, XGetVisualInfo);
    LOAD_SYM(x->lib_x11, XCreateColormap);
    LOAD_SYM(x->lib_x11, XCreateWindow);
    LOAD_SYM(x->lib_x11, XDestroyWindow);
    LOAD_SYM(x->lib_x11, XMapWindow);
    LOAD_SYM(x->lib_x11, XMoveWindow);
    LOAD_SYM(x->lib_x11, XResizeWindow);
    LOAD_SYM(x->lib_x11, XMoveResizeWindow);
    LOAD_SYM(x->lib_x11, XStoreName);
    LOAD_SYM(x->lib_x11, XAllocClassHint);
    LOAD_SYM(x->lib_x11, XSetClassHint);
    LOAD_SYM(x->lib_x11, XInternAtom);
    LOAD_SYM(x->lib_x11, XChangeProperty);
    LOAD_SYM(x->lib_x11, XSetWMProtocols);
    LOAD_SYM(x->lib_x11, XSendEvent);
    LOAD_SYM(x->lib_x11, XUngrabPointer);
    LOAD_SYM(x->lib_x11, XCreateFontCursor);
    LOAD_SYM(x->lib_x11, XDefineCursor);
    LOAD_SYM(x->lib_x11, XCreateGC);
    LOAD_SYM(x->lib_x11, XFreeGC);
    LOAD_SYM(x->lib_x11, XCreateImage);
    LOAD_SYM(x->lib_x11, XDestroyImage);
    LOAD_SYM(x->lib_x11, XPutImage);
    LOAD_SYM(x->lib_x11, XPending);
    LOAD_SYM(x->lib_x11, XNextEvent);
    LOAD_SYM(x->lib_x11, XPeekEvent);
    LOAD_SYM(x->lib_x11, XLookupKeysym);
    LOAD_SYM(x->lib_x11, XQueryPointer);
    LOAD_SYM(x->lib_x11, XTranslateCoordinates);
    LOAD_SYM(x->lib_x11, XSetInputFocus);
    LOAD_SYM(x->lib_x11, XGetInputFocus);
    LOAD_SYM(x->lib_x11, XSetErrorHandler);
    LOAD_SYM(x->lib_x11, XFlush);
    LOAD_SYM(x->lib_x11, XSync);
    LOAD_SYM(x->lib_x11, XFree);
#undef LOAD_SYM

    x->lib_xrender = dlopen("libXrender.so.1", RTLD_LAZY);
    if (x->lib_xrender) {
        *(void **)(&x->XRenderFindVisualFormat) = dlsym(x->lib_xrender, "XRenderFindVisualFormat");
    }

    x->lib_xfixes = dlopen("libXfixes.so.3", RTLD_LAZY);
    if (x->lib_xfixes) {
        *(void **)(&x->XFixesCreateRegion) = dlsym(x->lib_xfixes, "XFixesCreateRegion");
        *(void **)(&x->XFixesDestroyRegion) = dlsym(x->lib_xfixes, "XFixesDestroyRegion");
        *(void **)(&x->XFixesSetWindowShapeRegion) = dlsym(x->lib_xfixes, "XFixesSetWindowShapeRegion");
    }

    x->lib_xrandr = dlopen("libXrandr.so.2", RTLD_LAZY);
    if (x->lib_xrandr) {
        *(void **)(&x->XRRGetMonitors) = dlsym(x->lib_xrandr, "XRRGetMonitors");
        *(void **)(&x->XRRFreeMonitors) = dlsym(x->lib_xrandr, "XRRFreeMonitors");
    }

    return true;
}

static uint64_t now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ULL + (uint64_t)ts.tv_nsec / 1000000ULL;
}

static bool find_argb_visual(X11Api *x, Display *dpy, int screen, XVisualInfo *out_vi) {
    /* VisualScreenMask = 0x2, VisualDepthMask = 0x4, VisualClassMask = 0x8 */
    XVisualInfo tmpl;
    memset(&tmpl, 0, sizeof(tmpl));
    tmpl.screen = screen;
    tmpl.depth = 32;
    tmpl.c_class = TrueColor;

    int count = 0;
    XVisualInfo *list = x->XGetVisualInfo(dpy, 0x2 | 0x4 | 0x8, &tmpl, &count);
    if (list && count > 0) {
        for (int i = 0; i < count; i++) {
            if (x->XRenderFindVisualFormat) {
                XRenderPictFormat *fmt = x->XRenderFindVisualFormat(dpy, list[i].visual);
                if (fmt && fmt->direct.alphaMask != 0) {
                    *out_vi = list[i];
                    x->XFree(list);
                    return true;
                }
            }
        }
        *out_vi = list[0];
        x->XFree(list);
        return true;
    }
    if (list) x->XFree(list);

    return x->XMatchVisualInfo(dpy, screen, 32, TrueColor, out_vi) != 0;
}

static void apply_window_hints(X11Api *x, Display *dpy, Window root, Window win, bool send_net_msg) {
    /* Borderless via _MOTIF_WM_HINTS */
    Atom motif = x->XInternAtom(dpy, "_MOTIF_WM_HINTS", False);
    unsigned long motif_hints[5] = { 2, 0, 0, 0, 0 }; /* flags=decorations, decorations=0 */
    x->XChangeProperty(dpy, win, motif, motif, 32, PropModeReplace,
                       (const unsigned char *)motif_hints, 5);

    /* Always on top + skip taskbar/pager + sticky across workspaces */
    Atom net_state = x->XInternAtom(dpy, "_NET_WM_STATE", False);
    Atom state_above = x->XInternAtom(dpy, "_NET_WM_STATE_ABOVE", False);
    Atom state_skip_tb = x->XInternAtom(dpy, "_NET_WM_STATE_SKIP_TASKBAR", False);
    Atom state_skip_pg = x->XInternAtom(dpy, "_NET_WM_STATE_SKIP_PAGER", False);
    Atom state_sticky = x->XInternAtom(dpy, "_NET_WM_STATE_STICKY", False);

    Atom states[4] = { state_above, state_skip_tb, state_skip_pg, state_sticky };
    x->XChangeProperty(dpy, win, net_state, XA_ATOM, 32, PropModeReplace,
                       (const unsigned char *)states, 4);

    if (send_net_msg) {
        XEvent ev;
        memset(&ev, 0, sizeof(ev));
        ev.xclient.type = ClientMessage;
        ev.xclient.window = win;
        ev.xclient.message_type = net_state;
        ev.xclient.format = 32;
        ev.xclient.data.l[0] = _NET_WM_STATE_ADD;
        ev.xclient.data.l[1] = (long)state_above;
        ev.xclient.data.l[2] = (long)state_skip_tb;
        ev.xclient.data.l[3] = 1; /* normal application */
        x->XSendEvent(dpy, root, False, SubstructureRedirectMask | SubstructureNotifyMask, &ev);

        ev.xclient.data.l[1] = (long)state_skip_pg;
        ev.xclient.data.l[2] = (long)state_sticky;
        x->XSendEvent(dpy, root, False, SubstructureRedirectMask | SubstructureNotifyMask, &ev);
    }
}

static void update_input_shape_rect(X11Api *x, Display *dpy, Window win, int w, int h) {
    if (!x->XFixesCreateRegion || !x->XFixesDestroyRegion || !x->XFixesSetWindowShapeRegion) {
        return;
    }
    if (w <= 0 || h <= 0) return;
    XRectangle r = { 0, 0, (unsigned short)w, (unsigned short)h };
    XserverRegion reg = x->XFixesCreateRegion(dpy, &r, 1);
    x->XFixesSetWindowShapeRegion(dpy, win, ShapeInput, 0, 0, reg);
    x->XFixesDestroyRegion(dpy, reg);
}

static void update_input_shape(X11Api *x, Display *dpy, Window win, const PochyApp *app, bool full_rect) {
    if (!x->XFixesCreateRegion || !x->XFixesDestroyRegion || !x->XFixesSetWindowShapeRegion) {
        return;
    }
    if (app->disp_w <= 0 || app->disp_h <= 0) return;

    if (full_rect || !app->hit_mask) {
        update_input_shape_rect(x, dpy, win, app->disp_w, app->disp_h);
        return;
    }

    int w = app->disp_w;
    int h = app->disp_h;
    int cap = h * 4 + 16;
    XRectangle *rects = (XRectangle *)malloc((size_t)cap * sizeof(XRectangle));
    if (!rects) return;
    int nrect = 0;

    for (int y = 0; y < h; y++) {
        const uint8_t *row = &app->hit_mask[(size_t)y * (size_t)w];
        int x0 = 0;
        while (x0 < w) {
            while (x0 < w && !row[x0]) x0++;
            if (x0 >= w) break;
            int x1 = x0;
            while (x1 < w && row[x1]) x1++;
            if (nrect >= cap) {
                cap *= 2;
                XRectangle *nr = (XRectangle *)realloc(rects, (size_t)cap * sizeof(XRectangle));
                if (!nr) { free(rects); return; }
                rects = nr;
            }
            rects[nrect].x = (short)x0;
            rects[nrect].y = (short)y;
            rects[nrect].width = (unsigned short)(x1 - x0);
            rects[nrect].height = 1;
            nrect++;
            x0 = x1;
        }
    }

    if (nrect > 0) {
        XserverRegion reg = x->XFixesCreateRegion(dpy, rects, nrect);
        x->XFixesSetWindowShapeRegion(dpy, win, ShapeInput, 0, 0, reg);
        x->XFixesDestroyRegion(dpy, reg);
    }
    free(rects);
}

typedef struct {
    XImage  *ximg;
    uint8_t *buf;
    int      w;
    int      h;
} SurfaceBuf;

static void surface_free(X11Api *x, SurfaceBuf *sb) {
    if (sb->ximg) {
        x->XDestroyImage(sb->ximg); /* frees sb->buf too */
        sb->ximg = NULL;
        sb->buf = NULL;
    } else if (sb->buf) {
        free(sb->buf);
        sb->buf = NULL;
    }
    sb->w = sb->h = 0;
}

static bool surface_ensure(X11Api *x, Display *dpy, Visual *vis, int depth, SurfaceBuf *sb, int w, int h) {
    if (sb->ximg && sb->w == w && sb->h == h) return true;
    surface_free(x, sb);

    uint8_t *buf = (uint8_t *)calloc((size_t)w * (size_t)h * 4, 1);
    if (!buf) return false;
    XImage *img = x->XCreateImage(dpy, vis, (unsigned int)depth, ZPixmap, 0,
                                  (char *)buf, (unsigned int)w, (unsigned int)h, 32, 0);
    if (!img) {
        free(buf);
        return false;
    }
    sb->ximg = img;
    sb->buf = buf;
    sb->w = w;
    sb->h = h;
    return true;
}

static void blit_raw_bgra(X11Api *x, Display *dpy, Window win, GC gc, Visual *vis, int depth,
                          SurfaceBuf *sb, const uint8_t *bgra, int w, int h) {
    if (!bgra || w <= 0 || h <= 0) return;
    if (!surface_ensure(x, dpy, vis, depth, sb, w, h)) return;
    memcpy(sb->buf, bgra, (size_t)w * (size_t)h * 4);
    x->XPutImage(dpy, win, gc, sb->ximg, 0, 0, 0, 0, (unsigned int)w, (unsigned int)h);
    x->XFlush(dpy);
}

static void render_frame(X11Api *x, Display *dpy, Window win, GC gc, Visual *vis, int depth,
                         SurfaceBuf *sb, const PochyApp *app, int frame_idx, bool edit_mode) {
    if (!app->disp_frames || app->frame_count <= 0) return;
    frame_idx %= app->frame_count;
    if (!app->disp_frames[frame_idx].bgra) return;
    if (!surface_ensure(x, dpy, vis, depth, sb, app->disp_w, app->disp_h)) return;

    if (edit_mode) {
        pochy_render_edit_overlay(app->disp_frames[frame_idx].bgra, sb->buf, app->disp_w, app->disp_h);
    } else {
        memcpy(sb->buf, app->disp_frames[frame_idx].bgra,
               (size_t)app->disp_w * (size_t)app->disp_h * 4);
    }
    x->XPutImage(dpy, win, gc, sb->ximg, 0, 0, 0, 0,
                 (unsigned int)app->disp_w, (unsigned int)app->disp_h);
    x->XFlush(dpy);
}

static void detect_resize_edge(int lx, int ly, int w, int h, int *out_dx, int *out_dy) {
    int margin = 18;
    if (w < 80 || h < 80) margin = 12;
    int dx = 0, dy = 0;
    if (lx < margin) dx = -1;
    else if (lx >= w - margin) dx = 1;
    if (ly < margin) dy = -1;
    else if (ly >= h - margin) dy = 1;
    *out_dx = dx;
    *out_dy = dy;
}

/* Async dialog child process (file, color, multi-pet manager, or delete picker) */
typedef enum {
    DIALOG_NONE    = 0,
    DIALOG_FILE    = 1,
    DIALOG_COLOR   = 2,
    DIALOG_MANAGER = 3,
    DIALOG_DELETE  = 4
} DialogKind;

typedef struct {
    DialogKind kind;
    pid_t  pid;
    int    fd;
    char   buf[4096];
    size_t len;
} AsyncDialog;

static void start_file_picker(AsyncDialog *dlg, const char *current_path) {
    if (dlg->pid > 0) return;

    int pfd[2];
    if (pipe(pfd) != 0) return;

    pid_t pid = fork();
    if (pid < 0) {
        close(pfd[0]);
        close(pfd[1]);
        return;
    }

    if (pid == 0) {
        /* Child process */
        close(pfd[0]);
        dup2(pfd[1], STDOUT_FILENO);
        close(pfd[1]);

        int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) {
            dup2(devnull, STDERR_FILENO);
            close(devnull);
        }

        char start_dir[1024] = "";
        if (current_path && current_path[0]) {
            snprintf(start_dir, sizeof(start_dir), "%s", current_path);
            char *slash = strrchr(start_dir, '/');
            if (slash) *(slash + 1) = '\0';
            else start_dir[0] = '\0';
        }

        /* 1) Try zenity (Ubuntu / GNOME / GTK) */
        if (start_dir[0]) {
            char fn_arg[1100];
            snprintf(fn_arg, sizeof(fn_arg), "--filename=%s", start_dir);
            execlp("zenity", "zenity", "--file-selection",
                   "--title=Pochy — Selecciona un GIF o imagen",
                   fn_arg,
                   "--file-filter=GIFs e imágenes | *.gif *.GIF *.png *.PNG *.jpg *.JPG *.jpeg *.JPEG *.bmp *.BMP *.tga *.TGA",
                   "--file-filter=Todos los archivos | *",
                   (char *)NULL);
        } else {
            execlp("zenity", "zenity", "--file-selection",
                   "--title=Pochy — Selecciona un GIF o imagen",
                   "--file-filter=GIFs e imágenes | *.gif *.GIF *.png *.PNG *.jpg *.JPG *.jpeg *.JPEG *.bmp *.BMP *.tga *.TGA",
                   "--file-filter=Todos los archivos | *",
                   (char *)NULL);
        }

        /* 2) Fallback: kdialog (KDE) */
        execlp("kdialog", "kdialog", "--getopenfilename",
               start_dir[0] ? start_dir : ".",
               "*.gif *.png *.jpg *.jpeg *.bmp *.tga|GIFs e imágenes",
               "--title", "Pochy — Selecciona un GIF o imagen",
               (char *)NULL);

        /* 3) Fallback: yad */
        execlp("yad", "yad", "--file",
               "--title=Pochy — Selecciona un GIF o imagen",
               (char *)NULL);

        _exit(127);
    }

    /* Parent */
    close(pfd[1]);
    int flags = fcntl(pfd[0], F_GETFL, 0);
    if (flags >= 0) fcntl(pfd[0], F_SETFL, flags | O_NONBLOCK);
    dlg->kind = DIALOG_FILE;
    dlg->pid = pid;
    dlg->fd = pfd[0];
    dlg->len = 0;
    dlg->buf[0] = '\0';
}

static void start_color_picker(AsyncDialog *dlg, uint8_t init_r, uint8_t init_g, uint8_t init_b) {
    if (dlg->pid > 0) return;

    int pfd[2];
    if (pipe(pfd) != 0) return;

    pid_t pid = fork();
    if (pid < 0) {
        close(pfd[0]);
        close(pfd[1]);
        return;
    }

    if (pid == 0) {
        close(pfd[0]);
        dup2(pfd[1], STDOUT_FILENO);
        close(pfd[1]);

        int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) {
            dup2(devnull, STDERR_FILENO);
            close(devnull);
        }

        char color_arg[32];
        char hex_col[16];
        snprintf(hex_col, sizeof(hex_col), "#%02x%02x%02x", init_r, init_g, init_b);
        snprintf(color_arg, sizeof(color_arg), "--color=%s", hex_col);

        /* 1) zenity color selection (includes palette + custom + eyedropper) */
        execlp("zenity", "zenity", "--color-selection", "--show-palette",
               "--title=Pochy — Color de fondo a quitar (Cancelar = mantener original)",
               color_arg,
               (char *)NULL);

        /* 2) Fallback: kdialog */
        execlp("kdialog", "kdialog", "--getcolor", "--default", hex_col,
               "--title", "Pochy — Color de fondo a quitar",
               (char *)NULL);

        /* 3) Fallback: yad */
        execlp("yad", "yad", "--color", "--init-color", hex_col,
               "--title=Pochy — Color de fondo a quitar",
               (char *)NULL);

        _exit(127);
    }

    close(pfd[1]);
    int flags = fcntl(pfd[0], F_GETFL, 0);
    if (flags >= 0) fcntl(pfd[0], F_SETFL, flags | O_NONBLOCK);
    dlg->kind = DIALOG_COLOR;
    dlg->pid = pid;
    dlg->fd = pfd[0];
    dlg->len = 0;
    dlg->buf[0] = '\0';
}

static bool parse_color_string(const char *s, uint8_t *out_r, uint8_t *out_g, uint8_t *out_b) {
    if (!s || !s[0]) return false;
    int r = 0, g = 0, b = 0;
    if (sscanf(s, "rgba( %d , %d , %d", &r, &g, &b) == 3 ||
        sscanf(s, "rgb( %d , %d , %d", &r, &g, &b) == 3) {
        if (r < 0) r = 0;
        if (r > 255) r = 255;
        if (g < 0) g = 0;
        if (g > 255) g = 255;
        if (b < 0) b = 0;
        if (b > 255) b = 255;
        *out_r = (uint8_t)r;
        *out_g = (uint8_t)g;
        *out_b = (uint8_t)b;
        return true;
    }
    if (s[0] == '#') {
        size_t slen = strlen(s);
        unsigned int ur = 0, ug = 0, ub = 0;
        if (slen >= 13 && sscanf(s, "#%04x%04x%04x", &ur, &ug, &ub) == 3) {
            *out_r = (uint8_t)(ur >> 8);
            *out_g = (uint8_t)(ug >> 8);
            *out_b = (uint8_t)(ub >> 8);
            return true;
        }
        if (slen >= 7 && sscanf(s, "#%02x%02x%02x", &ur, &ug, &ub) == 3) {
            *out_r = (uint8_t)ur;
            *out_g = (uint8_t)ug;
            *out_b = (uint8_t)ub;
            return true;
        }
    }
    return false;
}

static void spawn_pet_instance(const char *exe_path, int target_pet_id) {
    pid_t pid = fork();
    if (pid < 0) return;
    if (pid == 0) {
        /* Double-fork so sibling Pochy detaches cleanly with no zombies */
        setsid();
        pid_t pid2 = fork();
        if (pid2 == 0) {
            char id_str[32];
            snprintf(id_str, sizeof(id_str), "%d", target_pet_id);
            execl(exe_path, exe_path, "--pet", id_str, (char *)NULL);
            _exit(127);
        }
        _exit(0);
    }
    waitpid(pid, NULL, 0);
}

static void start_pet_manager(AsyncDialog *dlg, bool delete_mode) {
    if (dlg->pid > 0) return;

    PochyPetInfo pets[64];
    int npets = pochy_pets_list(pets, 64);

    int pfd[2];
    if (pipe(pfd) != 0) return;

    pid_t pid = fork();
    if (pid < 0) {
        close(pfd[0]);
        close(pfd[1]);
        return;
    }

    if (pid == 0) {
        close(pfd[0]);
        dup2(pfd[1], STDOUT_FILENO);
        close(pfd[1]);

        int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) {
            dup2(devnull, STDERR_FILENO);
            close(devnull);
        }

        char *argv_z[64 * 5 + 32];
        int ac = 0;
        argv_z[ac++] = "zenity";
        argv_z[ac++] = "--list";
        argv_z[ac++] = "--checklist";
        argv_z[ac++] = "--width=580";
        argv_z[ac++] = "--height=380";
        argv_z[ac++] = "--print-column=2";
        argv_z[ac++] = "--separator=|";

        if (delete_mode) {
            argv_z[ac++] = "--title=Pochy — Eliminar personajes";
            argv_z[ac++] = "--text=Marca los personajes que quieres eliminar permanentemente:";
            argv_z[ac++] = "--ok-label=Eliminar marcados";
            argv_z[ac++] = "--cancel-label=Volver";
            argv_z[ac++] = "--column=Borrar";
        } else {
            argv_z[ac++] = "--title=Pochy — Gestor de personajes";
            argv_z[ac++] = "--text=Marca los personajes que quieres ABIERTOS (desmarca para cerrarlos) y pulsa Aplicar:";
            argv_z[ac++] = "--ok-label=Aplicar";
            argv_z[ac++] = "--cancel-label=Cancelar";
            argv_z[ac++] = "--extra-button=Añadir nuevo";
            argv_z[ac++] = "--extra-button=Eliminar...";
            argv_z[ac++] = "--column=Abierto";
        }
        argv_z[ac++] = "--column=ID";
        argv_z[ac++] = "--column=Estado";
        argv_z[ac++] = "--column=Personaje";
        argv_z[ac++] = "--column=Tamaño";

        char id_strs[64][16];
        char sz_strs[64][24];
        for (int i = 0; i < npets; i++) {
            snprintf(id_strs[i], sizeof(id_strs[i]), "%d", pets[i].id);
            snprintf(sz_strs[i], sizeof(sz_strs[i]), "%d px", pets[i].target_size);
            argv_z[ac++] = delete_mode ? "FALSE" : (pets[i].is_running ? "TRUE" : "FALSE");
            argv_z[ac++] = id_strs[i];
            argv_z[ac++] = pets[i].is_running ? "Abierto" : "Cerrado";
            argv_z[ac++] = pets[i].display_name;
            argv_z[ac++] = sz_strs[i];
        }
        argv_z[ac] = NULL;

        execvp("zenity", argv_z);
        _exit(127);
    }

    close(pfd[1]);
    int flags = fcntl(pfd[0], F_GETFL, 0);
    if (flags >= 0) fcntl(pfd[0], F_SETFL, flags | O_NONBLOCK);
    dlg->kind = delete_mode ? DIALOG_DELETE : DIALOG_MANAGER;
    dlg->pid = pid;
    dlg->fd = pfd[0];
    dlg->len = 0;
    dlg->buf[0] = '\0';
}

static bool id_in_pipe_list(const char *list, int target_id) {
    if (!list || !list[0]) return false;
    const char *p = list;
    while (*p) {
        char *end = NULL;
        long val = strtol(p, &end, 10);
        if (end > p && (int)val == target_id) return true;
        while (*end && *end != '|') end++;
        if (*end == '|') end++;
        p = end;
    }
    return false;
}

/* Returns:
 *   1 = OK (exit status 0; out_val may be empty e.g. all unchecked in checklist)
 *   2 = extra-button pressed (exit status != 0 but stdout non-empty)
 *  -1 = canceled / error (exit status != 0 and empty stdout)
 *   0 = still running
 */
static int poll_async_dialog(AsyncDialog *dlg, DialogKind *out_kind, char *out_val, size_t out_cap) {
    if (dlg->pid <= 0 || dlg->fd < 0) return 0;

    for (;;) {
        char tmp[256];
        ssize_t n = read(dlg->fd, tmp, sizeof(tmp));
        if (n > 0) {
            size_t space = sizeof(dlg->buf) - 1 - dlg->len;
            size_t cp = (size_t)n < space ? (size_t)n : space;
            if (cp > 0) {
                memcpy(dlg->buf + dlg->len, tmp, cp);
                dlg->len += cp;
                dlg->buf[dlg->len] = '\0';
            }
        } else if (n == 0) {
            DialogKind finished_kind = dlg->kind;
            close(dlg->fd);
            dlg->fd = -1;
            int status = 0;
            waitpid(dlg->pid, &status, 0);
            dlg->pid = 0;
            dlg->kind = DIALOG_NONE;
            if (out_kind) *out_kind = finished_kind;

            while (dlg->len > 0 && (dlg->buf[dlg->len - 1] == '\n' || dlg->buf[dlg->len - 1] == '\r')) {
                dlg->buf[--dlg->len] = '\0';
            }
            if (out_val && out_cap > 0) {
                snprintf(out_val, out_cap, "%s", dlg->buf);
            }
            if (WIFEXITED(status) && WEXITSTATUS(status) == 0) {
                return 1;
            }
            if (dlg->len > 0) {
                return 2;
            }
            return -1;
        } else {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                return 0;
            }
            DialogKind finished_kind = dlg->kind;
            close(dlg->fd);
            dlg->fd = -1;
            waitpid(dlg->pid, NULL, WNOHANG);
            dlg->pid = 0;
            dlg->kind = DIALOG_NONE;
            if (out_kind) *out_kind = finished_kind;
            return -1;
        }
    }
}

static void save_current_config(int pet_id, const PochyApp *app, int win_x, int win_y) {
    PochyConfig cfg;
    pochy_config_defaults(&cfg);
    snprintf(cfg.image_path, sizeof(cfg.image_path), "%s", app->current_path);
    cfg.win_x = win_x;
    cfg.win_y = win_y;
    cfg.has_pos = true;
    cfg.target_size = app->target_size;
    cfg.bg_mode = app->bg_mode;
    cfg.white_threshold = app->white_threshold;
    cfg.bg_r = app->bg_r;
    cfg.bg_g = app->bg_g;
    cfg.bg_b = app->bg_b;
    cfg.bg_color_explicit = app->bg_color_explicit;
    pochy_config_save_pet(pet_id, &cfg);
}

int main(int argc, char **argv) {
    signal(SIGINT, handle_signal);
    signal(SIGTERM, handle_signal);

    /* Parse optional --pet <id> and/or image path argument */
    int pet_id = 1;
    const char *cli_file = NULL;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--pet") == 0 && i + 1 < argc) {
            int parsed = atoi(argv[++i]);
            if (parsed >= 1) pet_id = parsed;
        } else if (argv[i][0] != '-') {
            cli_file = argv[i];
        }
    }

    char exe_path[1024] = "";
    ssize_t elen = readlink("/proc/self/exe", exe_path, sizeof(exe_path) - 1);
    if (elen > 0) {
        exe_path[elen] = '\0';
    } else if (argc > 0 && argv[0]) {
        snprintf(exe_path, sizeof(exe_path), "%s", argv[0]);
    }

    X11Api x;
    if (!load_x11_api(&x)) {
        return 1;
    }

    Display *dpy = x.XOpenDisplay(NULL);
    if (!dpy) {
        fprintf(stderr, "Pochy: No se pudo abrir el servidor gráfico X11/XWayland ($DISPLAY).\n");
        return 1;
    }
    x.XSetErrorHandler(ignore_x11_error);

    int screen = x.XDefaultScreen(dpy);
    Window root = x.XRootWindow(dpy, screen);
    int scr_w = x.XDisplayWidth(dpy, screen);
    int scr_h = x.XDisplayHeight(dpy, screen);

    XVisualInfo vinfo;
    if (!find_argb_visual(&x, dpy, screen, &vinfo)) {
        fprintf(stderr, "Pochy: No se encontró visual ARGB de 32 bits (necesita compositor activo).\n");
        x.XCloseDisplay(dpy);
        return 1;
    }

    /* Load per-pet config & media */
    PochyConfig cfg;
    pochy_config_load_pet(pet_id, &cfg);

    PochyApp app;
    pochy_init(&app);
    app.target_size = cfg.target_size;
    app.bg_mode = cfg.bg_mode;
    app.white_threshold = cfg.white_threshold;
    app.bg_r = cfg.bg_r;
    app.bg_g = cfg.bg_g;
    app.bg_b = cfg.bg_b;
    app.bg_color_explicit = cfg.bg_color_explicit;

    bool loaded = false;
    if (cli_file && cli_file[0]) {
        loaded = pochy_load_file(&app, cli_file);
    }
    if (!loaded && cfg.image_path[0]) {
        loaded = pochy_load_file(&app, cfg.image_path);
    }
    if (!loaded) {
        pochy_load_builtin_mascot(&app);
    }

    /* Determine a guaranteed visible initial position using real monitor rects (XRandR) */
    int ptr_x = scr_w / 2;
    int ptr_y = scr_h / 2;
    {
        Window qroot = None, qchild = None;
        int rx = 0, ry = 0, wx = 0, wy = 0;
        unsigned int mask = 0;
        if (x.XQueryPointer(dpy, root, &qroot, &qchild, &rx, &ry, &wx, &wy, &mask)) {
            ptr_x = rx;
            ptr_y = ry;
        }
    }

    int win_x = ptr_x - app.disp_w / 2;
    int win_y = ptr_y - app.disp_h / 2;
    bool placed = false;

    if (x.XRRGetMonitors && x.XRRFreeMonitors) {
        int nmon = 0;
        XRRMonitorInfo *mons = x.XRRGetMonitors(dpy, root, True, &nmon);
        if (mons && nmon > 0) {
            /* 1) If we have a saved pos, verify its center lies inside an active monitor */
            if (cfg.has_pos) {
                int cx = cfg.win_x + app.disp_w / 2;
                int cy = cfg.win_y + app.disp_h / 2;
                for (int i = 0; i < nmon; i++) {
                    if (cx >= mons[i].x && cx < mons[i].x + mons[i].width &&
                        cy >= mons[i].y && cy < mons[i].y + mons[i].height) {
                        win_x = cfg.win_x;
                        win_y = cfg.win_y;
                        placed = true;
                        break;
                    }
                }
            }
            /* 2) Otherwise, clamp inside the monitor containing the pointer (or primary monitor) */
            if (!placed) {
                int best = 0;
                bool found_ptr_mon = false;
                for (int i = 0; i < nmon; i++) {
                    if (ptr_x >= mons[i].x && ptr_x < mons[i].x + mons[i].width &&
                        ptr_y >= mons[i].y && ptr_y < mons[i].y + mons[i].height) {
                        best = i;
                        found_ptr_mon = true;
                        break;
                    }
                    if (mons[i].primary) best = i;
                }
                int mx = mons[best].x, my = mons[best].y;
                int mw = mons[best].width, mh = mons[best].height;
                if (found_ptr_mon) {
                    win_x = ptr_x - app.disp_w / 2;
                    win_y = ptr_y - app.disp_h / 2;
                } else {
                    win_x = mx + (mw - app.disp_w) / 2;
                    win_y = my + (mh - app.disp_h) / 2;
                }
                if (win_x < mx + 12) win_x = mx + 12;
                if (win_y < my + 12) win_y = my + 12;
                if (win_x + app.disp_w > mx + mw - 12) win_x = mx + mw - app.disp_w - 12;
                if (win_y + app.disp_h > my + mh - 12) win_y = my + mh - app.disp_h - 12;
                placed = true;
            }
            x.XRRFreeMonitors(mons);
        }
    }

    if (!placed) {
        if (cfg.has_pos && cfg.win_x >= 0 && cfg.win_y >= 0 &&
            cfg.win_x <= scr_w - app.disp_w && cfg.win_y <= scr_h - app.disp_h) {
            win_x = cfg.win_x;
            win_y = cfg.win_y;
        } else {
            win_x = ptr_x - app.disp_w / 2;
            win_y = ptr_y - app.disp_h / 2;
            if (win_x < 0) win_x = 0;
            if (win_y < 0) win_y = 0;
        }
    }

    Colormap cmap = x.XCreateColormap(dpy, root, vinfo.visual, AllocNone);
    Cursor hand_cur = x.XCreateFontCursor(dpy, XC_hand2);
    Cursor cur_tl = x.XCreateFontCursor(dpy, XC_top_left_corner);
    Cursor cur_tr = x.XCreateFontCursor(dpy, XC_top_right_corner);
    Cursor cur_bl = x.XCreateFontCursor(dpy, XC_bottom_left_corner);
    Cursor cur_br = x.XCreateFontCursor(dpy, XC_bottom_right_corner);
    Cursor cur_h  = x.XCreateFontCursor(dpy, XC_sb_h_double_arrow);
    Cursor cur_v  = x.XCreateFontCursor(dpy, XC_sb_v_double_arrow);

    XSetWindowAttributes swa;
    memset(&swa, 0, sizeof(swa));
    swa.colormap = cmap;
    swa.background_pixel = 0;
    swa.border_pixel = 0;
    swa.cursor = hand_cur;
    swa.event_mask = ExposureMask | ButtonPressMask | ButtonReleaseMask |
                     PointerMotionMask | EnterWindowMask | LeaveWindowMask |
                     KeyPressMask | KeyReleaseMask | StructureNotifyMask;

    Window win = x.XCreateWindow(
        dpy, root, win_x, win_y,
        (unsigned int)app.disp_w, (unsigned int)app.disp_h,
        0, vinfo.depth, InputOutput, vinfo.visual,
        CWColormap | CWBackPixel | CWBorderPixel | CWCursor | CWEventMask,
        &swa
    );

    x.XStoreName(dpy, win, "Pochy");
    XClassHint *ch = x.XAllocClassHint();
    if (ch) {
        ch->res_name = "pochy";
        ch->res_class = "Pochy";
        x.XSetClassHint(dpy, win, ch);
        x.XFree(ch);
    }

    Atom wm_delete = x.XInternAtom(dpy, "WM_DELETE_WINDOW", False);
    Atom net_moveresize = x.XInternAtom(dpy, "_NET_WM_MOVERESIZE", False);
    x.XSetWMProtocols(dpy, win, &wm_delete, 1);

    apply_window_hints(&x, dpy, root, win, false);
    update_input_shape(&x, dpy, win, &app, false);

    GC gc = x.XCreateGC(dpy, win, 0, NULL);
    SurfaceBuf sb = {0};

    x.XMapWindow(dpy, win);
    x.XMoveWindow(dpy, win, win_x, win_y);
    apply_window_hints(&x, dpy, root, win, true);
    render_frame(&x, dpy, win, gc, vinfo.visual, vinfo.depth, &sb, &app, 0, false);

    /* Persist initial pet profile & register PID for multi-pet manager */
    int64_t my_pid = (int64_t)getpid();
    save_current_config(pet_id, &app, win_x, win_y);
    pochy_pet_register_running(pet_id, my_pid, (uintptr_t)win);

    int cur_frame = 0;
    uint64_t next_frame_ms = now_ms() + (uint64_t)(app.disp_frames ? app.disp_frames[0].delay_ms : 100);
    bool running = true;
    bool deleted_self = false;
    bool config_dirty = false;

    bool is_hovered = false;
    Window prev_focus = None;
    int prev_revert = RevertToPointerRoot;

    bool edit_mode = false;
    bool ctrl_held = false;
    bool resizing = false;
    int resize_dir_x = 0, resize_dir_y = 0;
    int resize_start_rx = 0, resize_start_ry = 0;
    int resize_start_size = 200;
    int live_resize_size = 200;
    int anchor_left = 0, anchor_top = 0, anchor_right = 0, anchor_bottom = 0;
    uint64_t last_resize_ms = 0;
    Cursor active_cur = hand_cur;

    AsyncDialog picker = { .kind = DIALOG_NONE, .pid = 0, .fd = -1, .len = 0 };
    int xfd = x.XConnectionNumber(dpy);

    while (running && !g_quit_signal) {
        while (x.XPending(dpy) > 0) {
            XEvent ev;
            x.XNextEvent(dpy, &ev);

            switch (ev.type) {
                case Expose:
                    render_frame(&x, dpy, win, gc, vinfo.visual, vinfo.depth, &sb, &app, cur_frame, edit_mode);
                    break;

                case EnterNotify:
                    is_hovered = true;
                    if (!resizing && ev.xcrossing.mode == NotifyNormal) {
                        Window cur_f = None;
                        int cur_rev = RevertToPointerRoot;
                        x.XGetInputFocus(dpy, &cur_f, &cur_rev);
                        if (cur_f != win && cur_f != None) {
                            prev_focus = cur_f;
                            prev_revert = cur_rev;
                        }
                        x.XSetInputFocus(dpy, win, RevertToPointerRoot, CurrentTime);
                        x.XFlush(dpy);
                    }
                    break;

                case LeaveNotify:
                    if (!resizing && ev.xcrossing.mode == NotifyNormal) {
                        is_hovered = false;
                        ctrl_held = false;
                        if (active_cur != hand_cur) {
                            active_cur = hand_cur;
                            x.XDefineCursor(dpy, win, hand_cur);
                        }
                        if (prev_focus != None && prev_focus != win) {
                            Window cur_f = None;
                            int cur_rev = RevertToPointerRoot;
                            x.XGetInputFocus(dpy, &cur_f, &cur_rev);
                            if (cur_f == win) {
                                x.XSetInputFocus(dpy, prev_focus, prev_revert, CurrentTime);
                                x.XFlush(dpy);
                            }
                            prev_focus = None;
                        }
                    }
                    break;

                case ConfigureNotify: {
                    if (!resizing) {
                        Window dummy = None;
                        int rx = 0, ry = 0;
                        if (x.XTranslateCoordinates(dpy, win, root, 0, 0, &rx, &ry, &dummy)) {
                            if (rx != win_x || ry != win_y) {
                                win_x = rx;
                                win_y = ry;
                                config_dirty = true;
                            }
                        }
                    }
                    break;
                }

                case ButtonPress: {
                    unsigned int btn = ev.xbutton.button;
                    if (btn == Button1 && edit_mode) {
                        int edx = 0, edy = 0;
                        detect_resize_edge(ev.xbutton.x, ev.xbutton.y, app.disp_w, app.disp_h, &edx, &edy);
                        if (edx != 0 || edy != 0) {
                            /* Dragging a border or corner handle in edit mode -> fast anchored resize */
                            resizing = true;
                            resize_dir_x = edx;
                            resize_dir_y = edy;
                            resize_start_rx = ev.xbutton.x_root;
                            resize_start_ry = ev.xbutton.y_root;
                            resize_start_size = app.target_size;
                            live_resize_size = app.target_size;
                            anchor_left = win_x;
                            anchor_top = win_y;
                            anchor_right = win_x + app.disp_w;
                            anchor_bottom = win_y + app.disp_h;
                            last_resize_ms = 0;
                        } else {
                            /* Clicking interior in edit mode -> still lets you drag/move smoothly */
                            x.XUngrabPointer(dpy, CurrentTime);
                            XEvent mev;
                            memset(&mev, 0, sizeof(mev));
                            mev.xclient.type = ClientMessage;
                            mev.xclient.window = win;
                            mev.xclient.message_type = net_moveresize;
                            mev.xclient.format = 32;
                            mev.xclient.data.l[0] = ev.xbutton.x_root;
                            mev.xclient.data.l[1] = ev.xbutton.y_root;
                            mev.xclient.data.l[2] = _NET_WM_MOVERESIZE_MOVE;
                            mev.xclient.data.l[3] = Button1;
                            mev.xclient.data.l[4] = 1;
                            x.XSendEvent(dpy, root, False,
                                         SubstructureRedirectMask | SubstructureNotifyMask, &mev);
                            x.XFlush(dpy);
                        }
                    } else if (btn == Button1) {
                        /* Normal left-click drag -> move window */
                        x.XUngrabPointer(dpy, CurrentTime);
                        XEvent mev;
                        memset(&mev, 0, sizeof(mev));
                        mev.xclient.type = ClientMessage;
                        mev.xclient.window = win;
                        mev.xclient.message_type = net_moveresize;
                        mev.xclient.format = 32;
                        mev.xclient.data.l[0] = ev.xbutton.x_root;
                        mev.xclient.data.l[1] = ev.xbutton.y_root;
                        mev.xclient.data.l[2] = _NET_WM_MOVERESIZE_MOVE;
                        mev.xclient.data.l[3] = Button1;
                        mev.xclient.data.l[4] = 1;
                        x.XSendEvent(dpy, root, False,
                                     SubstructureRedirectMask | SubstructureNotifyMask, &mev);
                        x.XFlush(dpy);
                    } else if (btn == Button3) {
                        /* Right click -> open file selector */
                        start_file_picker(&picker, app.current_path);
                    } else if (btn == Button2) {
                        /* Middle click -> close */
                        running = false;
                    } else if (btn == Button4 || btn == Button5) {
                        /* Mouse wheel -> resize smoothly around current center */
                        int old_w = app.disp_w;
                        int old_h = app.disp_h;
                        pochy_adjust_size(&app, btn == Button4 ? 10 : -10);
                        win_x += (old_w - app.disp_w) / 2;
                        win_y += (old_h - app.disp_h) / 2;
                        x.XMoveResizeWindow(dpy, win, win_x, win_y,
                                            (unsigned int)app.disp_w, (unsigned int)app.disp_h);
                        update_input_shape(&x, dpy, win, &app, edit_mode);
                        render_frame(&x, dpy, win, gc, vinfo.visual, vinfo.depth, &sb, &app, cur_frame, edit_mode);
                        config_dirty = true;
                    }
                    break;
                }

                case MotionNotify: {
                    if (resizing) {
                        uint64_t tnow = now_ms();
                        int dx = (ev.xmotion.x_root - resize_start_rx) * resize_dir_x;
                        int dy = (ev.xmotion.y_root - resize_start_ry) * resize_dir_y;
                        int delta = (resize_dir_x && resize_dir_y)
                                    ? (abs(dx) >= abs(dy) ? dx : dy)
                                    : (resize_dir_x ? dx : dy);
                        int wanted = resize_start_size + delta;
                        if (wanted < 48) wanted = 48;
                        if (wanted > 900) wanted = 900;
                        if (abs(wanted - live_resize_size) >= 2 && (tnow - last_resize_ms) >= 16) {
                            /* Fast single-frame opaque resize: zero lag even on long GIFs */
                            uint8_t *ov = NULL;
                            int nw = 0, nh = 0;
                            if (pochy_render_live_resize(&app, cur_frame, wanted, &ov, &nw, &nh)) {
                                last_resize_ms = tnow;
                                live_resize_size = wanted;
                                if (resize_dir_x < 0) win_x = anchor_right - nw;
                                else if (resize_dir_x > 0) win_x = anchor_left;
                                else win_x = (anchor_left + anchor_right - nw) / 2;

                                if (resize_dir_y < 0) win_y = anchor_bottom - nh;
                                else if (resize_dir_y > 0) win_y = anchor_top;
                                else win_y = (anchor_top + anchor_bottom - nh) / 2;

                                x.XMoveResizeWindow(dpy, win, win_x, win_y, (unsigned int)nw, (unsigned int)nh);
                                update_input_shape_rect(&x, dpy, win, nw, nh);
                                blit_raw_bgra(&x, dpy, win, gc, vinfo.visual, vinfo.depth, &sb, ov, nw, nh);
                                free(ov);
                            }
                        }
                    } else if (edit_mode) {
                        int edx = 0, edy = 0;
                        detect_resize_edge(ev.xmotion.x, ev.xmotion.y, app.disp_w, app.disp_h, &edx, &edy);
                        Cursor want = hand_cur;
                        if (edx < 0 && edy < 0) want = cur_tl;
                        else if (edx > 0 && edy < 0) want = cur_tr;
                        else if (edx < 0 && edy > 0) want = cur_bl;
                        else if (edx > 0 && edy > 0) want = cur_br;
                        else if (edx != 0) want = cur_h;
                        else if (edy != 0) want = cur_v;
                        if (want != active_cur) {
                            active_cur = want;
                            x.XDefineCursor(dpy, win, want);
                            x.XFlush(dpy);
                        }
                    }
                    break;
                }

                case ButtonRelease: {
                    if (resizing && ev.xbutton.button == Button1) {
                        int dx = (ev.xbutton.x_root - resize_start_rx) * resize_dir_x;
                        int dy = (ev.xbutton.y_root - resize_start_ry) * resize_dir_y;
                        int delta = (resize_dir_x && resize_dir_y)
                                    ? (abs(dx) >= abs(dy) ? dx : dy)
                                    : (resize_dir_x ? dx : dy);
                        int wanted = resize_start_size + delta;
                        if (wanted < 48) wanted = 48;
                        if (wanted > 900) wanted = 900;
                        if (wanted != app.target_size) {
                            pochy_set_size(&app, wanted);
                            if (resize_dir_x < 0) win_x = anchor_right - app.disp_w;
                            else if (resize_dir_x > 0) win_x = anchor_left;
                            else win_x = (anchor_left + anchor_right - app.disp_w) / 2;

                            if (resize_dir_y < 0) win_y = anchor_bottom - app.disp_h;
                            else if (resize_dir_y > 0) win_y = anchor_top;
                            else win_y = (anchor_top + anchor_bottom - app.disp_h) / 2;

                            x.XMoveResizeWindow(dpy, win, win_x, win_y,
                                                (unsigned int)app.disp_w, (unsigned int)app.disp_h);
                            update_input_shape(&x, dpy, win, &app, edit_mode);
                            render_frame(&x, dpy, win, gc, vinfo.visual, vinfo.depth, &sb, &app, cur_frame, edit_mode);
                        }
                        resizing = false;
                        config_dirty = true;
                    }
                    break;
                }

                case KeyRelease: {
                    KeySym ks = x.XLookupKeysym(&ev.xkey, 0);
                    if (ks == XK_Control_L || ks == XK_Control_R) {
                        bool is_repeat = false;
                        if (x.XPending(dpy) > 0) {
                            XEvent nev;
                            x.XPeekEvent(dpy, &nev);
                            if (nev.type == KeyPress &&
                                nev.xkey.time == ev.xkey.time &&
                                nev.xkey.keycode == ev.xkey.keycode) {
                                is_repeat = true;
                            }
                        }
                        if (!is_repeat) {
                            ctrl_held = false;
                        }
                    }
                    break;
                }

                case KeyPress: {
                    KeySym ks = x.XLookupKeysym(&ev.xkey, 0);
                    if (ks == XK_Control_L || ks == XK_Control_R) {
                        if (!ctrl_held && !resizing) {
                            ctrl_held = true;
                            edit_mode = !edit_mode;
                            if (!edit_mode) {
                                active_cur = hand_cur;
                                x.XDefineCursor(dpy, win, hand_cur);
                                next_frame_ms = now_ms() + (uint64_t)(app.disp_frames ? app.disp_frames[cur_frame % app.frame_count].delay_ms : 100);
                            }
                            update_input_shape(&x, dpy, win, &app, edit_mode);
                            render_frame(&x, dpy, win, gc, vinfo.visual, vinfo.depth, &sb, &app, cur_frame, edit_mode);
                            config_dirty = true;
                        }
                    } else if (ks == XK_Escape) {
                        if (edit_mode) {
                            edit_mode = false;
                            resizing = false;
                            active_cur = hand_cur;
                            x.XDefineCursor(dpy, win, hand_cur);
                            update_input_shape(&x, dpy, win, &app, false);
                            render_frame(&x, dpy, win, gc, vinfo.visual, vinfo.depth, &sb, &app, cur_frame, false);
                            next_frame_ms = now_ms() + (uint64_t)(app.disp_frames ? app.disp_frames[cur_frame % app.frame_count].delay_ms : 100);
                        } else {
                            running = false;
                        }
                    } else if (ks == XK_q || ks == XK_Q ||
                               ((ks == XK_x || ks == XK_X) && is_hovered)) {
                        running = false;
                    } else if (ks == XK_c || ks == XK_C) {
                        uint8_t dr = app.bg_r, dg = app.bg_g, db = app.bg_b;
                        if (!app.bg_color_explicit) {
                            pochy_detect_border_color(&app, &dr, &dg, &db);
                        }
                        start_color_picker(&picker, dr, dg, db);
                    } else if (ks == XK_o || ks == XK_O) {
                        save_current_config(pet_id, &app, win_x, win_y);
                        start_pet_manager(&picker, false);
                    } else if (ks == XK_w || ks == XK_W) {
                        int old_w = app.disp_w, old_h = app.disp_h;
                        pochy_cycle_bg_mode(&app);
                        win_x += (old_w - app.disp_w) / 2;
                        win_y += (old_h - app.disp_h) / 2;
                        x.XMoveResizeWindow(dpy, win, win_x, win_y,
                                            (unsigned int)app.disp_w, (unsigned int)app.disp_h);
                        update_input_shape(&x, dpy, win, &app, edit_mode);
                        render_frame(&x, dpy, win, gc, vinfo.visual, vinfo.depth, &sb, &app, cur_frame, edit_mode);
                        config_dirty = true;
                    } else if (ks == XK_plus || ks == XK_equal || ks == XK_KP_Add) {
                        int old_w = app.disp_w, old_h = app.disp_h;
                        pochy_adjust_threshold(&app, 6);
                        win_x += (old_w - app.disp_w) / 2;
                        win_y += (old_h - app.disp_h) / 2;
                        x.XMoveResizeWindow(dpy, win, win_x, win_y,
                                            (unsigned int)app.disp_w, (unsigned int)app.disp_h);
                        update_input_shape(&x, dpy, win, &app, edit_mode);
                        render_frame(&x, dpy, win, gc, vinfo.visual, vinfo.depth, &sb, &app, cur_frame, edit_mode);
                        config_dirty = true;
                    } else if (ks == XK_minus || ks == XK_KP_Subtract) {
                        int old_w = app.disp_w, old_h = app.disp_h;
                        pochy_adjust_threshold(&app, -6);
                        win_x += (old_w - app.disp_w) / 2;
                        win_y += (old_h - app.disp_h) / 2;
                        x.XMoveResizeWindow(dpy, win, win_x, win_y,
                                            (unsigned int)app.disp_w, (unsigned int)app.disp_h);
                        update_input_shape(&x, dpy, win, &app, edit_mode);
                        render_frame(&x, dpy, win, gc, vinfo.visual, vinfo.depth, &sb, &app, cur_frame, edit_mode);
                        config_dirty = true;
                    } else if (ks == XK_r || ks == XK_R) {
                        int old_w = app.disp_w, old_h = app.disp_h;
                        pochy_set_size(&app, 200);
                        win_x += (old_w - app.disp_w) / 2;
                        win_y += (old_h - app.disp_h) / 2;
                        x.XMoveResizeWindow(dpy, win, win_x, win_y,
                                            (unsigned int)app.disp_w, (unsigned int)app.disp_h);
                        update_input_shape(&x, dpy, win, &app, edit_mode);
                        render_frame(&x, dpy, win, gc, vinfo.visual, vinfo.depth, &sb, &app, cur_frame, edit_mode);
                        config_dirty = true;
                    }
                    break;
                }

                case ClientMessage:
                    if ((Atom)ev.xclient.data.l[0] == wm_delete) {
                        running = false;
                    }
                    break;

                default:
                    break;
            }
        }

        /* Check async dialog result (file, color, multi-pet manager, or delete picker) */
        if (picker.pid > 0) {
            DialogKind dkind = DIALOG_NONE;
            char result[4096] = "";
            int dres = poll_async_dialog(&picker, &dkind, result, sizeof(result));
            if (dres != 0) {
                if (dkind == DIALOG_FILE && dres == 1 && result[0]) {
                    int old_w = app.disp_w, old_h = app.disp_h;
                    if (pochy_load_file(&app, result)) {
                        uint8_t dr = 255, dg = 255, db = 255;
                        pochy_detect_border_color(&app, &dr, &dg, &db);
                        pochy_set_bg_color(&app, dr, dg, db,
                                           app.has_native_alpha ? POCHY_BG_OFF : POCHY_BG_SMART,
                                           false);
                        cur_frame = 0;
                        win_x += (old_w - app.disp_w) / 2;
                        win_y += (old_h - app.disp_h) / 2;
                        x.XMoveResizeWindow(dpy, win, win_x, win_y,
                                            (unsigned int)app.disp_w, (unsigned int)app.disp_h);
                        update_input_shape(&x, dpy, win, &app, edit_mode);
                        render_frame(&x, dpy, win, gc, vinfo.visual, vinfo.depth, &sb, &app, 0, edit_mode);
                        next_frame_ms = now_ms() + (uint64_t)app.disp_frames[0].delay_ms;
                        save_current_config(pet_id, &app, win_x, win_y);
                        config_dirty = false;

                        /* Immediately open background color selector pre-filled with detected border color */
                        start_color_picker(&picker, dr, dg, db);
                    }
                } else if (dkind == DIALOG_COLOR) {
                    int old_w = app.disp_w, old_h = app.disp_h;
                    uint8_t cr = 255, cg = 255, cb = 255;
                    if (dres == 1 && parse_color_string(result, &cr, &cg, &cb)) {
                        pochy_set_bg_color(&app, cr, cg, cb, POCHY_BG_SMART, true);
                    } else {
                        /* Cancel -> keep original background/alpha untouched */
                        pochy_set_bg_color(&app, app.bg_r, app.bg_g, app.bg_b, POCHY_BG_OFF, false);
                    }
                    win_x += (old_w - app.disp_w) / 2;
                    win_y += (old_h - app.disp_h) / 2;
                    x.XMoveResizeWindow(dpy, win, win_x, win_y,
                                        (unsigned int)app.disp_w, (unsigned int)app.disp_h);
                    update_input_shape(&x, dpy, win, &app, edit_mode);
                    render_frame(&x, dpy, win, gc, vinfo.visual, vinfo.depth, &sb, &app, cur_frame, edit_mode);
                    save_current_config(pet_id, &app, win_x, win_y);
                    config_dirty = false;
                } else if (dkind == DIALOG_MANAGER) {
                    if (dres == 2) {
                        if (strcmp(result, "Añadir nuevo") == 0) {
                            int new_id = pochy_pets_create_new();
                            if (exe_path[0]) spawn_pet_instance(exe_path, new_id);
                        } else if (strcmp(result, "Eliminar...") == 0) {
                            start_pet_manager(&picker, true);
                        }
                    } else if (dres == 1) {
                        PochyPetInfo pets[64];
                        int npets = pochy_pets_list(pets, 64);
                        for (int i = 0; i < npets; i++) {
                            bool want_open = id_in_pipe_list(result, pets[i].id);
                            if (want_open && !pets[i].is_running) {
                                if (exe_path[0]) spawn_pet_instance(exe_path, pets[i].id);
                            } else if (!want_open && pets[i].is_running) {
                                if (pets[i].id == pet_id) {
                                    running = false;
                                } else if (pets[i].pid > 1) {
                                    kill((pid_t)pets[i].pid, SIGTERM);
                                }
                            }
                        }
                    }
                } else if (dkind == DIALOG_DELETE && dres == 1 && result[0]) {
                    PochyPetInfo pets[64];
                    int npets = pochy_pets_list(pets, 64);
                    for (int i = 0; i < npets; i++) {
                        if (!id_in_pipe_list(result, pets[i].id)) continue;
                        if (pets[i].id == pet_id) {
                            deleted_self = true;
                            running = false;
                        } else {
                            if (pets[i].is_running && pets[i].pid > 1) {
                                kill((pid_t)pets[i].pid, SIGTERM);
                                struct timespec ts_wait = { 0, 80000000L };
                                nanosleep(&ts_wait, NULL);
                            }
                            pochy_pet_delete_files(pets[i].id);
                        }
                    }
                }
            }
        }

        if (!running || g_quit_signal) break;

        /* Advance animation if multi-frame and NOT paused in edit mode */
        uint64_t t = now_ms();
        int timeout_ms = 250;
        if (app.frame_count > 1 && !edit_mode) {
            if (t >= next_frame_ms) {
                cur_frame = (cur_frame + 1) % app.frame_count;
                render_frame(&x, dpy, win, gc, vinfo.visual, vinfo.depth, &sb, &app, cur_frame, false);
                int delay = app.disp_frames[cur_frame].delay_ms;
                next_frame_ms = t + (uint64_t)(delay > 10 ? delay : 50);
            }
            uint64_t rem = next_frame_ms > t ? (next_frame_ms - t) : 1;
            timeout_ms = rem > 250 ? 250 : (int)rem;
        }

        if (config_dirty && !deleted_self) {
            save_current_config(pet_id, &app, win_x, win_y);
            config_dirty = false;
        }

        struct pollfd pfds[2];
        int nfds = 1;
        pfds[0].fd = xfd;
        pfds[0].events = POLLIN;
        if (picker.pid > 0 && picker.fd >= 0) {
            pfds[1].fd = picker.fd;
            pfds[1].events = POLLIN;
            nfds = 2;
        }
        poll(pfds, (nfds_t)nfds, timeout_ms);
    }

    if (picker.pid > 0) {
        if (picker.fd >= 0) close(picker.fd);
        kill(picker.pid, SIGTERM);
        waitpid(picker.pid, NULL, 0);
    }

    if (deleted_self) {
        pochy_pet_delete_files(pet_id);
    } else {
        save_current_config(pet_id, &app, win_x, win_y);
        pochy_pet_unregister_running(pet_id, my_pid);
    }
    surface_free(&x, &sb);
    x.XFreeGC(dpy, gc);
    x.XDestroyWindow(dpy, win);
    x.XCloseDisplay(dpy);
    pochy_destroy(&app);
    return 0;
}
