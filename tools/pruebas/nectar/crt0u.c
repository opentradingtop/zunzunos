/* Arranque al estilo de Visual C++ 2015 y posteriores (ucrt: api-ms-win-crt-*.dll) */
#define NX_UCRT
#include "sdk.h"
IMP int __cdecl _configure_narrow_argv(int); IMP int *__cdecl __p___argc(void); IMP char ***__cdecl __p___argv(void); IMP int __cdecl _initialize_narrow_environment(void);
IMP void __cdecl _set_app_type(int); IMP int __cdecl _crt_atexit(void (__cdecl *)(void)); IMP int __cdecl _initterm_e(void *, void *);
int main(int, char **);
int _fltused;
void mainCRTStartup(void) { _set_app_type(1); _configure_narrow_argv(2); _initialize_narrow_environment(); exit(main(*__p___argc(), *__p___argv())); }
