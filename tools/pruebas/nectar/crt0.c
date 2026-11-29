/* Arranque al estilo de MinGW: __getmainargs de msvcrt.dll, main y exit */
#include "sdk.h"
typedef struct { int newmode; } nx_si;
IMP int __cdecl __getmainargs(int *, char ***, char ***, int, nx_si *); IMP void __cdecl __set_app_type(int);
int main(int, char **);
int _fltused;
void mainCRTStartup(void) { int argc; char **argv, **env; nx_si si = {0}; __set_app_type(1); __getmainargs(&argc, &argv, &env, 0, &si); exit(main(argc, argv)); }
