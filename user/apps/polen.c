/* Polen: ejecuta programas de Linux empaquetados (.zpk) en ZunzunOS. Ver docs/POLEN.md.
   Uso: polen                                  abre Firefox (o explica como instalarlo)
        polen PAQUETE.zpk                      instala el paquete si no esta en /sys/PROGRAMAS y lo abre
        polen --prueba PAQUETE.zpk [orden...]  ejecuta una orden del paquete y escribe el resultado en el registro
   La capa del kernel esta en kernel/polen; el servidor de ventanas, en polen/wl.c. */
#include "z.h"
#include "polen/lx.h"
#define M_ALTGR 8
static void plog(const char *f, ...) { char b[400]; va_list a; va_start(a, f); vsnprintf(b, 400, f, a); va_end(a); z_log(b); }
#include "polen/wl.c"
static char env[8192]; static int envn; static char name[64] = "Firefox", cmd[2048], datos[400]; static int test;
static void setenv_(const char *s) { int l = strlen(s) + 1; if (envn + l < (int)sizeof env) { memcpy(env + envn, s, l); envn += l; } }
static int run(const char *c) {   /* palabras separadas por espacios; "..." las agrupa */
    static char b[16384]; int n = 0; const char *p = c; while (*p && n < 6000) { while (*p == ' ') p++; if (!*p) break; int q = 0; while (*p && (q || *p != ' ')) { if (*p == '"') q = !q; else b[n++] = *p; p++; } b[n++] = 0; } b[n++] = 0; memcpy(b + n, env, envn); n += envn; b[n++] = 0; return pl_spawn(b, n);
}

/* ---------- ventana de espera e instalacion ---------- */
static zwin *sw; static char smsg[300]; static int sperc = -1; static u64 st0;
static int wraptext(zwin *w, int x, int y, int mw, const char *s, u32 c) { char l[200]; int n = 0, sp = -1; const char *p = s; while (*p) { n = 0; sp = -1; int cw = 0; const char *q = p; while (*q && *q != '\n' && cw < mw / 8 && n < 198) { if (*q == ' ') sp = n; if ((*q & 0xC0) != 0x80) cw++; l[n++] = *q++; } if (*q && *q != '\n' && sp > 0) n = sp; l[n] = 0; g_text(w, x, y, l, c); y += 20; p += n; while (*p == ' ') p++; if (*p == '\n') p++; } return y; }
static void s_draw(void) {
    if (!sw) return; g_clear(sw, UI_BG); g_round(sw, 24, 26, 56, 56, 14, 0xEA580C); g_text2(sw, 36, 38, "Ff", 0xFFFFFF, 2); g_text2(sw, 98, 28, name, UI_TEXT, 2); g_text(sw, 98, 62, smsg, UI_MUTED);
    int W = sw->w - 48; g_round(sw, 24, 104, W, 8, 4, UI_LINE); if (sperc >= 0) g_round(sw, 24, 104, MAX(8, W * sperc / 100), 8, 4, UI_ACC); else { int p = (int)((z_ms() - st0) / 6 % (W - 90)); g_round(sw, 24 + p, 104, 90, 8, 4, UI_ACC); } zw_present(sw);
}
static void s_open(const char *m) { strncpy0(smsg, m, 300); if (!sw) { zsys s; z_sysinfo(&s); st0 = z_ms(); sw = zw_new(name, (s.scr_w - 460) / 2, (s.scr_h - 132) / 2, 460, 132, WF_DECOR); } s_draw(); }
static int s_closed; static void s_ev(zevent *e) { if (e->type == EV_THEME) z_theme_get(&TH); if (sw && e->win == (u32)sw->id && e->type == EV_CLOSE) s_closed = 1; }
static void s_close(void) { if (sw) zw_close(sw); sw = 0; }
static void box(const char *msg) { if (test) { plog("polen: %s", msg); return; } s_close(); zsys s; z_sysinfo(&s); zwin *w = zw_new(name, (s.scr_w - 520) / 2, (s.scr_h - 200) / 2, 520, 200, WF_DECOR); zevent e; if (!w) return;
    for (;;) { g_clear(w, UI_BG); wraptext(w, 20, 20, 480, msg, UI_TEXT); ui_button(w, 400, 154, 100, 30, "Aceptar", 2); zw_present(w); if (!z_event(&e, -1) || e.win != (u32)w->id) continue; if (e.type == EV_CLOSE || (e.type == EV_KEY && (e.ch == 27 || e.ch == '\n')) || (e.type == EV_DOWN && ui_in(e.x, e.y, 400, 154, 100, 30))) break; } zw_close(w); }
static const char *base(const char *p) { const char *b = strrchr(p, '/'); return b ? b + 1 : p; }
static void titulo(const char *p, char *o) { int k = 0; for (p = base(p); *p && *p != '.' && k < 60; p++, k++) o[k] = k && *p >= 'A' && *p <= 'Z' ? *p | 32 : *p; o[k] = 0; }   /* FIREFOX.ZPK -> Firefox */
static int is_zpk(const char *p) { char m[4]; int f = z_open(p, O_READ); if (f < 0) return 0; long r = z_read(f, m, 4); z_close(f); return r == 4 && !memcmp(m, "ZPK1", 4); }
static int install(const char *src, char *dst) {   /* copia el paquete a /sys/PROGRAMAS; 0 si queda instalado */
    zdirent d; char m[400], t[240]; if (z_stat(src, &d)) return -2; snprintf(dst, 200, "/sys/PROGRAMAS/%s", base(src)); snprintf(t, 240, "%s.parte", dst); zdirent o; u64 old = z_stat(dst, &o) ? 0 : o.size;
    zmount mn[24]; int k = z_mounts(mn, 24); for (int i = 0; i < k; i++) if (!strcmp(mn[i].name, "sys") || !strcmp(mn[i].name, "/sys")) if (mn[i].free_b < d.size + (8 << 20)) { snprintf(m, 400, _("No hay sitio: el programa ocupa %lu MB y en el disco del sistema quedan %lu MB libres."), d.size >> 20, mn[i].free_b >> 20); box(m); return -28; }
    (void)old; z_mkdir("/sys/PROGRAMAS"); int f = z_open(src, O_READ), g = z_open(t, O_WRITE | O_CREATE | O_TRUNC), e = 0; if (f < 0 || g < 0) { if (f >= 0) z_close(f); if (g >= 0) z_close(g); return -5; } char *b = malloc(1 << 20); u64 n = 0; long r; s_closed = 0; s_open(_("Instalando...")); u64 ti = 0;
    while ((r = z_read(f, b, 1 << 20)) > 0) { if (z_write(g, b, r) != r) { e = -28; break; } n += r; if (z_ms() - ti > 120) { ti = z_ms(); sperc = d.size ? (int)(n * 100 / d.size) : 0; s_draw(); zevent ev; while (z_event(&ev, 0)) s_ev(&ev); if (s_closed) { e = -125; break; } } } if (r < 0) e = r; free(b); z_close(f); z_close(g); if (!e && n != d.size) e = -5;
    if (e) { z_unlink(t); sperc = -1; if (e != -125) box(_("No se pudo copiar el programa al disco del sistema.")); else s_close(); return e; } z_unlink(dst); e = z_rename(t, dst); z_sync(); sperc = -1; plog("polen: instalado %s (%lu MB)", dst, n >> 20); z_notify(); return e;
}
static int find(char *o) { static const char *N = "FIREFOX.ZPK"; zdirent d; strcpy(o, "/sys/PROGRAMAS/FIREFOX.ZPK"); if (!z_stat(o, &d)) return 1; zmount m[24]; int k = z_mounts(m, 24); for (int i = 0; i < k; i++) { const char *r = m[i].name[0] == '/' ? m[i].name + 1 : m[i].name; if (!strcmp(r, "rd")) continue; snprintf(o, 200, "/%s/%s", r, N); if (!z_stat(o, &d)) return 2; snprintf(o, 200, "/%s/PROGRAMAS/%s", r, N); if (!z_stat(o, &d)) return 2; } return 0; }
static int missing(char *o) {   /* no hay paquete: explicar y dejar elegirlo. 1 si se eligio uno */
    zsys s; z_sysinfo(&s); zwin *w = zw_new(name, (s.scr_w - 560) / 2, (s.scr_h - 270) / 2, 560, 270, WF_DECOR); zevent e; int r = -1; if (!w) return 0;
    while (r < 0) { g_clear(w, UI_BG); g_round(w, 24, 24, 56, 56, 14, 0xEA580C); g_text2(w, 36, 36, "Ff", 0xFFFFFF, 2); g_text2(w, 98, 34, _("Firefox no está instalado"), UI_TEXT, 2);
        wraptext(w, 24, 100, 512, _("Firefox se instala aparte porque no es parte de ZunzúnOS. Copia el archivo FIREFOX.ZPK en una memoria USB o en cualquier disco y conéctalo a este equipo, o elige aquí el archivo si ya lo tienes."), UI_TEXT);
        ui_button(w, 24, 222, 100, 32, "Cancelar", 0); ui_button(w, 356, 222, 180, 32, "Elegir archivo...", 2); zw_present(w); if (!z_event(&e, -1)) continue; if (e.win != (u32)w->id) continue; if (e.type == EV_CLOSE || (e.type == EV_KEY && e.ch == 27)) r = 0; else if (e.type == EV_DOWN) { if (ui_in(e.x, e.y, 24, 222, 100, 32)) r = 0; else if (ui_in(e.x, e.y, 356, 222, 180, 32) && z_pick_file(tr("Elegir programa"), "zpk", o, 200)) r = 1; } }
    zw_close(w); return r; }

/* ---------- datos del programa (perfil): se guardan en /sys/ZUNZUN/POLEN al cerrar ---------- */
/* archivo: "ZPD1" y, por cada archivo, {u32 largo del nombre, u32 permisos, u64 tamano} nombre datos */
typedef struct { u8 *b; long n, cap; int err; } of_t;
static void of_put(of_t *o, const void *p, long n) { if (o->n + n > o->cap) { long c = MAX(o->cap * 2, o->n + n + (4 << 20)); u8 *q = c > 512l << 20 ? 0 : realloc(o->b, c); if (!q) { o->err = 1; return; } o->b = q; o->cap = c; } memcpy(o->b + o->n, p, n); o->n += n; }
static int skip(const char *n) { static const char *X[] = {"cache2", "startupCache", "shader-cache", "lock", ".parentlock", "crashes", "minidumps", "datareporting", "saved-telemetry-pings", "Crash Reports", "Pending Pings", "thumbnails", ".startup-incomplete", "safebrowsing", "jumpListCache", "cache"}; for (unsigned i = 0; i < sizeof X / sizeof *X; i++) if (!strcmp(n, X[i])) return 1; return 0; }
static int extra(const char *n) { return !strcmp(n, "security_state") || strstr(n, "rsegmnoittet-es.sqlite") != 0; }   /* listas que publica Mozilla (bloqueos, certificados): ocupan mucho y se pueden volver a bajar */
/* g: 0 los datos del usuario, 1 solo los extra; in: ya dentro de una carpeta extra */
static void pack(of_t *o, const char *dir, int depth, int g, int in) {
    int f = l_open(dir, 0x10000, 0); if (f < 0) return; char *b = malloc(32768); long r; char *ns = malloc(65536); int nn = 0; while ((r = l_getdents(f, b, 32768)) > 0) for (long i = 0; i < r;) { char *e = b + i; int l = *(u16 *)(e + 16), t = (u8)e[18]; const char *n = e + 19; i += l; if (!strcmp(n, ".") || !strcmp(n, "..") || skip(n) || nn > 65000) continue; ns[nn++] = t; strcpy(ns + nn, n); nn += strlen(n) + 1; } l_close(f); free(b);
    for (int i = 0; i < nn;) { int t = ns[i++]; char p[700]; snprintf(p, 700, "%s/%s", dir, ns + i); i += strlen(ns + i) + 1; int x = in || extra(base(p)); if (t == 4) { if (depth < 12 && (g || !x)) pack(o, p, depth + 1, g, x); continue; } if (t != 8 || x != g) continue; u64 st[18]; if (L2(6, p, st)) continue; long sz = st[6]; int g = l_open(p, 0, 0); if (g < 0) continue; const char *rel = p + 13; struct { u32 l, m; u64 s; } h = {strlen(rel), (u32)st[3] & 0777, sz}; of_put(o, &h, 16); of_put(o, rel, h.l); char *q = malloc(262144); while (sz > 0) { long k = l_read(g, q, MIN(sz, 262144)); if (k <= 0) { memset(q, 0, 4096); k = MIN(sz, 4096); } of_put(o, q, k); sz -= k; } free(q); l_close(g); }
    free(ns); }
static void dfile(char *o, const char *x) { char n[40]; int k = 0; for (const char *p = name; *p && k < 30; p++) if ((*p | 32) >= 'a' && (*p | 32) <= 'z') n[k++] = *p & ~32; n[k] = 0; snprintf(o, 120, "/sys/ZUNZUN/POLEN/%s.%s", n, x); }
/* Se hace una copia en memoria con los programas parados un instante (asi las bases de datos quedan coherentes) y se escribe al disco a
   trozos, sin parar las ventanas. Si nada ha cambiado desde la ultima vez no se escribe */
static of_t so; static int sfd = -1, sg; static long soff; static u64 shash[2], snext, sini;
static u64 hash(const u8 *b, long n) { u64 h = 14695981039346656037ul; for (; n >= 8; b += 8, n -= 8) h = (h ^ *(const u64 *)b) * 1099511628211ul, h ^= h >> 29; return h; }
static void d_drop(void) { if (sfd >= 0) z_close(sfd); sfd = -1; free(so.b); memset(&so, 0, sizeof so); }
static int d_begin(int ice, int g) {   /* 1: hay una copia que escribir */
    if (!datos[0]) return 0; d_drop(); sini = z_ms(); if (ice) pl_ice(1); of_put(&so, "ZPD1", 4); char d[440]; strncpy0(d, datos, 400); for (char *p = d; *p;) { char *e = strchr(p, ' '); if (e) *e = 0; char q[460]; snprintf(q, 460, "/home/zunzun/%s", p); pack(&so, q, 0, g, 0); if (!e) break; p = e + 1; }
    if (ice) pl_ice(0); struct { u32 l, m; u64 s; } h = {0, 0, 0}; of_put(&so, &h, 16); if (so.err) { plog("polen: sin memoria para guardar los datos"); d_drop(); return 0; } u64 k = hash(so.b, so.n); if (k == shash[g]) { d_drop(); return 0; } shash[g] = k; sg = g;
    char t[120]; dfile(t, g ? "NUX" : "NUE"); z_mkdir("/sys/ZUNZUN"); z_mkdir("/sys/ZUNZUN/POLEN"); sfd = z_open(t, O_WRITE | O_CREATE | O_TRUNC); soff = 0; if (sfd < 0) { plog("polen: no se pueden guardar los datos (%d)", sfd); d_drop(); shash[g] = 0; return 0; } return 1;
}
static void d_step(void) {   /* escribe el siguiente trozo y, con el ultimo, pone la copia en su sitio (la anterior queda como .ANT) */
    if (sfd < 0) return; long k = MIN(so.n - soff, 262144); char a[120], t[120], v[120]; dfile(a, sg ? "EXT" : "DAT"); dfile(t, sg ? "NUX" : "NUE"); dfile(v, "ANT"); if (k && z_write(sfd, so.b + soff, k) != k) { d_drop(); z_unlink(t); shash[sg] = 0; plog("polen: no hay sitio para guardar los datos"); return; } soff += k; if (soff < so.n) return;
    long n = so.n; d_drop(); if (sg) z_unlink(a); else { z_unlink(v); z_rename(a, v); } z_rename(t, a); z_sync(); plog("polen: datos guardados (%ld KB, %lu ms)", n >> 10, z_ms() - sini);
}
static void d_save(void) { for (int g = 0; g < 2; g++) if (d_begin(0, g)) while (sfd >= 0) d_step(); }
static void d_auto(void) { if (sfd >= 0) { d_step(); return; } if (!datos[0] || z_ms() < snext) return; snext = z_ms() + 600000; d_begin(1, 0); }   /* a los 3 minutos y luego cada 10 */
static int rd_all(int f, void *p, long n) { while (n > 0) { long r = z_read(f, p, n); if (r <= 0) return 0; p = (char *)p + r; n -= r; } return 1; }
static int d_load1(const char *a) {
    int f = z_open(a, O_READ); if (f < 0) return -1; char m[4]; int ok = 0, k = 0; u8 *b = malloc(1 << 20); if (rd_all(f, m, 4) && !memcmp(m, "ZPD1", 4)) for (;;) { struct { u32 l, m; u64 s; } h; char n[700], p[720]; if (!rd_all(f, &h, 16)) break; if (!h.l) { ok = 1; break; } if (h.l > 600 || !rd_all(f, n, h.l)) break; n[h.l] = 0; if (strstr(n, "..")) break; snprintf(p, 720, "/home/zunzun/%s", n); for (char *q = p + 13; (q = strchr(q, '/')); q++) { *q = 0; L2(83, p, 0700); *q = '/'; } int g = l_open(p, 0x241, h.m); u64 s = h.s; while (s) { long c = MIN(s, 1 << 20); if (!rd_all(f, b, c)) break; if (g >= 0) l_write(g, b, c); s -= c; } if (g >= 0) l_close(g); if (s) break; k++; }
    free(b); z_close(f); plog("polen: datos de %s: %d archivos%s", a, k, ok ? "" : ", incompleto"); return ok ? 0 : -1;
}
static void d_load(void) { char a[120]; if (!datos[0]) return; zdirent d; dfile(a, "EXT"); if (!z_stat(a, &d)) d_load1(a); dfile(a, "DAT"); if (!z_stat(a, &d) && !d_load1(a)) return; dfile(a, "ANT"); if (!z_stat(a, &d)) d_load1(a); }

/* /etc/polen.txt del paquete: nombre=, orden=, env= (varias), datos= (carpetas de la casa que se conservan) */
static void conf(void) {
    int f = l_open("/etc/polen.txt", 0, 0); if (f < 0) return; static char b[8192]; long n = l_read(f, b, 8191); l_close(f); if (n <= 0) return; b[n] = 0;
    for (char *p = b; *p;) { char *e = strchr(p, '\n'); if (e) *e = 0; if (!strncmp(p, "nombre=", 7)) strncpy0(name, p + 7, 64); else if (!strncmp(p, "orden=", 6)) strncpy0(cmd, p + 6, sizeof cmd); else if (!strncmp(p, "datos=", 6)) strncpy0(datos, p + 6, sizeof datos); else if (!strncmp(p, "env=", 4)) setenv_(p + 4); if (!e) break; p = e + 1; }
}
static void casa(void) { char d[440]; strncpy0(d, datos, 400); for (char *p = d; *p;) { char *e = strchr(p, ' '); if (e) *e = 0; char q[460]; snprintf(q, 460, "/home/zunzun/%s", p); for (char *k = q + 13; (k = strchr(k, '/')); k++) { *k = 0; L2(83, q, 0700); *k = '/'; } L2(83, q, 0700); if (!e) break; p = e + 1; } }   /* crea las carpetas de datos */
/* carpetas del usuario (documentos, descargas, escritorio) para los dialogos de abrir y guardar. Va despues de recuperar el perfil */
static void carpetas(void) {
    char d[200], b[1200]; z_docdir(d); char dl[220]; snprintf(dl, 220, "%s/Descargas", d); z_mkdir(dl); int live = strncmp(d, "/sys", 4) != 0; L2(83, "/home/zunzun/.config", 0700); int g = l_open("/home/zunzun/.config/user-dirs.dirs", 0x241, 0600);
    if (g >= 0) { int n = snprintf(b, sizeof b, "XDG_DESKTOP_DIR=\"/zunzun%s/ESCRITORIO\"\nXDG_DOWNLOAD_DIR=\"/zunzun%s\"\nXDG_DOCUMENTS_DIR=\"/zunzun%s\"\nXDG_PICTURES_DIR=\"/zunzun%s\"\nXDG_MUSIC_DIR=\"/zunzun%s\"\nXDG_VIDEOS_DIR=\"/zunzun%s\"\n", live ? "/rd/tmp" : "/sys", dl, d, d, d, d); l_write(g, b, n); l_close(g); }
    L2(83, "/home/zunzun/.config/gtk-3.0", 0700); g = l_open("/home/zunzun/.config/gtk-3.0/bookmarks", 0x241, 0600); if (g >= 0) { int n = snprintf(b, sizeof b, "file:///zunzun %s\n", _("Unidades")); l_write(g, b, n); l_close(g); }
}
/* El reloj del equipo lleva la hora local y los programas de Linux necesitan la universal: la calcula la orden date del paquete, que conoce las reglas de cada zona */
static void zona(void) {
    char z[48], c[200], b[32]; z_zona(z, 48); if (!z[0]) return; snprintf(c, 200, "TZ=%s", z); setenv_(c); u32 t[6]; z_time(t); snprintf(c, 200, "/bin/sh -c \"date -d '%04u-%02u-%02u %02u:%02u:%02u' +%%s >/tmp/.hora\"", t[5], t[4], t[3], t[2], t[1], t[0]); int p = run(c), x; if (p < 0) return; u64 t0 = z_ms(); while (l_wait(&x) != p && z_ms() - t0 < 3000) z_sleep(5);
    int f = l_open("/tmp/.hora", 0, 0); long n = f < 0 ? 0 : l_read(f, b, 31); if (f >= 0) l_close(f); if (n < 9) { plog("polen: no se pudo calcular la zona horaria %s", z); return; } b[n] = 0; long u = 0; for (char *q = b; *q >= '0' && *q <= '9'; q++) u = u * 10 + *q - '0';
    int y = t[5], m = t[4]; y -= m <= 2; long e = y / 400, ye = y - e * 400, dy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + t[3] - 1, l = (e * 146097 + ye * 365 + ye / 4 - ye / 100 + dy - 719468) * 86400 + t[2] * 3600 + t[1] * 60 + t[0]; pl_offset(u - l); plog("polen: zona %s, %ld s", z, u - l);
}
static int other(void) {   /* ya hay otro Polen abierto: traer sus ventanas */
    zproc p[64]; int n = z_procs(p, 64), me = 0, o = 0; for (int i = 0; i < n; i++) if (!strcmp(p[i].name, "polen") && p[i].pid > me) me = p[i].pid; for (int i = 0; i < n; i++) if (!strcmp(p[i].name, "polen") && p[i].pid != me) o = p[i].pid; if (!o) return 0; zwininfo w[64]; n = zw_list(w, 64); for (int i = 0; i < n; i++) if (w[i].pid == o) zw_op(w[i].id, 1, 0, 0); plog("polen: ya estaba abierto (%d)", o); return 1;
}
int main(const char *args) {
    char pkg[200] = "", dst[200]; const char *a = args; if (!strncmp(a, "--prueba ", 9)) { test = 1; a += 9; } if (test) { int k = 0; while (*a && *a != ' ' && k < 199) pkg[k++] = *a++; pkg[k] = 0; while (*a == ' ') a++; } else { strncpy0(pkg, a, 200); if (other()) return 0; }
    if (z_sess(0, 0, 0) & 2) { box(_("Los programas de Linux no se pueden abrir en la sesión de invitado.")); return 1; }
    if (!pkg[0]) { int f = find(pkg); if (!f && !missing(pkg)) return 0; }
    if (!test && !is_zpk(pkg)) { box(_("Este archivo no es un programa para ZunzúnOS.")); return 1; }
    zdirent d; if (!test && strncmp(pkg, "/sys/PROGRAMAS/", 15) && !z_stat("/sys", &d)) { char m[300]; z_stat(pkg, &d); titulo(pkg, name); snprintf(m, 300, _("¿Instalar %s en este equipo? Ocupa %lu MB."), name, d.size >> 20); if (!ui_confirm(_("Instalar programa"), m)) return 0; int e = install(pkg, dst); if (e) return 1; strcpy(pkg, dst); }
    zsys s; z_sysinfo(&s); if (!test && s.mem_total < 1900ul << 20) { char m[300]; snprintf(m, 300, _("Este programa necesita al menos 2 GB de memoria y el equipo tiene %lu MB."), s.mem_total >> 20); box(m); return 1; }
    if (!test) s_open(_("Abriendo...")); u64 t0 = z_ms(); int r = pl_enable(pkg); plog("polen: %s: %d", pkg, r); if (r < 0) { box(_("No se pudo abrir el paquete del programa. Puede que esté dañado: cópialo de nuevo.")); return 1; }
    setenv_("PATH=/usr/bin:/bin:/usr/sbin:/sbin"); setenv_("HOME=/home/zunzun"); setenv_("USER=zunzun"); setenv_("LOGNAME=zunzun"); setenv_("TERM=dumb"); setenv_("XDG_RUNTIME_DIR=/run/user/1000"); setenv_("WAYLAND_DISPLAY=wayland-0"); setenv_("XDG_SESSION_TYPE=wayland"); setenv_("GDK_BACKEND=wayland"); setenv_(TH.lang ? "LANG=en_US.UTF-8" : "LANG=es_ES.UTF-8"); setenv_(TH.lang ? "LANGUAGE=en_US:en" : "LANGUAGE=es_ES:es");
    conf(); casa(); zona(); if (test) { if (a[0]) { strncpy0(cmd, a, sizeof cmd); datos[0] = 0; } } else d_load(); carpetas(); if (wl_start("/run/user/1000/wayland-0")) return 1;
    if (!test) z_diag();   /* por si el equipo se queda parado: lo ultimo que se supo */
    u64 tg = 0; int pid = run(cmd), fin = 0, st = 0; plog("polen: %s: pid %d", cmd, pid); if (pid < 0) { box(_("No se pudo iniciar el programa.")); return 1; } u64 tf = 0, td = 0;
    snext = z_ms() + 180000; u64 tm = z_ms(); if (test) pl_trace(2, 0); while (!fin) {
        if (test && z_ms() - tm > 15000) { tm = z_ms(); pl_trace(2, 1); pl_trace(1, 0); { static int nv; if (++nv == 5) pl_trace(2, 3); } zsys q; z_sysinfo(&q); plog("polen: %lu zonas, %lu Mpx, %lu Mpx con mezcla, %lu ms", st_n, st_px >> 20, st_bl >> 20, st_ms / q.tsc_khz); st_n = st_px = st_bl = st_ms = 0; wltr = 12; }
        if (!test) d_auto(); wl_step(sw ? 40 : sfd >= 0 ? 5 : 250, s_ev); if (sw) { if (everm) { s_close(); plog("polen: primera ventana a los %lu ms", z_ms() - t0); tg = z_ms() + 40000; } else if (z_ms() - td > 40) { td = z_ms(); s_draw(); } if (s_closed) { l_kill(pid, 15); s_closed = 0; } }
        if (tg && z_ms() > tg) { tg = 0; u64 o[4] = {0}; pl_info(o); plog("polen: %lu procesos, %lu hilos, %lu MB", o[0], o[1], o[2] >> 10); z_diag(); }
        if (test && everm == 1) { everm = 2; plog("polen: primera ventana a los %lu ms", z_ms() - t0); }
        for (;;) { int x = 0; long w = l_wait(&x); if (w <= 0) break; if (w == pid) { st = x; tf = z_ms() + 1; plog("polen: fin %d estado %x", pid, st); } } if (tf && (!cls || z_ms() - tf > 3000)) fin = 1;
    }
    if (!test) { d_save(); z_diag(); } if (test) pl_trace(1, 0); if (!test && !everm) { char m[300]; snprintf(m, 300, _("%s se cerró sin llegar a abrir su ventana (código %d). El detalle está en el registro del sistema."), name, st >> 8 ? st >> 8 : st); box(m); } return 0;
}
