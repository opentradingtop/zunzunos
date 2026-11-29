# El iPhone en ZunzúnOS

ZunzúnOS usa el iPhone para conectarse a Internet por el cable USB (el «Punto de acceso personal» de iOS). iOS solo
comparte la conexión con un ordenador emparejado, el del aviso «¿Confiar en este ordenador?». ZunzúnOS hace ese
emparejamiento de Apple con código propio: claves RSA, certificados, el protocolo usbmux y el TLS con certificado de
cliente.

## Cómo se usa

1. Enchufa el iPhone y desbloquéalo.
2. La primera vez, ZunzúnOS abre una ventana y el iPhone pregunta «¿Confiar en este ordenador?». Pulsa «Confiar» y
   escribe tu código.
3. Activa «Punto de acceso personal» en los Ajustes del iPhone.

Las siguientes veces no aparece nada: ZunzúnOS usa el registro guardado. Si el iPhone olvida el equipo (por ejemplo,
tras restablecer la privacidad), se vuelve a emparejar solo.

## Las piezas

| Archivo | Qué hace |
|---|---|
| `kernel/ehci.c`, `kernel/xhci.c` | En la configuración del iPhone, además de la red (`FF/FD/01`), abren los dos canales de la interfaz usbmux (`FF/FE/02`). |
| `kernel/imux.c` | Llamada 117, `z_imux`: número de conexión del iPhone enchufado, escribir un paquete (con paquete vacío de cierre si hace falta) y leer con plazo. |
| `user/lib/zusbmux.c` | El protocolo usbmux: saludo de versión 2, `SETUP` y un TCP reducido hasta el puerto 62078. |
| `user/lib/ziphone.c` | El lockdownd: peticiones, registro de emparejamiento, `Pair` y `StartSession` con TLS. |
| `user/lib/zcert.c` | Base64, PEM, claves RSA en PKCS#1 y certificados X.509. |
| `user/lib/zplist.c` | Listas de propiedades de Apple en XML. |
| `user/lib/zcrypto.c` | Generar claves RSA (Miller-Rabin) y firmar con PKCS#1 v1.5 y PSS. |
| `user/lib/ztls.c` | Si el programa da certificado y clave, los presenta cuando el servidor los pide (TLS 1.3 y 1.2). |
| `user/apps/iphone.c` | El ayudante que lanza el escritorio al ver el usbmux: empareja, abre la sesión y anota cada paso. |

## El protocolo

- **usbmux.** Cada paquete lleva protocolo y longitud y, desde la versión 2, `0xFEEDFACE` y dos números de secuencia,
  todo en big endian. El ordenador pide la versión 2 (con la cabecera corta de 8 bytes) y envía `SETUP` con el byte
  `07`. Encima va un TCP sin retransmisiones (el USB no pierde datos), con ventana de 128 KB.
- **lockdownd** (puerto 62078). Cada mensaje son 4 bytes de longitud y un plist XML. Sin emparejar responde a
  `QueryType` y a valores como `ProductVersion`, `UniqueDeviceID` o `DevicePublicKey`.
- **Emparejar.** ZunzúnOS crea una raíz y una clave del equipo (RSA de 2048 bits), firma con la raíz el certificado
  del equipo y uno para la clave pública del iPhone, y envía `Pair` con los tres certificados, `HostID` y
  `SystemBUID`. Mientras el aviso está en pantalla, el iPhone responde `PairingDialogResponsePending`; si está
  bloqueado, `PasswordProtected`. Al aceptar devuelve `EscrowBag`.
- **Sesión.** `StartSession` con `HostID`: el iPhone pide TLS (`EnableSessionSSL`) y ZunzúnOS se identifica con el
  certificado del equipo. iOS 27 elige TLS 1.2.
- Los certificados no llevan nombres, como los de Apple, y se fechan desde un año antes para que el reloj del equipo
  no los deje «aún no válidos».

## El registro de emparejamiento

Queda en `/sys/ZUNZUN/IPHONE/<UDID>.plist` y lleva las claves privadas del equipo y de la raíz. Quien tenga la memoria
USB puede presentarse ante ese iPhone como ordenador de confianza, igual que con los registros de macOS o Linux. Para
retirar la confianza en el iPhone: Ajustes → General → Transferir o restablecer el iPhone → Restablecer → Restablecer
localización y privacidad. Ningún registro ni clave entra en el repositorio.

## Qué anota en DIAGNOST.TXT

Las líneas `iphone:` dicen hasta dónde llega: `usbmux listo`, `usbmux de version 2`, `registro guardado encontrado` o
`EMPAREJADO`, `sesion abierta (TLS 1.2), iOS ...` y, si la red del iPhone consigue dirección, `COMPARTE INTERNET`.
Primero se cierra la sesión, como hace usbmuxd en Linux. Si en 25 segundos no hay dirección, se abre otra, se mantiene
mientras el iPhone siga enchufado y se anota si así llega.

## Pruebas

- `tools/pruebas/iphone/correr.sh DIR` (en el Mac): RSA y firmas, plist, certificados y TLS con certificado de cliente
  contra OpenSSL y Python. Si hay un iPhone emparejado con el Mac, también el usbmux propio: `falso_usbmux.py` hace de
  iPhone en el lado usbmux, comprueba cada número de secuencia, trocea los paquetes al azar y pasa la conexión al
  lockdownd del iPhone de verdad (por el usbmuxd de macOS), con sesión TLS completa.
- `t_emparejar DIR` empareja de verdad desde el Mac con el código de ZunzúnOS (el iPhone pide «Confiar»). `DIR` guarda
  claves privadas: fuera del repositorio.
- La parte USB (los canales de EHCI y xHCI) solo se prueba en un equipo real: QEMU de Homebrew no trae `usb-redir` y
  macOS no deja pasar el iPhone a la máquina virtual.

## Probado

- ThinkPad X220 con ZunzúnOS 2.12 e iPhone SE (2.ª generación, iOS 27.2.1): con el registro guardado abre la sesión
  sin volver a pedir «Confiar», recibe dirección por DHCP y pasa datos: el navegador abre páginas HTTPS y la Radio
  suena por Internet.

## Pendiente

- Cuando la pantalla del iPhone se bloquea con la conexión parada, iOS deja de aceptar datos por el cable
  (`usb-red: el iPhone ha dejado de aceptar datos (error -2)`) y no vuelve hasta desenchufarlo y enchufarlo. Hay que
  recuperarlo solo, por ejemplo abriendo otra vez la sesión de lockdownd.
- Raspberry Pi: el controlador DWC2 aún no abre los canales usbmux.
