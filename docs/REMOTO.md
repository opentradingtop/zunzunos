# Escritorio remoto de ZunzúnOS

Ver y controlar otro equipo como si estuvieras delante: su pantalla, su teclado y su ratón, el **portapapeles en los
dos sentidos** (texto, imágenes y **archivos**), el **sonido** del otro equipo y el envío de archivos. Funciona entre
ZunzúnOS y **Linux (Debian con escritorio X11: XFCE, MATE, LXQt, Cinnamon…)** en cualquier combinación.

Está inspirado en RustDesk (número de equipo, contraseña de un solo uso, aviso en el equipo controlado, relé propio),
pero el protocolo y el código son propios: cifrado Noise XX (X25519, AES-256-GCM y SHA-256), un códec de pantalla por
mosaicos y el codificador MP3 de ZunzúnOS para el sonido. En Linux es **el mismo programa**
(`user/apps/remoto.c`) compilado con una capa (`linux/zlinux.c`) que hace con X11 y PulseAudio lo que en ZunzúnOS hace
el núcleo.

## Cómo se usa

En el equipo que se va a controlar:

1. Abre **Escritorio remoto** (en ZunzúnOS, menú Internet; en Debian, «Escritorio remoto de ZunzúnOS» en el menú de
   aplicaciones o `zzremoto` en un terminal).
2. Marca **Dejar que otros controlen este equipo**. Aparecen **su número** (9 cifras, por ejemplo `327 523 618`), su
   **dirección en la red local** (por ejemplo `192.168.1.50`) y una **contraseña de un solo uso** (8 letras y números). El servicio queda en marcha aunque cierres la ventana y arranca
   solo al entrar en el escritorio (en ZunzúnOS lo arranca el escritorio; en Linux, `~/.config/autostart`).

En el equipo desde el que se controla:

1. Abre **Escritorio remoto**, escribe el número (o la dirección local que sale en la ventana del otro equipo, como
   `192.168.1.50`, o una de Internet como `casa.duckdns.org:7143`) y pulsa **Conectar**. Los equipos de la red local
   salen solos en la lista, con su dirección: doble clic para conectar.
2. Escribe la contraseña (mayúsculas o minúsculas, da igual) o pulsa **Pedir permiso**: en el otro equipo sale
   «… quiere ver y controlar este equipo» con **Aceptar** y **Rechazar** (se rechaza solo a los 30 s).
3. **Recordar la contraseña** guarda para ese equipo una clave sacada de la contraseña (no la contraseña); útil con la
   contraseña fija.

Mientras dura la sesión, el equipo controlado muestra arriba a la derecha **«Controlado por …»** con un botón
**Desconectar**. Al terminar, la contraseña de un solo uso cambia.

### La ventana del visor

- La pantalla del otro equipo se ajusta a la ventana (**Ajustar**) o se ve a tamaño real; **Pantalla completa** la
  pone 1:1 si las dos pantallas son iguales. En pantalla completa, la barra aparece al llevar el ratón al borde de
  arriba.
- **Teclado**: todas las teclas van al otro equipo, también Mayús, Ctrl, Alt, Windows y los atajos (Alt+Tab, Ctrl+W…).
  Se mandan por **posición** (código HID), así que el otro equipo las interpreta con **su** distribución de teclado:
  lo natural es que los dos tengan la misma (por ejemplo, español).
- **Calidad**: *máxima* (sin pérdida), *equilibrada* (las zonas de fotos o vídeo van en JPEG y, cuando se quedan
  quietas, se repasan sin pérdida) o *rápida*.
- **Sonido: sí/no**: lo que suena en el otro equipo se oye aquí (MP3 de 128 kbps, 48 kHz estéreo).
- **Enviar archivos…**: el archivo elegido queda en **Documentos/Recibidos** del otro equipo.
- **Actualizar** pide la pantalla entera otra vez. Arriba a la derecha: cuadros por segundo, KB/s y tiempo de ida y
  vuelta.

### Portapapeles

Lo que copias en un equipo se puede pegar en el otro, en los dos sentidos, sin hacer nada más:

- **texto** (Ctrl+C / Ctrl+V en cualquier programa);
- **imágenes** (van en PNG);
- **archivos y carpetas**: cópialos en Archivos (ZunzúnOS) o en el gestor de archivos de Linux (Thunar, Caja, Nemo,
  PCManFM…; usa `x-special/gnome-copied-files`, `x-special/mate-copied-files` y `text/uri-list`) y pega en el otro.
  Los archivos viajan en cuanto se copian (a una carpeta de paso: `/rd/tmp` en ZunzúnOS, `~/.cache/zzremoto` en
  Linux) y quedan listos para pegar. Si lo copiado pasa de **256 MB**, el visor pregunta antes de traerlo o mandarlo.

## Por Internet

Dentro de una red local los equipos se encuentran solos (difusión UDP en el puerto 7143) y **no hace falta relé**. Para
llegar desde otra red hay dos formas:

**A) Dirección directa.** En el router de la casa del equipo que se controla, reenvía el puerto **TCP 7143** a la
dirección local de ese equipo (la que sale en su ventana). Desde **fuera** de esa casa conecta a su IP pública (o a un
nombre de DNS dinámico, como `casa.duckdns.org`). Desde **dentro** de la misma casa la IP pública no sirve: usa la local.

**B) Relé** (funciona siempre, también con CGNAT, el anclaje del móvil o dos routers seguidos).

### Qué es el relé

Un **punto de encuentro**: un programa pequeño, **`zzremoto-rele`**, en marcha en una máquina a la que lleguen los dos
equipos. El equipo que se deja controlar se conecta a él y se queda esperando; el visor se conecta también y el relé los
une. Como los dos llaman **hacia fuera**, funciona aunque no se puedan abrir puertos. El relé **no ve nada**: pasa bytes
cifrados de extremo a extremo, y el buzón de cada equipo es SHA-256 de su número.

**No es la dirección del otro equipo ni la de tu router**: es la de la máquina donde está en marcha `zzremoto-rele`.

Dónde ponerlo:
- **Un servidor de Internet** (un VPS): lo más cómodo, siempre accesible.
- **Un equipo Debian de casa** siempre encendido: abre (reenvía) en el router el puerto **TCP 7142** hacia él.
  Los equipos de fuera usan la IP pública de la casa (o un nombre de DNS dinámico); los de dentro, si el router no
  sabe «volver» a su propia IP pública, la dirección local de ese equipo.

Ponerlo en marcha en Debian (viene en el paquete `zzremoto`):

```
zzremoto-rele                                  # en primer plano (Ctrl+C para pararlo)
sudo systemctl enable --now zzremoto-rele      # como servicio, también tras reiniciar
sudo ufw allow 7142                            # si ese Debian tiene cortafuegos
```

(En otros sistemas: `python3 tools/zred-rele.py --puerto 7142 [--clave SECRETO]`; es el mismo relé de Red local.)

Después, en **los dos** equipos: botón **Relé…** → `servidor:7142` (o `servidor:7142/SECRETO`) → **Probar** (dice si
contesta y con qué IP pública ve a este equipo) → **Guardar**. El equipo controlado mostrará «Esperando también en el
relé» y desde cualquier sitio se conecta con su número.

### Si no conecta

La ventana del visor dice qué ha fallado y qué hacer. Lo más habitual:

| Mensaje | Qué hacer |
|---|---|
| «Ningún equipo de la red local contesta con el número…» | En el otro equipo, marca «Dejar que otros controlen este equipo» y comprueba el número. Si es un Debian con cortafuegos: `sudo ufw allow 7143`. O escribe su dirección local. |
| «… contestó en la red local, pero no deja conectar» | El cortafuegos de ese equipo deja pasar la búsqueda pero no la conexión: abre el puerto TCP 7143. |
| «No contesta 203.0.113.7 (puerto TCP 7143)» con una IP pública | Falta el reenvío del puerto 7143 en el router de esa casa, o lo intentas desde dentro de la misma casa (usa la dirección local). |
| «El relé (…) no contesta» | En esa máquina no está en marcha `zzremoto-rele`, o falta abrir el puerto 7142. Prueba con **Relé… → Probar**. |
| «El relé funciona, pero ese equipo no está esperando en él» | Pon el mismo relé en el otro equipo y deja marcada su casilla. |
| «Sesión Wayland» (en Debian) | Cierra la sesión y entra eligiendo la sesión X11 (Xorg). |

## Seguridad

- **Cifrado de extremo a extremo** con el saludo Noise XX (X25519 efímero y fijo en cada lado, AES-256-GCM, SHA-256):
  cada conexión tiene claves nuevas, cada mensaje va numerado (no se pueden repetir, quitar ni reordenar) y cualquier
  cambio se detecta.
- **El número es la huella de la clave** del equipo (SHA-256 de su clave pública X25519): al conectar por número, el
  visor comprueba que la clave que contesta corresponde a ese número. Además recuerda la clave de cada equipo
  (`REMOTO-EQUIPOS.TXT`) y **no conecta si cambia** («podría ser un impostor»).
- **Contraseña**: nunca viaja. El visor demuestra que la sabe con HMAC-SHA256 de una clave PBKDF2-HMAC-SHA256
  (20 000 vueltas, con la clave pública del equipo como sal) sobre la huella de la sesión cifrada, que solo vale para
  esa conexión. La de un solo uso cambia tras cada sesión; la **fija** (Contraseña fija…, 8 caracteres o más) se
  guarda solo como esa clave derivada.
- **Fuerza bruta**: 3 intentos por conexión; 5 fallos (o rechazos) en 10 minutos desde una dirección la bloquean 10
  minutos; por el relé, como no se ve la dirección, los fallos cuentan todos juntos. Como mucho 8 saludos a la vez.
- **Lo que no se puede**: el visor solo puede pedir los archivos que el equipo controlado ha copiado al portapapeles
  durante esa sesión; los nombres de lo que llega no pueden llevar `..`, rutas absolutas ni caracteres de control, y
  lo que se envía a Recibidos nunca pisa un archivo que ya exista. En ZunzúnOS, mover el ratón, teclear y oír el
  equipo (llamada 122) solo lo puede hacer el propio programa `remoto` y no en la sesión de invitado.
- Siempre se ve que el equipo está controlado (el aviso rojo) y se puede cortar desde él.

## En Debian

Requisitos: un escritorio **X11** (XFCE, MATE, LXQt, Cinnamon, o GNOME/KDE en su sesión «Xorg») y PulseAudio o
PipeWire con `pipewire-pulse` (lo normal en Debian 12 y 13). Con Wayland, el visor funciona (por XWayland), pero el
equipo no se puede controlar: hace falta la sesión X11.

Instalar el paquete (amd64 o arm64):

```
sudo apt install ./zzremoto_2.15_amd64.deb
```

Compilarlo uno mismo:

```
sudo apt install gcc make libx11-dev libxext-dev libxtst-dev libxfixes-dev libpulse-dev
make -f linux/Makefile            # deja build/linux/zzremoto
linux/paquete.sh                  # y el .deb
```

Incluye el relé, **`zzremoto-rele`**, y su servicio de systemd (apagado hasta que se active con
`sudo systemctl enable --now zzremoto-rele`).

Dónde guarda las cosas: identidad y ajustes en `~/.config/zzremoto` (`REMOTO-ID-<MAC>.TXT`, `REMOTO-EQUIPOS.TXT`,
`AJUSTES.TXT`), estado del servicio en `$XDG_RUNTIME_DIR/zzremoto`, archivos de paso en `~/.cache/zzremoto`, lo
recibido en `Documentos/Recibidos`. `zzremoto --servicio` deja controlar el equipo y `zzremoto --ver NUMERO` abre el
visor directamente.

## Detalles técnicos

| | |
|---|---|
| Puertos | TCP 7143 (conexiones), UDP 7143 (descubrimiento: `ZZR1\|BUSCA\|número o *` → `ZZR1\|AQUI\|número\|puerto\|nombre\|sistema`); relé TCP 7142 |
| Saludo | `ZZR1` y tres mensajes Noise XX (`Noise_XX_25519_AESGCM_SHA256`, prólogo `ZZREMOTO1`), cada uno con 2 bytes de largo |
| Mensajes | 4 bytes de largo + AES-GCM(tipo + datos) + 16 de etiqueta (`user/apps/remoto/zzr.h`) |
| Pantalla | mosaicos de 64×64; solo los que cambian, juntando los seguidos de una fila: liso, paleta de hasta 256 colores (índices de 1-8 bits con LZ), color sin pérdida (planos con diferencia a la izquierda y LZ) o JPEG; repaso sin pérdida de lo que se quedó quieto. Como mucho 2 cuadros sin confirmar (el visor confirma cada uno): la imagen no se retrasa aunque la red sea lenta |
| Puntero | forma (imagen ARGB hasta 64×64) y posición aparte de la imagen; el visor lo pinta él mismo |
| Sonido | ZunzúnOS: copia de lo que va a la tarjeta (`snd.c`); Linux: el monitor de la salida (`@DEFAULT_MONITOR@`). MP3 de 128 kbps; el visor salta audio si se acumulan más de 0,4 s |
| Teclas | códigos HID; en Linux, HID → código de Linux → keycode de X (+8) con XTest |
| Archivos | lotes con id; el que recibe pide archivo a archivo y el otro los manda en trozos de 64 KB entre cuadro y cuadro |
| Identidad | `REMOTO-ID-<MAC>.TXT` (clave privada X25519 y clave de la contraseña fija), una por tarjeta de red como Red local |
| Núcleo de ZunzúnOS | llamada 122 `z_remote` (0 puntero, 1 tecla, 2 ratón, 3/4 copia del sonido, 5 contador del portapapeles); `zw_op` 6 (no pintar el puntero sobre la ventana) y 7 (todas las teclas tal cual a la ventana con el foco) |

### Pruebas

- `tools/pruebas/remoto/correr.sh`: en el Mac con ASan y UBSan: compresor LZ (también con datos rotos), códec (sin
  pérdida, JPEG y repaso, tamaños raros, 3000 cuadros rotos), Noise XX (los dos lados, mensajes alterados o
  desordenados, impostor) y PBKDF2 con los vectores del RFC 7914.
- `tools/remoto_test.py`: dos ZunzúnOS en QEMU con un cable virtual: número y contraseña, pantalla completa, teclear y
  guardar en el Editor del otro, portapapeles de texto en los dos sentidos, archivos copiados en Archivos (con su
  CRC), «Enviar archivos…» y un tono de 440 Hz que se oye en el otro.
- `tools/remoto_linux_test.py`: dos Debian 13 en Docker (Xvfb, PulseAudio): teclado en un xterm, portapapeles con
  `xclip`, archivos como los copia un gestor de archivos, sonido, contraseña equivocada, «Pedir permiso» aceptado y
  conexión por el relé desde otra red.
- `tools/remoto_cruzada_test.py`: ZunzúnOS (QEMU) ↔ Debian (Docker) en los dos sentidos.
