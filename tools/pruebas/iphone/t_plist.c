/* plist propio en el Mac: lee un XML y lo vuelve a escribir (Python compara con plistlib). Uso: t_plist ENTRADA SALIDA */
#include <stdio.h>
#include <stdlib.h>
#include "../../../user/lib/zplist.h"
int main(int argc, char **argv) {
    FILE *f = fopen(argv[1], "rb"); if (!f) return 2; static char b[1 << 20]; int n = fread(b, 1, sizeof b, f); fclose(f);
    zpl *p = zpl_parse(b, n); if (!p) { printf("no se pudo leer %s\n", argv[1]); return 1; }
    char *x; int l = zpl_xml(p, &x); if (l < 0) return 1; f = fopen(argv[2], "wb"); fwrite(x, 1, l, f); fclose(f); free(x); zpl_free(p);
    /* y uno construido a mano, como los mensajes del lockdownd */
    zpl *d = zpl_dict(); zpl_set(d, "Label", zpl_str("ZunzunOS")); zpl_set(d, "Request", zpl_str("Pair"));
    zpl *r = zpl_dict(); u8 bin[300]; for (int i = 0; i < 300; i++) bin[i] = i * 7; zpl_set(r, "DeviceCertificate", zpl_data(bin, 300)); zpl_set(r, "HostID", zpl_str("A<&>B"));
    zpl_set(d, "PairRecord", r); zpl_set(d, "ProtocolVersion", zpl_str("2")); zpl_set(d, "Request", zpl_str("Pair2"));
    zpl_set(d, "Numeros", zpl_add(zpl_add(zpl_arr(), zpl_int(-9007199254740993LL)), zpl_bool(1)));
    l = zpl_xml(d, &x); char nm[600]; snprintf(nm, sizeof nm, "%s.mano", argv[2]); f = fopen(nm, "wb"); fwrite(x, 1, l, f); fclose(f); free(x);
    if (zpl_gs(d, "Request") == 0 || strcmp(zpl_gs(d, "Request"), "Pair2")) { printf("zpl_set no sustituye\n"); return 1; }
    zpl_free(d); return 0; }
