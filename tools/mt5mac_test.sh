#!/bin/bash
# Pruebas de mac/mt5/mt5mac (MetaTrader 5 en Mac) sin un Mac.
#
# 1. Simulado: órdenes de macOS falsas (uname, sw_vers, sysctl, arch, softwareupdate,
#    osascript, caffeinate...), un curl que sirve archivos de prueba (lista de versiones
#    de GitHub, un motor Wine falso en .tar.xz, instaladores) y un Wine falso que
#    registra lo que se le pide. Recorre instalar, abrir, vigilar, cerrar, copias,
#    configuración, instancias, reparar, motor y desinstalar.
# 2. Con el Wine real de Linux (si está; apt install wine64): crea el Windows,
#    comprueba el registro y abre un "terminal" de verdad (cmd.exe) con el vigilante.
#
# Uso: bash tools/mt5mac_test.sh [carpeta-de-trabajo]

# shellcheck disable=SC1090,SC2120,SC2012
RAIZ=$(cd "$(dirname "$0")/.." && pwd)
MT5MAC="$RAIZ/mac/mt5/mt5mac"
# Carpeta de trabajo: nueva (mktemp) o una vacía/de una prueba anterior (con la marca).
if [ -n "$1" ]; then
	if [ -e "$1" ] && [ ! -f "$1/.mt5mac-prueba" ] && [ -n "$(ls -A "$1" 2>/dev/null)" ]; then
		echo "$1 no está vacía y no es de una prueba anterior; elige otra carpeta" >&2
		exit 2
	fi
	mkdir -p "$1" || exit 2
	T=$(cd "$1" && pwd) || exit 2
	find "$T" -mindepth 1 -maxdepth 1 -exec rm -rf {} +
else
	T=$(mktemp -d) || exit 2
fi
case "$T" in ""|/|"$HOME"|/home|/root|/tmp) echo "carpeta de trabajo no válida: '$T'" >&2; exit 2 ;; esac
touch "$T/.mt5mac-prueba"

BIEN=0
MAL=0
comprobar() {
	local desc=$1
	shift
	if "$@"; then
		BIEN=$((BIEN + 1))
		printf '  ok   %s\n' "$desc"
	else
		MAL=$((MAL + 1))
		printf '  MAL  %s\n' "$desc"
	fi
}
contiene() { grep -q -- "$2" "$1" 2>/dev/null; }
no_contiene() { ! grep -q -- "$2" "$1" 2>/dev/null; }
cuenta() { grep -c -- "$2" "$1" 2>/dev/null; }
plist_valido() { python3 -I -c 'import plistlib,sys; plistlib.load(open(sys.argv[1],"rb"))' "$1"; }
plist_clave() { python3 -I -c 'import plistlib,sys; d=plistlib.load(open(sys.argv[1],"rb")); print(d[sys.argv[2]])' "$1" "$2"; }

# ---------------------------------------------------------------------------------
# Órdenes de macOS falsas
# ---------------------------------------------------------------------------------

FALSOS="$T/falsos"
mkdir -p "$FALSOS"
REG="$T/llamadas.log"
export FALSO_REG="$REG"
export FALSO_DIR="$T"

cat >"$FALSOS/uname" <<'EOF'
#!/bin/bash
case "$1" in
	-s) echo "${FALSO_SO:-Darwin}" ;;
	-m) echo arm64 ;;
	*) /usr/bin/uname "$@" ;;
esac
EOF
cat >"$FALSOS/sw_vers" <<'EOF'
#!/bin/bash
case "$1" in
	-productVersion) echo "${FALSO_MACOS:-15.1}" ;;
	-buildVersion) echo 24B83 ;;
esac
EOF
cat >"$FALSOS/sysctl" <<'EOF'
#!/bin/bash
case "$2" in
	hw.optional.arm64) echo 1 ;;
	sysctl.proc_translated) echo 0 ;;
	machdep.cpu.brand_string) echo "Apple M2" ;;
	hw.memsize) echo 17179869184 ;;
	*) exit 1 ;;
esac
EOF
# Rosetta "instalado" si existe el archivo rosetta; softwareupdate lo crea.
cat >"$FALSOS/arch" <<'EOF'
#!/bin/bash
[ "$1" = -x86_64 ] && [ -f "$FALSO_DIR/rosetta" ] && exit 0
exit 1
EOF
cat >"$FALSOS/softwareupdate" <<'EOF'
#!/bin/bash
echo "softwareupdate $*" >>"$FALSO_REG"
touch "$FALSO_DIR/rosetta"
EOF
for o in osascript open caffeinate launchctl xattr defaults; do
	cat >"$FALSOS/$o" <<EOF
#!/bin/bash
echo "$o \$*" >>"\$FALSO_REG"
exit 0
EOF
done
cat >"$FALSOS/system_profiler" <<'EOF'
#!/bin/bash
[ -n "$FALSO_RETINA" ] && echo "          Display Type: Built-in Liquid Retina XDR Display"
echo "          Resolution: 3024 x 1964"
EOF

# curl falso: sirve los archivos de $FALSO_DIR/servidor según la URL.
cat >"$FALSOS/curl" <<'EOF'
#!/bin/bash
dest="" url=""
while [ $# -gt 0 ]; do
	case "$1" in
		-o) dest=$2; shift ;;
		-H|-C|--connect-timeout|--retry|--retry-delay) shift ;;
		-*) ;;
		*) url=$1 ;;
	esac
	shift
done
echo "curl $url" >>"$FALSO_REG"
S="$FALSO_DIR/servidor"
case "$url" in
	*api.github.com*) f="$S/versiones.json" ;;
	*mt5setup.exe) f="$S/mt5setup.exe" ;;
	*LinkId=2124703*) f="$S/webview2.exe" ;;
	*.tar.xz) f="$S/$(basename "$url")" ;;
	*) f="" ;;
esac
[ -n "$f" ] && [ -f "$f" ] || { echo "curl: (22) 404 $url" >&2; exit 22; }
if [ -n "$dest" ]; then cp "$f" "$dest"; else cat "$f"; fi
EOF
chmod 755 "$FALSOS"/*

# ---------------------------------------------------------------------------------
# Wine falso dentro de un .tar.xz como los de macOS (Wine Stable.app/...)
# ---------------------------------------------------------------------------------

hacer_motor() { # hacer_motor CANAL VERSION
	local canal=$1 ver=$2 d="$T/hacer/$1" app
	case "$canal" in stable) app="Wine Stable.app" ;; *) app="Wine Devel.app" ;; esac
	rm -rf "$d"
	mkdir -p "$d/$app/Contents/Resources/wine/bin"
	cat >"$d/$app/Contents/Resources/wine/bin/wine" <<EOF
#!/bin/bash
echo "wine[$ver] \$*" >>"\$FALSO_REG"
echo "WINEPREFIX=\$WINEPREFIX WINEDEBUG=\$WINEDEBUG WINEDLLOVERRIDES=\$WINEDLLOVERRIDES" >>"\$FALSO_DIR/entorno.log"
U="\$WINEPREFIX/drive_c/users/\${USER:-yo}"
case "\$1" in
	--version) echo "wine-$ver" ;;
	wineboot)
		mkdir -p "\$WINEPREFIX/drive_c/windows/system32" "\$U/AppData/Roaming"
		[ -e "\$U/Documents" ] || ln -s "\$HOME" "\$U/Documents"
		touch "\$WINEPREFIX/system.reg" "\$WINEPREFIX/user.reg" ;;
	regedit) cp "\$3" "\$WINEPREFIX/ultimo.reg" ;;
	winecfg|taskkill|MicrosoftEdgeWebview2Setup.exe) [ "\$1" = taskkill ] && touch "\$FALSO_DIR/cerrar-ya" ;;
	*setup*.exe)
		d="\$WINEPREFIX/drive_c/Program Files/\${FALSO_CARPETA_MT5:-MetaTrader 5}"
		mkdir -p "\$d"; echo exe >"\$d/terminal64.exe"
		m="\$U/AppData/Roaming/MetaQuotes/Terminal/D0E8209F77C8CF37AD8BF550E51FF075"
		mkdir -p "\$m/MQL5/Experts" "\$m/bases/Servidor/history" "\$m/profiles/charts/Default"
		echo asesor >"\$m/MQL5/Experts/MiAsesor.ex5"
		echo velas >"\$m/bases/Servidor/history/EURUSD.hcc"
		echo perfil >"\$m/profiles/charts/Default/chart01.chr" ;;
	terminal64.exe)
		echo "abierto \$*" >>"\$FALSO_DIR/terminal.log"
		c=0
		if [ -s "\$FALSO_DIR/codigos" ]; then
			c=\$(head -n 1 "\$FALSO_DIR/codigos"); sed -i '1d' "\$FALSO_DIR/codigos"
		fi
		if [ "\$c" = esperar ]; then
			n=0
			while [ ! -f "\$FALSO_DIR/cerrar-ya" ] && [ \$n -lt 300 ]; do sleep 0.1; n=\$((n + 1)); done
			rm -f "\$FALSO_DIR/cerrar-ya"; c=0
		fi
		exit "\$c" ;;
esac
exit 0
EOF
	cat >"$d/$app/Contents/Resources/wine/bin/wineserver" <<'EOF'
#!/bin/bash
echo "wineserver $*" >>"$FALSO_REG"
exit 0
EOF
	chmod 755 "$d/$app/Contents/Resources/wine/bin/"*
	(cd "$d" && tar -cJf "$T/servidor/wine-$canal-$ver-osx64.tar.xz" "$app")
}

mkdir -p "$T/servidor"
hacer_motor stable 11.0
hacer_motor devel 11.23
echo "MZ instalador" >"$T/servidor/mt5setup.exe"
echo "MZ webview2" >"$T/servidor/webview2.exe"
SUMA_STABLE=$(sha256sum "$T/servidor/wine-stable-11.0-osx64.tar.xz" | awk '{print $1}')
SUMA_DEVEL=$(sha256sum "$T/servidor/wine-devel-11.23-osx64.tar.xz" | awk '{print $1}')

# Lista de versiones como la de la API de GitHub (la más reciente primero; la de devel
# no trae suma, como pasa con las versiones antiguas).
hacer_json() { # hacer_json SUMA_STABLE [indent]
	python3 -I - "$1" "$2" "$SUMA_DEVEL" >"$T/servidor/versiones.json" <<'EOF'
import json, sys
suma, indent, suma_devel = sys.argv[1], sys.argv[2], sys.argv[3]
base = "https://github.com/Gcenx/macOS_Wine_builds/releases/download"
def asset(i, tag, nombre, dig):
    return {"url": "https://api.github.com/repos/Gcenx/macOS_Wine_builds/releases/assets/%d" % i,
            "id": i, "name": nombre, "label": "", "uploader": {"login": "Gcenx", "id": 1},
            "content_type": "application/x-xz", "state": "uploaded", "size": 1000,
            "digest": dig, "download_count": 5,
            "browser_download_url": "%s/%s/%s" % (base, tag, nombre)}
rel = [
    {"url": "https://api.github.com/repos/Gcenx/macOS_Wine_builds/releases/2", "tag_name": "11.23",
     "prerelease": False, "assets": [
        asset(21, "11.23", "wine-devel-11.23-osx64.tar.xz", "sha256:" + suma_devel),
        asset(22, "11.23", "wine-staging-11.23-osx64.tar.xz", None)]},
    {"url": "https://api.github.com/repos/Gcenx/macOS_Wine_builds/releases/1", "tag_name": "11.0_1",
     "prerelease": False, "assets": [
        asset(11, "11.0_1", "wine-stable-11.0-osx64.tar.xz", "sha256:" + suma),
        asset(12, "11.0_1", "wine-devel-11.0-osx64.tar.xz", None)]},
]
if indent:
    print(json.dumps(rel, indent=2))
else:
    print(json.dumps(rel, separators=(",", ":")))
EOF
}

# Entorno de un "Mac" aislado en $T/casa.
nuevo_mac() {
	rm -rf "$T/casa" "$T/rosetta" "$REG" "$T/terminal.log" "$T/codigos" "$T/entorno.log"
	mkdir -p "$T/casa"
	export HOME="$T/casa"
	export USER=ana
	export PATH="$FALSOS:/usr/bin:/bin:/usr/sbin:/sbin"
	export MT5MAC_BASE="$HOME/Library/Application Support/MT5Mac"
	export MT5MAC_LOGS="$HOME/Library/Logs/MT5Mac"
	export MT5MAC_APPS="$HOME/Applications"
	export MT5MAC_AGENTES="$HOME/Library/LaunchAgents"
	export MT5MAC_ESPERA_INICIAL=1
	unset FALSO_SO FALSO_MACOS FALSO_RETINA MT5MAC_INSTANCIA
}

mt5() { bash "$MT5MAC" "$@" </dev/null >>"$T/salida.log" 2>&1; }
BASE() { printf '%s\n' "$MT5MAC_BASE"; }
PRE() { printf '%s\n' "$MT5MAC_BASE/instancias/${1:-principal}/prefijo"; }
DATOS() { printf '%s\n' "$(PRE "$1")/drive_c/users/ana/AppData/Roaming/MetaQuotes/Terminal/D0E8209F77C8CF37AD8BF550E51FF075"; }

echo "== Prueba simulada (Mac falso, Wine falso)"

# --- Fuera de macOS no hace nada
nuevo_mac
export FALSO_SO=Linux
mt5 instalar -s
comprobar "fuera de macOS se niega" test $? -ne 0
comprobar "  y lo explica" contiene "$T/salida.log" "es para macOS"
unset FALSO_SO
export FALSO_MACOS=10.15.7
mt5 instalar -s
comprobar "macOS 10.15 se rechaza" test $? -ne 0
unset FALSO_MACOS

# --- Lectura de la lista de versiones (compacta y con sangría)
hacer_json "$SUMA_STABLE" ""
cp "$T/servidor/versiones.json" "$T/compacta.json"
hacer_json "$SUMA_STABLE" 2
cp "$T/servidor/versiones.json" "$T/sangria.json"
# shellcheck disable=SC1090
R1=$( . "$MT5MAC"; motor_elegir_archivo "$T/compacta.json" stable )
R2=$( . "$MT5MAC"; motor_elegir_archivo "$T/sangria.json" stable )
R3=$( . "$MT5MAC"; motor_elegir_archivo "$T/sangria.json" staging )
R4=$( . "$MT5MAC"; motor_elegir_archivo "$T/sangria.json" devel )
URL_ST="https://github.com/Gcenx/macOS_Wine_builds/releases/download/11.0_1/wine-stable-11.0-osx64.tar.xz"
comprobar "JSON compacto: stable con su suma" test "$R1" = "$URL_ST $SUMA_STABLE"
comprobar "JSON con sangría: stable con su suma" test "$R2" = "$URL_ST $SUMA_STABLE"
comprobar "staging sin suma (digest null)" test "$R3" = "https://github.com/Gcenx/macOS_Wine_builds/releases/download/11.23/wine-staging-11.23-osx64.tar.xz "
comprobar "devel: la más reciente" test "${R4%% *}" = "https://github.com/Gcenx/macOS_Wine_builds/releases/download/11.23/wine-devel-11.23-osx64.tar.xz"

# --- Suma equivocada: no se instala nada
nuevo_mac
touch "$T/rosetta"
hacer_json "0000000000000000000000000000000000000000000000000000000000000000" ""
mt5 instalar -s
comprobar "suma SHA-256 equivocada: falla" test $? -ne 0
comprobar "  y no queda motor" test ! -f "$(BASE)/motor/actual"

# --- Instalación completa
nuevo_mac
hacer_json "$SUMA_STABLE" ""
export FALSO_RETINA=1
: >"$T/salida.log"
mt5 instalar -s
comprobar "instalar termina bien" test $? -eq 0
comprobar "instala Rosetta 2 si falta" contiene "$REG" "softwareupdate --install-rosetta --agree-to-license"
comprobar "descarga el motor stable (no el devel)" contiene "$REG" "curl $URL_ST"
comprobar "motor registrado" contiene "$(BASE)/motor/actual" "wine-stable-11.0-osx64/Wine Stable.app/Contents/Resources/wine/bin"
comprobar "borra el .tar.xz descargado" test ! -f "$(BASE)/motor/descargas/wine-stable-11.0-osx64.tar.xz"
comprobar "prefijo creado" test -f "$(PRE)/system.reg"
comprobar "wineboot sin Mono ni Gecko" contiene "$T/entorno.log" "WINEDLLOVERRIDES=mscoree,mshtml=;winemenubuilder.exe=d"
comprobar "Wine en silencio (WINEDEBUG=-all)" contiene "$T/entorno.log" "WINEDEBUG=-all"
comprobar "registro: Windows 10" contiene "$(PRE)/ultimo.reg" '"Version"="win10"'
comprobar "registro: sin ventana de fallo" contiene "$(PRE)/ultimo.reg" '"ShowCrashDialog"=dword:00000000'
comprobar "registro: Retina detectada" contiene "$(PRE)/ultimo.reg" '"RetinaMode"="y"'
comprobar "registro: 192 ppp con Retina" contiene "$(PRE)/ultimo.reg" '"LogPixels"=dword:000000c0'
comprobar "registro: Cmd hace de Ctrl" contiene "$(PRE)/ultimo.reg" '"LeftCommandIsCtrl"="y"'
comprobar "winecfg -v win10" contiene "$REG" "winecfg -v win10"
comprobar "regedit con ruta relativa" contiene "$REG" "regedit /S ajustes.reg"
comprobar "Documentos de Windows: carpeta propia, no la del Mac" sh -c "[ -d '$(PRE)/drive_c/users/ana/Documents' ] && [ ! -L '$(PRE)/drive_c/users/ana/Documents' ]"
comprobar "App Nap desactivado para el motor" contiene "$REG" "defaults write wine64-preloader NSAppSleepDisabled -bool YES"
comprobar "instala WebView2 en silencio" contiene "$REG" "MicrosoftEdgeWebview2Setup.exe /silent /install"
comprobar "instalador de MT5 en modo /auto" contiene "$REG" "mt5setup.exe /auto"
comprobar "config: TERMINAL" contiene "$(BASE)/instancias/principal/config" "TERMINAL=drive_c/Program Files/MetaTrader 5/terminal64.exe"
comprobar "herramienta copiada" test -x "$(BASE)/bin/mt5mac"
comprobar "  es mt5mac (no otro programa)" cmp -s "$MT5MAC" "$(BASE)/bin/mt5mac"
comprobar "icono copiado" test -f "$(BASE)/bin/MT5Mac.icns"
APP="$HOME/Applications/MT5 Mac.app"
comprobar "app creada" test -x "$APP/Contents/MacOS/mt5mac-app"
comprobar "  Info.plist válido" plist_valido "$APP/Contents/Info.plist"
comprobar "  ejecutable correcto" test "$(plist_clave "$APP/Contents/Info.plist" CFBundleExecutable)" = mt5mac-app
comprobar "  identificador" test "$(plist_clave "$APP/Contents/Info.plist" CFBundleIdentifier)" = top.tonyfluxa.mt5mac.principal
comprobar "  con icono" test -f "$APP/Contents/Resources/MT5Mac.icns"
comprobar "  el lanzador es bash válido" bash -n "$APP/Contents/MacOS/mt5mac-app"

# --- Instalar otra vez no repite nada
: >"$REG"
mt5 instalar -s
comprobar "segunda instalación: no descarga nada" no_contiene "$REG" "curl"
comprobar "  ni reinstala MT5" no_contiene "$REG" "mt5setup.exe"

# --- Abrir sin vigilar
: >"$T/terminal.log"
echo 0 >"$T/codigos"
mt5 abrir --sin-vigilar
comprobar "abrir: MT5 se abre una vez" test "$(cuenta "$T/terminal.log" abierto)" = 1
comprobar "  mantiene el Mac despierto" contiene "$REG" "caffeinate -ims -w"
comprobar "  el cerrojo se suelta al cerrar" test ! -f "$(BASE)/instancias/principal/abierto.pid"

# --- La app abre MT5 vigilado
: >"$T/terminal.log"
echo 0 >"$T/codigos"
MT5MAC_BASE="$(BASE)" bash "$APP/Contents/MacOS/mt5mac-app" </dev/null >/dev/null 2>&1
comprobar "la app abre MT5" test "$(cuenta "$T/terminal.log" abierto)" = 1
comprobar "  y escribe en su registro" contiene "$HOME/Library/Logs/MT5Mac/principal.log" "abriendo MetaTrader 5"

# --- Vigilante: se cae dos veces y luego se cierra normalmente
: >"$T/terminal.log"
: >"$REG"
printf '5\n3\n0\n' >"$T/codigos"
mt5 abrir --vigilar
comprobar "vigilar: tres aperturas (dos fallos y cierre normal)" test "$(cuenta "$T/terminal.log" abierto)" = 3
comprobar "  avisa de cada reapertura" test "$(cuenta "$REG" "se vuelve a abrir")" = 2
comprobar "  limpia procesos colgados tras un fallo" contiene "$REG" "wineserver -k"
comprobar "  se anota el código del fallo" contiene "$HOME/Library/Logs/MT5Mac/mt5mac.log" "terminó con el código 5"

# --- Vigilante: se rinde tras MAX_REINICIOS
mt5 config MAX_REINICIOS 2
: >"$T/terminal.log"
: >"$REG"
printf '5\n5\n5\n5\n5\n' >"$T/codigos"
mt5 vigilar
comprobar "MAX_REINICIOS=2: tres aperturas y se rinde" test "$(cuenta "$T/terminal.log" abierto)" = 3
comprobar "  y avisa" contiene "$REG" "se ha cerrado 2 veces en una hora"
mt5 config MAX_REINICIOS 5

# --- cerrar con MT5 abierto y vigilado
: >"$T/terminal.log"
echo esperar >"$T/codigos"
rm -f "$T/cerrar-ya"
bash "$MT5MAC" vigilar </dev/null >/dev/null 2>&1 &
VPID=$!
n=0
until [ -s "$T/terminal.log" ] || [ $n -gt 50 ]; do sleep 0.1; n=$((n + 1)); done
mt5 estado
comprobar "estado: abierto" contiene "$T/salida.log" "Abierto:        sí"
mt5 abrir
comprobar "abrir con MT5 abierto: solo lo trae al frente" contiene "$T/salida.log" "ya está abierto; se trae al frente"
mt5 cerrar
n=0
while kill -0 $VPID 2>/dev/null && [ $n -lt 50 ]; do sleep 0.1; n=$((n + 1)); done
comprobar "cerrar: el vigilante termina" test "$(kill -0 $VPID 2>/dev/null; echo $?)" = 1
comprobar "  cierre amable (taskkill sin /f)" contiene "$REG" "taskkill /IM terminal64.exe"
comprobar "  sin reabrir" test "$(cuenta "$T/terminal.log" abierto)" = 2
comprobar "  sin cerrojo" test ! -f "$(BASE)/instancias/principal/abierto.pid"

# --- Copias de seguridad
mt5 copia
COPIA=$(ls -1t "$(BASE)/copias/principal/"*.tar.gz 2>/dev/null | head -n 1)
comprobar "copia hecha" test -f "$COPIA"
comprobar "  con los asesores (MQL5)" sh -c "tar -tzf '$COPIA' | grep -q 'MQL5/Experts/MiAsesor.ex5'"
comprobar "  con los perfiles" sh -c "tar -tzf '$COPIA' | grep -q 'profiles/charts/Default/chart01.chr'"
comprobar "  sin el historial (bases)" sh -c "! tar -tzf '$COPIA' | grep -q 'EURUSD.hcc'"
rm -f "$(DATOS)/MQL5/Experts/MiAsesor.ex5"
mt5 restaurar ultima
comprobar "restaurar devuelve el asesor" test "$(cat "$(DATOS)/MQL5/Experts/MiAsesor.ex5" 2>/dev/null)" = asesor
sleep 1
mt5 copia --completa
COPIA=$(ls -1t "$(BASE)/copias/principal/"*.tar.gz | head -n 1)
comprobar "copia --completa incluye el historial" sh -c "tar -tzf '$COPIA' | grep -q 'EURUSD.hcc'"
mt5 config COPIAS_A_GUARDAR 2
sleep 1; mt5 copia
sleep 1; mt5 copia
comprobar "solo se guardan las últimas COPIAS_A_GUARDAR" test "$(ls -1 "$(BASE)/copias/principal/"*.tar.gz | wc -l)" -eq 2

# --- Configuración
: >"$T/salida.log"
mt5 config RETINA talvez
comprobar "config: valor no válido rechazado" contiene "$T/salida.log" "RETINA: auto, si o no"
mt5 config NOEXISTE 1
comprobar "config: clave desconocida rechazada" contiene "$T/salida.log" "clave desconocida"
mt5 config RETINA no
comprobar "config RETINA no: se aplica al registro" contiene "$(PRE)/ultimo.reg" '"RetinaMode"="n"'
comprobar "  con 96 ppp" contiene "$(PRE)/ultimo.reg" '"LogPixels"=dword:00000060'
mt5 config CMD_COMO_CTRL no
comprobar "config CMD_COMO_CTRL no" contiene "$(PRE)/ultimo.reg" '"LeftCommandIsCtrl"="n"'
: >"$T/salida.log"
mt5 config VIGILAR
comprobar "config CLAVE muestra el valor" contiene "$T/salida.log" "^si$"
mt5 config DEPURAR si
: >"$T/entorno.log"
echo 0 >"$T/codigos"
mt5 abrir --sin-vigilar
comprobar "DEPURAR=si: registro de Wine detallado" contiene "$T/entorno.log" "WINEDEBUG=err+all"
mt5 config DEPURAR no

# --- Abrir al iniciar sesión
mt5 inicio-sesion si
AG="$HOME/Library/LaunchAgents/top.tonyfluxa.mt5mac.principal.plist"
comprobar "inicio-sesion si: LaunchAgent creado" plist_valido "$AG"
comprobar "  abre vigilado" sh -c "python3 -I -c 'import plistlib,sys; d=plistlib.load(open(sys.argv[1],\"rb\")); assert d[\"ProgramArguments\"][-2:]==[\"abrir\",\"--vigilar\"]; assert d[\"RunAtLoad\"]' '$AG'"
mt5 inicio-sesion no
comprobar "inicio-sesion no: LaunchAgent borrado" test ! -f "$AG"

# --- Segunda instancia con el instalador de un bróker
echo "MZ broker" >"$T/broker5setup.exe"
: >"$REG"
FALSO_CARPETA_MT5="Mi Broker MT5 Terminal" mt5 -i broker2 instalar --instalador "$T/broker5setup.exe" --sin-webview2
comprobar "instancia broker2 instalada" test $? -eq 0
comprobar "  usa el instalador del bróker" contiene "$REG" "broker5setup.exe /auto"
comprobar "  sin WebView2" no_contiene "$REG" "MicrosoftEdgeWebview2Setup"
comprobar "  reutiliza el motor (no lo descarga otra vez)" no_contiene "$REG" "curl"
comprobar "  encuentra el terminal en otra carpeta" contiene "$(BASE)/instancias/broker2/config" "TERMINAL=drive_c/Program Files/Mi Broker MT5 Terminal/terminal64.exe"
comprobar "  su propia app" test -d "$HOME/Applications/MT5 Mac (broker2).app"
comprobar "  Windows separado" test -f "$(PRE broker2)/system.reg"
: >"$T/salida.log"
mt5 instancias
comprobar "instancias lista las dos" sh -c "grep -q '^principal' '$T/salida.log' && grep -q '^broker2' '$T/salida.log'"

# --- Diagnóstico
: >"$T/salida.log"
mt5 diagnostico
comprobar "diagnóstico guardado" test -f "$HOME/Library/Logs/MT5Mac/diagnostico-principal.txt"
comprobar "  ve Rosetta" contiene "$T/salida.log" "Rosetta 2:        instalado"
comprobar "  ve el motor" contiene "$T/salida.log" "wine-11.0"

# --- Reparar: falta el terminal
rm -f "$(PRE)/drive_c/Program Files/MetaTrader 5/terminal64.exe"
: >"$REG"
mt5 reparar
comprobar "reparar reinstala MT5 si falta" test -f "$(PRE)/drive_c/Program Files/MetaTrader 5/terminal64.exe"
comprobar "  pone al día el Windows" contiene "$REG" "wineboot -u"

# --- Reparar a fondo: Windows nuevo con los mismos datos
echo "mio" >"$(DATOS)/MQL5/Experts/Propio.ex5"
mt5 reparar --a-fondo
comprobar "reparar --a-fondo: aparta el Windows viejo" sh -c "ls -d '$(BASE)/instancias/principal/'prefijo.roto-* >/dev/null 2>&1"
comprobar "  conserva los asesores propios" test "$(cat "$(DATOS)/MQL5/Experts/Propio.ex5" 2>/dev/null)" = mio

# --- Motor: actualizar a devel y volver
: >"$REG"
mt5 motor actualizar devel
comprobar "motor actualizar devel" contiene "$(BASE)/motor/actual" "wine-devel-11.23-osx64"
comprobar "  guarda el anterior" contiene "$(BASE)/motor/anterior" "wine-stable-11.0-osx64"
comprobar "  pone al día las dos instancias" test "$(cuenta "$REG" "wineboot -u")" = 2
mt5 motor volver
comprobar "motor volver" contiene "$(BASE)/motor/actual" "wine-stable-11.0-osx64"
: >"$T/salida.log"
mt5 motor estado
comprobar "motor estado" contiene "$T/salida.log" "Actual:   wine-11.0"

# --- Desinstalar una instancia
mt5 -i broker2 desinstalar -s
comprobar "desinstalar broker2" test ! -d "$(BASE)/instancias/broker2"
comprobar "  borra su app" test ! -d "$HOME/Applications/MT5 Mac (broker2).app"
comprobar "  pero deja una copia de sus datos" sh -c "ls '$(BASE)/copias/broker2/'*.tar.gz >/dev/null 2>&1"
comprobar "  la principal sigue" test -f "$(PRE)/system.reg"
mt5 -s desinstalar --todo
comprobar "desinstalar --todo" test ! -d "$(BASE)"
comprobar "  sin apps" test ! -d "$APP"

# --- La app sin nada instalado ofrece reparar
nuevo_mac
(
	. "$MT5MAC"
	fijar_instancia principal
	cmd_app >/dev/null
)
MT5MAC_BASE="$(BASE)" bash "$HOME/Applications/MT5 Mac.app/Contents/MacOS/mt5mac-app" </dev/null >/dev/null 2>&1
comprobar "app sin instalar: pregunta si reparar" contiene "$REG" "osascript -e button returned of (display dialog"
comprobar "cargar mt5mac con source no copia otro programa" cmp -s "$MT5MAC" "$(BASE)/bin/mt5mac"

# ---------------------------------------------------------------------------------
# Con el Wine real (Linux)
# ---------------------------------------------------------------------------------

WREAL=""
for d in /usr/lib/wine /usr/lib64/wine /opt/wine-stable/bin; do
	if [ -x "$d/wineserver" ] && { [ -x "$d/wine64" ] || [ -x "$d/wine" ]; }; then WREAL=$d; break; fi
done
CMDPE=$(ls /usr/lib/x86_64-linux-gnu/wine/x86_64-windows/cmd.exe /usr/lib/wine/x86_64-windows/cmd.exe /usr/lib64/wine/x86_64-windows/cmd.exe 2>/dev/null | head -n 1)

if [ -z "$WREAL" ] || [ -z "$CMDPE" ] || [ -n "$SIN_WINE_REAL" ]; then
	echo "== (sin Wine real: se salta la segunda parte; apt install wine64)"
elif ! (export WINEPREFIX="$T/sonda" WINEDEBUG=-all; timeout 120 "$WREAL/wine64" wineboot --init >/dev/null 2>&1; r=$?; timeout 20 "$WREAL/wineserver" -k >/dev/null 2>&1; [ $r -eq 0 ]) 2>/dev/null; then
	echo "== (el Wine de este equipo no arranca: se salta la segunda parte)"
else
	echo "== Prueba con Wine real ($WREAL)"
	nuevo_mac
	touch "$T/rosetta"
	export FALSO_RETINA=1
	unset DISPLAY WAYLAND_DISPLAY
	# "Instalador" de MT5: un .bat que copia cmd.exe como terminal64.exe.
	cp "$CMDPE" "$T/cmd64.exe"
	cat >"$T/instalar-mt5.bat" <<EOF
@echo off
mkdir "C:\\Program Files\\MetaTrader 5"
copy "Z:${T//\//\\}\\cmd64.exe" "C:\\Program Files\\MetaTrader 5\\terminal64.exe"
mkdir "%APPDATA%\\MetaQuotes\\Terminal\\ABCDEF\\MQL5\\Experts"
echo asesor> "%APPDATA%\\MetaQuotes\\Terminal\\ABCDEF\\MQL5\\Experts\\Real.ex5"
EOF
	: >"$T/salida.log"
	mt5 instalar -s --motor "$WREAL" --sin-webview2 --instalador "$T/instalar-mt5.bat"
	comprobar "Wine real: instalar termina bien" test $? -eq 0 || tail -20 "$T/salida.log"
	comprobar "  prefijo de 64 bits creado" test -d "$(PRE)/drive_c/windows/syswow64" -o -f "$(PRE)/system.reg"
	comprobar "  registro: Windows 10" contiene "$(PRE)/user.reg" '"Version"="win10"'
	comprobar "  registro: RetinaMode" contiene "$(PRE)/user.reg" '"RetinaMode"="y"'
	comprobar "  registro: Cmd como Ctrl" contiene "$(PRE)/user.reg" '"LeftCommandIsCtrl"="y"'
	comprobar "  registro: 192 ppp" contiene "$(PRE)/user.reg" '"LogPixels"=dword:000000c0'
	comprobar "  registro: sin ventana de fallo" contiene "$(PRE)/user.reg" '"ShowCrashDialog"=dword:00000000'
	comprobar "  registro: sin accesos directos de Wine" contiene "$(PRE)/user.reg" '"winemenubuilder.exe"=""'
	comprobar "  terminal instalado por el instalador" test -f "$(PRE)/drive_c/Program Files/MetaTrader 5/terminal64.exe"
	# El terminal es cmd.exe: sus argumentos deciden cómo termina.
	mt5 config ARGUMENTOS "/c exit 0"
	mt5 abrir --sin-vigilar
	comprobar "  abrir: el terminal real termina con 0" test $? -eq 0
	mt5 config ARGUMENTOS "/c exit 7"
	mt5 config MAX_REINICIOS 1
	: >"$REG"
	mt5 vigilar
	comprobar "  vigilar: reabre tras un fallo real (código 7) y se rinde" test "$(grep -c 'terminó con el código 7' "$HOME/Library/Logs/MT5Mac/mt5mac.log")" = 2
	mt5 copia
	comprobar "  copia de los datos de Windows" sh -c "tar -tzf \"\$(ls -1t '$(BASE)/copias/principal/'*.tar.gz | head -n 1)\" | grep -q 'MQL5/Experts/Real.ex5'"
	"$WREAL/wineserver" -k >/dev/null 2>&1
	WINEPREFIX="$(PRE)" "$WREAL/wineserver" -k >/dev/null 2>&1
fi

echo
echo "Resultado: $BIEN bien, $MAL mal  (registro: $T/salida.log)"
[ $MAL -eq 0 ]
