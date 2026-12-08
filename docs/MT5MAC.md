# MetaTrader 5 en Mac con Apple Silicon (`mt5mac`)

`mac/mt5/mt5mac` es un entorno personal e independiente para usar **MetaTrader 5** de forma estable en
cualquier Mac con chip M1, M2, M3, M4 o posterior (también en Mac con Intel). No hace falta Homebrew, CrossOver,
Parallels ni una licencia de Windows, ni permisos de administrador (salvo una vez para instalar Rosetta 2 si falta).

## Cómo funciona

MetaTrader 5 es un programa de Windows para procesadores x86-64. Para usarlo en un Mac con Apple Silicon hacen falta
dos traducciones:

| Capa | Qué traduce | Quién lo hace |
|---|---|---|
| Procesador | Instrucciones x86-64 → ARM64 | **Rosetta 2** (de Apple, viene con macOS) |
| Sistema | Windows (kernel32, user32, gdi32, red…) → macOS | **Wine** para macOS (compilaciones de Gcenx, las mismas que usa Homebrew) |

Es la misma base que usa la versión para Mac que publica MetaQuotes. Escribir un emulador de Windows desde cero que
corra MT5 de forma estable no es realista (MT5 usa miles de funciones de Windows; Néctar, el de ZunzúnOS, solo cubre
programas sencillos), así que `mt5mac` se apoya en Wine y le añade lo que hace falta para usarlo a diario y operar
sin vigilancia:

- **Motor propio y fijo**: descarga su Wine a su carpeta y no lo cambia hasta que se lo pidas. Con
  `motor volver` se vuelve al anterior si una versión nueva da problemas.
- **Un Windows 10 aislado por instancia** (prefijo de Wine): sin Mono ni Gecko, sin accesos directos sueltos, sin
  ventanas de fallo y sin acceso a tus carpetas Documentos, Escritorio y Descargas.
- **Vigilante**: si MT5 se cae, limpia los procesos colgados y lo vuelve a abrir (10 s, 20 s, 40 s… hasta 5 min de
  espera; como máximo 5 veces por hora, configurable) y te avisa con una notificación.
- **El Mac no se duerme** mientras MT5 está abierto (`caffeinate`) y App Nap no frena el motor.
- **App propia** «MT5 Mac» en Aplicaciones y Launchpad, y opción de abrir MT5 al iniciar sesión.
- **Copias de seguridad** de asesores, indicadores, scripts, perfiles, plantillas y cuentas.
- **Varias instancias**: una por bróker o por cuenta, cada una con su Windows y su MT5.
- **Pantallas Retina**: texto nítido a 192 ppp; la tecla Cmd izquierda hace de Ctrl (Cmd+C, Cmd+V, Cmd+Z en MetaEditor).
- **Diagnóstico** y **reparación** en una orden.

## Requisitos

- Mac con Apple Silicon (o Intel) y **macOS 11 Big Sur o posterior** (recomendado macOS 13 o posterior).
- Unos **3 GB libres**.
- Conexión a Internet durante la instalación (descarga el motor de GitHub, el instalador de MetaQuotes y, opcional,
  WebView2 de Microsoft).

## Instalar

Copia la carpeta `mac/mt5` al Mac (o descarga el repositorio) y elige una de estas formas:

1. **Doble clic** en `Instalar MT5.command`. Si macOS dice que no puede comprobar el desarrollador: botón derecho →
   **Abrir**, o Ajustes del Sistema → Privacidad y seguridad → **Abrir igualmente**.
2. **Terminal**:

```bash
bash mac/mt5/mt5mac instalar
```

La instalación, de unos minutos:

1. Comprueba el Mac y la versión de macOS, y el espacio libre.
2. Instala **Rosetta 2** si falta (puede pedir la contraseña del Mac).
3. Descarga la última versión estable de **Wine para macOS** y comprueba su suma SHA-256 con la que publica GitHub.
4. Crea un **Windows 10 aislado** y lo ajusta (Retina, Cmd como Ctrl, tipografía suavizada).
5. Instala **Microsoft Edge WebView2** (algunas ventanas de MT5 son páginas web). Si falla, MT5 funciona igual.
6. Descarga e instala **MetaTrader 5** en modo automático.
7. Crea la app **MT5 Mac** en `~/Applications` (aparece en Launchpad y en Spotlight).

Al terminar, el instalador de MT5 suele abrir el terminal: inicia sesión con los datos de tu bróker.

Para instalar el MT5 de tu bróker en lugar del de MetaQuotes:

```bash
bash mac/mt5/mt5mac instalar --instalador ~/Downloads/broker5setup.exe
```

La herramienta se copia a `~/Library/Application Support/MT5Mac/bin/mt5mac`; desde entonces puedes borrar la
carpeta descargada. Para tenerla a mano en Terminal:

```bash
echo 'alias mt5mac="bash \"$HOME/Library/Application Support/MT5Mac/bin/mt5mac\""' >> ~/.zshrc
```

## Uso diario

Abre **MT5 Mac** desde Aplicaciones, Launchpad o el Dock. O en Terminal:

| Orden | Qué hace |
|---|---|
| `mt5mac abrir` | Abre MT5 (vigilado, salvo `--sin-vigilar`). Si ya está abierto, lo trae al frente |
| `mt5mac cerrar` | Cierra MT5 de forma ordenada (guarda perfiles y configuración) |
| `mt5mac estado` | Motor, Windows, MT5, si está abierto, copias… |
| `mt5mac carpeta` | Abre en Finder la carpeta de datos (MQL5, perfiles) |
| `mt5mac inicio-sesion si` | Abrir MT5 vigilado al iniciar sesión en el Mac (`no` para quitarlo) |

Para copiar archivos a MT5 (un asesor `.ex5`, un indicador) usa `mt5mac carpeta`, o en MT5 **Archivo → Abrir carpeta
de datos**: se abre en Finder.

## Operar 24 horas (asesores expertos)

- Deja MT5 abierto con el vigilante (es lo normal al abrirlo desde la app).
- Activa `mt5mac inicio-sesion si` para que, tras un reinicio o un corte de luz, MT5 vuelva solo al iniciar sesión
  (conviene activar el inicio de sesión automático en Ajustes del Sistema → Usuarios y grupos).
- `MANTENER_DESPIERTO=si` impide el reposo por inactividad, y el reposo del sistema con el cargador puesto. **Cerrar la
  tapa de un portátil lo duerme igualmente** salvo con pantalla externa, teclado y cargador conectados. En un Mac de
  sobremesa revisa Ajustes del Sistema → Energía → «Evitar el reposo automático cuando la pantalla esté apagada».
- MT5 reconecta solo cuando vuelve la red.
- El vigilante reabre MT5 si **se cierra** por un fallo, pero no detecta un MT5 colgado que siga abierto. En ese caso:
  `mt5mac cerrar` y `mt5mac abrir`.

Para operar sin interrupciones de verdad, un VPS con Windows sigue siendo lo más fiable; `mt5mac` busca que el Mac
sea un puesto de trabajo estable, no un servidor.

## Varias cuentas o brókers (instancias)

Cada instancia es un Windows separado con su MT5, su app y su configuración. Comparten el motor.

```bash
mt5mac -i broker2 instalar --instalador ~/Downloads/broker2-mt5setup.exe
```

```bash
mt5mac -i broker2 abrir
```

```bash
mt5mac instancias
```

La app de esa instancia se llama «MT5 Mac (broker2)». Sin `-i` se usa la instancia `principal`.

## Copias de seguridad

```bash
mt5mac copia
```

Guarda en `~/Library/Application Support/MT5Mac/copias/INSTANCIA/` la carpeta de datos de MT5: **MQL5** (asesores,
indicadores, scripts, bibliotecas, archivos), **perfiles**, plantillas, configuración y cuentas guardadas. No guarda el
historial de cotizaciones (`bases`), los registros ni la caché del probador, que MT5 vuelve a descargar; con
`--completa` se incluyen. Se conservan las últimas 10 (`COPIAS_A_GUARDAR`).

```bash
mt5mac copias
```

```bash
mt5mac restaurar ultima
```

`reparar --a-fondo` y `desinstalar` hacen una copia antes de tocar nada.

## Configuración

```bash
mt5mac config
```

```bash
mt5mac config RETINA no
```

| Clave | Por defecto | Qué hace |
|---|---|---|
| `RETINA` | `auto` | `si`: texto nítido a 192 ppp. `no`: 96 ppp escalado (más grande y algo borroso). `auto`: según la pantalla |
| `CMD_COMO_CTRL` | `si` | La tecla Cmd izquierda hace de Ctrl |
| `VIGILAR` | `si` | Volver a abrir MT5 si se cierra por un fallo |
| `MANTENER_DESPIERTO` | `si` | El Mac no se duerme mientras MT5 está abierto |
| `MAX_REINICIOS` | `5` | Reaperturas por fallo como máximo en una hora |
| `COPIAS_A_GUARDAR` | `10` | Copias de seguridad que se conservan |
| `WEBVIEW2` | `si` | Instalar Microsoft Edge WebView2 al instalar MT5 |
| `DEPURAR` | `no` | Registro detallado de Wine (para buscar fallos; más lento) |
| `ARGUMENTOS` | vacío | Argumentos para MT5, p. ej. `/portable` |
| `TERMINAL` | se detecta | `terminal64.exe` dentro del Windows de la instancia |

`RETINA` y `CMD_COMO_CTRL` se aplican al momento si MT5 está cerrado, o la próxima vez que se abra.

## Actualizaciones

- **MetaTrader 5** se actualiza solo (LiveUpdate), como en Windows.
- **El motor** solo cambia cuando lo pides:

```bash
mt5mac motor actualizar
```

```bash
mt5mac motor volver
```

`motor actualizar devel` o `staging` prueban versiones más nuevas de Wine; `motor actualizar URL` o una ruta usan
otra compilación (por ejemplo una `.app` de Wine que ya tengas). `motor limpiar` borra los motores que no son el actual
ni el anterior.

- **mt5mac**: vuelve a ejecutar `instalar` con la versión nueva; no reinstala lo que ya está.

## Problemas frecuentes

| Síntoma | Qué hacer |
|---|---|
| No abre, o se cierra al momento | `mt5mac reparar`; si sigue, `mt5mac diagnostico` y mira el registro |
| Algo está roto en el Windows | `mt5mac reparar --a-fondo` (Windows nuevo con tus datos restaurados) |
| Texto diminuto | `mt5mac config RETINA no`, o en MT5 sube la escala |
| Texto borroso | `mt5mac config RETINA si` |
| Gráficos lentos o mucha CPU | Menos gráficos abiertos y menos barras por gráfico (Herramientas → Opciones → Gráficos) |
| Cmd+Q ya no cierra MT5 | Es por `CMD_COMO_CTRL=si`: cierra con Archivo → Salir, o `mt5mac config CMD_COMO_CTRL no` |
| Ventanas web en blanco (Mercado, Señales) | `mt5mac -i INSTANCIA instalar --forzar` con `WEBVIEW2=si`; si no, son solo esas ventanas |
| Una versión nueva del motor da problemas | `mt5mac motor volver` |

El informe de `mt5mac diagnostico` se guarda en `~/Library/Logs/MT5Mac/diagnostico-INSTANCIA.txt`: incluye la versión
de macOS, Rosetta, el motor, la configuración y las últimas líneas del registro; no incluye contraseñas ni datos de
tus cuentas.

## Desinstalar

```bash
mt5mac -i broker2 desinstalar
```

```bash
mt5mac desinstalar --todo
```

La primera borra una instancia (antes copia sus datos); la segunda, todo: motor, instancias, copias, apps y registros.

## Dónde está cada cosa

| Ruta | Contenido |
|---|---|
| `~/Library/Application Support/MT5Mac/bin/` | `mt5mac` y su icono |
| `~/Library/Application Support/MT5Mac/motor/` | Motores Wine descargados; `actual` y `anterior` dicen cuál se usa |
| `~/Library/Application Support/MT5Mac/instancias/NOMBRE/prefijo/` | El Windows de la instancia (`drive_c`) |
| `~/Library/Application Support/MT5Mac/instancias/NOMBRE/config` | Configuración de la instancia |
| `~/Library/Application Support/MT5Mac/copias/NOMBRE/` | Copias de seguridad |
| `~/Library/Logs/MT5Mac/` | Registros (`mt5mac.log`, `NOMBRE.log`) y diagnósticos |
| `~/Applications/MT5 Mac.app` | La app |
| `~/Library/LaunchAgents/top.tonyfluxa.mt5mac.NOMBRE.plist` | Abrir al iniciar sesión |

## Seguridad y privacidad

- Todo queda dentro de tu usuario; no se instala nada en el sistema salvo Rosetta 2, que es de Apple.
- Descargas: el motor de los lanzamientos de GitHub de Gcenx/macOS_Wine_builds (con su suma SHA-256 cuando GitHub la
  publica), MT5 de `download.mql5.com` (MetaQuotes) y WebView2 de `go.microsoft.com` (Microsoft).
- El Windows de MT5 no ve tus carpetas Documentos, Escritorio ni Descargas. Sí puede leer el resto del disco a
  través de la unidad `Z:` de Wine, que Wine necesita para funcionar.
- `mt5mac` no envía nada a ningún sitio ni guarda tus contraseñas; las cuentas las guarda MT5, como en Windows.

## Límites

- MetaQuotes no da soporte a MT5 sobre Wine que no sea el suyo. Lo básico (gráficos, órdenes, asesores, indicadores,
  MetaEditor, probador de estrategias) funciona con Wine; algunas ventanas web pueden fallar.
- El probador de estrategias con muchos agentes rinde menos que en Windows nativo: Rosetta 2 traduce cada instrucción.
- Apple ha anunciado que Rosetta 2 seguirá completo hasta macOS 27 y que después solo quedará una parte. Si llega a
  faltar, hará falta un Wine para ARM con su propia emulación de x86; `mt5mac motor actualizar URL` permite cambiar de
  motor sin tocar los datos.
- Las pruebas automáticas (`tools/mt5mac_test.sh`) recorren todas las órdenes con un Mac y un Wine simulados, y con el
  Wine de Linux cuando está disponible; la primera instalación en cada modelo de Mac conviene revisarla con
  `mt5mac diagnostico`.

## Pruebas

```bash
bash tools/mt5mac_test.sh
```

Simula macOS (uname, sw_vers, sysctl, Rosetta, osascript, caffeinate, launchctl…), un servidor con la lista de versiones
de GitHub y un Wine falso, y recorre: instalación (con suma correcta y equivocada), app y su Info.plist, abrir, vigilante
(reaperturas, límite por hora, cierre ordenado), copias y restauración, configuración, inicio de sesión, instancias,
diagnóstico, reparación, motor y desinstalación. Si hay un Wine de Linux que arranque (`apt install wine64`), repite lo
esencial con él: Windows real, registro y vigilante con un programa de Windows de verdad.

El icono (`mac/mt5/MT5Mac.icns`, dibujo propio) se genera con:

```bash
python3 -I tools/mkicono_mt5.py mac/mt5/MT5Mac.icns
```
