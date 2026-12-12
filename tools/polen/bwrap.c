/* bwrap para los paquetes de Polen: GTK lanza cada cargador de imagenes con bubblewrap, que usa espacios de nombres y
   filtros de llamadas que Polen no tiene. Este sustituto entiende sus opciones, aplica las que se pueden (variables de
   entorno y carpeta de trabajo) y ejecuta el programa SIN aislarlo.
   Se compila en el paquete: cc -Os -static -s bwrap.c -o bwrap */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/prctl.h>
#include <signal.h>
int main(int c, char **v) {
    static const char *two[] = {"--bind", "--bind-try", "--dev-bind", "--dev-bind-try", "--ro-bind", "--ro-bind-try", "--symlink", "--file", "--bind-data", "--ro-bind-data", "--chmod", "--setenv", "--bind-fd", "--ro-bind-fd", 0};
    static const char *one[] = {"--args", "--argv0", "--userns", "--userns2", "--pidns", "--uid", "--gid", "--hostname", "--chdir", "--unsetenv", "--lock-file", "--sync-fd", "--remount-ro", "--exec-label", "--file-label", "--proc", "--dev", "--tmpfs", "--mqueue", "--dir", "--seccomp", "--add-seccomp-fd", "--block-fd", "--userns-block-fd", "--info-fd", "--json-status-fd", "--cap-add", "--cap-drop", "--perms", "--size", 0};
    const char *path = getenv("PATH"), *home = getenv("HOME"), *run = getenv("XDG_RUNTIME_DIR"), *cache = getenv("XDG_CACHE_HOME"); char p0[512], h0[512], r0[512], c0[512]; snprintf(p0, 512, "%s", path ? path : "/usr/bin:/bin"); snprintf(h0, 512, "%s", home ? home : "/"); snprintf(r0, 512, "%s", run ? run : ""); snprintf(c0, 512, "%s", cache ? cache : ""); char *a0 = 0; int i = 1;
    for (; i < c; i++) {
        char *o = v[i]; int n = 0; if (o[0] != '-') break; if (!strcmp(o, "--")) { i++; break; } if (!strcmp(o, "--version")) { puts("bubblewrap 0.11.0"); return 0; }
        for (int k = 0; two[k]; k++) if (!strcmp(o, two[k])) n = 2; for (int k = 0; one[k]; k++) if (!strcmp(o, one[k])) n = 1; if (i + n >= c) return 1;
        if (!strcmp(o, "--clearenv")) clearenv(); else if (!strcmp(o, "--setenv")) setenv(v[i + 1], v[i + 2], 1); else if (!strcmp(o, "--unsetenv")) unsetenv(v[i + 1]); else if (!strcmp(o, "--argv0")) a0 = v[i + 1]; else if (!strcmp(o, "--chdir")) { if (chdir(v[i + 1])) { } } else if (!strcmp(o, "--die-with-parent")) prctl(PR_SET_PDEATHSIG, SIGKILL); i += n;
    }
    if (i >= c) return 1; setenv("PATH", p0, 0); setenv("HOME", h0, 1); if (r0[0]) setenv("XDG_RUNTIME_DIR", r0, 1); if (c0[0]) setenv("XDG_CACHE_HOME", c0, 1); else unsetenv("XDG_CACHE_HOME"); char *prog = v[i]; if (a0) v[i] = a0; execvp(prog, v + i); perror("bwrap"); return 127;
}
