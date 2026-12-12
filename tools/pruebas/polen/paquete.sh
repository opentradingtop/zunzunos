#!/bin/bash
# Paquete de pruebas de Polen: prueba.c compilado con musl (estatico y dinamico), Python y prueba.py, y aplay con dos tonos.
# Uso: tools/pruebas/polen/paquete.sh   (deja build/polen/PRUEBA.ZPK; necesita Docker y red)
set -euo pipefail
cd "$(dirname "$0")/../../.."; R=$PWD; D=$R/tools/pruebas/polen; W=$R/build/polen; mkdir -p "$W/prueba"; [ "$W/mkzpk" -nt "$R/tools/polen/mkzpk.c" ] || cc -O2 -o "$W/mkzpk" "$R/tools/polen/mkzpk.c"
cp "$D/prueba.c" "$R/tools/polen/alsa.c" "$W/prueba/"
python3 -I - "$W/prueba" <<'P'
import math, struct, sys, wave
for f, r in ((440, 44100), (1000, 48000)):
    w = wave.open(f'{sys.argv[1]}/t{f}.wav', 'wb'); w.setnchannels(1); w.setsampwidth(2); w.setframerate(r); w.writeframes(b''.join(struct.pack('<h', int(8000 * math.sin(2 * math.pi * f * i / r))) for i in range(r * 3))); w.close()
open(sys.argv[1] + '/suena.sh', 'w').write('#!/bin/sh\naplay -q /usr/bin/t440.wav & sleep 1; aplay -q /usr/bin/t1000.wav; wait; echo FIN sonido\n')
P
docker run --rm --platform linux/amd64 -v "$W/prueba:/t" alpine:edge sh -ec 'apk add -q --no-cache gcc musl-dev linux-headers alsa-lib-dev; gcc -O1 -static -o /t/prueba-est /t/prueba.c; gcc -O1 -o /t/prueba-din /t/prueba.c; gcc -O2 -s -shared -fPIC -DPIC -o /t/zunzun.so /t/alsa.c -lasound'
docker run --rm --platform linux/amd64 -v "$W/prueba:/t" alpine:edge sh -ec 'apk add -q --no-cache python3 ca-certificates-bundle alsa-utils; tar -C / --exclude=./proc --exclude=./sys --exclude=./dev --exclude=./t --exclude=./var/cache/apk --exclude=./etc/resolv.conf --exclude=./etc/hosts --exclude=./etc/hostname -cf /t/raiz.tar .'
a=(); for f in prueba-est prueba-din t440.wav t1000.wav suena.sh; do chmod 755 "$W/prueba/$f"; a+=(-a "usr/bin/$f=$W/prueba/$f"); done
"$W/mkzpk" "$W/PRUEBA.ZPK" "$W/prueba/raiz.tar" "${a[@]}" -a "usr/bin/prueba.py=$D/prueba.py" -a "usr/lib/alsa-lib/libasound_module_pcm_zunzun.so=$W/prueba/zunzun.so" -a "etc/asound.conf=$R/tools/polen/asound.conf"; rm -f "$W/prueba/raiz.tar"
