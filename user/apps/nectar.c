/* Nectar: ejecuta programas de Windows en ZunzunOS (al estilo de Wine). Ver docs/NECTAR.md.
   Uso: nectar [--prueba] RUTA.exe [argumentos]   (sin ruta, pregunta que programa abrir)
   El motor esta en user/apps/nectar/ y entra aqui por #include, como Alquimia. */
#include "nectar/nx.h"
#include "nectar/mem.c"
#include "nectar/pe.c"
#include "nectar/k32.c"
#include "nectar/k32b.c"
#include "nectar/fmt.c"
#include "nectar/crt.c"
#include "nectar/crt2.c"
#include "nectar/consola.c"
#include "nectar/gdi.c"
#include "nectar/u32.c"
#include "nectar/u32w.c"
#include "nectar/varios.c"
#include "nectar/tabla.c"

#define STACK_TOP 0x7FFFFFF00000UL
static char exe_z[320], exe_args[1024];

static int file_exists(const char *p) { zdirent d; return !z_stat(p, &d) && !d.is_dir; }
/* separa "RUTA.exe argumentos": la ruta puede tener espacios (viene de Archivos) */
static int split_args(const char *a) {
    if (file_exists(a)) { strncpy0(exe_z, a, 320); exe_args[0] = 0; return 1; }
    for (const char *p = a; *p; p++) if (!strncasecmp(p, ".exe", 4) && (p[4] == ' ' || !p[4])) {
        int n = p + 4 - a; if (n >= 320) return 0; memcpy(exe_z, a, n); exe_z[n] = 0; const char *r = p + 4; while (*r == ' ') r++; strncpy0(exe_args, r, 1024);
        return file_exists(exe_z);
    }
    strncpy0(exe_z, a, 320); return file_exists(a);
}
static void mkdirs(const char *z) { char t[320]; strncpy0(t, z, 320); for (char *p = t + 1; *p; p++) if (*p == '/') { *p = 0; z_mkdir(t); *p = '/'; } z_mkdir(t); }
static u64 low_copy(const void *p, long n) { void *d = nx_alloc(n); memcpy(d, p, n); return (u64)d; }

static int pick_exe(void) {
    zsys s; z_sysinfo(&s); int w = 560, h = 250; zwin *win = zw_new("Néctar", (s.scr_w - w) / 2, (s.scr_h - h) / 2 - 40, w, h, WF_DECOR); if (!win) return 0;
    zevent e; int r = -1;
    while (r < 0) {
        g_clear(win, UI_BG); g_grad(win, 0, 0, w, 86, 0xB45309, 0xD97706); g_text2(win, 24, 18, "Néctar", 0xFFFFFF, 3);
        g_text(win, 26, 62, "Programas de Windows en ZunzúnOS", 0xFEF3C7);
        g_text(win, 26, 108, "Elige un programa .exe para ejecutarlo. Néctar sirve para", UI_TEXT);
        g_text(win, 26, 128, "programas sencillos de 32 y 64 bits (consola y ventanas).", UI_TEXT);
        ui_button(win, w - 340, h - 50, 150, 32, "Cerrar", 0); ui_button(win, w - 180, h - 50, 160, 32, "Elegir programa...", 2); zw_present(win);
        if (!z_event(&e, -1) || e.win != (u32)win->id) continue;
        if (e.type == EV_CLOSE || (e.type == EV_KEY && e.ch == 27)) r = 0;
        else if ((e.type == EV_KEY && e.ch == '\n') || (e.type == EV_DOWN && ui_in(e.x, e.y, w - 180, h - 50, 160, 32))) {
            char p[320] = ""; if (z_pick_file(tr("Elige un programa de Windows"), "exe", p, 320)) { strncpy0(exe_z, p, 320); r = file_exists(exe_z); }
        } else if (e.type == EV_DOWN && ui_in(e.x, e.y, w - 340, h - 50, 150, 32)) r = 0;
    }
    zw_close(win); return r;
}

/* el arranque que tiene que hacerse en la pila del programa (en 32 bits, por debajo de 4 GB) */
static u64 start_prog(void *arg) {
    nx_thread *t = arg; (void)t;
    nx_tls_thread(1); nx_dll_notify(1);
    u64 entry = nx_exe->base + nx_exe->entry;
    nx_log("entrada en 0x%lx", (unsigned long)entry);
    u32 r = (u32)nx_call(entry, 1, nx_peb_addr());
    nx_log("la funcion de entrada ha vuelto: %u", r);
    k_ExitProcess(r);
}

int main(const char *a) {
    while (!strncmp(a, "--prueba", 8)) { nx_prueba = 1; a += 8; while (*a == ' ') a++; }
    if (!*a) { if (!pick_exe()) return 0; } else if (!split_args(a)) { char m[400]; snprintf(m, 400, tr("No se encuentra el programa %s."), a); nx_fatal("Néctar", m); }
    /* C: en /sys/NECTAR/C (o en la memoria si no hay disco del sistema) */
    zdirent d; if (z_stat("/sys", &d)) strcpy(nx_croot, "/rd/tmp/NECTAR/C");
    mkdirs(nx_croot); { char t[320]; snprintf(t, 320, "%s/windows/temp", nx_croot); mkdirs(t); snprintf(t, 320, "%s/windows/system32", nx_croot); mkdirs(t); snprintf(t, 320, "%s/users/zunzun", nx_croot); mkdirs(t); }
    char wexe[320]; nx_winpath(exe_z, wexe, 320);
    strncpy0(nx_cdir, wexe, 300); { char *s = strrchr(nx_cdir, '\\'); if (s) { if (s - nx_cdir == 2) s[1] = 0; else *s = 0; } }
    ctype_init();
    nx_hstdin = nx_hnew(HT_CON_IN, 0); nx_hstdout = nx_hnew(HT_CON_OUT, 0); nx_hstderr = nx_hnew(HT_CON_OUT, 0);
    nx_log("abriendo %s (%s)", exe_z, wexe);
    /* cargar el .exe (y sus DLL) */
    char err[400] = "";
    nx_mod *m = load_pe(exe_z, wexe, 0, 0, err, 400);
    if (!m) { char t[500]; snprintf(t, 500, "%s\n\n%s", wexe, err[0] ? err : tr("No se puede cargar el programa.")); nx_fatal("Néctar", t); }
    st_init(); u32_init();
    const u8 *oh = (const u8 *)(m->base + *(u32 *)(m->base + 0x3C) + 24);
    u16 subsys = *(u16 *)(oh + 68); u64 stack = nx_is32 ? *(u32 *)(oh + 72) : *(u64 *)(oh + 72);
    con_gui = subsys == 2;
    { const char *b = strrchr(wexe, '\\'); con_title(b ? b + 1 : wexe); }
    /* linea de ordenes */
    { char cl[1500], a8[1500]; snprintf(cl, 1500, "\"%s\"%s%s", wexe, exe_args[0] ? " " : "", exe_args); int n = nx_u2a(cl, a8, 1500);
      nx_cmdline_a = low_copy(a8, n + 1); WCHAR w[1500]; int wn = nx_u2w(cl, w, 1500); nx_cmdline_w = low_copy(w, (wn + 1) * 2); }
    env_init();
    nx_log("programa de %d bits, %s, pila %lu KB", nx_is32 ? 32 : 64, con_gui ? "ventanas" : "consola", (unsigned long)(stack >> 10));
    if (!con_gui) con_open();
    if (nx_is32) {
        u64 ss = MAX(MIN(stack, 64UL << 20), 1UL << 20) + (256 << 10), lo = nx_vres(0, ss, VK_STACK);
        if (!lo) nx_fatal("Néctar", tr("No hay memoria para la pila del programa."));
        nx_thread *t = nx_thread_main(lo, lo + ss);
        nx_on_stack(lo + ss - 64, start_prog, t);
    } else {
        nx_thread *t = nx_thread_main(STACK_TOP - (8UL << 20), STACK_TOP);
        start_prog(t);
    }
    return 0;
}
