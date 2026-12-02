/* Capa de Linux del escritorio remoto de ZunzunOS (docs/REMOTO.md).

   El programa user/apps/remoto.c es el mismo en ZunzunOS y en Linux: aqui se atienden sus "llamadas al sistema"
   (sc5, las mismas que atiende el nucleo de ZunzunOS) con lo que da Linux:
     ventanas, teclado y raton ... Xlib (XIM para los acentos), XShm para pintar
     ver la pantalla .............. XShm (XShmGetImage de la ventana raiz)
     controlar el equipo .......... XTest (teclas por posicion: codigo HID -> codigo de Linux -> X)
     puntero ...................... XFixes (forma e imagen del puntero)
     portapapeles ................. selecciones X11 (texto, imagenes PNG y archivos: x-special/gnome-copied-files,
                                    x-special/mate-copied-files y text/uri-list), con INCR para lo grande; XFixes avisa de
                                    los cambios
     sonido ....................... PulseAudio (tambien en PipeWire con pipewire-pulse): se oye por la salida y se
                                    graba "lo que suena" del monitor (@DEFAULT_MONITOR@)
     archivos, red, hilos ......... POSIX
   Las rutas de ZunzunOS se llevan a las de Linux: /sys/ZUNZUN -> ~/.config/zzremoto, /sys/DOCS -> la carpeta de
   Documentos, /rd/tmp -> $XDG_RUNTIME_DIR/zzremoto, /cache -> ~/.cache/zzremoto, /autostart -> ~/.config/autostart; el
   resto, tal cual.
   Codigo propio; usa las bibliotecas del sistema (Xlib, Xext, Xtst, Xfixes, libpulse). Licencia 0BSD. */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <time.h>
#include <dirent.h>
#include <signal.h>
#include <math.h>
#include <malloc.h>
#include <link.h>
#include <locale.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <sys/random.h>
#include <sys/wait.h>
#include <sys/statvfs.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/Xatom.h>
#include <X11/keysym.h>
#include <X11/extensions/XShm.h>
#include <X11/extensions/XTest.h>
#include <X11/extensions/Xfixes.h>
#include <pulse/simple.h>
#include <pulse/error.h>

typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64; typedef int32_t i32;
/* estructuras como en user/lib/z.h */
typedef struct { u32 type, win; i32 x, y; u32 key, ch, mods, btn; } zevent;
enum { ZEV_NONE, ZEV_KEY, ZEV_KEYUP, ZEV_MOVE, ZEV_DOWN, ZEV_UP, ZEV_WHEEL, ZEV_CLOSE, ZEV_RESIZE, ZEV_FOCUS, ZEV_BLUR, ZEV_WINLIST, ZEV_ENTER, ZEV_LEAVE, ZEV_THEME, ZEV_JOY, ZEV_REDRAW };
#define WF_DECOR 1
#define WF_RESIZE 2
#define WF_POPUP 16
typedef struct { i32 x, y, w, h; u32 flags; u64 title; } zwincfg;
typedef struct { u32 id; i32 x, y, w, h; u32 flags, state; u64 canvas; char title[64]; int pid; } zwininfo;
typedef struct { u64 size; u32 is_dir; u32 mtime; char name[256]; } zdirent;
typedef struct { int pid; int threads; char name[32]; u64 mem_kb; u64 cpu; } zproc;
typedef struct { u64 mem_total, mem_free, uptime_ms; u32 scr_w, scr_h, nproc, boot_mode; char cpu[49]; char pad[7]; u64 tsc_khz; int layout; u8 hwmac[6], pad2[2]; } zsys;
typedef struct { char name[16]; char fstype[8]; char label[16]; u64 total, free_b; char dev[16]; u32 ro, pad; } zmount;
typedef struct { u8 mac[6]; u8 up, dhcp, local; u32 ip, mask, gw, dns; u64 rxp, txp, rxb, txb; char name[8]; char kind[16]; } znet;
typedef struct { u32 acc, inact, border, ttxt, ttxt2, close, d1, d2, panel1, panel2, ui_acc, ui_acc2, ui_bg, ui_panel, ui_line, ui_text, ui_muted, ui_white; u32 title_sc, text_sc, panel_top, menu_grid, icon_sc, show_icons, motif, lang, gen; } ztheme;
extern ztheme TH;
#define E_NOENT -2
#define E_IO -5
#define E_ACCES -13
#define E_INVAL -22
#define E_NOSYS -38
#define E_TIMEOUT -110
#define E_CONN -111
int z_png_encode(const u32 *px, int w, int h, u8 **out, long *n); int z_png_decode(const u8 *d, long n, u32 **out, int *w, int *h);
void zc_seed(const void *d, int n);
int z_app_main(const char *args);

#define MIN_(a, b) ((a) < (b) ? (a) : (b))
static char g_args[1024], self_exe[600];
static int zerr(void) { int e = errno; return e == ENOENT ? E_NOENT : e == EACCES || e == EPERM ? E_ACCES : e == EEXIST ? -17 : e == ENOTDIR ? -20 : e == EISDIR ? -21 : e == ENOSPC ? -28 : e == ENOTEMPTY ? -39 : E_IO; }
u64 z_cycles(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (u64)t.tv_sec * 1000000000ull + t.tv_nsec; }
static u64 now_ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (u64)t.tv_sec * 1000 + t.tv_nsec / 1000000; }
/* matematicas (en ZunzunOS son de x87) */
double z_sqrt(double x) { return sqrt(x); } double z_sin(double x) { return sin(x); } double z_cos(double x) { return cos(x); } double z_tan(double x) { return tan(x); }
double z_atan(double x) { return atan(x); } double z_ln(double x) { return log(x); } double z_exp(double x) { return exp(x); } double z_pow(double a, double b) { return pow(a, b); } double z_floor(double x) { return floor(x); }
size_t z_msize(void *v) { return v ? malloc_usable_size(v) : 0; }
char *strncpy0(char *d, const char *s, size_t n);

/* ---------- textos fijos del programa (para traducirlos al pintarlos, como en ZunzunOS) ---------- */
static struct { uintptr_t a, b; } ro[8]; static int nro;
static int phdr_cb(struct dl_phdr_info *i, size_t sz, void *d) {
    if (i->dlpi_name && i->dlpi_name[0]) return 0;   /* solo el programa */
    for (int k = 0; k < i->dlpi_phnum && nro < 8; k++) { const ElfW(Phdr) *p = &i->dlpi_phdr[k]; if (p->p_type == PT_LOAD && !(p->p_flags & PF_W)) { ro[nro].a = i->dlpi_addr + p->p_vaddr; ro[nro].b = ro[nro].a + p->p_memsz; nro++; } }
    return 1; }
/* sesion Wayland: la pantalla y el control solo se pueden hacer en X11 (en Wayland, X11 solo ve sus propias ventanas) */
int zl_wayland(void) { const char *t = getenv("XDG_SESSION_TYPE"), *w = getenv("WAYLAND_DISPLAY"); return (t && !strcmp(t, "wayland")) || (w && *w); }
int zl_is_ro(const void *p) { uintptr_t x = (uintptr_t)p; for (int i = 0; i < nro; i++) if (x >= ro[i].a && x < ro[i].b) return 1; return 0; }

/* ---------- rutas de ZunzunOS -> Linux ---------- */
static char home[300], cfgdir[400], docsdir[400], rundir[400], cachedir[400];
static void mkpath(const char *p) { char b[600]; snprintf(b, sizeof b, "%s", p); for (char *q = b + 1; *q; q++) if (*q == '/') { *q = 0; mkdir(b, 0700); *q = '/'; } mkdir(b, 0700); }
static void xdg_docs(void) {
    snprintf(docsdir, sizeof docsdir, "%s/Documentos", home); char f[400]; snprintf(f, sizeof f, "%s/.config/user-dirs.dirs", home); FILE *u = fopen(f, "r"); int found = 0;
    if (u) { char l[600]; while (fgets(l, sizeof l, u)) if (!strncmp(l, "XDG_DOCUMENTS_DIR=\"", 19)) { char *v = l + 19, *e = strchr(v, '"'); if (e) *e = 0; if (!strncmp(v, "$HOME", 5)) snprintf(docsdir, sizeof docsdir, "%s%s", home, v + 5); else snprintf(docsdir, sizeof docsdir, "%s", v); found = 1; } fclose(u); }
    struct stat st; if (!found && stat(docsdir, &st)) { snprintf(docsdir, sizeof docsdir, "%s/Documents", home); if (stat(docsdir, &st)) snprintf(docsdir, sizeof docsdir, "%s", home); } }
static void paths_init(void) {
    const char *h = getenv("HOME"); snprintf(home, sizeof home, "%s", h ? h : "/tmp");
    const char *c = getenv("XDG_CONFIG_HOME"); if (c && *c) snprintf(cfgdir, sizeof cfgdir, "%s/zzremoto", c); else snprintf(cfgdir, sizeof cfgdir, "%s/.config/zzremoto", home);
    const char *r = getenv("XDG_RUNTIME_DIR"); if (r && *r) snprintf(rundir, sizeof rundir, "%s/zzremoto", r); else snprintf(rundir, sizeof rundir, "/tmp/zzremoto-%d", (int)getuid());
    const char *k = getenv("XDG_CACHE_HOME"); if (k && *k) snprintf(cachedir, sizeof cachedir, "%s/zzremoto", k); else snprintf(cachedir, sizeof cachedir, "%s/.cache/zzremoto", home);
    xdg_docs(); mkpath(cfgdir); mkpath(rundir); mkpath(cachedir); }
static const char *zpath(const char *p, char *o) {
    static const struct { const char *z; int k; } M[] = {{"/sys/ZUNZUN", 0}, {"/sys/DOCS", 1}, {"/rd/tmp", 2}, {"/cache", 3}, {"/autostart", 4}};
    for (int i = 0; i < 5; i++) { int l = strlen(M[i].z); if (!strncmp(p, M[i].z, l) && (p[l] == 0 || p[l] == '/')) { char as[400]; snprintf(as, sizeof as, "%s/autostart", cfgdir); char *sl = strrchr(as, '/'); *sl = 0; sl = strrchr(as, '/'); snprintf(sl, sizeof as - (sl - as), "/autostart");
            const char *b = M[i].k == 0 ? cfgdir : M[i].k == 1 ? docsdir : M[i].k == 2 ? rundir : M[i].k == 3 ? cachedir : as; snprintf(o, 1024, "%s%s", b, p + l); return o; } }
    if (!strncmp(p, "/rd/bin/", 8)) { snprintf(o, 1024, "%s", self_exe); return o; }
    snprintf(o, 1024, "%s", p); return o; }

/* ---------- teclas: HID (lo que usa ZunzunOS) <-> codigo de Linux (evdev; en X es ese + 8) ---------- */
static const u8 HID2EV[256] = {
    [0x04] = 30, 48, 46, 32, 18, 33, 34, 35, 23, 36, 37, 38, 50, 49, 24, 25, 16, 19, 31, 20, 22, 47, 17, 45, 21, 44,   /* a-z */
    [0x1E] = 2, 3, 4, 5, 6, 7, 8, 9, 10, 11,                                                                         /* 1-0 */
    [0x28] = 28, 1, 14, 15, 57, 12, 13, 26, 27, 43, 43, 39, 40, 41, 51, 52, 53, 58,                                  /* Intro... Bloq Mayus */
    [0x3A] = 59, 60, 61, 62, 63, 64, 65, 66, 67, 68, 87, 88,                                                         /* F1-F12 */
    [0x46] = 99, 70, 119, 110, 102, 104, 111, 107, 109, 106, 105, 108, 103,                                          /* Impr Pant ... arriba */
    [0x53] = 69, 98, 55, 74, 78, 96, 79, 80, 81, 75, 76, 77, 71, 72, 73, 82, 83,                                     /* teclado numerico */
    [0x64] = 86, 127, 116, 117,                                                                                       /* <> (102), menu, encender, = */
    [0x7F] = 113, 115, 114,                                                                                           /* silencio, volumen */
    [0xE0] = 29, 42, 56, 125, 97, 54, 100, 126 };                                                                     /* Ctrl, Mayus, Alt, Windows */
static u8 EV2HID[256];
static void keys_init(void) { for (int h = 255; h >= 0; h--) if (HID2EV[h]) EV2HID[HID2EV[h]] = h; EV2HID[43] = 0x31; }   /* la tecla junto a Intro (c en espanol) es 0x31 en ZunzunOS */

/* ---------- ventanas ---------- */
typedef struct { int used, id, x, y, w, h, full, popup, nocur, rawkb, grabbed, mapped; u32 flags; Window xw; XImage *img; XShmSegmentInfo shm; int has_shm; u32 *px; XIC ic; char title[64]; } zlw_t;
#define MAXW 32
static Display *D; static int scr; static Window root; static Visual *vis; static int depth; static GC gc; static XIM xim; static int use_shm;
static zlw_t W[MAXW]; static int next_id = 1;
static Atom A_DEL, A_PROTO, A_NAME, A_UTF8, A_STATE, A_FULL, A_MAXH, A_MAXV, A_TYPE, A_DIALOG;
static zevent Q[512]; static int qh, qt; static Cursor blank;
static void qpush(zevent e) { int n = (qt + 1) % 512; if (n == qh) return; Q[qt] = e; qt = n; }
static zlw_t *wget(int id) { for (int i = 0; i < MAXW; i++) if (W[i].used && W[i].id == id) return &W[i]; return 0; }
static zlw_t *wfind(Window xw) { for (int i = 0; i < MAXW; i++) if (W[i].used && W[i].xw == xw) return &W[i]; return 0; }
static int x_ok(void) { if (D) return 1; D = XOpenDisplay(0); if (!D) { fprintf(stderr, "zzremoto: no hay pantalla X (DISPLAY)\n"); return 0; }
    scr = DefaultScreen(D); root = RootWindow(D, scr); vis = DefaultVisual(D, scr); depth = DefaultDepth(D, scr); gc = DefaultGC(D, scr); use_shm = XShmQueryExtension(D);
    A_DEL = XInternAtom(D, "WM_DELETE_WINDOW", 0); A_PROTO = XInternAtom(D, "WM_PROTOCOLS", 0); A_NAME = XInternAtom(D, "_NET_WM_NAME", 0); A_UTF8 = XInternAtom(D, "UTF8_STRING", 0);
    A_STATE = XInternAtom(D, "_NET_WM_STATE", 0); A_FULL = XInternAtom(D, "_NET_WM_STATE_FULLSCREEN", 0); A_MAXH = XInternAtom(D, "_NET_WM_STATE_MAXIMIZED_HORZ", 0); A_MAXV = XInternAtom(D, "_NET_WM_STATE_MAXIMIZED_VERT", 0);
    A_TYPE = XInternAtom(D, "_NET_WM_WINDOW_TYPE", 0); A_DIALOG = XInternAtom(D, "_NET_WM_WINDOW_TYPE_DIALOG", 0);
    setlocale(LC_CTYPE, ""); XSetLocaleModifiers(""); xim = XOpenIM(D, 0, 0, 0); if (!xim) { XSetLocaleModifiers("@im=none"); xim = XOpenIM(D, 0, 0, 0); }
    static char z[8]; Pixmap p = XCreateBitmapFromData(D, root, z, 1, 1); XColor c; memset(&c, 0, sizeof c); blank = XCreatePixmapCursor(D, p, p, &c, &c, 0, 0); XFreePixmap(D, p);
    return 1; }
static int shm_err; static int shm_handler(Display *d, XErrorEvent *e) { shm_err = 1; return 0; }
static void canvas_free(zlw_t *w) {
    if (!w->img) return;
    if (w->has_shm) { XShmDetach(D, &w->shm); XSync(D, 0); w->img->data = 0; XDestroyImage(w->img); shmdt(w->shm.shmaddr); } else { w->img->data = 0; XDestroyImage(w->img); free(w->px); }
    w->img = 0; w->px = 0; }
static void canvas_new(zlw_t *w, int cw, int ch) {
    canvas_free(w); w->w = cw; w->h = ch; w->has_shm = 0;
    if (use_shm) { XShmSegmentInfo *s = &w->shm; w->img = XShmCreateImage(D, vis, depth, ZPixmap, 0, s, cw, ch);
        if (w->img) { s->shmid = shmget(IPC_PRIVATE, (size_t)w->img->bytes_per_line * ch, IPC_CREAT | 0600); s->shmaddr = s->shmid >= 0 ? shmat(s->shmid, 0, 0) : (char *)-1;
            if (s->shmaddr != (char *)-1) { w->img->data = s->shmaddr; s->readOnly = 0; shm_err = 0; XErrorHandler old = XSetErrorHandler(shm_handler); XShmAttach(D, s); XSync(D, 0); XSetErrorHandler(old); shmctl(s->shmid, IPC_RMID, 0);
                if (!shm_err && w->img->bits_per_pixel == 32) { w->has_shm = 1; w->px = (u32 *)s->shmaddr; memset(w->px, 0, (size_t)cw * ch * 4); return; }
                shmdt(s->shmaddr); }
            w->img->data = 0; XDestroyImage(w->img); w->img = 0; } }
    w->px = calloc((size_t)cw * ch, 4); w->img = XCreateImage(D, vis, depth, ZPixmap, 0, (char *)w->px, cw, ch, 32, cw * 4); }
static void set_title(zlw_t *w, const char *t) { snprintf(w->title, 64, "%s", t); XChangeProperty(D, w->xw, A_NAME, A_UTF8, 8, PropModeReplace, (const u8 *)t, strlen(t)); XStoreName(D, w->xw, t); }
static void net_state(zlw_t *w, Atom a, int on) { XEvent e; memset(&e, 0, sizeof e); e.xclient.type = ClientMessage; e.xclient.window = w->xw; e.xclient.message_type = A_STATE; e.xclient.format = 32; e.xclient.data.l[0] = on ? 1 : 0; e.xclient.data.l[1] = a; e.xclient.data.l[2] = 0; e.xclient.data.l[3] = 1;
    XSendEvent(D, root, 0, SubstructureRedirectMask | SubstructureNotifyMask, &e); }
static int w_create(zwincfg *c, const char *title) {
    if (!x_ok()) return E_IO; zlw_t *w = 0; for (int i = 0; i < MAXW; i++) if (!W[i].used) { w = &W[i]; break; } if (!w) return -12;
    memset(w, 0, sizeof *w); w->used = 1; w->id = next_id++; w->flags = c->flags; int sw = DisplayWidth(D, scr), sh = DisplayHeight(D, scr);
    w->full = (c->flags & WF_POPUP) && c->x == 0 && c->y == 0 && c->w >= sw && c->h >= sh; w->popup = (c->flags & WF_POPUP) && !w->full;
    int x = c->x < 0 ? (sw - c->w) / 2 : c->x, y = c->y < 0 ? (sh - c->h) / 2 : c->y; if (c->x < 0 && c->y == 0 && sh > c->h + 60) y = 30;
    XSetWindowAttributes a; memset(&a, 0, sizeof a); a.override_redirect = w->popup; a.background_pixel = BlackPixel(D, scr);
    a.event_mask = ExposureMask | KeyPressMask | KeyReleaseMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask | StructureNotifyMask | FocusChangeMask | EnterWindowMask | LeaveWindowMask;
    w->xw = XCreateWindow(D, root, x, y, c->w, c->h, 0, depth, InputOutput, vis, CWOverrideRedirect | CWBackPixel | CWEventMask, &a);
    w->x = x; w->y = y; canvas_new(w, c->w, c->h);
    XSetWMProtocols(D, w->xw, &A_DEL, 1); set_title(w, title);
    XSizeHints *h = XAllocSizeHints(); h->flags = USPosition | PPosition; h->x = x; h->y = y; if (!(c->flags & WF_RESIZE) && !w->full) { h->flags |= PMinSize | PMaxSize; h->min_width = h->max_width = c->w; h->min_height = h->max_height = c->h; } XSetWMNormalHints(D, w->xw, h); XFree(h);
    XClassHint ch; ch.res_name = "zzremoto"; ch.res_class = "Zzremoto"; XSetClassHint(D, w->xw, &ch);
    if (w->full) XChangeProperty(D, w->xw, A_STATE, XA_ATOM, 32, PropModeReplace, (u8 *)&A_FULL, 1);
    if (xim) w->ic = XCreateIC(xim, XNInputStyle, XIMPreeditNothing | XIMStatusNothing, XNClientWindow, w->xw, XNFocusWindow, w->xw, NULL);
    XMapRaised(D, w->xw); XFlush(D); return w->id; }   /* sin tomar el foco: el aviso del servicio no debe quitarselo al programa que se controla */
static void w_present(zlw_t *w, int x, int y, int cw, int ch) {
    if (!w->img) return; if (cw <= 0 || ch <= 0) { x = y = 0; cw = w->w; ch = w->h; }
    if (x < 0) { cw += x; x = 0; } if (y < 0) { ch += y; y = 0; } if (x + cw > w->w) cw = w->w - x; if (y + ch > w->h) ch = w->h - y; if (cw <= 0 || ch <= 0) return;
    if (w->has_shm) XShmPutImage(D, w->xw, gc, w->img, x, y, x, y, cw, ch, 0); else XPutImage(D, w->xw, gc, w->img, x, y, x, y, cw, ch); XFlush(D); }
static void w_destroy(zlw_t *w) { if (w->grabbed) XUngrabKeyboard(D, CurrentTime); if (w->ic) XDestroyIC(w->ic); canvas_free(w); XDestroyWindow(D, w->xw); XFlush(D); w->used = 0; }
static u32 x_mods(unsigned st) { return (st & ShiftMask ? 1 : 0) | (st & ControlMask ? 2 : 0) | (st & Mod1Mask ? 4 : 0); }
static u32 x_btns(unsigned st) { return (st & Button1Mask ? 1 : 0) | (st & Button3Mask ? 2 : 0) | (st & Button2Mask ? 4 : 0); }
static void x_event(XEvent *ev) {
    if (XFilterEvent(ev, None)) return;
    zlw_t *w = wfind(ev->xany.window); if (!w) return; zevent e; memset(&e, 0, sizeof e); e.win = w->id;
    switch (ev->type) {
    case Expose: w_present(w, ev->xexpose.x, ev->xexpose.y, ev->xexpose.width, ev->xexpose.height); return;
    case ConfigureNotify: { int nw = ev->xconfigure.width, nh = ev->xconfigure.height; Window ch; XTranslateCoordinates(D, w->xw, root, 0, 0, &w->x, &w->y, &ch);
        if ((nw != w->w || nh != w->h) && ((w->flags & WF_RESIZE) || w->full)) { e.type = ZEV_RESIZE; e.x = nw; e.y = nh; qpush(e); } return; }
    case KeyPress: case KeyRelease: {
        XKeyEvent *k = &ev->xkey; int ev_code = k->keycode - 8; e.key = ev_code >= 0 && ev_code < 256 ? EV2HID[ev_code] : 0; e.mods = x_mods(k->state);
        if (ev->type == KeyRelease) { e.type = ZEV_KEYUP; if (e.key) qpush(e); return; }
        e.type = ZEV_KEY; char buf[64]; KeySym ks = 0; Status st = 0; int n = w->ic ? Xutf8LookupString(w->ic, k, buf, sizeof buf - 1, &ks, &st) : XLookupString(k, buf, sizeof buf - 1, &ks, 0);
        if (n < 0) n = 0; buf[n] = 0; u32 ch = 0; const u8 *s = (const u8 *)buf;
        if (n) { u32 c = s[0]; if (c >= 0xF0 && n >= 4) c = (c & 7) << 18 | (s[1] & 63) << 12 | (s[2] & 63) << 6 | (s[3] & 63); else if (c >= 0xE0 && n >= 3) c = (c & 15) << 12 | (s[1] & 63) << 6 | (s[2] & 63); else if (c >= 0xC0 && n >= 2) c = (c & 31) << 6 | (s[1] & 63); ch = c; }
        if (ks == XK_Return || ks == XK_KP_Enter) ch = '\n'; else if (ks == XK_BackSpace) ch = 8; else if (ks == XK_Tab || ks == XK_ISO_Left_Tab) ch = '\t'; else if (ks == XK_Escape) ch = 27; else if (ks == XK_Delete || ks == XK_KP_Delete) ch = 127;
        else if ((k->state & ControlMask) && ks >= XK_a && ks <= XK_z) ch = ks - XK_a + 1; else if ((k->state & ControlMask) && ks >= XK_A && ks <= XK_Z) ch = ks - XK_A + 1;
        else if (ch == '\r') ch = '\n';
        e.ch = ch; if (!e.key && !ch) return; qpush(e); return; }
    case ButtonPress: case ButtonRelease: { int b = ev->xbutton.button; e.x = ev->xbutton.x; e.y = ev->xbutton.y; e.mods = x_mods(ev->xbutton.state);
        if (b == 4 || b == 5) { if (ev->type == ButtonPress) { e.type = ZEV_WHEEL; e.key = b == 4 ? 1 : (u32)-1; e.btn = x_btns(ev->xbutton.state); qpush(e); } return; }
        if (b > 3) return; e.type = ev->type == ButtonPress ? ZEV_DOWN : ZEV_UP; e.btn = b == 1 ? 1 : b == 3 ? 2 : 4; qpush(e);
        if (ev->type == ButtonPress && !w->popup) XSetInputFocus(D, w->xw, RevertToParent, CurrentTime); return; }
    case MotionNotify: { XEvent nx; while (XCheckTypedWindowEvent(D, w->xw, MotionNotify, &nx)) *ev = nx; e.type = ZEV_MOVE; e.x = ev->xmotion.x; e.y = ev->xmotion.y; e.btn = x_btns(ev->xmotion.state); qpush(e); return; }
    case EnterNotify: e.type = ZEV_ENTER; qpush(e); return;
    case LeaveNotify: e.type = ZEV_LEAVE; qpush(e); return;
    case FocusIn: if (w->ic) XSetICFocus(w->ic); if (w->rawkb && w->full && !w->grabbed) w->grabbed = XGrabKeyboard(D, w->xw, 1, GrabModeAsync, GrabModeAsync, CurrentTime) == GrabSuccess; e.type = ZEV_FOCUS; qpush(e); return;
    case FocusOut: if (ev->xfocus.mode == NotifyGrab || ev->xfocus.mode == NotifyUngrab) return; if (w->ic) XUnsetICFocus(w->ic); if (w->grabbed) { XUngrabKeyboard(D, CurrentTime); w->grabbed = 0; } e.type = ZEV_BLUR; qpush(e); return;
    case ClientMessage: if ((Atom)ev->xclient.data.l[0] == A_DEL) { e.type = ZEV_CLOSE; qpush(e); } return;
    } }
static int ev_pop(zevent *o, long ms) {
    if (!x_ok()) { if (ms > 0) usleep(ms * 1000); return 0; }
    u64 end = ms > 0 ? now_ms() + ms : 0;
    for (;;) {
        while (XPending(D)) { XEvent ev; XNextEvent(D, &ev); x_event(&ev); }
        if (qh != qt) { *o = Q[qh]; qh = (qh + 1) % 512; return 1; }
        if (ms == 0) return 0; long left = ms < 0 ? 1000 : (long)(end - now_ms()); if (ms > 0 && left <= 0) return 0;
        struct pollfd p = {ConnectionNumber(D), POLLIN, 0}; poll(&p, 1, (int)(left > 1000 ? 1000 : left)); } }

/* ---------- ver la pantalla, puntero y controlar (otra conexion con X, de los hilos del servicio) ---------- */
static Display *DC; static Window rootc; static XImage *cimg; static XShmSegmentInfo cshm; static int cw_, ch_, cur_dirty = 1, fx_ev, cur_serial; static u32 cbtn;
static pthread_mutex_t clk = PTHREAD_MUTEX_INITIALIZER;
static int cap_ok(void) {
    if (DC) return 1; DC = XOpenDisplay(0); if (!DC) return 0; rootc = DefaultRootWindow(DC); int eb, er, mj, mn;
    if (XFixesQueryExtension(DC, &fx_ev, &er)) XFixesSelectCursorInput(DC, rootc, XFixesDisplayCursorNotifyMask); else fx_ev = -1;
    if (!XTestQueryExtension(DC, &eb, &er, &mj, &mn)) fprintf(stderr, "zzremoto: falta la extension XTEST (no se podra controlar el equipo)\n");
    return 1; }
static int cap_image(int w, int h) {
    if (cimg && cw_ == w && ch_ == h) return 0;
    if (cimg) { XShmDetach(DC, &cshm); XSync(DC, 0); cimg->data = 0; XDestroyImage(cimg); shmdt(cshm.shmaddr); cimg = 0; }
    if (!XShmQueryExtension(DC)) return -1; cimg = XShmCreateImage(DC, DefaultVisual(DC, DefaultScreen(DC)), DefaultDepth(DC, DefaultScreen(DC)), ZPixmap, 0, &cshm, w, h); if (!cimg) return -1;
    cshm.shmid = shmget(IPC_PRIVATE, (size_t)cimg->bytes_per_line * h, IPC_CREAT | 0600); cshm.shmaddr = cimg->data = shmat(cshm.shmid, 0, 0); cshm.readOnly = 0;
    XShmAttach(DC, &cshm); XSync(DC, 0); shmctl(cshm.shmid, IPC_RMID, 0); cw_ = w; ch_ = h; return 0; }
static long cap_screen(u32 *dst, long max) {
    pthread_mutex_lock(&clk); if (!cap_ok()) { pthread_mutex_unlock(&clk); return E_IO; }
    Window r; int x, y; unsigned w, h, b, d; XGetGeometry(DC, rootc, &r, &x, &y, &w, &h, &b, &d); long ret = (long)w << 16 | h;
    if ((long)w * h <= max && !cap_image(w, h) && XShmGetImage(DC, rootc, cimg, 0, 0, AllPlanes)) {
        for (unsigned j = 0; j < h; j++) { const u8 *s = (const u8 *)cimg->data + (size_t)j * cimg->bytes_per_line; u32 *o = dst + (size_t)j * w;
            if (cimg->bits_per_pixel == 32) memcpy(o, s, (size_t)w * 4); else for (unsigned i = 0; i < w; i++) { u16 v = ((const u16 *)s)[i]; o[i] = (u32)(v >> 11 & 31) << 19 | (u32)(v >> 5 & 63) << 10 | (u32)(v & 31) << 3; } } }
    pthread_mutex_unlock(&clk); return ret; }
/* out: x, y, forma (numero de serie de XFixes), an, al, px, py; devuelve 1 si dejo la imagen en px (ARGB, hasta 64x64) */
static long cap_cursor(i32 *out, u32 *px) {
    pthread_mutex_lock(&clk); if (!cap_ok()) { pthread_mutex_unlock(&clk); return E_IO; }
    while (XPending(DC)) { XEvent e; XNextEvent(DC, &e); if (fx_ev >= 0 && e.type == fx_ev + XFixesCursorNotify) cur_dirty = 1; }
    Window r, c; int rx, ry, wx, wy; unsigned m; XQueryPointer(DC, rootc, &r, &c, &rx, &ry, &wx, &wy, &m); out[0] = rx; out[1] = ry; long res = 0;
    if (fx_ev >= 0 && cur_dirty && px) { XFixesCursorImage *ci = XFixesGetCursorImage(DC); cur_dirty = 0;
        if (ci) { int w = ci->width, h = ci->height, s = 1; while (w / s > 64 || h / s > 64) s++; int ow = w / s, oh = h / s; cur_serial = (int)(ci->cursor_serial & 0x3FFFFFFF);
            for (int j = 0; j < oh; j++) for (int i = 0; i < ow; i++) { u32 v = (u32)ci->pixels[(size_t)j * s * w + (size_t)i * s]; u32 a = v >> 24;
                if (a && a < 255) { u32 r2 = MIN_(255, (v >> 16 & 255) * 255 / a), g2 = MIN_(255, (v >> 8 & 255) * 255 / a), b2 = MIN_(255, (v & 255) * 255 / a); v = a << 24 | r2 << 16 | g2 << 8 | b2; } px[j * ow + i] = v; }
            out[3] = ow; out[4] = oh; out[5] = ci->xhot / s; out[6] = ci->yhot / s; res = 1; XFree(ci); } }
    out[2] = cur_serial; pthread_mutex_unlock(&clk); return res; }
static void inj_key(int hid, int down) { if (hid < 0 || hid > 255 || !HID2EV[hid]) return; pthread_mutex_lock(&clk); if (cap_ok()) { XTestFakeKeyEvent(DC, HID2EV[hid] + 8, down, CurrentTime); XFlush(DC); } pthread_mutex_unlock(&clk); }
static void inj_mouse(int x, int y, u32 b, int wheel) {
    pthread_mutex_lock(&clk); if (cap_ok()) { XTestFakeMotionEvent(DC, DefaultScreen(DC), x, y, CurrentTime); static const int XB[3] = {1, 3, 2};
        for (int i = 0; i < 3; i++) if ((b ^ cbtn) & (1u << i)) XTestFakeButtonEvent(DC, XB[i], (b >> i) & 1, CurrentTime);
        cbtn = b; for (int k = 0; k < (wheel < 0 ? -wheel : wheel) && k < 20; k++) { int bt = wheel > 0 ? 4 : 5; XTestFakeButtonEvent(DC, bt, 1, CurrentTime); XTestFakeButtonEvent(DC, bt, 0, CurrentTime); }
        XFlush(DC); } pthread_mutex_unlock(&clk); }

/* ---------- portapapeles (hilo propio con su conexion con X) ---------- */
static Display *DK; static Window KW; static Atom K_CLIP, K_TARGETS, K_UTF8, K_STRING, K_TEXT, K_PLAIN, K_URIS, K_GNOME, K_MATE, K_PNG, K_INCR, K_PROP, K_ATOM;
static pthread_mutex_t kl = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t kc = PTHREAD_COND_INITIALIZER; static int kpipe[2] = {-1, -1}, kready;
static u8 *own; static long own_n; static int own_kind, own_on;   /* lo que ofrece este programa: 0 texto, 1 archivos, 2 imagen */
static u8 *own_uris, *own_gnome, *own_paths, *own_png; static long own_uris_n, own_gnome_n, own_paths_n, own_png_n;
static volatile long kgen; static u8 *got; static long got_n, got_gen = -1; static int fetch_done;
typedef struct { Window w; Atom prop, type; u8 *d; long n, pos; int on; } incr_t; static incr_t outi[8];
#define KCHUNK 262144
static void pct_enc(const char *p, char *o, int cap) { static const char H[] = "0123456789ABCDEF"; int k = 0; for (const u8 *s = (const u8 *)p; *s && k < cap - 4; s++) { u8 c = *s; if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || strchr("/-_.~", c)) o[k++] = c; else { o[k++] = '%'; o[k++] = H[c >> 4]; o[k++] = H[c & 15]; } } o[k] = 0; }
static void pct_dec(const char *p, char *o, int cap) { int k = 0; for (; *p && k < cap - 1; p++) { if (*p == '%' && p[1] && p[2]) { int v = 0; for (int i = 1; i <= 2; i++) { char c = p[i]; v = v * 16 + (c >= '0' && c <= '9' ? c - '0' : (c | 32) - 'a' + 10); } o[k++] = v; p += 2; } else o[k++] = *p; } o[k] = 0; }
static void own_build(void) {   /* las formas que se ofrecen a los demas programas */
    free(own_uris); free(own_gnome); free(own_paths); free(own_png); own_uris = own_gnome = own_paths = own_png = 0; own_uris_n = own_gnome_n = own_paths_n = own_png_n = 0;
    if (own_kind == 1) { size_t cap = own_n * 3 + 64; own_uris = malloc(cap); own_gnome = malloc(cap + 8); own_paths = malloc(cap); long a = 0, b = 0, c = 0; b += sprintf((char *)own_gnome, "copy");
        const char *t = strchr((const char *)own, '\n'); for (const char *p = t ? t + 1 : ""; *p; ) { const char *e = strchr(p, '\n'); int l = e ? e - p : (int)strlen(p); if (l > 0 && l < 1000) { char pz[1024], pa[1024], en[6200]; memcpy(pz, p, l); pz[l] = 0; zpath(pz, pa); pct_enc(pa, en, sizeof en);   /* rutas de ZunzunOS -> las reales */
                a += sprintf((char *)own_uris + a, "file://%s\r\n", en); b += sprintf((char *)own_gnome + b, "\nfile://%s", en); c += sprintf((char *)own_paths + c, "%s%s", c ? "\n" : "", pa); } p += l; if (*p) p++; }
        own_uris_n = a; own_gnome_n = b; own_paths_n = c; }
    else if (own_kind == 2 && own_n >= 12) { int w, h; memcpy(&w, own + 4, 4); memcpy(&h, own + 8, 4); if (w > 0 && h > 0 && (long)w * h * 4 + 12 <= own_n) z_png_encode((const u32 *)(own + 12), w, h, &own_png, &own_png_n); } }
static int own_data(Atom t, const u8 **d, long *n, Atom *type) {
    *type = t;
    if (own_kind == 0 && (t == K_UTF8 || t == K_PLAIN || t == K_STRING || t == K_TEXT)) { *d = own; *n = own_n; if (t == K_TEXT) *type = K_UTF8; return 1; }
    if (own_kind == 1) { if (t == K_URIS) { *d = own_uris; *n = own_uris_n; return 1; } if (t == K_GNOME || t == K_MATE) { *d = own_gnome; *n = own_gnome_n; return 1; } if (t == K_UTF8 || t == K_PLAIN || t == K_STRING || t == K_TEXT) { *d = own_paths; *n = own_paths_n; if (t == K_TEXT) *type = K_UTF8; return 1; } }
    if (own_kind == 2 && t == K_PNG && own_png) { *d = own_png; *n = own_png_n; return 1; }
    return 0; }
static void serve(XSelectionRequestEvent *r) {
    XSelectionEvent s; memset(&s, 0, sizeof s); s.type = SelectionNotify; s.display = r->display; s.requestor = r->requestor; s.selection = r->selection; s.target = r->target; s.time = r->time; s.property = None;
    Atom prop = r->property ? r->property : r->target; pthread_mutex_lock(&kl);
    if (own_on && r->selection == K_CLIP) {
        if (r->target == K_TARGETS) { Atom T[10]; int n = 0; T[n++] = K_TARGETS; if (own_kind == 0) { T[n++] = K_UTF8; T[n++] = K_PLAIN; T[n++] = K_STRING; T[n++] = K_TEXT; } else if (own_kind == 1) { T[n++] = K_GNOME; T[n++] = K_MATE; T[n++] = K_URIS; T[n++] = K_UTF8; T[n++] = K_PLAIN; } else if (own_png) T[n++] = K_PNG;
            XChangeProperty(DK, r->requestor, prop, K_ATOM, 32, PropModeReplace, (u8 *)T, n); s.property = prop; }
        else { const u8 *d; long n; Atom ty; if (own_data(r->target, &d, &n, &ty)) {
            if (n <= KCHUNK) { XChangeProperty(DK, r->requestor, prop, ty, 8, PropModeReplace, d, (int)n); s.property = prop; }
            else { incr_t *x = 0; for (int i = 0; i < 8; i++) if (!outi[i].on) { x = &outi[i]; break; }
                if (x) { x->on = 1; x->w = r->requestor; x->prop = prop; x->type = ty; x->n = n; x->pos = 0; x->d = malloc(n); memcpy(x->d, d, n); XSelectInput(DK, r->requestor, PropertyChangeMask); long sz = n; XChangeProperty(DK, r->requestor, prop, K_INCR, 32, PropModeReplace, (u8 *)&sz, 1); s.property = prop; } } } } }
    pthread_mutex_unlock(&kl); XSendEvent(DK, r->requestor, 0, 0, (XEvent *)&s); XFlush(DK); }
static void incr_step(XPropertyEvent *p) {
    if (p->state != PropertyDelete) return;
    for (int i = 0; i < 8; i++) { incr_t *x = &outi[i]; if (!x->on || x->w != p->window || x->prop != p->atom) continue;
        long k = x->n - x->pos; if (k > KCHUNK) k = KCHUNK; XChangeProperty(DK, x->w, x->prop, x->type, 8, PropModeReplace, x->d + x->pos, (int)k); x->pos += k;
        if (!k) { free(x->d); x->on = 0; } XFlush(DK); } }
/* leer lo que ofrece otro programa: espera la respuesta (con INCR si es grande) */
static int wait_notify(Atom target, XEvent *out, int ms) { u64 end = now_ms() + ms; for (;;) { while (XPending(DK)) { XEvent e; XNextEvent(DK, &e); if (e.type == SelectionNotify && e.xselection.requestor == KW && e.xselection.target == target) { *out = e; return 0; } if (e.type == SelectionRequest) serve(&e.xselectionrequest); else if (e.type == PropertyNotify) incr_step(&e.xproperty); } long left = (long)(end - now_ms()); if (left <= 0) return -1; struct pollfd p = {ConnectionNumber(DK), POLLIN, 0}; poll(&p, 1, (int)left); } }
static u8 *read_prop(Atom *type, long *n) {
    Atom t; int f; unsigned long ni, after; u8 *d = 0; *n = 0; u8 *all = 0; long an = 0;
    if (XGetWindowProperty(DK, KW, K_PROP, 0, 0x7FFFFFF, True, AnyPropertyType, &t, &f, &ni, &after, &d) != Success) return 0; *type = t;
    if (t == K_INCR) { if (d) XFree(d); u64 end = now_ms() + 10000;
        for (;;) { XEvent e; int got1 = 0; while (!got1) { while (XPending(DK)) { XNextEvent(DK, &e); if (e.type == PropertyNotify && e.xproperty.window == KW && e.xproperty.atom == K_PROP && e.xproperty.state == PropertyNewValue) { got1 = 1; break; } if (e.type == SelectionRequest) serve(&e.xselectionrequest); } if (got1) break; if (now_ms() > end) { free(all); return 0; } struct pollfd p = {ConnectionNumber(DK), POLLIN, 0}; poll(&p, 1, 100); }
            u8 *c = 0; if (XGetWindowProperty(DK, KW, K_PROP, 0, 0x7FFFFFF, True, AnyPropertyType, &t, &f, &ni, &after, &c) != Success) { free(all); return 0; }
            long cb = (long)ni * (f == 32 ? sizeof(long) : f / 8); if (!cb) { if (c) XFree(c); break; } all = realloc(all, an + cb + 1); memcpy(all + an, c, cb); an += cb; XFree(c); *type = t; }
        if (all) all[an] = 0; *n = an; return all; }
    long cb = (long)ni * (f == 32 ? sizeof(long) : f / 8); all = malloc(cb + 1); if (d) memcpy(all, d, cb); all[cb] = 0; if (d) XFree(d); *n = cb; return all; }
static u8 *convert(Atom target, long *n, Atom *type) { XConvertSelection(DK, K_CLIP, target, K_PROP, KW, CurrentTime); XFlush(DK); XEvent e; if (wait_notify(target, &e, 3000) || e.xselection.property == None) return 0; return read_prop(type, n); }
/* lo que hay en el portapapeles de X, en el formato de ZunzunOS: texto, "ZIMG" + an + al + pixeles o "ZFILES1 C\n" + rutas */
static void fetch(void) {
    long n = 0; Atom ty; u8 *t = convert(K_TARGETS, &n, &ty); u8 *res = 0; long rn = 0; int have_gnome = 0, have_mate = 0, have_uris = 0, have_png = 0, have_utf8 = 0, have_str = 0;
    if (t) { Atom *a = (Atom *)t; for (long i = 0; i < n / (long)sizeof(Atom); i++) { if (a[i] == K_GNOME) have_gnome = 1; else if (a[i] == K_MATE) have_mate = 1; else if (a[i] == K_URIS) have_uris = 1; else if (a[i] == K_PNG) have_png = 1; else if (a[i] == K_UTF8) have_utf8 = 1; else if (a[i] == K_STRING) have_str = 1; } free(t); }
    else have_utf8 = 1;
    if (have_gnome || have_mate || have_uris) {   /* archivos: solo si todo son file:// */
        u8 *u = convert(have_gnome ? K_GNOME : have_mate ? K_MATE : K_URIS, &n, &ty);
        if (u) { size_t cap = n + 32; char *o = malloc(cap + 16); long k = sprintf(o, "ZFILES1 C\n"); int bad = 0, cnt = 0;
            for (char *p = (char *)u; *p; ) { char *e = strpbrk(p, "\r\n"); int l = e ? e - p : (int)strlen(p); if (l > 0) { char ln[4096]; int m = l < 4095 ? l : 4095; memcpy(ln, p, m); ln[m] = 0;
                    if (!strcmp(ln, "copy") || !strcmp(ln, "cut") || ln[0] == '#') {} else if (!strncmp(ln, "file://", 7)) { char *q = ln + 7; if (*q != '/') q = strchr(q, '/'); if (q) { char dec[4096]; pct_dec(q, dec, sizeof dec); long dl = strlen(dec); if (k + dl + 2 < (long)cap) { memcpy(o + k, dec, dl); k += dl; o[k++] = '\n'; cnt++; } } } else bad = 1; }
                p += l; while (*p == '\r' || *p == '\n') p++; }
            free(u); if (!bad && cnt) { res = (u8 *)o; rn = k; } else free(o); } }
    if (!res && have_png) { u8 *p = convert(K_PNG, &n, &ty); u32 *px; int w, h; if (p && !z_png_decode(p, n, &px, &w, &h)) { rn = 12 + (long)w * h * 4; res = malloc(rn); memcpy(res, "ZIMG", 4); memcpy(res + 4, &w, 4); memcpy(res + 8, &h, 4); memcpy(res + 12, px, (long)w * h * 4); free(px); } free(p); }
    if (!res && (have_utf8 || have_str)) { res = convert(have_utf8 ? K_UTF8 : K_STRING, &n, &ty); rn = res ? n : 0; }
    pthread_mutex_lock(&kl); free(got); got = res; got_n = rn; pthread_mutex_unlock(&kl); }
static void *clip_thread(void *a) {
    for (;;) {
        while (XPending(DK)) { XEvent e; XNextEvent(DK, &e); int fx_base = (int)(intptr_t)a;
            if (e.type == SelectionRequest) serve(&e.xselectionrequest);
            else if (e.type == SelectionClear && e.xselectionclear.selection == K_CLIP) { pthread_mutex_lock(&kl); own_on = 0; pthread_mutex_unlock(&kl); }
            else if (e.type == PropertyNotify) incr_step(&e.xproperty);
            else if (fx_base >= 0 && e.type == fx_base + XFixesSelectionNotify) { XFixesSelectionNotifyEvent *s = (XFixesSelectionNotifyEvent *)&e; if (s->selection == K_CLIP && s->owner != KW) { pthread_mutex_lock(&kl); own_on = 0; kgen++; pthread_mutex_unlock(&kl); } } }
        struct pollfd p[2] = {{ConnectionNumber(DK), POLLIN, 0}, {kpipe[0], POLLIN, 0}}; poll(p, 2, 500);
        if (p[1].revents & POLLIN) { char c; while (read(kpipe[0], &c, 1) == 1) {
                if (c == 'o') { XSetSelectionOwner(DK, K_CLIP, KW, CurrentTime); XFlush(DK); }
                else if (c == 'g') { fetch(); pthread_mutex_lock(&kl); fetch_done = 1; pthread_cond_broadcast(&kc); pthread_mutex_unlock(&kl); } } } }
    return 0; }
static int clip_ok(void) {
    pthread_mutex_lock(&kl); if (kready) { pthread_mutex_unlock(&kl); return kready > 0; }
    kready = -1; DK = XOpenDisplay(0); if (DK && !pipe(kpipe)) { fcntl(kpipe[0], F_SETFL, O_NONBLOCK);
        KW = XCreateSimpleWindow(DK, DefaultRootWindow(DK), -10, -10, 1, 1, 0, 0, 0); XSelectInput(DK, KW, PropertyChangeMask);
        K_CLIP = XInternAtom(DK, "CLIPBOARD", 0); K_TARGETS = XInternAtom(DK, "TARGETS", 0); K_UTF8 = XInternAtom(DK, "UTF8_STRING", 0); K_STRING = XA_STRING; K_TEXT = XInternAtom(DK, "TEXT", 0); K_PLAIN = XInternAtom(DK, "text/plain;charset=utf-8", 0);
        K_URIS = XInternAtom(DK, "text/uri-list", 0); K_GNOME = XInternAtom(DK, "x-special/gnome-copied-files", 0); K_MATE = XInternAtom(DK, "x-special/mate-copied-files", 0); K_PNG = XInternAtom(DK, "image/png", 0); K_INCR = XInternAtom(DK, "INCR", 0); K_PROP = XInternAtom(DK, "ZZREMOTO_PROP", 0); K_ATOM = XA_ATOM;
        int fe, fr; int base = XFixesQueryExtension(DK, &fe, &fr) ? fe : -1; if (base >= 0) XFixesSelectSelectionInput(DK, DefaultRootWindow(DK), K_CLIP, XFixesSetSelectionOwnerNotifyMask);
        XFlush(DK); pthread_t t; pthread_create(&t, 0, clip_thread, (void *)(intptr_t)base); pthread_detach(t); kready = 1; }
    pthread_mutex_unlock(&kl); return kready > 0; }
static long clip_set(const u8 *b, long n) {
    if (!clip_ok()) return E_IO; pthread_mutex_lock(&kl); free(own); own = malloc(n + 1); memcpy(own, b, n); own[n] = 0; own_n = n;
    own_kind = n >= 12 && !memcmp(b, "ZIMG", 4) ? 2 : n >= 8 && !memcmp(b, "ZFILES1 ", 8) ? 1 : 0; own_build(); own_on = 1; kgen++; free(got); got = 0; got_gen = -1; pthread_mutex_unlock(&kl);
    char c = 'o'; if (write(kpipe[1], &c, 1) < 0) {} return n; }
static long clip_get(u8 *b, long n) {
    if (!clip_ok()) return 0; pthread_mutex_lock(&kl);
    if (own_on) { long k = b ? (n < own_n ? n : own_n) : own_n; if (b) memcpy(b, own, k); pthread_mutex_unlock(&kl); return k; }
    if (got_gen != kgen) { fetch_done = 0; long g = kgen; char c = 'g'; if (write(kpipe[1], &c, 1) < 0) {} struct timespec ts; clock_gettime(CLOCK_REALTIME, &ts); ts.tv_sec += 4; while (!fetch_done) if (pthread_cond_timedwait(&kc, &kl, &ts)) break; got_gen = g; }
    long k = b ? (n < got_n ? n : got_n) : got_n; if (b && got) memcpy(b, got, k); pthread_mutex_unlock(&kl); return k; }

/* ---------- sonido: salida y "lo que suena" (monitor) con PulseAudio ---------- */
#define ARING (1 << 19)
static u8 *aring; static long ah, al_; static pthread_mutex_t alk = PTHREAD_MUTEX_INITIALIZER; static pthread_cond_t acv = PTHREAD_COND_INITIALIZER; static int aplay_on, avol = 85;
static void *play_thread(void *a) {
    pa_sample_spec ss = {PA_SAMPLE_S16LE, 48000, 2}; pa_buffer_attr at = {(uint32_t)-1, 48000 * 4 / 8, (uint32_t)-1, (uint32_t)-1, (uint32_t)-1}; int err;
    pa_simple *s = pa_simple_new(0, "ZunzunOS escritorio remoto", PA_STREAM_PLAYBACK, 0, "sonido del otro equipo", &ss, 0, &at, &err);
    if (!s) { fprintf(stderr, "zzremoto: PulseAudio: %s\n", pa_strerror(err)); pthread_mutex_lock(&alk); aplay_on = -1; pthread_mutex_unlock(&alk); return 0; }
    static u8 buf[8192];
    for (;;) { pthread_mutex_lock(&alk); while (!al_) pthread_cond_wait(&acv, &alk); long k = al_ < (long)sizeof buf ? al_ : (long)sizeof buf; for (long i = 0; i < k; i++) buf[i] = aring[(ah + i) % ARING]; ah = (ah + k) % ARING; al_ -= k; pthread_cond_broadcast(&acv); pthread_mutex_unlock(&alk);
        if (avol < 100) { int16_t *v = (int16_t *)buf; for (long i = 0; i < k / 2; i++) v[i] = v[i] * avol / 100; }
        if (pa_simple_write(s, buf, k, &err) < 0) { usleep(10000); } } }
static long audio_write(const u8 *b, long n) {
    pthread_mutex_lock(&alk); if (!aring) { aring = malloc(ARING); pthread_t t; aplay_on = 1; pthread_create(&t, 0, play_thread, 0); pthread_detach(t); }
    if (aplay_on < 0) { pthread_mutex_unlock(&alk); return E_NOSYS; } long d = 0;
    while (d < n) { while (al_ == ARING) pthread_cond_wait(&acv, &alk); long k = ARING - al_; if (k > n - d) k = n - d; for (long i = 0; i < k; i++) aring[(ah + al_ + i) % ARING] = b[d + i]; al_ += k; d += k; pthread_cond_broadcast(&acv); }
    pthread_mutex_unlock(&alk); return d; }
static long audio_space(void) { pthread_mutex_lock(&alk); long r = aring ? ARING - al_ : ARING; pthread_mutex_unlock(&alk); return r; }
#define MRING (1 << 18)
static u8 *mring; static long mh, ml; static volatile int mon_on, mon_run; static pthread_mutex_t mlk = PTHREAD_MUTEX_INITIALIZER;
static void *mon_thread(void *a) {
    pa_sample_spec ss = {PA_SAMPLE_S16LE, 48000, 2}; pa_buffer_attr at = {(uint32_t)-1, (uint32_t)-1, (uint32_t)-1, (uint32_t)-1, 48000 * 4 / 50}; int err;
    pa_simple *s = pa_simple_new(0, "ZunzunOS escritorio remoto", PA_STREAM_RECORD, "@DEFAULT_MONITOR@", "lo que suena en este equipo", &ss, 0, &at, &err);
    if (!s) { fprintf(stderr, "zzremoto: PulseAudio (monitor): %s\n", pa_strerror(err)); mon_run = 0; return 0; }
    u8 buf[3840]; while (mon_on) { if (pa_simple_read(s, buf, sizeof buf, &err) < 0) break; pthread_mutex_lock(&mlk); for (long i = 0; i < (long)sizeof buf && ml < MRING; i++) { mring[(mh + ml) % MRING] = buf[i]; ml++; } pthread_mutex_unlock(&mlk); }
    pa_simple_free(s); mon_run = 0; return 0; }
static long mon_ctl(int on) { if (on) { if (!mring) mring = malloc(MRING); pthread_mutex_lock(&mlk); mh = ml = 0; pthread_mutex_unlock(&mlk); if (!mon_run) { mon_on = 1; mon_run = 1; pthread_t t; pthread_create(&t, 0, mon_thread, 0); pthread_detach(t); } } else mon_on = 0; return 0; }
static long mon_read(u8 *b, long n) { if (!mring) return 0; pthread_mutex_lock(&mlk); long c = n < ml ? n : ml; for (long i = 0; i < c; i++) b[i] = mring[(mh + i) % MRING]; mh = (mh + c) % MRING; ml -= c; pthread_mutex_unlock(&mlk); return c; }

/* ---------- red ---------- */
static void sin_of(u32 ip, int port, struct sockaddr_in *a) { memset(a, 0, sizeof *a); a->sin_family = AF_INET; a->sin_port = htons(port); a->sin_addr.s_addr = ip; }
static int wait_fd(int fd, int ev, int to) { struct pollfd p = {fd, (short)ev, 0}; int r = poll(&p, 1, to < 0 ? -1 : to); return r > 0 ? 0 : r == 0 ? E_TIMEOUT : E_IO; }
static long n_socket(int t) { int s = socket(AF_INET, t == 1 ? SOCK_STREAM : SOCK_DGRAM, 0); if (s < 0) return E_IO; int one = 1; if (t == 2) setsockopt(s, SOL_SOCKET, SO_BROADCAST, &one, sizeof one); else setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one); fcntl(s, F_SETFD, FD_CLOEXEC); return s; }
static long n_connect(int s, u32 ip, int port, int to) {
    struct sockaddr_in a; sin_of(ip, port, &a); int fl = fcntl(s, F_GETFL); fcntl(s, F_SETFL, fl | O_NONBLOCK); int r = connect(s, (struct sockaddr *)&a, sizeof a);
    if (r && errno == EINPROGRESS) { r = wait_fd(s, POLLOUT, to > 0 ? to : 15000); if (!r) { int e = 0; socklen_t l = sizeof e; getsockopt(s, SOL_SOCKET, SO_ERROR, &e, &l); r = e ? E_CONN : 0; } } else if (r) r = E_CONN;
    fcntl(s, F_SETFL, fl); return r; }
static long n_send(int s, const u8 *b, long n) { long d = 0; while (d < n) { long r = send(s, b + d, n - d, MSG_NOSIGNAL); if (r < 0) { if (errno == EINTR) continue; return d ? d : E_CONN; } d += r; } return d; }
static long n_recv(int s, u8 *b, long n, int to) { int r = wait_fd(s, POLLIN, to); if (r) return r; long k = recv(s, b, n, 0); return k < 0 ? E_CONN : k; }
static long n_dns(const char *h, u32 *ip) { struct addrinfo hi, *r; memset(&hi, 0, sizeof hi); hi.ai_family = AF_INET; if (getaddrinfo(h, 0, &hi, &r)) return E_NOENT; *ip = ((struct sockaddr_in *)r->ai_addr)->sin_addr.s_addr; freeaddrinfo(r); return 0; }
static long n_bind(int s, int port) { int one = 1; setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one); struct sockaddr_in a; sin_of(INADDR_ANY, port, &a); if (bind(s, (struct sockaddr *)&a, sizeof a)) return E_ACCES; int t; socklen_t l = sizeof t; getsockopt(s, SOL_SOCKET, SO_TYPE, &t, &l); if (t == SOCK_STREAM) listen(s, 16); return 0; }
static long n_accept(int s, int to) { int r = wait_fd(s, POLLIN, to); if (r) return r; int c = accept(s, 0, 0); if (c < 0) return E_CONN; int one = 1; setsockopt(c, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one); fcntl(c, F_SETFD, FD_CLOEXEC); return c; }
static long n_sendto(int s, u32 ip, int port, const u8 *b, long n) { struct sockaddr_in a; sin_of(ip, port, &a); long r = sendto(s, b, n, 0, (struct sockaddr *)&a, sizeof a); return r < 0 ? E_IO : r; }
static long n_recvfrom(int s, u8 *b, long n, int to, u32 *from) { int r = wait_fd(s, POLLIN, to); if (r) return r; struct sockaddr_in a; socklen_t l = sizeof a; long k = recvfrom(s, b, n, 0, (struct sockaddr *)&a, &l); if (k < 0) return E_IO; from[0] = a.sin_addr.s_addr; from[1] = ntohs(a.sin_port); return k; }
static long n_peer(int s, u32 *from) { struct sockaddr_in a; socklen_t l = sizeof a; if (getpeername(s, (struct sockaddr *)&a, &l)) return E_INVAL; from[0] = a.sin_addr.s_addr; from[1] = ntohs(a.sin_port); return 0; }
/* la tarjeta que identifica al equipo: mejor una fisica, y con MAC (en Docker hay tunl0, erspan0... con MAC 0) */
static void if_mac(const char *n, u8 *mac);
static void first_if(char *name, int cap) { name[0] = 0; DIR *d = opendir("/sys/class/net"); if (!d) return; struct dirent *e; char best[64] = ""; int bs = -1;
    while ((e = readdir(d))) { if (e->d_name[0] == '.' || !strcmp(e->d_name, "lo")) continue; char p[300]; snprintf(p, sizeof p, "/sys/class/net/%s/type", e->d_name); FILE *f = fopen(p, "r"); int ty = 0; if (f) { char l[16] = ""; if (fgets(l, sizeof l, f)) for (char *q = l; *q >= '0' && *q <= '9'; q++) ty = ty * 10 + (*q - '0'); fclose(f); } if (ty != 1) continue;
        u8 m[6]; if_mac(e->d_name, m); int nz = m[0] | m[1] | m[2] | m[3] | m[4] | m[5]; snprintf(p, sizeof p, "/sys/class/net/%s/device", e->d_name); struct stat st; int sc = (nz ? 1 : 0) + (!stat(p, &st) ? 2 : 0);
        if (sc > bs || (sc == bs && strcmp(e->d_name, best) < 0)) { bs = sc; snprintf(best, sizeof best, "%s", e->d_name); } }
    closedir(d); snprintf(name, cap, "%s", best); }
/* sin fscanf: con _GNU_SOURCE, glibc 2.38 lo cambia por __isoc23_fscanf y el programa ya no iria en Debian 12 */
static int hexv(char c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; }
static void if_mac(const char *n, u8 *mac) { char p[200], l[64] = ""; snprintf(p, sizeof p, "/sys/class/net/%s/address", n); FILE *f = fopen(p, "r"); memset(mac, 0, 6); if (!f) return; if (!fgets(l, sizeof l, f)) l[0] = 0; fclose(f);
    for (int i = 0; i < 6; i++) { int a = hexv(l[i * 3]), b = hexv(l[i * 3 + 1]); if (a < 0 || b < 0) { memset(mac, 0, 6); return; } mac[i] = a * 16 + b; } }
static long n_info(znet *o) {
    memset(o, 0, sizeof *o); char n[64]; first_if(n, sizeof n); if_mac(n, o->mac); snprintf(o->name, 8, "%s", n); snprintf(o->kind, 16, "linux");
    /* la direccion de la tarjeta por la que sale la ruta por omision (no la de docker0, virbr0...) */
    char dif[64] = ""; FILE *rt = fopen("/proc/net/route", "r"); if (rt) { char l[300]; while (fgets(l, sizeof l, rt)) { char *t = strchr(l, '\t'); if (t && !strncmp(t + 1, "00000000", 8)) { int k = t - l; if (k > 63) k = 63; memcpy(dif, l, k); dif[k] = 0; break; } } fclose(rt); }
    struct ifaddrs *ia; if (!getifaddrs(&ia)) { int best = -1;
        for (struct ifaddrs *i = ia; i; i = i->ifa_next) { if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || (i->ifa_flags & IFF_LOOPBACK) || !(i->ifa_flags & IFF_UP)) continue;
            int sc = dif[0] && !strcmp(i->ifa_name, dif) ? 3 : strncmp(i->ifa_name, "docker", 6) && strncmp(i->ifa_name, "br-", 3) && strncmp(i->ifa_name, "veth", 4) && strncmp(i->ifa_name, "virbr", 5) ? 2 : 1;
            if (sc > best) { best = sc; o->ip = ((struct sockaddr_in *)i->ifa_addr)->sin_addr.s_addr; o->mask = i->ifa_netmask ? ((struct sockaddr_in *)i->ifa_netmask)->sin_addr.s_addr : 0; o->up = 1; o->dhcp = 1; } }
        freeifaddrs(ia); }
    return 0; }

/* ---------- archivos ---------- */
static long f_open(const char *p, int fl) { char b[1024]; zpath(p, b); int m = (fl & 2) ? ((fl & 1) ? O_RDWR : O_WRONLY) : O_RDONLY; if (fl & 4) m |= O_CREAT; if (fl & 8) m |= O_TRUNC; if (fl & 16) m |= O_APPEND; int f = open(b, m | O_CLOEXEC, 0644); return f < 0 ? zerr() : f; }
static long f_stat(const char *p, zdirent *d) { char b[1024]; zpath(p, b); struct stat st; if (stat(b, &st)) return zerr(); memset(d, 0, sizeof *d); d->size = st.st_size; d->is_dir = S_ISDIR(st.st_mode); d->mtime = (u32)st.st_mtime; const char *s = strrchr(b, '/'); snprintf(d->name, 256, "%s", s && s[1] ? s + 1 : b); return 0; }
static long f_readdir(const char *p, long idx, zdirent *o) {
    char b[1024]; zpath(p, b); DIR *d = opendir(b); if (!d) return zerr(); struct dirent *e; long i = 0; long r = E_NOENT;
    while ((e = readdir(d))) { if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue; if (i++ == idx) { char f[1300]; snprintf(f, sizeof f, "%s/%s", b, e->d_name); struct stat st; memset(o, 0, sizeof *o); snprintf(o->name, 256, "%s", e->d_name); if (!stat(f, &st)) { o->size = st.st_size; o->is_dir = S_ISDIR(st.st_mode); o->mtime = (u32)st.st_mtime; } r = 0; break; } }
    closedir(d); return r; }
static long f_unlink(const char *p) { char b[1024]; zpath(p, b); struct stat st; if (!stat(b, &st) && S_ISDIR(st.st_mode)) return rmdir(b) ? zerr() : 0; return unlink(b) ? zerr() : 0; }
static long f_mounts(zmount *o, int n) {
    static const struct { const char *n, *l; } M[] = {{"home", "Personal"}, {"media", "Discos"}, {"tmp", "Temporal"}}; int k = 0;
    for (int i = 0; i < 3 && k < n; i++) { char p[40]; snprintf(p, 40, "/%s", M[i].n); struct statvfs v; if (statvfs(p, &v)) continue; memset(&o[k], 0, sizeof o[k]); snprintf(o[k].name, 16, "%s", M[i].n); snprintf(o[k].fstype, 8, "linux"); snprintf(o[k].label, 16, "%s", M[i].l); o[k].total = (u64)v.f_blocks * v.f_frsize; o[k].free_b = (u64)v.f_bavail * v.f_frsize; k++; }
    return k; }

/* ---------- procesos e hilos ---------- */
typedef struct { void (*fn)(void *); void *arg; } th_t;
static void *th_entry(void *a) { th_t t = *(th_t *)a; free(a); t.fn(t.arg); return 0; }
int zl_thread(void (*fn)(void *), void *arg) { th_t *t = malloc(sizeof *t); t->fn = fn; t->arg = arg; pthread_t p; pthread_attr_t at; pthread_attr_init(&at); pthread_attr_setstacksize(&at, 4 << 20); int r = pthread_create(&p, &at, th_entry, t); pthread_attr_destroy(&at); if (r) { free(t); return -12; } pthread_detach(p); return 1; }
static long p_spawn(const char *path, const char *args) {
    if (strncmp(path, "/rd/bin/remoto", 14)) return E_NOENT; pid_t p = fork(); if (p < 0) return E_IO;
    if (!p) { setsid(); if (fork()) _exit(0); execl(self_exe, self_exe, args && *args ? args : (char *)0, (char *)0); _exit(127); }
    waitpid(p, 0, 0); return 2; }

/* ---------- llamadas al sistema de ZunzunOS ---------- */
long sc5(long n, long a, long b, long c, long d, long e) {
    switch (n) {
    case 0: exit((int)a);
    case 1: sched_yield(); return 0;
    case 2: if (a > 0) usleep((useconds_t)a * 1000); return 0;
    case 3: return (long)now_ms();
    case 4: { time_t t = time(0); struct tm m; localtime_r(&t, &m); u32 *o = (u32 *)a; o[0] = m.tm_sec; o[1] = m.tm_min; o[2] = m.tm_hour; o[3] = m.tm_mday; o[4] = m.tm_mon + 1; o[5] = m.tm_year + 1900; return 0; }
    case 5: { char p[300]; snprintf(p, 300, "%s", (const char *)a); return p_spawn(p, (const char *)b); }
    case 6: return kill((pid_t)a, SIGTERM) ? E_INVAL : 0;
    case 7: return 0;
    case 8: { zsys *s = (zsys *)a; memset(s, 0, sizeof *s); if (x_ok()) { s->scr_w = DisplayWidth(D, scr); s->scr_h = DisplayHeight(D, scr); } long pg = sysconf(_SC_PHYS_PAGES), ps = sysconf(_SC_PAGESIZE), av = sysconf(_SC_AVPHYS_PAGES); s->mem_total = (u64)pg * ps; s->mem_free = (u64)av * ps; s->uptime_ms = now_ms();
        char nm[64]; first_if(nm, sizeof nm); if_mac(nm, s->hwmac); FILE *f = fopen("/proc/cpuinfo", "r"); if (f) { char l[300]; while (fgets(l, sizeof l, f)) if (!strncmp(l, "model name", 10)) { char *v = strchr(l, ':'); if (v) { v += 2; v[strcspn(v, "\n")] = 0; snprintf(s->cpu, 49, "%s", v); } break; } fclose(f); } s->layout = 1; return 0; }
    case 11: memcpy((void *)a, g_args, 1024); return 0;
    case 12: { fprintf(stderr, "[remoto] %s\n", (const char *)a); const char *lf = getenv("ZZREMOTO_REGISTRO"); if (lf) { FILE *f = fopen(lf, "a"); if (f) { fprintf(f, "[remoto] %s\n", (const char *)a); fclose(f); } } return 0; }
    case 13: return 0;
    case 15: return clip_set((const u8 *)a, b);
    case 16: return clip_get((u8 *)a, b);
    case 20: { zwincfg *cf = (zwincfg *)a; return w_create(cf, cf->title ? (const char *)(uintptr_t)cf->title : ""); }
    case 21: { zlw_t *w = wget((int)a); if (!w) return E_INVAL; w_destroy(w); return 0; }
    case 22: { zlw_t *w = wget((int)a); if (!w) return E_INVAL; w_present(w, (int)b, (int)c, (int)d, (int)e); return 0; }
    case 23: { zlw_t *w = wget((int)a); if (!w) return E_INVAL;
        switch (b) {
        case 1: XMapRaised(D, w->xw); XSetInputFocus(D, w->xw, RevertToParent, CurrentTime); break;
        case 2: XIconifyWindow(D, w->xw, scr); break;
        case 3: XMoveWindow(D, w->xw, (int)c, (int)d); break;
        case 4: net_state(w, A_MAXH, 1); net_state(w, A_MAXV, 1); break;
        case 5: { zevent ev; memset(&ev, 0, sizeof ev); ev.type = ZEV_CLOSE; ev.win = w->id; ev.x = (int)c; qpush(ev); break; }
        case 6: w->nocur = !!c; XDefineCursor(D, w->xw, w->nocur ? blank : None); break;
        case 7: w->rawkb = !!c; break;
        default: return E_INVAL; }
        XFlush(D); return 0; }
    case 24: { zlw_t *w = wget((int)a); if (!w) return E_INVAL; zwininfo *i = (zwininfo *)b; memset(i, 0, sizeof *i); Window ch; XTranslateCoordinates(D, w->xw, root, 0, 0, &w->x, &w->y, &ch);
        i->id = w->id; i->x = w->x; i->y = w->y; i->w = w->w; i->h = w->h; i->flags = w->flags; i->canvas = (u64)(uintptr_t)w->px; snprintf(i->title, 64, "%s", w->title); i->pid = getpid(); return 0; }
    case 25: return 0;
    case 26: return ev_pop((zevent *)a, b);
    case 27: { zlw_t *w = wget((int)a); if (!w || b <= 0 || c <= 0) return E_INVAL; canvas_new(w, (int)b, (int)c); return 0; }
    case 28: { zlw_t *w = wget((int)a); if (!w) return E_INVAL; set_title(w, (const char *)b); XFlush(D); return 0; }
    case 40: return f_open((const char *)a, (int)b);
    case 41: return close((int)a) ? E_INVAL : 0;
    case 42: { long r = read((int)a, (void *)b, c); return r < 0 ? zerr() : r; }
    case 43: { long r = write((int)a, (const void *)b, c); return r < 0 ? zerr() : r; }
    case 44: { off_t r = lseek((int)a, b, c == 0 ? SEEK_SET : c == 1 ? SEEK_CUR : SEEK_END); return r < 0 ? zerr() : r; }
    case 45: return f_stat((const char *)a, (zdirent *)b);
    case 46: return f_readdir((const char *)a, b, (zdirent *)c);
    case 47: { char p[1024]; zpath((const char *)a, p); return mkdir(p, 0755) && errno != EEXIST ? zerr() : 0; }
    case 48: return f_unlink((const char *)a);
    case 49: { char p[1024], q[1024]; zpath((const char *)a, p); zpath((const char *)b, q); return rename(p, q) ? zerr() : 0; }
    case 50: return f_mounts((zmount *)a, (int)b);
    case 51: sync(); return 0;
    case 60: return n_socket((int)a);
    case 61: return n_connect((int)a, (u32)b, (int)c, (int)d);
    case 62: return n_send((int)a, (const u8 *)b, c);
    case 63: return n_recv((int)a, (u8 *)b, c, (int)d);
    case 64: return n_dns((const char *)a, (u32 *)b);
    case 65: return E_NOSYS;
    case 66: return n_info((znet *)a);
    case 67: return n_bind((int)a, (int)b);
    case 68: return n_accept((int)a, (int)b);
    case 69: return n_sendto((int)a, (u32)b, (int)c, (const u8 *)d, e);
    case 70: return n_recvfrom((int)a, (u8 *)b, c, (int)d, (u32 *)e);
    case 71: return n_peer((int)a, (u32 *)b);
    case 80: return audio_write((const u8 *)a, b);
    case 81: snprintf((char *)a, b, "PulseAudio"); return 1;
    case 82: if (a >= 0) avol = a > 100 ? 100 : (int)a; return avol;
    case 83: return audio_space();
    case 102: return 0;
    case 103: return 0;
    case 109: return 1;
    case 110: return 0;
    case 112: return cap_screen((u32 *)a, b);
    case 120: pthread_exit(0);
    case 122:
        switch (a) {
        case 0: return cap_cursor((i32 *)b, (u32 *)c);
        case 1: inj_key((int)b, (int)c); return 0;
        case 2: inj_mouse((int)b, (int)c, (u32)d & 7, (int)e); return 0;
        case 3: return mon_ctl((int)b);
        case 4: return mon_read((u8 *)b, c);
        case 5: clip_ok(); return kgen; }
        return E_INVAL;
    }
    static int warned[128]; if (n >= 0 && n < 128 && !warned[n]) { warned[n] = 1; fprintf(stderr, "zzremoto: llamada %ld sin hacer en Linux\n", n); }
    return E_NOSYS; }

static void theme(void) {
    static const ztheme T = {0x0F766E, 0x3B4252, 0x111827, 0xFFFFFF, 0xC8CDD6, 0xC0392B, 0x0B3B3C, 0x134E4A, 0x1F2937, 0x111827, 0x0F766E, 0xCCFBF1, 0xF3F4F6, 0xE5E7EB, 0xC4C9D2, 0x1F2937, 0x6B7280, 0xFFFFFF, 1, 1, 0, 0, 1, 1, 1, 0, 0};
    TH = T; const char *l = getenv("LC_ALL"); if (!l || !*l) l = getenv("LC_MESSAGES"); if (!l || !*l) l = getenv("LANG"); TH.lang = !(l && !strncmp(l, "es", 2));
    const char *f = getenv("ZZREMOTO_IDIOMA"); if (f) TH.lang = !strcmp(f, "en"); }
int main(int argc, char **argv) {
    XInitThreads(); signal(SIGPIPE, SIG_IGN); signal(SIGCHLD, SIG_IGN);
    { ssize_t k = readlink("/proc/self/exe", self_exe, sizeof self_exe - 1); self_exe[k > 0 ? k : 0] = 0; }
    dl_iterate_phdr(phdr_cb, 0); paths_init(); keys_init(); theme();
    { u8 r[64]; if (getrandom(r, sizeof r, 0) == sizeof r) zc_seed(r, sizeof r); }
    int k = 0; for (int i = 1; i < argc && k < 1000; i++) k += snprintf(g_args + k, 1024 - k, "%s%s", i > 1 ? " " : "", argv[i]);
    if (!strcmp(g_args, "--help") || !strcmp(g_args, "-h")) { printf("zzremoto: escritorio remoto de ZunzunOS para Linux\n  zzremoto              ventana principal\n  zzremoto --servicio   dejar controlar este equipo\n  zzremoto --ver DEST   ver y controlar otro equipo (numero de 9 cifras o direccion)\n"); return 0; }
    return z_app_main(g_args); }
