# Polen — Firefox y programas de Linux en ZunzúnOS

Polen ejecuta programas de Linux (x86-64) dentro de ZunzúnOS, sin emular un PC y sin llevar Linux dentro: el núcleo
de ZunzúnOS contesta él mismo a las llamadas que esos programas harían a Linux, y un servidor de ventanas propio
les da una ventana normal del escritorio. Se hizo para poder instalar **Firefox**, un navegador moderno completo
(JavaScript, WebAssembly, vídeo, HTTPS…), sin cambiarle nada.

Todo lo que hay en ZunzúnOS es código propio: la capa del núcleo (`kernel/polen`) y el servidor de ventanas
(`user/apps/polen`) están escritos desde cero. **Firefox no es parte de ZunzúnOS**: es un programa de terceros, con sus
propias licencias, que se instala aparte desde el archivo `FIREFOX.ZPK`. Ni el repositorio ni la imagen del sistema lo
llevan.

**Autor:** [tonyfluxa.top](https://tonyfluxa.top)

---

## Instalar Firefox

1. **Hacer el paquete** (una vez, en el Mac o en Linux, con Docker abierto y conexión a Internet):

   ```bash
   tools/polen/firefox.sh
   ```

   Deja `build/polen/FIREFOX.ZPK` (unos 210 MB) y `FIREFOX-LICENCIAS.TXT`, con la versión, la licencia y la página de
   cada componente.
2. **Copiarlo** a una memoria USB o a cualquier disco que vea ZunzúnOS.
3. En ZunzúnOS, **doble clic en `FIREFOX.ZPK`** en Archivos (o escribir `polen` en el Terminal) y aceptar. Se copia en
   `/sys/PROGRAMAS`.
4. Desde entonces está en **Inicio → Internet → Firefox**. La primera vez, la Guardia de red pregunta si puede salir a
   Internet, como con cualquier otro programa.

Para quitarlo: **Configuración → Desinstalar programas → Firefox**. Pregunta aparte si se borran también los
marcadores, el historial y las contraseñas.

**Hace falta:** un PC de 64 bits, 2 GB de memoria como mínimo (mejor 4 GB) y unos 250 MB libres en el disco del
sistema. No está en los sistemas de 32 bits ni en la Raspberry Pi, ni se puede abrir en la sesión de invitado.

## Qué funciona y qué no

| Funciona | No funciona |
|---|---|
| Firefox ESR sin modificar, en español o inglés según el idioma del sistema | Aceleración por la tarjeta gráfica: todo lo dibuja el procesador. Sin WebGL |
| JavaScript con compilador JIT, WebAssembly, Workers, IndexedDB | Vídeo con protección DRM (Netflix y parecidos) |
| Vídeo y sonido (probado con H.264/AAC y VP8/Opus) | Micrófono y cámara: no hay videollamadas |
| Pestañas, marcadores e historial, que se conservan al cerrar | HTTP/3 e IPv6 (se usa HTTP/2 sobre IPv4) |
| Descargas (van a `DOCS/Descargas`), abrir y subir archivos | Imprimir directamente: se guarda como PDF y se imprime desde el Lector PDF |
| Copiar y pegar texto entre Firefox y ZunzúnOS | Copiar y pegar imágenes con los programas de ZunzúnOS |
| Aislamiento de procesos de Firefox (filtros seccomp) | Actualizarse solo: se vuelve a hacer el paquete y se instala encima |

**En un PC de verdad** se ha probado en un ThinkPad X220 (i5-2520M, 16 GB, red por cable) con la 2.18: carga páginas y
reproduce vídeos de YouTube. La primera ventana tardó unos 10 segundos con el perfil recién creado, arrancando desde una
memoria USB, y Firefox llegó a usar 1,4 GB. Con la 2.17 se abría, pero no cargaba ninguna página por un fallo del TCP de
ZunzúnOS. En otros equipos no se ha probado.

Al cerrarlo, guardar los datos puede tardar varios segundos si el sistema está en una memoria USB: no hay que sacarla
hasta que el equipo se haya apagado.

Otros programas de Linux pueden funcionar si se empaquetan igual (`tools/polen/mkzpk.c`), pero lo único que se prueba
es Firefox y lo que él usa.

## Dónde quedan los datos

Mientras está abierto, Firefox trabaja en memoria. Sus datos se guardan en el disco del sistema al cerrarlo, al apagar
o reiniciar el equipo y cada 10 minutos (la primera vez a los 3), solo si han cambiado:

| Archivo | Qué es |
|---|---|
| `/sys/PROGRAMAS/FIREFOX.ZPK` | El programa |
| `/sys/ZUNZUN/POLEN/FIREFOX.DAT` | El perfil: marcadores, historial, contraseñas, sesiones, extensiones |
| `/sys/ZUNZUN/POLEN/FIREFOX.ANT` | La copia anterior del perfil |
| `/sys/ZUNZUN/POLEN/FIREFOX.EXT` | Listas que Firefox puede volver a descargar |

Si el equipo se apaga de golpe se pierde lo hecho desde la última copia.

## Si algo falla

`/sys/DIAGNOST.TXT` recoge lo que ha pasado: se guarda al abrir Firefox, 40 segundos después de su primera ventana, al
cerrarlo y al apagar. Las líneas que importan empiezan por `polen:`, `[polen]` o `[firefox-esr]`; una de ellas dice
cuánto tardó la primera ventana. Si el equipo se queda parado con un mensaje `PANICO`, ese texto solo está en la
pantalla: hazle una foto.

## Seguridad y privacidad

- **La Guardia de red** trata a Firefox como a un programa más (`zpk.firefox`): permitir, preguntar o bloquear, y un
  registro de sus conexiones. Pregunta con el nombre del sitio.
- **Archivos:** los programas de Linux solo ven `DOCS`, `ESCRITORIO`, su carpeta temporal y los demás discos. Los
  ajustes del sistema, las reglas de red y los programas instalados no existen para ellos. Los volúmenes protegidos
  contra escritura siguen protegidos.
- **Llamadas al sistema:** un programa de Linux no puede usar las llamadas de ZunzúnOS (`int 0x40`).
- **Los procesos que abren páginas** corren con los filtros de Firefox (seccomp-BPF), que el núcleo aplica de verdad.
- **Un programa defectuoso o malicioso no puede parar el equipo con sus llamadas**: direcciones imposibles, tamaños
  enormes, números de llamada que no existen o archivos que otro hilo cierra a la vez acaban en un error o cierran ese
  programa. Si se agota la memoria, el núcleo conserva 8 MB para él. Son casos de la prueba `capa` (`abusos`), que
  pasa igual en un Linux de verdad.
- **Límite conocido:** Linux aísla además con `bubblewrap` los programas auxiliares que leen los iconos y las imágenes
  de la interfaz (glycin). Aquí `bwrap` es una pieza propia (`tools/polen/bwrap.c`) que los ejecuta **sin** ese
  aislamiento añadido.
- **Sin telemetría** ni contenidos patrocinados, y sin las descargas y miniaturas que Firefox hace por su cuenta
  (`tools/polen/firefox/zunzun.js`). Las listas de seguridad de Mozilla sí se actualizan.

Un navegador hay que tenerlo al día: conviene volver a hacer el paquete cuando salga una versión nueva de Firefox ESR.

### Antes de repartir el paquete

Hacer `FIREFOX.ZPK` para uso propio no plantea problemas. Publicarlo es otra cosa: lleva más de cien componentes con
sus licencias (MPL, LGPL, GPL…), que obligan a acompañarlo de los avisos y a ofrecer el código fuente, y «Firefox» y
su logotipo son marcas de Mozilla, con normas propias sobre quién puede distribuirlo con ese nombre y con ajustes
cambiados. Por eso aquí se publica la receta y no el paquete.

## Cómo funciona

```
 FIREFOX.ZPK ─▶ sistema de archivos en memoria (trozos LZ4, se leen al usarlos)
      │
  firefox (ELF de Linux, musl) ──syscall──▶ kernel/polen ──▶ memoria, hilos, red y discos de ZunzúnOS
      │                                          │
      └── Wayland (socket y memoria compartida) ─┴─▶ user/apps/polen ──▶ ventana del escritorio
```

- **Entrada:** los programas de Linux usan la instrucción `syscall`; los de ZunzúnOS, `int 0x40`. No se mezclan.
- **Memoria:** zonas con permisos, copia al escribir, archivos proyectados y memoria compartida (`mem.c`).
- **Procesos:** `fork`, `clone`, `execve`, hilos, señales, `futex`, `epoll`, sockets Unix con paso de descriptores,
  temporizadores, `/proc` y `/dev` (`proc.c`, `ipc.c`, `fs.c`). La hora se lee sin entrar en el núcleo (`vdso/`).
- **Red:** los sockets de Linux van a la pila TCP/IP del sistema, a través de la Guardia.
- **Ventanas:** un servidor Wayland pequeño (`wl.c`): ventanas, menús, cursor, teclado con la distribución del sistema,
  ratón y rueda, portapapeles y arrastrar y soltar.
- **Sonido:** una conexión de ALSA (`tools/polen/alsa.c`) entrega el sonido al núcleo, que lo mezcla.

### El formato ZPK

Un `.zpk` es un árbol de archivos en uno solo: cabecera, índice, tabla de trozos y datos en trozos de 128 KB
comprimidos con LZ4. Se abre al momento porque solo se descomprime lo que se usa. `etc/polen.txt`, dentro del paquete,
dice qué programa se arranca y con qué variables.

## Código

| Archivo | Qué hay |
|---|---|
| `kernel/polen/sys.c` | Entrada de las llamadas y control desde el lanzador |
| `kernel/polen/mem.c` | Zonas de memoria |
| `kernel/polen/fs.c` | Archivos en memoria, paquete ZPK, `/proc`, `/dev` y paso a los discos de ZunzúnOS |
| `kernel/polen/ipc.c` | Tuberías, sockets, `epoll`, `eventfd`, temporizadores y sonido |
| `kernel/polen/proc.c` | Procesos, hilos, señales, `futex` y cargador ELF |
| `kernel/polen/seccomp.c` | Filtros seccomp-BPF |
| `user/apps/polen.c` | Instalar, arrancar y guardar los datos |
| `user/apps/polen/wl.c` | Servidor Wayland |
| `tools/polen/` | Hacer los paquetes |

Con `polen --prueba PAQUETE.ZPK ORDEN` se ejecuta cualquier orden del paquete y el detalle sale en el registro (`dmesg`).

## Pruebas

```bash
tools/pruebas/polen/paquete.sh
```

```bash
tools/polen_test.py CARPETA [capa|firefox|todo]
```

La primera orden hace el paquete de pruebas (Docker y red). La segunda arranca ZunzúnOS en QEMU y comprueba dos cosas:

- **capa:** 233 comprobaciones de las llamadas de Linux con un programa en C (estático y dinámico) y otro en Python, y
  dos programas sonando a la vez.
- **firefox:** instalar el paquete, dar permiso en la Guardia, una página con JavaScript, WebAssembly, Workers y
  almacenamiento, escribir, pegar, la rueda, una descarga, sonido, cerrar, volver a abrir con los datos guardados y
  apagar el equipo con Firefox abierto.

Forma parte de `tools/regresion.sh`; si no están los paquetes, esa parte se salta. La red se prueba aparte con
`tools/tcp_test.py`, que pone entre ZunzúnOS e Internet un cable con retraso, pérdidas, desorden y límites de tamaño.
