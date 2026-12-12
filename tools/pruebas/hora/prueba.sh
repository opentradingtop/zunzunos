#!/bin/bash
# Compara las reglas de hora de verano de z_zona_min (user/lib/zmisc.c) y el cambio de fecha de kernel/main.c con las del Mac o Linux, hora a hora, de 2025 a 2037
set -e; cd "$(dirname "$0")/../../.."; D="$(mktemp -d)"; python3 -I - "$D" <<'P'
import sys
d = sys.argv[1]; s = open('user/lib/zmisc.c', encoding='utf8').read(); m = open('kernel/main.c', encoding='utf8').read()
def trozo(t, a, b): i = t.index(a); return t[i:t.index(b, i) + len(b)]
c = '#include <stdio.h>\n#include <string.h>\n#include <stdlib.h>\ntypedef unsigned u32; typedef int i32; typedef long i64;\n' + trozo(s, 'const char *const z_zonas[]', '};\n') + trozo(s, 'static long zdia(', '\n}\n') + trozo(m, 'static i64 civ(', '\n}\n')
c += '''int main(void) { for (int i = 0; z_zonas[i]; i++) { printf("%s", z_zonas[i]); for (long t = 28928160; t < 35765280; t += 60) printf(" %d", z_zona_min(z_zonas[i], t)); puts(""); }
 u32 o[6]; for (int i = 0; i < 200000; i++) { long t = 15778080 + (i * 7919L) % 25000000; int mi = i % 1999 - 999; u32 a[6]; long d = t / 1440; a[0] = 0; a[1] = t % 60; a[2] = t / 60 % 24; a[3] = 1; a[4] = 1; a[5] = 1970; mueve(a, 1); mueve(a, -1); a[5] = 2000; a[4] = 1 + i % 12; a[3] = 1 + i % 28; a[5] += i % 99; memcpy(o, a, sizeof o); mueve(o, mi); long x = civ(a[5], a[4], a[3]) * 1440 + a[2] * 60 + a[1] + mi, y = civ(o[5], o[4], o[3]) * 1440 + o[2] * 60 + o[1]; if (x != y || o[4] < 1 || o[4] > 12 || o[3] < 1 || o[3] > 31 || o[2] > 23 || o[1] > 59) { printf("MAL fecha %d\\n", i); return 1; } mueve(o, -mi); if (memcmp(o, a, sizeof o)) { printf("MAL vuelta %d\\n", i); return 1; } } (void)d_; return 0; }'''.replace('(void)d_; ', '')
open(d + '/p.c', 'w').write(c)
P
clang -O1 -Wno-everything -fsanitize=address,undefined -o "$D/p" "$D/p.c"; "$D/p" > "$D/sal"; python3 - "$D" <<'P'
import sys, datetime, zoneinfo
mal = n = 0
for l in open(sys.argv[1] + '/sal'):
    z, *v = l.split(); assert z != 'MAL', l; zi = zoneinfo.ZoneInfo(z); t0 = datetime.datetime(1970, 1, 1, tzinfo=datetime.timezone.utc)
    for k, x in enumerate(v):
        u = t0 + datetime.timedelta(minutes=28928160 + 60 * k); n += 1
        if int(u.astimezone(zi).utcoffset().total_seconds()) // 60 != int(x): mal += 1; (mal < 6) and print('FALLO: hora', z, u, x)
print(f'ok hora: {n} horas comprobadas en 21 zonas' if not mal else f'FALLO: hora: {mal} diferencias'); sys.exit(mal > 0)
P
rm -rf "$D"
