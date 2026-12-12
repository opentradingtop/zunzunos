#!/bin/bash
# Regresion completa en QEMU. Uso: tools/regresion.sh DIRECTORIO_DE_TRABAJO
S="$1"; cd "$(dirname "$0")/.." || exit 1
# los discos de prueba se crean solos si faltan (la carpeta temporal se puede vaciar); el destino del rescate se rehace cada vez.
# Van en DIRECTORIO/k: la ruta no puede tener espacios porque va dentro de las opciones de QEMU
K="${K:-$S/k}"; case "$K" in *" "*) echo "FALLO: la carpeta de pruebas no puede tener espacios: $K"; exit 1;; esac; tools/mkpruebas.sh "$K" >/dev/null && tools/mkpruebas.sh "$K" dst || { echo "FALLO: discos de prueba"; exit 1; }
ok() { echo "== $1"; }
make >/dev/null 2>&1 || { echo "FALLO: make"; exit 1; }
STICK="-device usb-ehci,id=e -device usb-kbd,bus=e.0 -device usb-tablet,bus=e.0 -drive if=none,id=st,format=raw,file=$K/stick.img -device usb-storage,bus=e.0,drive=st,bootindex=0"
mkstick() { cp build/zunzun.img "$K/stick.img"; }
filt() { grep -E 'FALLO|PANICO|fallo de pagina|excepcion|Traceback|termino: -' | grep -v 'prueba-fs\|\[prueba\] .*: FALLO$' ; }
ok "apps"; mkstick; cp build/zunzun.img "$K/limpia.img"; python3 -I tools/gui_test.py "$S/r-gui" bios "-nic user,model=e1000 -audiodev none,id=au -device intel-hda -device hda-output,audiodev=au" 2>&1 | filt
cp "$K/limpia.img" build/zunzun.img
ok "ofimatica"; python3 -I tools/office_test.py "$S/r-of" bios "-device ich9-ahci,id=a -drive if=none,id=h0,format=raw,file=$K/docs.img -device ide-hd,drive=h0,bus=a.0 -device sdhci-pci -drive if=none,id=sd,format=raw,file=$K/sdc.img -device sd-card,drive=sd" 2>&1 | filt
ok "rescate"; Q="-device ich9-ahci,id=a"; i=0; for n in dst fat ntfs carve; do Q="$Q -drive if=none,id=h$i,format=raw,file=$K/$n.img -device ide-hd,drive=h$i,bus=a.$i"; i=$((i+1)); done
Q="$Q -drive if=none,id=h4,format=raw,file=blkdebug:$K/blk.cfg:$K/bad.img -device ide-hd,drive=h4,bus=a.4 -drive if=none,id=h5,format=raw,file=$K/lost.img -device ide-hd,drive=h5,bus=a.5"
BORRADOS=$(tools/mkpruebas.sh "$K" borrados) python3 -I tools/rescue_test.py "$S/r-res" "$Q" 2>&1 | filt
ok "discos"; rm -f "$K"/inst.img "$K"/f32.img "$K"/f16.img "$K"/ex.img "$K"/e2.img; truncate -s 2048m "$K/inst.img"; truncate -s 512m "$K/f32.img"; truncate -s 256m "$K/f16.img"; truncate -s 512m "$K/ex.img"; truncate -s 512m "$K/e2.img"
make usb-img DISK_BYTES=4026531840 >/dev/null 2>&1; cp build/usb.img "$K/stick.img"; truncate -s 4026531840 "$K/stick.img"; Q="$STICK -device ich9-ahci,id=a"; i=0; for n in inst f32 f16 ex e2; do Q="$Q -drive if=none,id=h$i,format=raw,file=$K/$n.img -device ide-hd,drive=h$i,bus=a.$i"; i=$((i+1)); done
python3 -I tools/disk_test.py "$S/r-disk" bios "$Q" 2>&1 | filt
ok "bordes, tema, grabadora, restaurar"; cp build/usb.img "$K/stick.img"; truncate -s 4026531840 "$K/stick.img"; cp "$K/inst.img" "$K/hd.img"; hdiutil create -quiet -size 512m -fs "MS-DOS FAT32" -volname COPIAS -layout NONE -type UDTO -ov -o "$K/st2" && mv "$K/st2.cdr" "$K/store.img"
python3 -I tools/new_test.py "$S/r-new" bios "$STICK -device ich9-ahci,id=a -drive if=none,id=h0,format=raw,file=$K/hd.img -device ide-hd,drive=h0,bus=a.0 -drive if=none,id=h1,format=raw,file=$K/store.img -device ide-hd,drive=h1,bus=a.1 -audiodev none,id=au -device intel-hda -device hda-duplex,audiodev=au" 2>&1 | filt
ok "idioma, configuracion, imagenes, papelera"; mkstick; python3 -I tools/v21_test.py "$S/r-v21" bios "$STICK -device ich9-ahci,id=a" all 2>&1 | filt
ok "impresion"; mkstick; python3 -I tools/fake_printer.py "$S/r-jobs" > "$S/r-fake.log" 2>&1 & FP=$!; sleep 1
python3 -I tools/print_test.py "$S/r-prn" "-nic user,model=e1000 $STICK" all 2>&1 | filt; kill $FP
Q1=$(grep -l "LANGUAGE = QPDL" "$S"/r-jobs/* 2>/dev/null | tail -1); if [ -n "$Q1" ]; then python3 -I tools/qpdl2png.py "$Q1" "$S/r-prn/qpdl" 2>&1 | filt; else echo "FALLO: no llego el trabajo Samsung SPL2"; fi
ok "imprimir en todos los programas, red e impresora en la barra"; mkstick; rm -rf "$S/r-pj"; python3 -I tools/fake_printer.py "$S/r-pj" > "$S/r-fake2.log" 2>&1 & FP=$!; sleep 1
python3 -I tools/imprimir_test.py "$S/r-imp" "$S/r-pj" "-nic user,model=e1000 $STICK" 2>&1 | filt; kill $FP 2>/dev/null; wait $FP 2>/dev/null
ok "captura de pantalla y cancelar impresion"; mkstick; rm -rf "$S/r-pj3"; python3 -I tools/fake_printer.py "$S/r-pj3" > "$S/r-fake3.log" 2>&1 & FP=$!; sleep 1
python3 -I tools/captura_test.py "$S/r-cap" "$K/stick.img" "-nic user,model=e1000 $STICK" 2>&1 | filt; kill $FP 2>/dev/null; wait $FP 2>/dev/null
ok "lugares, accesos directos y seleccionar"; mkstick; python3 -I tools/seleccion_test.py "$S/r-sel" "$STICK" 2>&1 | filt
ok "grabar pantalla y videos"; mkstick; python3 -I tools/video_test.py "$S/r-vid" "$K/stick.img" "$STICK" 2>&1 | filt
ok "formulas de la hoja"; tools/pruebas/hoja/correr.sh "$S/r-hoja" 2>&1 | filt
ok "alquimia (en el anfitrion)"; tools/alquimia_test.sh "$S/r-alq" 2>&1 | filt
ok "nectar: programas de Windows de 32 y 64 bits (consola, msvcrt, ucrt, reubicacion, ventanas, menus y dialogos)"; python3 -I tools/nectar_test.py "$S/r-nectar" 2>&1 | filt
ok "tcp con redes como las de verdad (paquetes pequenos, desorden, perdidas) y hora de verano"; python3 -I tools/tcp_test.py "$S/r-tcp" 2>&1 | filt; tools/pruebas/hora/prueba.sh 2>&1 | filt
ok "polen: programas de Linux y Firefox (si estan hechos los paquetes de build/polen)"; python3 -I tools/polen_test.py "$S/r-polen" 2>&1 | filt
ok "teclado, copiar y pegar, cookies y navegador"; mkstick; rm -rf "$S/r-web"; python3 -I tools/fake_web.py "$S/r-web" > "$S/r-web.log" 2>&1 & FW=$!; sleep 1
python3 -I tools/tareas_test.py "$S/r-tar" "$S/r-web" "-nic user,model=e1000 $STICK" 2>&1 | filt; kill $FW 2>/dev/null; wait $FW 2>/dev/null
ok "navegador: historial y gestor de cookies"; mkstick; rm -rf "$S/r-wb"; python3 -I tools/fake_web.py "$S/r-wb" > "$S/r-wb.log" 2>&1 & FW=$!; sleep 1
python3 -I tools/navegador_test.py "$S/r-nav" "$S/r-wb" "-nic user,model=e1000 $STICK" 2>&1 | filt; kill $FW 2>/dev/null; wait $FW 2>/dev/null
ok "tls: certificado de cliente pedido por el servidor (smtp.gmail.com)"; tools/pruebas/tls_cliente/correr.sh "$S/r-tlscli" 2>&1 | filt
ok "correo"; mkstick; rm -rf "$S/r-mail"; python3 -I tools/fake_mail.py "$S/r-mail" > "$S/r-mail.log" 2>&1 & FM=$!; sleep 1
python3 -I tools/correo_test.py "$S/r-cor" "$S/r-mail" "-nic user,model=e1000 $STICK" 2>&1 | filt; kill $FM 2>/dev/null; wait $FM 2>/dev/null
ok "nube (pCloud falso)"; python3 -I tools/nube_test.py "$S/r-nube" 2>&1 | filt
ok "radio (catalogo y emision falsos, sonido grabado)"; python3 -I tools/radio_test.py "$S/r-radio" 2>&1 | filt
ok "lumen (chat con IA)"; mkstick; rm -rf "$S/r-or"; python3 -I tools/fake_openrouter.py "$S/r-or" > "$S/r-or.log" 2>&1 & FO=$!; sleep 1
python3 -I tools/lumen_test.py "$S/r-lum" "$S/r-or" "-nic user,model=e1000 $STICK" "$K/stick.img" 2>&1 | filt; kill $FO 2>/dev/null; wait $FO 2>/dev/null
ok "teclado: repeticion, deshacer y atajos"; mkstick; python3 -I tools/teclado_test.py "$S/r-tec" "$STICK" 2>&1 | filt
ok "bateria (en el Mac, EC simulado)"; tools/pruebas/bateria/correr.sh "$S/r-bat" 2>&1 | filt
ok "red local (dos equipos con cable directo)"; python3 -I tools/red_test.py "$S/r-red" 2>&1 | filt
ok "red local (uno con router, el otro con direccion local; cambio de cable)"; python3 -I tools/red_test.py "$S/r-rt" router 2>&1 | filt
ok "red local (identidad copiada de otro equipo; anadir un equipo de otra red)"; python3 -I tools/red_test.py "$S/r-otra" otra 2>&1 | filt
ok "guardia de red: permisos de Internet y registro"; mkstick; python3 -I tools/guardia_test.py "$S/r-gua" "-nic user,model=e1000 $STICK" 2>&1 | filt
ok "escrituras seguras (apagon a mitad de guardar)"; python3 -I tools/escritura_test.py "$S/r-esc" 2>&1 | filt
ok "cifrado de datos (opcional, frase de paso)"; tools/pruebas/cifrado/correr.sh "$S/r-cifh" 2>&1 | filt; python3 -I tools/cifrado_test.py "$S/r-cif" 2>&1 | filt
ok "audio: codificador y decodificador MP3 propios (en el Mac, contra macOS)"; tools/pruebas/mp3/correr.sh "$S/r-mp3h" 2>&1 | filt
ok "audio: grabar en MP3 estereo, convertir y tocar MP3"; python3 -I tools/audio_test.py "$S/r-aud" 2>&1 | filt
ok "javascript: motor Colibri (igual que Node)"; python3 -I tools/js_test.py "$S/r-js" 2>&1 | filt
ok "navegador JS: DOM, eventos, formularios, fetch y temporizadores"; python3 -I tools/navjs_test.py "$S/r-nj" 2>&1 | filt
ok "clics en el texto: 1 cursor, 2 palabra, 3 todo"; python3 -I tools/clics_test.py "$S/r-cl" 2>&1 | filt
ok "forense: lectores NTFS y registro (en el Mac, con discos estropeados)"; tools/pruebas/forense/correr.sh "$S/r-foh" 2>&1 | filt
ok "forense: reconocer un Windows y guardar el expediente"; python3 -I tools/forense_test.py "$S/r-fo" 2>&1 | filt
ok "forense: Lab (expediente anonimizado, pruebas pedidas y aprobadas)"; python3 -I tools/forense_lab_test.py "$S/r-fl" 2>&1 | filt
ok "clonar: MBR y GPT, mayor y menor, sector ilegible, sistema en uso; las copias arrancan"; python3 -I tools/clonar_test.py "$S/r-clon" 2>&1 | filt
ok "sesiones: PIN, invitado, bloqueo, tres PIN incorrectos apagan, idioma y apagar en la pantalla de inicio"; python3 -I tools/sesion_test.py "$S/r-ses" "$K" 2>&1 | filt
ok "bateria protegida (simulada): aviso al 20 %, guardar y apagar, cargador, modos, pantalla de inicio"; python3 -I tools/bateria_test.py "$S/r-batq" "$K" 2>&1 | filt
ok "escritorio remoto (en el Mac): LZ, codec de pantalla, Noise XX, PBKDF2"; tools/pruebas/remoto/correr.sh "$S/r-remh" 2>&1 | filt
ok "escritorio remoto: dos ZunzunOS, teclado, pantalla completa, portapapeles, archivos, enviar y sonido"; python3 -I tools/remoto_test.py "$S/r-rem" 2>&1 | filt
if docker info >/dev/null 2>&1 && docker image inspect zzremoto-debian >/dev/null 2>&1; then
ok "escritorio remoto en Debian (Docker): teclado, portapapeles, archivos, sonido, permiso y rele"; python3 -I tools/remoto_linux_test.py "$S/r-reml" 2>&1 | filt
ok "escritorio remoto ZunzunOS <-> Debian en los dos sentidos"; python3 -I tools/remoto_cruzada_test.py "$S/r-remc" 2>&1 | filt
else ok "escritorio remoto en Debian: sin Docker (o sin la imagen zzremoto-debian), no se prueba"; fi
ok "raspberry pi 2 (QEMU raspi2b): arranque, tactil, teclado en pantalla, calibracion, tarjeta SD, teclado y red USB"; make pi >/dev/null 2>&1 || echo "FALLO: make pi"
mkdir -p "$S/r-pi/fw"; for f in bootcode.bin start.elf fixup.dat; do echo "solo para QEMU" > "$S/r-pi/fw/$f"; done
python3 -I tools/mkpi.py sd build/pi/kernel7.img "$S/r-pi/fw" "$K/pi-sd.img" 268435456 >/dev/null && python3 -I tools/pi_test.py "$S/r-pi" --sd "$K/pi-sd.img" --usb 2>&1 | filt
ok "32 bits (Atom N270 en QEMU): instalar, arrancar el disco en 32 y 64 bits, actualizar; programas; USB 1.1; pantalla de 1024x600"; make i386 >/dev/null 2>&1 || echo "FALLO: make i386"
make usb-img DISK_BYTES=4026531840 >/dev/null 2>&1 && python3 -I tools/i386_test.py "$S/r-i386" 2>&1 | grep -E "FALLO|falta|PANICO|fallo de pagina|excepcion"
cp build/zunzun.img "$K/z64.img"; make i386-img >/dev/null 2>&1 && cp build/i386/zunzun.img build/zunzun.img && ZZ_I386=1 python3 -I tools/gui_test.py "$S/r-gui32" bios "-cpu n270 -nic user,model=e1000 -audiodev none,id=au -device intel-hda -device hda-output,audiodev=au" 2>&1 | filt; cp "$K/z64.img" build/zunzun.img
cp build/i386/zunzun.img "$K/u32.img"; truncate -s 64m "$K/u11.img"; python3 -I tools/vm.py --mode bios --img "$K/u32.img" --out "$S/r-uhci" --timeout 60 --port 4706 --qemu "-cpu n270 -device piix3-usb-uhci,id=u -device usb-kbd,bus=u.0 -device usb-mouse,bus=u.0 -drive if=none,id=m,format=raw,file=$K/u11.img -device usb-storage,bus=u.0,drive=m" 'wait:escritorio listo' 'sleep:6' 'exit:3' >/dev/null 2>&1
for w in "HID teclado" "HID puntero" "hub dir" "almacenamiento dir"; do grep -q "uhci.*$w" "$S/r-uhci/serial-bios.log" || echo "FALLO: uhci sin $w"; done
python3 -I tools/vm.py --mode bios --img "$K/u32.img" --out "$S/r-600" --timeout 60 --port 4701 --size 1024,600 --vga VGA,vgamem_mb=32,xres=1024,yres=600 --qemu "-cpu n270" 'wait:escritorio listo' 'sleep:1' 'click:500,300' 'sleep:2' 'shot:escritorio' 'exit:3' >/dev/null 2>&1; grep -q "wm: 1024x600" "$S/r-600/serial-bios.log" || echo "FALLO: pantalla de 1024x600"
ok "fin"
