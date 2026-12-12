#!/bin/sh
# Se ejecuta dentro de un Alpine limpio (tools/polen/firefox.sh): instala todo y deja /t/raiz.tar
set -e
apk add -q --no-cache curl
curl() { command curl -fsSL --retry 3 "$@"; }
mkdir /d; cd /d
V=$(apk search -x firefox-esr | sed 's/^firefox-esr-//; s/-r[0-9]*$//'); M=https://ftp.mozilla.org/pub/firefox/releases/${V}esr
curl -o es.xpi $M/linux-x86_64/xpi/es-ES.xpi; curl -o sumas $M/SHA256SUMS
S=$(grep ' linux-x86_64/xpi/es-ES.xpi$' sumas | cut -d' ' -f1); [ -n "$S" ]; echo "$S  es.xpi" | sha256sum -c -
# diccionario espanol (RLA-ES, licencia GPL/LGPL/MPL), de la coleccion de LibreOffice
D=https://raw.githubusercontent.com/LibreOffice/dictionaries/master/es; for f in es_ES.aff es_ES.dic README_hunspell_es.txt; do curl -o $f $D/$f; done
apk del -q curl
apk add -q --no-cache firefox-esr font-dejavu ca-certificates-bundle adwaita-icon-theme xkeyboard-config musl-locales tzdata alsa-lib icu-data-full gtk+3.0-lang glib-lang
find /usr/share/locale -mindepth 1 -maxdepth 1 ! -name es ! -name 'locale.alias' -exec rm -rf {} +   # de las traducciones de GTK, solo la espanola
[ "$(apk list -I firefox-esr 2>/dev/null | sed 's/^firefox-esr-//; s/-r.*//')" = "$V" ]
E=/usr/lib/firefox-esr/browser/extensions; mkdir -p $E /usr/share/hunspell /usr/share/licenses; cp es.xpi $E/langpack-es-ES@firefox.mozilla.org.xpi; cp es_ES.* README_hunspell_es.txt /usr/share/hunspell/
# que lleva el paquete y con que licencia (el codigo fuente de cada uno: https://git.alpinelinux.org/aports y la direccion indicada)
{ echo "Firefox $V para ZunzunOS: componentes, version, licencia y pagina"; echo; awk -F: '/^P:/{p=$2} /^V:/{v=$2} /^U:/{u=substr($0,3)} /^L:/{l=substr($0,3)} /^$/{if(p)print p"  "v"  "l"  "u; p=""}' /lib/apk/db/installed | sort; echo "es-ES.xpi  $V  MPL-2.0  https://www.mozilla.org/firefox/"; echo "es_ES (hunspell)  GPL-3.0/LGPL-3.0/MPL-1.1  https://github.com/sbosio/rla-es"; } > /t/PAQUETES.TXT
cp /t/PAQUETES.TXT /usr/share/licenses/PAQUETES.TXT; cd /; rm -rf /d
tar -C / --exclude=./proc --exclude=./sys --exclude=./dev --exclude=./t --exclude=./var/cache/apk --exclude=./etc/resolv.conf --exclude=./etc/hosts --exclude=./etc/hostname -cf /t/raiz.tar .
