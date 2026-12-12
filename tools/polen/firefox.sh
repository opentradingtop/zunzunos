#!/bin/bash
# Hace FIREFOX.ZPK: Firefox ESR para ZunzunOS. Uso: tools/polen/firefox.sh [SALIDA]   (por defecto build/polen/FIREFOX.ZPK)
# Necesita Docker y red. No forma parte de ZunzunOS ni de su repositorio: es un programa de terceros que se instala aparte.
#   1. compila para Linux nuestras dos piezas de apoyo (bwrap.c y alsa.c)
#   2. instala en un Alpine Linux limpio Firefox y lo que necesita, con el gestor de paquetes de Alpine, que comprueba las firmas
#   3. anade el idioma espanol oficial de Mozilla (comprobado con la suma que publica Mozilla) y el diccionario espanol
#   4. lo empaqueta con mkzpk
set -euo pipefail
cd "$(dirname "$0")/../.."; R=$PWD; T=$R/tools/polen; W=$R/build/polen; O=${1:-$W/FIREFOX.ZPK}; mkdir -p "$W/trabajo"
[ "$W/mkzpk" -nt "$T/mkzpk.c" ] || cc -O2 -o "$W/mkzpk" "$T/mkzpk.c"
cp "$T/bwrap.c" "$T/alsa.c" "$T/firefox/raiz.sh" "$W/trabajo/"
IMG=${ALPINE:-alpine:edge}
docker run --rm --platform linux/amd64 -v "$W/trabajo:/t" "$IMG" sh -ec 'apk add -q --no-cache gcc musl-dev linux-headers alsa-lib-dev; gcc -O2 -static -s -o /t/bwrap /t/bwrap.c; gcc -O2 -s -shared -fPIC -DPIC -o /t/zunzun.so /t/alsa.c -lasound'
docker run --rm --platform linux/amd64 -v "$W/trabajo:/t" "$IMG" sh /t/raiz.sh
"$W/mkzpk" "$O" "$W/trabajo/raiz.tar" -x "$T/firefox/exclusiones.txt" -a "etc/polen.txt=$T/firefox/polen.txt" \
  -a "usr/lib/firefox-esr/browser/defaults/preferences/zunzun.js=$T/firefox/zunzun.js" -a "usr/bin/bwrap=$W/trabajo/bwrap" \
  -a "usr/lib/alsa-lib/libasound_module_pcm_zunzun.so=$W/trabajo/zunzun.so" -a "etc/asound.conf=$T/asound.conf"
cp "$W/trabajo/PAQUETES.TXT" "$(dirname "$O")/FIREFOX-LICENCIAS.TXT"; rm -f "$W/trabajo/raiz.tar"; ls -la "$O"
