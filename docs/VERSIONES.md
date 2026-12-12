# Versiones de ZunzúnOS

La cifra está en `user/lib/version.h` y sube con cada actualización que se graba en la memoria USB o se publica.
Se ve en Acerca de y en la primera línea del registro de arranque (y por tanto en `DIAGNOST.TXT`).

## 2.18 — 12/12/2026

**Firefox no cargaba ninguna página en un PC de verdad** (visto en un ThinkPad X220 con la 2.17). El fallo no era de
Firefox, sino del TCP de ZunzúnOS, y en QEMU no se notaba porque su red no pierde, desordena ni limita paquetes:
- Cada servidor anuncia el tamaño máximo de segmento que admite (Google 1412, Wikipedia 1432…). ZunzúnOS no lo leía y
  enviaba siempre 1460, así que el saludo TLS de Firefox, que ocupa más de un paquete, se perdía. Ahora lo respeta, hace
  caso de los avisos de los routers (ICMP «hace falta fragmentar») y, si un router calla, prueba con paquetes menores.
  Podía afectar también a otros envíos largos, como los adjuntos del Correo.
- Los paquetes que llegaban **desordenados** se tiraban y el servidor tenía que repetirlos todos. Ahora se guardan.
- Tres acuses repetidos hacen reenviar lo que falta sin esperar al reloj.
- Pruebas nuevas con redes como las de verdad: `tools/cable.py` y `tools/tcp_test.py`.

Comprobado después en el mismo X220: Firefox carga páginas y reproduce vídeos de YouTube.

Además:
- **Reloj del equipo en hora universal** (Configuración → Fecha y hora): para los PC que también tienen Linux, donde la
  hora salía atrasada o adelantada. Se guarda por equipo y sigue los cambios de verano e invierno de la zona elegida.
- El registro ya no se llena con los datos de la tarjeta de red cuando no hay cable: en `DIAGNOST.TXT` se conserva el
  arranque.
- Los archivos de los programas de Linux tenían la fecha adelantada y Firefox revisaba las letras cada 30 segundos.

## 2.17 — 12/12/2026

**Firefox en ZunzúnOS.** Se puede instalar Firefox completo, sin modificar, desde el archivo `FIREFOX.ZPK`, que se hace
con `tools/polen/firefox.sh` y no forma parte del sistema (docs/POLEN.md). Solo en PC de 64 bits con 2 GB de memoria o
más; probado en QEMU, todavía no en un PC de verdad.
- **Polen**, capa propia del núcleo (`kernel/polen`) que ejecuta programas de Linux x86-64: procesos, hilos, señales,
  `futex`, `epoll`, memoria compartida, sockets, filtros seccomp y archivos. Con un servidor Wayland propio
  (`user/apps/polen`): ventanas, menús, teclado, ratón, portapapeles y arrastrar y soltar.
- Se instala con doble clic, sale en Inicio → Internet y se quita en Configuración → Desinstalar programas. Sus datos se
  guardan al cerrarlo, cada 10 minutos y al apagar o reiniciar el equipo (también desde el Terminal).
- La **Guardia de red** lo trata como a un programa más, y ahora pregunta con el nombre del sitio. Los programas de Linux
  solo ven los documentos y los demás discos, no los ajustes del sistema.
- **Varios programas pueden sonar a la vez**: el núcleo mezcla el sonido de los programas de Linux.
- **Zona horaria** en Configuración → Fecha y hora (la usa Firefox).
- La ventana de permiso de la Guardia ya no puede quedar tapada por otra ventana.
- `DIAGNOST.TXT` se guarda también al abrir y al cerrar Firefox.
- Corregido: la **rueda del ratón** iba al revés en los ratones PS/2 (y en el Terminal, en los USB).

## 2.16 — 03/12/2026

**Sistema de 32 bits para PC antiguos** (Asus Eee PC 701, 900, 900A, 901, 1000, 1000H, 1001, 1005, 1015, y PC con
Pentium M, Celeron M o Atom N270/N280). La misma memoria USB sirve para los dos: el cargador mira el procesador y, si no
tiene modo de 64 bits, arranca `ZUNZUN/KERNEL32.BIN` e `INITRD32.BIN` (docs/EEEPC.md).
- Núcleo i686 propio (`kernel/i386`): paginación de dos niveles con páginas de 4 MB, temporizador del APIC local o, si
  no lo hay, el PIT; hasta 1,5 GB de RAM. Los programas se compilan para Pentium M (SSE2). Faltan, de momento, el
  Navegador JS, la Consola JavaScript y Néctar.
- **Instalar** y **Actualizar** copian y conservan los dos sistemas; el arranque de un disco sigue funcionando en los
  dos tipos de procesador.
- **USB 1.1 (UHCI)**: teclados, ratones, hubs, impresoras y memorias de baja y plena velocidad en los chipsets Intel
  ICH6/ICH7/NM10 y VIA (también sirve en PC de 64 bits con ICH8-ICH10, que antes no veían esos aparatos).
- **Red por cable Atheros** de los Eee PC: L1c/L2c/L2c-b (AR8131, AR8132, AR8151, AR8152), L1e (AR8121/AR8113/AR8114)
  y L2. Sin poder probarlas en QEMU: anotan su estado en el registro (DIAGNOST.TXT).
- **Pantallas pequeñas** (1024x600 y 800x480): el cargador pide el modo del ancho del panel; con gráficas Intel GMA se
  apaga el escalador del panel para que la imagen quede 1:1. Las ventanas que no caben se muestran reducidas, los
  grupos del escritorio se juntan y la pantalla de inicio se adapta.
- **Brillo** con las gráficas Intel GMA 900/950/3150 (Eee PC) y X3100/4500 (GM965, GM45).
- Corregido: los volúmenes de NTFS con saltos de más de 2 GB entre fragmentos se leían mal en 32 bits.

## 2.15 — 01/12/2026

Escritorio remoto, más fácil de poner en marcha:
- La ventana muestra la **dirección local** de este equipo debajo de su número, y la lista «En la red local» la de
  cada equipo encontrado: se puede conectar escribiendo la dirección, sin depender de la búsqueda.
- **Mensajes claros** al fallar: si nadie contesta con ese número en la red local (qué comprobar: la casilla, el número,
  el cortafuegos con `sudo ufw allow 7143`), si contesta pero tiene el puerto cerrado, si el relé no contesta, no se
  encuentra, no acepta la clave o el equipo no espera en él, si es el número de este mismo equipo, o si una dirección
  pública no responde (reenvío del puerto 7143 y que desde dentro de la casa hay que usar la local).
- **Ventana del relé** (botón «Relé…»): explica qué es (un punto de encuentro que tiene que estar en marcha en una
  máquina a la que lleguen los dos equipos; no es la IP del otro equipo ni la del router), con **Probar** (dice si
  contesta y con qué IP pública ve a este equipo), Guardar y Quitar el relé; avisa si se escribe un número de equipo.
  La ventana principal dice además por qué el relé no funciona (no contesta, no se encuentra, clave).
- Debian: el relé viene en el paquete como **`zzremoto-rele`**, con el servicio de systemd `zzremoto-rele`
  (`sudo systemctl enable --now zzremoto-rele`); la dirección que se muestra es la de la tarjeta por la que sale a la
  red (no la de Docker u otras virtuales).

## 2.14 — 01/12/2026

- **Escritorio remoto** (menú Internet; `docs/REMOTO.md`): ver y controlar otro equipo, **ZunzúnOS o Linux** (Debian con
  escritorio X11), por la red local o por Internet:
  - número de 9 cifras (huella de la clave del equipo) y **contraseña de un solo uso** que cambia tras cada sesión, o
    contraseña fija, o **Pedir permiso** (Aceptar/Rechazar en el otro equipo); el equipo controlado muestra siempre
    «Controlado por …» con **Desconectar**;
  - pantalla por mosaicos (liso, paleta, color sin pérdida o JPEG con repaso sin pérdida), en ventana ajustada o a
    **pantalla completa**; puntero propio; calidad máxima, equilibrada o rápida;
  - **todo el teclado** (también Mayús, Ctrl, Alt, Windows y los atajos) y el ratón;
  - **portapapeles en los dos sentidos**: texto, imágenes y **archivos y carpetas** (Archivos de ZunzúnOS y los
    gestores de archivos de Linux); **sonido** del otro equipo (MP3 de 128 kbps); **Enviar archivos…** a
    Documentos/Recibidos;
  - cifrado de extremo a extremo con **Noise XX** (X25519, AES-256-GCM, SHA-256); la contraseña nunca viaja (PBKDF2 +
    HMAC ligado a la sesión); bloqueo tras 5 fallos; aviso si la clave de un equipo conocido cambia;
  - en la red local los equipos se encuentran solos (UDP 7143); por Internet, dirección directa (TCP 7143) o el **relé**
    de Red local (`tools/zred-rele.py`), que no ve nada de lo que pasa.
- **Versión para Debian**: `zzremoto` es el mismo programa compilado con la capa `linux/zlinux.c` (Xlib, XShm, XTest,
  XFixes y PulseAudio); paquete `.deb` con `linux/paquete.sh` (amd64 y arm64), entrada en el menú de aplicaciones y
  arranque automático del servicio.
- Núcleo: llamada 122 `z_remote` (puntero, inyectar teclas y ratón, copia de lo que suena, contador de cambios del
  portapapeles); `zw_op` 6 (la ventana pinta su propio puntero) y 7 (todas las teclas tal cual a la ventana con el
  foco); la captura de pantalla ya no recompone la pantalla entera, solo la zona del puntero.
- Batería: al pasar a «máxima autonomía» se vuelve a poner en el X220 la parada de fábrica (0, que es el 100 %), que es
  la que el controlador traía (`DIAGNOST.TXT` del X220: «antes 0-0»).
- Pruebas: `tools/pruebas/remoto` (Mac), `tools/remoto_test.py` (dos ZunzúnOS en QEMU), `tools/remoto_linux_test.py`
  (dos Debian en Docker, también relé, contraseña equivocada y permiso) y `tools/remoto_cruzada_test.py` (ZunzúnOS ↔
  Debian en los dos sentidos).

## 2.13 — 01/12/2026

- **Pantalla de inicio**: desde el primer momento, el idioma (**Español / English**, arriba a la izquierda) y un botón
  **Apagar** (arriba a la derecha); en la pantalla de 3,5" de la Raspberry Pi van abajo. Con el teclado, Tab recorre
  Administrador, Invitado, idioma y Apagar. El idioma elegido ahí es el del sistema.
- **Tres PIN incorrectos seguidos apagan el equipo** (no lo bloquean), al entrar y al desbloquear. Tras el primer fallo
  avisa «Quedan 2 intentos» y tras el segundo «Al siguiente fallo se apaga». Desde el tercero el núcleo ya no admite más
  intentos (llamada 109 → `SESS_APAGAR`); para probar otro PIN hay que volver a arrancar. Al cambiar el PIN con la sesión
  abierta se mantiene la espera de antes (operación 6).
- **Proteger la batería** (Configuración → Batería; activado de serie):
  - carga hasta el **80 %** y, con el cargador enchufado, no pasa de ahí (vuelve a cargar por debajo del 75 %);
  - sin cargador se usa hasta el **20 %**: aviso «Batería al 20 %» con cuenta atrás de 60 s, «Guardar y apagar ahora» o
    «Seguir sin proteger la batería». Después se pide a cada programa que se cierre (`EV_CLOSE` con `CLOSE_APAGAR`):
    Editor, Hoja y Presentar preguntan «¿Guardar los cambios?» y Escritor guarda solo; cuando no queda ninguno (o tras
    2 minutos) se apaga. Con la pantalla bloqueada guardan sin preguntar (`CLOSE_APAGAR_YA`; si el documento no tenía
    nombre, «Guardado al apagar» en Documentos). En la pantalla de inicio se apaga al acabar la cuenta atrás;
  - al enchufar el cargador se cancela; con el cargador enchufado nunca se apaga por la batería;
  - **máxima autonomía** (protección desactivada): carga al 100 % y se usa hasta el final; al 1 % pide guardar y apaga
    (cuenta atrás de 30 s). Se cambia en cualquier momento.
  - El límite de carga lo aplica el **controlador del ThinkPad X220** (EC: bit 2 del registro 0x03 elige el umbral de
    inicio o el de parada, el registro 0x24 lleva el porcentaje con el bit 7; documentado por coreboot), así que se
    respeta también con el equipo apagado. Solo se toca en el X220, reconocido por el DSDT (`LENOVO TP-8D`) o por la
    SMBIOS (`ThinkPad X220`), y se comprueba leyendo los umbrales de vuelta. En otros equipos Configuración dice que no
    se puede limitar la carga; el apagado al 20 % funciona igual.
- Núcleo: llamada 121 `z_bat_ctl` (estado y umbrales, fijarlos —solo el escritorio—, batería simulada y modelo); lectura
  de la SMBIOS; `DIAGNOST.TXT` incluye `bateria: modelo ...` y `bateria: limite de carga 75-80 % (...) comprobado`.
- Pruebas: `tools/bateria_test.py` (batería simulada con `/sys/ZUNZUN/BATERIA-SIMULADA.TXT`, cuatro arranques: guardar y
  apagar con el Editor, cargador y cambio de modo, seguir sin proteger, pantalla de inicio), `tools/sesion_test.py` con
  los tres PIN y el idioma y el apagado en la pantalla de inicio, y `tools/pruebas/bateria` con los umbrales del EC y la
  detección del modelo.

## 2.12 — 29/11/2026

- **iPhone: con la 2.11 ya empareja, abre la sesión (TLS 1.2) y recibe dirección por DHCP, pero no pasaba nada más.**
  - `iphone` ya no se cierra al tener dirección: sigue vivo mientras el iPhone esté enchufado y vacía su canal usbmux,
    como hace usbmuxd en Linux (si nadie lo lee, el iPhone puede quedarse atascado). Al desenchufarlo lo anota.
  - Al recibir la dirección por DHCP se pregunta enseguida por la MAC de la puerta de enlace: el iPhone nunca pregunta
    por la nuestra. Y una consulta DNS que no puede salir porque aún falta esa MAC espera la respuesta del ARP en vez
    de gastar los tres intentos en el mismo instante.
  - `DIAGNOST.TXT`: durante los 3 primeros minutos con dirección, una línea `red:` cada 10 s con lo recibido y enviado
    y si la puerta contesta; `red: DNS sin respuesta (...)`; `usb-red: el iPhone ha dejado de aceptar datos` /
    `vuelve a aceptar datos`. La dirección de la línea `COMPARTE INTERNET` sale en el orden correcto.
  - Escritorio: si se desenchufa y se vuelve a enchufar el iPhone muy deprisa, `iphone` se lanza igualmente.
  - **Probado en el X220: hay Internet por el cable del iPhone**, el navegador abre páginas HTTPS y la Radio suena.
    Pendiente: si la pantalla del iPhone se bloquea, deja de aceptar datos hasta desenchufarlo y enchufarlo.

## 2.11 — 29/11/2026

- **iPhone: la sesión no se abría tras pulsar «Confiar».** `z_time` da {segundo, minuto, hora, día, mes, año} y el
  programa `iphone` lo leía al revés, así que los certificados del emparejamiento salían con fechas imposibles
  (`00242417291126Z`). El iPhone los guardaba al emparejar, pero luego no podía montar con ellos el TLS de la sesión y
  cortaba la conexión («respuesta no válida del servidor 55/00»); sin sesión, iOS no deja pasar datos por el cable
  (`rx=0 tx=0`). En el Mac no se veía porque la prueba toma la fecha del Mac.
  - Los registros guardados con esas fechas se borran y se empareja de nuevo (el iPhone vuelve a pedir «Confiar»).
  - Los certificados con fechas imposibles ya no se crean (`zx509_make` los rechaza; prueba en `t_cert`).
  - `DIAGNOST.TXT` dice más: el error del usbmux junto al del TLS, «el servidor no contesta al saludo o cierra la
    conexión» en vez de `55/00`, y `usb-red: el iPhone no acepta datos ... (error N)` / `el iPhone ya acepta datos`.

## 2.10 — 29/11/2026

- **Néctar** (`docs/NECTAR.md`): ejecuta programas de Windows (`.exe` de 32 y 64 bits, de consola y de ventanas), al
  estilo de Wine y con código propio: cargador PE, puente entre los modos de 32 y 64 bits del procesador y versiones
  propias de kernel32, msvcrt/ucrt, user32 y gdi32 (ventanas, menús, diálogos de los recursos, controles estándar,
  dibujo GDI, consola con colores, archivos, hilos). Está en Inicio → Sistema → Néctar; los `.exe` se abren con
  doble clic en Archivos.
- Núcleo: cabecera de programa `ZUNAPP02` con dirección de carga; llamadas 118 `z_vmem` (memoria en una dirección
  concreta), 119 (bases de `fs` y `gs` de cada hilo) y 120 (terminar un hilo); segmento de código de 32 bits.
- Escritorio: un acceso directo a un programa (`ZACCESO1` + `/rd/bin/programa`) lo abre y se dibuja con su icono.
- Terminal: un programa con varios argumentos recibe el resto de la línea.
- Pruebas: `tools/nectar_test.py` (8 programas de Windows propios, 66 comprobaciones en QEMU).
- Se grabó en la memoria junto con lo de la 2.9 (emparejamiento del iPhone).

## 2.9 — 28/11/2026

- **iPhone: emparejamiento propio** (`docs/IPHONE.md`). iOS solo comparte Internet por el cable con un ordenador en el
  que se ha pulsado «Confiar». Al enchufar el iPhone, el escritorio lanza `iphone`, que lo empareja la primera vez
  (ventana con «Desbloquea el iPhone» y «pulsa Confiar») y en las siguientes abre la sesión con el registro guardado
  en `/sys/ZUNZUN/IPHONE`. Cada paso queda en `DIAGNOST.TXT` (líneas `iphone:`).
  - usbmux (`user/lib/zusbmux.c`): saludo de versión 2, `SETUP` y TCP reducido hasta el lockdownd (puerto 62078).
  - lockdownd (`user/lib/ziphone.c`): `Pair` con certificados propios y `StartSession` con TLS y certificado del equipo.
  - Probado desde el Mac contra un iPhone SE de 2.ª generación con iOS 27.2.1: empareja y abre la sesión (TLS 1.2).
    Falta comprobar en el X220 que, emparejado, el iPhone pasa datos.
- Criptografía: generar claves RSA (Miller-Rabin) y firmar con PKCS#1 v1.5 y PSS; certificados X.509 y claves PEM
  (`user/lib/zcert.c`); listas de propiedades de Apple en XML (`user/lib/zplist.c`).
- TLS: presenta certificado de cliente cuando el programa lo da (TLS 1.3 con RSA-PSS y TLS 1.2 con PKCS#1); sin nombre
  de servidor no envía SNI.
- Núcleo: canales usbmux del iPhone en EHCI y xHCI (aún no en la Raspberry Pi) y llamada 117 `z_imux`.
- Pruebas: `tools/pruebas/iphone/correr.sh` (RSA, plist, certificados y TLS contra OpenSSL y Python; con un iPhone
  emparejado en el Mac, usbmux propio de ida y vuelta hasta el iPhone de verdad).

## 2.8 — 28/11/2026

- **Red local por Internet** (`docs/RED.md`): los equipos de una misma red se conectan también entre casas
  distintas, con las mismas carpetas, impresoras y mensajes. Pestaña **Internet** en Red local:
  - el servicio abre el puerto TCP 7141 en el router con PCP, UPnP IGD (SSDP y SOAP) o NAT-PMP y lo renueva;
    detecta CGNAT y doble NAT; direcciones a mano con IP o nombre DNS (`*:7141` = la IP pública del momento);
    IP pública por el router, el relé o un servidor STUN opcional;
  - cada equipo anuncia sus direcciones con número de secuencia y los equipos se pasan las de los demás: un
    equipo que cambia de IP se reencuentra; comprobación cada minuto (punto verde «en línea por Internet»);
  - **invitación por Internet** con un código `ZRED1-…@dirección` (secreto de 80 bits, un solo uso, 2 días) y el
    mismo código de 6 cifras en las dos pantallas;
  - **relé** opcional `tools/zred-rele.py` (Python 3) para CGNAT y móviles: solo pasa bytes cifrados de extremo a
    extremo y no sabe de qué red es nadie;
  - seguridad: por Internet solo se atiende lo autenticado (saludo `HOLA2` sin datos en claro e invitaciones con
    código), bloqueo de direcciones que fallan, límite de saludos, plazo de 8 s por saludo; el acceso por Internet
    se activa y desactiva en cada equipo.
- **Adjuntos en los mensajes** (red local e Internet): hasta 10 archivos de 64 MB, por partes con SHA-256, barra
  de progreso, reanudación tras un corte y cola de mensajes pendientes que el servicio reintenta. Se guardan en
  Documentos/Red/Adjuntos y se abren con su programa desde la conversación.
- Núcleo: multidifusión IPv4 de salida (SSDP), dirección del otro extremo de una conexión TCP (`z_peer`), como
  mucho 16 conexiones a medio abrir por puerto y se liberan las que no terminan.
- Pruebas: `tools/red_internet_test.py` (tres casas con routers falsos UPnP, NAT-PMP y CGNAT, y el relé) y
  `tools/imgfs.py` para que las pruebas que miran dentro de la imagen funcionen también en Linux (mtools).
- **Alquimia** (`docs/ALQUIMIA.md`), familia Sistema: las web apps PRESSA / PRESSA PRO y ALQUIMIA en un solo
  programa nativo, con tres pestañas:
  - **Comprimir**: ZIP, TAR.GZ, TAR y GZ con deflate propio por flujo (Rápida, Normal, Máxima); contraseña opcional
    WinZip AES-256 (AE-2) en ZIP; manómetro del espacio ahorrado;
  - **Extraer**: ZIP (AES AE-1/AE-2, ZipCrypto, ZIP64, nombres UTF-8 o CP437), TAR (GNU y pax), TAR.GZ y GZ, con
    comprobación de CRC y HMAC, selección de lo que se extrae y rutas peligrosas contenidas en el destino;
  - **Convertir**: imágenes, sonido, vídeo AVI, documentos, tablas y comprimidos entre sí, y cualquier archivo a
    Base64, HEX, data URI o SHA-256.
  - Archivos: botón derecho → **Comprimir o convertir...**; doble clic en un `.zip/.tar/.gz/.tgz` lo abre en Alquimia.
  - Biblioteca: `z_pick_dir` (el selector sirve también para carpetas) y `zc_aes_key`/`zc_aes_enc`.
  - Pruebas en el Mac o Linux sin arrancar el sistema: `tools/alquimia_test.sh` (219 comprobaciones contra unzip,
    tar, gzip, Python, PIL, ffmpeg, pdftotext… y capturas de la interfaz).
- Raspberry Pi: `make pi` vuelve a compilar (`redlocal.c` usaba `long long`, que en ARM no se puede escribir).

## 2.7 — 26/11/2026

- ZunzúnOS arranca en la **Raspberry Pi 2 Model B** (BCM2836, ARMv7 de 32 bits) con la pantalla táctil de 3,5"
  de 480x320 del conector GPIO. Guía: `docs/RASPBERRY.md`.
  - Kernel ARM propio en `kernel/pi`: arranque desde el firmware (`kernel7.img`), MMU con tablas de dos niveles,
    excepciones, temporizador genérico, UART, buzón del firmware, tarjeta SD (EMMC) y apagado/reinicio. El resto
    del kernel (gestor de ventanas, VFS, FAT, planificador, llamadas al sistema...) es el mismo que en x86_64.
  - Pantalla ILI9486 por SPI (se envían solo las zonas que cambian) y táctil XPT2046 con calibración de tres
    puntos, que se guarda en `ZUNZUN/TACTIL.TXT`. Un toque es un clic.
  - Teclado en pantalla con la distribución española o inglesa: se abre con el botón del teclado de la barra y
    sirve en todas las ventanas.
  - Pantalla pequeña: la pantalla de inicio, el PIN y el menú Inicio caben en 480x320; las ventanas que no caben
    se muestran reducidas. Los grupos del escritorio van uno por línea, con iconos pequeños en filas. El
    Navegador ocupa toda la pantalla y pone su barra en dos filas: botones y menú «Más» (marcadores, historial,
    imprimir) arriba y la dirección debajo; al tocar la dirección sale el teclado en pantalla.
  - USB con un controlador propio para el DWC2 de la Pi: teclado, ratón, memorias, impresoras, hubs y la red de
    la placa (LAN9514), que recibe dirección por DHCP. Probado en la Pi 2 de verdad: red, teclado y ratón USB.
  - El LED verde late mientras todo va bien y parpadea rápido si hay un error fatal; el registro del arranque se
    guarda en `ARRANQUE.TXT` de la tarjeta. `tools/grabar-sd.sh` graba la tarjeta desde el Mac.
  - Todas las aplicaciones menos el Navegador JS y la Consola JS (el motor Colibrí aún no tiene su parte ARM).
    Sin sonido todavía.
  - `make pi` hace `build/pi/kernel7.img`; `make pi-sd` la tarjeta SD. Prueba en QEMU: `tools/pi_test.py`.
- El código de los programas usa sufijos `LL`/`ULL` en las constantes de 64 bits (igual en x86_64).

## 2.6 — 26/11/2026

- Clonar: copia exacta de una unidad entera en otra, sector a sector, para cambiar el disco duro o el SSD de un equipo
  o duplicar una memoria USB. Sirve para cualquier sistema (ZunzúnOS, Windows, Linux) y la copia arranca igual que
  el original.
  - Destino mayor: se copia todo y el espacio de más queda libre al final. Destino menor: solo si todas las
    particiones caben.
  - GPT: la cabecera, su copia de seguridad (que va al final del disco) y el MBR protector se ajustan al tamaño del
    destino.
  - Sectores ilegibles: se reintentan uno a uno y quedan a cero; se avisa de cuántos y dónde.
  - Se puede clonar el sistema en uso: mientras se copia, el origen queda en solo lectura.
  - Comprobación final opcional: se vuelve a leer el destino y se compara con lo escrito.
  - Con Clonar abierto, el equipo no se apaga solo por inactividad.

## 2.5 — 25/11/2026

- Correo: ya se puede enviar con Gmail. Su servidor de envío pide un certificado de cliente opcional y el TLS propio
  se paraba ahí; ahora contesta sin certificado y sigue (TLS 1.3 y 1.2).

## 2.4 — 25/11/2026

- Radio: emisoras de todo el mundo (catálogo abierto Radio Browser): populares, mi país, países, géneros, búsqueda
  y favoritas. Emisiones MP3 por HTTP y HTTPS con el título de lo que suena (metadatos ICY) y redirecciones.
- Traducciones con rutas de Windows (barra invertida) arregladas en inglés.

## 2.3 — 25/11/2026

- Nube: archivos de pCloud (entrar con correo y contraseña; en la memoria solo queda la llave de la sesión).
  Navegar, abrir, guardar en Documentos, subir, nueva carpeta, cambiar nombre y borrar.
- El lector JSON acepta valores ausentes sin fallar.

## 2.2 — 24/11/2026

- Mensajes de la Red local como conversaciones: el primer mensaje decide el grupo (uno o varios equipos) y las
  respuestas van a todo el grupo; diálogo con burbujas y aviso de mensajes sin leer.
- Escritorio con categorías plegables.
- Correo: guardar borradores y carpetas de borradores y enviados.
- Navegador JS: ya no se cierra al pasar de una página con JavaScript a otra. Botón Historial en los navegadores y
  borrar las visitas elegidas.
- Forense: rastreador de desastres de sistemas (Windows, NTFS y registro) con Labs de IA (protocolo zz-forense/1).
- Clics en el texto: 1 clic pone el cursor, 2 eligen la palabra, 3 todo.
- Colibrí, motor JavaScript propio; decodificador MP3 propio; adjuntos en Correo.
- Red local: impresoras compartidas, guardia de red, identidad por equipo, añadir equipos de otra red.
- LUMEN (chat con IA), copiar y pegar entre ventanas, cookies, Sitios y 80 funciones en la Hoja.

## 2.1 — 19/11/2026

- Primera versión grabada en el ThinkPad X220: kernel de 64 bits, escritorio, red, sonido y programas propios.
