/* Listas de propiedades de Apple en XML (plist): los mensajes del lockdownd del iPhone y su registro de emparejamiento */
#pragma once
#ifdef ZC_HOST
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
typedef uint8_t u8; typedef int64_t i64;
#else
#include "z.h"
#endif
enum { ZPL_DICT, ZPL_ARR, ZPL_STR, ZPL_INT, ZPL_BOOL, ZPL_DATA, ZPL_REAL, ZPL_DATE };
typedef struct zpl { int t; char *k; char *s; u8 *b; int n; i64 i; struct zpl *hijo, *ult, *sig; } zpl;
/* s: texto de STR, REAL y DATE; b/n: DATA; i: INT y BOOL; hijo..sig: elementos de DICT y ARR (k = clave en un DICT) */
zpl *zpl_dict(void); zpl *zpl_arr(void); zpl *zpl_str(const char *s); zpl *zpl_int(i64 v); zpl *zpl_bool(int v); zpl *zpl_data(const void *b, int n);
zpl *zpl_set(zpl *d, const char *k, zpl *v);  /* anade o sustituye; devuelve d */
zpl *zpl_add(zpl *a, zpl *v);                 /* devuelve a */
zpl *zpl_get(const zpl *d, const char *k);
const char *zpl_gs(const zpl *d, const char *k); /* la cadena de esa clave o 0 */
int zpl_xml(const zpl *p, char **out);        /* XML completo con cabecera; *out con malloc; devuelve la longitud o -1 */
zpl *zpl_parse(const char *x, int n);         /* 0 si no es un plist XML valido */
void zpl_free(zpl *p);
