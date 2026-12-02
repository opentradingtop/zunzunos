#!/bin/sh
# Crea el paquete .deb de zzremoto (escritorio remoto de ZunzunOS) para la arquitectura de este Debian.
# Se ejecuta dentro de Debian (por ejemplo, en el contenedor de linux/Dockerfile). Uso: linux/paquete.sh [CARPETA]
set -e; cd "$(dirname "$0")/.."
A=$(dpkg --print-architecture); O="${1:-build/linux-$A}"; V=$(sed -n 's/.*ZZ_VERSION "\(.*\)".*/\1/p' user/lib/version.h)
make -s -f linux/Makefile O="$O"
P="$O/paquete"; rm -rf "$P"; mkdir -p "$P/DEBIAN" "$P/usr/bin" "$P/usr/share/applications" "$P/usr/share/icons/hicolor/64x64/apps" "$P/usr/share/doc/zzremoto"
install -m755 "$O/zzremoto" "$P/usr/bin/zzremoto"; strip "$P/usr/bin/zzremoto"
install -m644 linux/zzremoto.desktop "$P/usr/share/applications/zzremoto.desktop"
install -m755 tools/zred-rele.py "$P/usr/bin/zzremoto-rele"   # el rele (Python 3), para el equipo que haga de punto de encuentro
mkdir -p "$P/usr/lib/systemd/system"; install -m644 linux/zzremoto-rele.service "$P/usr/lib/systemd/system/zzremoto-rele.service"
printf '#!/bin/sh\nset -e\nif [ -d /run/systemd/system ]; then systemctl daemon-reload >/dev/null 2>&1 || true; fi\n' > "$P/DEBIAN/postinst"; cp "$P/DEBIAN/postinst" "$P/DEBIAN/postrm"; chmod 755 "$P/DEBIAN/postinst" "$P/DEBIAN/postrm"
install -m644 linux/zzremoto.png "$P/usr/share/icons/hicolor/64x64/apps/zzremoto.png"
{ cat LICENSE; echo; cat NOTICE; } > "$P/usr/share/doc/zzremoto/copyright"; install -m644 docs/REMOTO.md "$P/usr/share/doc/zzremoto/REMOTO.md"
S=$(du -ks "$P/usr" | cut -f1)
cat > "$P/DEBIAN/control" <<FIN
Package: zzremoto
Version: $V
Architecture: $A
Maintainer: Tony Fluxá <194670297+opentradingtop@users.noreply.github.com>
Installed-Size: $S
Depends: libc6, libx11-6, libxext6, libxtst6, libxfixes3, libpulse0, python3
Recommends: pulseaudio-utils | pipewire-pulse
Section: net
Priority: optional
Homepage: https://github.com/opentradingtop/zunzunos
Description: ZunzúnOS remote desktop (escritorio remoto de ZunzúnOS)
 See and control another computer running ZunzúnOS or Linux (X11): screen,
 keyboard and mouse, clipboard (text, images and files, both ways), sound
 and file sending. End-to-end encrypted (Noise XX: X25519, AES-256-GCM),
 9-digit number and one-time password, local network discovery and an
 optional relay for the Internet (zzremoto-rele, included, with a systemd
 service). Same program as in ZunzúnOS.
 .
 Ver y controlar otro equipo con ZunzúnOS o Linux (X11): pantalla, teclado
 y ratón, portapapeles (texto, imágenes y archivos, en los dos sentidos),
 sonido y envío de archivos. Cifrado de extremo a extremo.
FIN
dpkg-deb --root-owner-group --build "$P" "$O/zzremoto_${V}_$A.deb" >/dev/null && echo "$O/zzremoto_${V}_$A.deb"
