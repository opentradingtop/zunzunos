/* Prueba de consola al estilo de Visual C++ 2015 y posteriores: printf de ucrt (__stdio_common_vfprintf) */
#define NX_UCRT
#include "sdk.h"
IMP int __cdecl __stdio_common_vfprintf(unsigned long long, FILE *, const char *, void *, va_list);
IMP int __cdecl __stdio_common_vsprintf(unsigned long long, char *, size_t, const char *, void *, va_list);
IMP FILE *__cdecl __acrt_iob_func(unsigned);
static int printf(const char *f, ...) { va_list a; va_start(a, f); int r = __stdio_common_vfprintf(0, __acrt_iob_func(1), f, 0, a); va_end(a); return r; }
static int snprintf(char *b, size_t n, const char *f, ...) { va_list a; va_start(a, f); int r = __stdio_common_vsprintf(2, b, n, f, 0, a); va_end(a); return r; }
int main(int argc, char **argv) {
    printf("Hola desde ucrt (%d bits)\n", (int)sizeof(void *) * 8);
    char b[8]; int n = snprintf(b, sizeof b, "%s", "abcdefghij");
    printf("%s snprintf %d '%s'\n", n == 10 && !strcmp(b, "abcdefg") ? "OK" : "MAL", n, b);
    printf("%s ucrt %.2f %lld\n", "OK", 2.5, 1LL << 40);
    printf("FIN ucrt\n");
    return 0;
}
