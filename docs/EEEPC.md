# ZunzúnOS en PC de 32 bits (Asus Eee PC)

La memoria USB de ZunzúnOS lleva dos sistemas: el de 64 bits (`ZUNZUN/KERNEL.BIN` e `INITRD.BIN`) y el de 32 bits
(`ZUNZUN/KERNEL32.BIN` e `INITRD32.BIN`). El cargador BIOS pregunta al procesador si tiene modo de 64 bits y elige solo.
No hay que hacer nada distinto: se graba igual y se arranca igual (en el Eee PC, tecla **Esc** al encender).

## Equipos

| Modelos | Procesador | Pantalla | Red por cable | Sistema |
|---|---|---|---|---|
| 701, 900 | Celeron M 353 | 800x480, 1024x600 | Atheros L2 | 32 bits |
| 900A, 901, 1000, 1000H | Atom N270 | 1024x600 | Atheros L1e (AR8121/AR8113/AR8114) | 32 bits |
| 1001, 1005HA, 1008 | Atom N270/N280 | 1024x600 | Atheros AR8132 (L2c) | 32 bits |
| 1001P, 1005PE, 1015PE | Atom N450/N455 | 1024x600 | Atheros AR8152 (L2c-b) | 64 bits |

Los Atom N450 y posteriores tienen modo de 64 bits: arrancan el sistema de 64 bits, con los mismos controladores.

## Qué funciona

- Teclado, panel táctil (PS/2), disco interno (IDE/SATA), USB 2.0 (EHCI) y **USB 1.1 (UHCI)**: ratones y teclados USB,
  impresoras, memorias y hubs.
- Sonido (HD Audio) y brillo de la pantalla (gráficas Intel GMA 900/950/3150).
- **Pantalla**: el cargador pide el modo VESA del tamaño del panel. Si la BIOS de vídeo no lo tiene (paneles de
  1024x600 y 800x480), elige uno del mismo ancho y más alto; el núcleo apaga el escalador del panel para que la imagen
  quede 1:1 y usa solo las líneas que se ven. Las ventanas que no caben se muestran reducidas.
- **Red por cable** Atheros: controladores nuevos que todavía no se han probado en el equipo real. Escriben su estado
  en el registro del sistema; si no conecta, el archivo `DIAGNOST.TXT` de la memoria dice por qué.
- Todos los programas menos el Navegador JS, la Consola JavaScript, Néctar (programas de Windows) y Polen (Firefox),
  que de momento solo están en el sistema de 64 bits.

## Límites

- Hasta 1,5 GB de RAM (con 2 GB, el resto no se usa).
- Solo arranque BIOS (los Eee PC no tienen UEFI).
- Sin WiFi.

## Probarlo en QEMU

```bash
make i386-img
```

```bash
make i386-run
```

`i386-run` usa `-cpu n270` (un Atom sin modo de 64 bits). Para ver la pantalla de 1024x600 de un Eee PC, la tarjeta de
vídeo puede anunciar ese panel: `-device VGA,xres=1024,yres=600`. La prueba completa del sistema de 32 bits (instalar,
arrancar el disco en 32 y 64 bits y actualizarlo) es `python3 -I tools/i386_test.py CARPETA`.
