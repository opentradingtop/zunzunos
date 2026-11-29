# Versiones de ZunzúnOS

La cifra está en `user/lib/version.h` y sube con cada actualización que se graba en la memoria USB o se publica.
Se ve en Acerca de y en la primera línea del registro de arranque (y por tanto en `DIAGNOST.TXT`).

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
