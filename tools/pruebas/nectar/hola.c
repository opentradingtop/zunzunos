/* Prueba de consola para Nectar (msvcrt.dll, como un programa de MinGW). Cada linea que empieza por "OK" o "MAL" se
   comprueba desde tools/nectar_test.py en el registro del sistema. */
#include "sdk.h"
static int cmp(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }
static DWORD WINAPI hilo(void *p) { int n = (int)(size_t)p, s = 0; for (int i = 1; i <= n; i++) { s += i; Sleep(5); } return s; }
static int crit[16]; static volatile int cuenta;
static DWORD WINAPI sumador(void *p) { for (int i = 0; i < 2000; i++) { EnterCriticalSection(crit); cuenta++; LeaveCriticalSection(crit); } return 0; }
static void fin(void) { printf("atexit llamado\n"); }
static long long jb[32];
static void salta(int v) { longjmp(jb, v); }
int main(int argc, char **argv) {
    printf("Hola desde Windows (%d bits)\n", (int)sizeof(void *) * 8);
    printf("argc=%d arg1=%s\n", argc, argc > 1 ? argv[1] : "-");
    char b[200];
    sprintf(b, "[%5d|%-5d|%05.1f|%x|%s|%c|%I64d|%.3e|%g|%p]", 42, 7, 3.14159, 255, "texto", 'Z', (i64)1234567890123LL, 12345.678, 0.0001, (void *)0x1234);
    printf("%s %s\n", strcmp(b, sizeof(void *) == 8 ? "[   42|7    |003.1|ff|texto|Z|1234567890123|1.235e+04|0.0001|0000000000001234]" : "[   42|7    |003.1|ff|texto|Z|1234567890123|1.235e+04|0.0001|00001234]") ? "MAL formato" : "OK formato", b);
    double r = sqrt(2.0) * 1000000; int ok = (int)r == 1414213 && (int)(sin(1.0) * 1e6) == 841470 && pow(2.0, 10.0) == 1024.0 && floor(-2.5) == -3.0 && (int)(atan2(1.0, 1.0) * 1e6) == 785398 && (int)(log(10.0) * 1e6) == 2302585 && (int)(exp(1.0) * 1e6) == 2718281;
    printf("%s matematicas sqrt(2)=%.6f sin(1)=%.6f\n", ok ? "OK" : "MAL", sqrt(2.0), sin(1.0));
    double d = atof("2.5e3"), d2 = strtod("-0.125", 0); int x = 0; char w[20]; int n = sscanf("17 abc 3.5", "%d %s %lf", &x, w, &d);
    printf("%s conversiones %g %g %d %s %g %d\n", d2 == -0.125 && x == 17 && !strcmp(w, "abc") && d == 3.5 && n == 3 && strtol("ff", 0, 16) == 255 ? "OK" : "MAL", atof("2.5e3"), d2, x, w, d, n);
    int *v = malloc(100000 * sizeof(int)); long long s = 0; for (int i = 0; i < 100000; i++) v[i] = i; for (int i = 0; i < 100000; i++) s += v[i]; v = realloc(v, 200000 * sizeof(int)); v[199999] = 5; free(v);
    printf("%s memoria suma=%I64d\n", s == 4999950000LL ? "OK" : "MAL", s);
    int a[] = {5, 3, 9, 1, 7, 2}; qsort(a, 6, sizeof(int), cmp);
    printf("%s qsort %d %d %d %d %d %d\n", a[0] == 1 && a[5] == 9 && a[2] == 3 ? "OK" : "MAL", a[0], a[1], a[2], a[3], a[4], a[5]);
    FILE *f = fopen("prueba.txt", "w"); fprintf(f, "linea uno\nlinea %d\n", 2); fclose(f);
    f = fopen("prueba.txt", "rb"); char raw[64]; size_t got = fread(raw, 1, 64, f); fclose(f);
    f = fopen("prueba.txt", "r"); char l1[64] = "", l2[64] = ""; fgets(l1, 64, f); fgets(l2, 64, f); long pos = ftell(f); fclose(f);
    printf("%s archivos %d bytes (con CRLF), '%s' pos=%ld\n", got == 20 && raw[9] == '\r' && !strcmp(l2, "linea 2\n") && pos == 20 ? "OK" : "MAL", (int)got, l1[0] ? "linea uno" : "?", pos);
    char ini[64]; WritePrivateProfileStringA("General", "Nombre", "Zunzun", ".\\prueba.ini"); GetPrivateProfileStringA("General", "Nombre", "nada", ini, 64, ".\\prueba.ini");
    printf("%s ini %s\n", !strcmp(ini, "Zunzun") ? "OK" : "MAL", ini);
    char *t = getenv("TEMP"); char mod[260]; GetModuleFileNameA(0, mod, 260);
    printf("%s entorno TEMP=%s exe=%s\n", t && !strcmp(t, "C:\\windows\\temp") && mod[1] == ':' ? "OK" : "MAL", t ? t : "(null)", mod);
    SYSTEMTIME st; GetLocalTime(&st); printf("%s hora %04d-%02d-%02d\n", st.wYear >= 2024 ? "OK" : "MAL", st.wYear, st.wMonth, st.wDay);
    DWORD code = 0; HANDLE h = CreateThread(0, 0, hilo, (void *)10, 0, 0); WaitForSingleObject(h, INFINITE); GetExitCodeThread(h, &code); CloseHandle(h);
    printf("%s hilo devolvio %u\n", code == 55 ? "OK" : "MAL", code);
    InitializeCriticalSection(crit); HANDLE hs[3]; for (int i = 0; i < 3; i++) hs[i] = CreateThread(0, 0, sumador, 0, 0, 0); for (int i = 0; i < 3; i++) WaitForSingleObject(hs[i], INFINITE);
    printf("%s seccion critica %d\n", cuenta == 6000 ? "OK" : "MAL", cuenta);
    DWORD tls = TlsAlloc(); TlsSetValue(tls, (void *)77); printf("%s tls %d\n", (size_t)TlsGetValue(tls) == 77 ? "OK" : "MAL", (int)(size_t)TlsGetValue(tls));
    volatile int pasos = 0; int jr = _setjmp(jb); pasos++; if (!jr) salta(9); printf("%s setjmp %d pasos=%d\n", jr == 9 && pasos == 2 ? "OK" : "MAL", jr, pasos);
    HINSTANCE k = GetModuleHandleA("kernel32.dll"); void *gp = GetProcAddress(k, "GetTickCount"); void *no = GetProcAddress(k, "FuncionQueNoExiste");
    printf("%s getprocaddress %s %s\n", k && gp && !no ? "OK" : "MAL", gp ? "si" : "no", no ? "si" : "no");
    if (gp) { DWORD (WINAPI *gt)(void) = (DWORD (WINAPI *)(void))gp; printf("%s llamada por puntero %s\n", gt() > 0 ? "OK" : "MAL", "GetTickCount"); }
    void *va = VirtualAlloc(0, 1 << 20, 0x3000, 4); memset(va, 1, 1 << 20); printf("%s virtualalloc\n", va && ((char *)va)[12345] == 1 && VirtualFree(va, 0, 0x8000) ? "OK" : "MAL");
    SetConsoleTextAttribute(GetStdHandle((DWORD)-11), 0x0A); printf("verde "); SetConsoleTextAttribute(GetStdHandle((DWORD)-11), 0x07); printf("normal\n");
    atexit(fin);
    printf("Escribe tu nombre: "); fflush(stdout); char nom[64]; if (fgets(nom, 64, stdin)) printf("Hola, %s", nom);
    printf("FIN hola\n");
    return 3;
}
