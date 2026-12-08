#!/bin/sh
# Prueba LUMEN en el anfitrion (Linux o macOS) sin arrancar ZunzunOS: tools/lumen/prueba.sh [CARPETA]
# Compila user/apps/lumen.c con la biblioteca del sistema y la red del anfitrion, arranca los proveedores falsos
# (tools/lumen/fake_proveedores.py) y comprueba ajustes, proveedores, salto automatico y atajos. Deja capturas en
# CARPETA/capturas. CARPETA tiene que ser corta (LUMEN guarda sus rutas en 48 letras): por defecto /tmp/lumen.
set -e
R=$(cd "$(dirname "$0")/../.." && pwd); T=${1:-/tmp/lumen}; PORT=${PORT:-18082}
[ ${#T} -le 40 ] || { echo "FALLO: la carpeta tiene que tener 40 letras como mucho: $T"; exit 1; }
B=$(mktemp -d)
rm -rf "$T"; mkdir -p "$T/srv" "$T/capturas"
python3 -I "$R/tools/alquimia/mkhost.py" "$R/user/lib/z.h" "$B/z.h" >/dev/null
for f in gfx.c font8x16.h i18n.c i18n_tab.h office.c extra.c zvideo.c zrag.c zsel.c zhttp.c ztls.c ztls.h zcert.c zcert.h zcrypto.c zcrypto.h zjson.c zmisc.c zmp3.c zmp3d.c mp3tab.h zprint.c zp_metrics.h version.h; do cp "$R/user/lib/$f" "$B/"; done
CF="-ffunction-sections -fdata-sections -O1 -w -fno-builtin -fno-strict-aliasing -I$B -include $B/z.h"
cc $CF -c "$R/tools/lumen/prueba.c" -o "$B/prueba.o"
cc $CF -Dz_docdir=z_docdir_g -c "$B/office.c" -o "$B/office.o"
for f in extra zvideo zrag zsel ztls zcert zcrypto zjson zmp3 zmp3d; do cc $CF -c "$B/$f.c" -o "$B/$f.o"; done
cc $CF -Dzw_new=zw_new_g -Dzw_close=zw_close_g -Dzw_present=zw_present_g -Dzw_present_rect=zw_present_rect_g -Dzw_resized=zw_resized_g -Dui_confirm=ui_confirm_g -Dui_prompt=ui_prompt_g -c "$B/gfx.c" -o "$B/gfx.o"
cc $CF -Dtrl=trl_i18n -c "$B/i18n.c" -o "$B/i18n.o"
cc $CF -Dz_http_ex=z_http_ex_real -c "$B/zhttp.c" -o "$B/zhttp.o"
cc $CF -Dui_menu=ui_menu_g -Dzw_screen=zw_screen_g -Dz_cfg_get=z_cfg_get_g -Dz_cfg_set=z_cfg_set_g -Dz_cfg_gets=z_cfg_gets_g -Dz_cfg_sets=z_cfg_sets_g -c "$B/zmisc.c" -o "$B/zmisc.o"
cc $CF -Dzp_print_text=zp_print_text_g -c "$B/zprint.c" -o "$B/zprint.o"
cc -O2 -w -DUI_HOST -c "$R/tools/alquimia/shim.c" -o "$B/shim.o"
cc -O2 -w -c "$R/tools/lumen/red.c" -o "$B/red.o"
if [ "$(uname)" = Darwin ]; then LF="-Wl,-dead_strip"; else LF="-no-pie -Wl,--gc-sections"; fi
cc $LF -o "$B/prueba" "$B"/*.o -lm
python3 -I "$R/tools/lumen/fake_proveedores.py" "$T/srv" "$PORT" & S=$!
trap 'kill $S 2>/dev/null; rm -rf "$B"' EXIT
sleep 1
"$B/prueba" "$PORT" "$T" "$T/capturas"
