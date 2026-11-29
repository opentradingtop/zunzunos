# Néctar — programas de Windows en ZunzúnOS

Néctar ejecuta programas de Windows (`.exe`) dentro de ZunzúnOS, con la misma idea que Wine en Linux:
no emula un PC entero. Carga el programa en memoria, le da nuestras propias versiones de las bibliotecas
de Windows (`kernel32`, `msvcrt`, `user32`, `gdi32`…) y lo deja correr directamente en el procesador.

Todo es código propio, igual que el resto del sistema: el cargador PE, el puente entre los modos de 32 y
64 bits del procesador y cada función de Windows. No se copia nada de Wine ni de Microsoft.

**Autor:** [tonyfluxa.top](https://tonyfluxa.top)

---

## Cómo se usa

- **Archivos:** abre un `.exe` con doble clic (los `.exe` se asocian a Néctar).
- **Inicio → Sistema → Néctar:** pregunta qué programa abrir.
- **Terminal:** `nectar /sys/DOCS/juego/juego.exe argumentos`

Los programas de consola abren una ventana de consola de 80 × 25 con colores. Al terminar, la consola
espera una tecla para que se pueda leer el resultado. La rueda del ratón muestra las líneas anteriores.

Con `nectar --prueba RUTA.exe` Néctar escribe en el registro del sistema (`dmesg`) todo lo que hace:
módulos cargados, ventanas creadas, cada línea de la consola… Sirve para las pruebas y para averiguar
por qué no funciona un programa.

## Qué programas funcionan

Néctar está pensado para **programas sencillos**: utilidades de consola, programas con ventanas,
menús y cuadros de diálogo clásicos, y juegos 2D que dibujan con GDI.

| Funciona | Todavía no |
|---|---|
| `.exe` de 32 bits (x86) y de 64 bits (x86-64) | Programas de 16 bits (Windows 3.x) y de MS-DOS |
| Consola: `printf`, `scanf`, colores, `_getch`, `ReadConsoleInput` | Excepciones de C++ y SEH (`throw`, `__try`) |
| msvcrt (MinGW) y ucrt (Visual C++ 2015 en adelante) | Programas de .NET |
| Archivos, carpetas, INI, hora, hilos, secciones críticas, TLS | DirectX, OpenGL, sonido |
| Ventanas, mensajes, ratón, teclado, temporizadores | ListView, TreeView y barras de herramientas (salen vacías) |
| GDI: líneas, rectángulos, elipses, polígonos, texto, `BitBlt`, DIB | Barras de desplazamiento (se guardan los valores pero no se dibujan) |
| Botones, casillas, texto, edición, listas, combos, progreso, estado | Registro de Windows (se finge vacío) |
| Menús y aceleradores, diálogos desde los recursos del `.exe` | Otros programas lanzados con `CreateProcess` |
| `MessageBox`, abrir y guardar archivos con el selector de ZunzúnOS | Fuentes TrueType (se usa la del sistema, escalada) |
| DLL que acompañan al programa (se cargan desde su carpeta) | `msvcp*.dll` (biblioteca de C++) |

Cuando un programa llama a una función que Néctar todavía no tiene, Néctar lo dice con el nombre exacto
(`KERNEL32!Función`) y cierra el programa sin dañar nada. Esa lista de faltas es la hoja de ruta.

## Unidades

| Unidad | En ZunzúnOS | Para qué |
|---|---|---|
| `C:` | `/sys/NECTAR/C` | `C:\windows`, `C:\windows\temp`, `C:\users\zunzun`… (se crean solas) |
| `Z:` | `/` (la raíz) | El programa ve su propia carpeta como `Z:\sys\DOCS\…` |

El directorio actual al empezar es la carpeta del `.exe`. Los archivos INI sin ruta van a `C:\windows`,
como en Windows. Las DLL se buscan junto al programa, en el directorio actual y en `C:\windows\system32`.

## Cómo funciona

```
 programa.exe ──llama──▶ tabla de importaciones ──▶ nuestras funciones (ms_abi)
                              (32 bits: un puente de 12 bytes por función)
```

- **Néctar vive en 0x7C000000.** Es la primera aplicación con cabecera `ZUNAPP02`, que lleva su propia
  dirección de carga. Así queda libre la memoria baja, donde los `.exe` quieren estar (casi siempre en
  `0x400000`, la misma dirección que el resto de programas de ZunzúnOS).
- **64 bits:** las funciones propias usan la convención de llamada de Windows (`__attribute__((ms_abi))`)
  y el programa las llama directamente. `gs` apunta a un TEB de Windows.
- **32 bits:** el programa corre en el modo de compatibilidad del procesador (selector de código `0x1B`).
  Cada función importada es un puente de 12 bytes: `mov eax, índice; ljmp 0x2B:nx_entry32`, que pasa a
  64 bits, lee los argumentos de la pila de 32 bits y vuelve con `lretq` quitando los argumentos
  (stdcall) o dejándolos (cdecl). Las llamadas al revés (procedimientos de ventana, `qsort`, hilos)
  usan `nx_cb32`. `fs` apunta al TEB de 32 bits, como en Windows. Los resultados `double` vuelven en
  `st(0)`, y `setjmp`/`longjmp` y las funciones `_CIsin`, `_ftol`… son rutinas de 32 bits que no cambian
  de modo.
- **Memoria:** todo lo que ve el programa está por debajo de `0x7C000000` para que también sirva a los de
  32 bits: el `.exe`, sus pilas, `VirtualAlloc` y el montón de Windows (`HeapAlloc`, `malloc`).

### Lo que se añadió al kernel

| Cambio | Para qué |
|---|---|
| Cabecera `ZUNAPP02` con dirección de carga (`kernel/sched.c`) | Néctar en `0x7C000000` |
| Llamada 118 `z_vmem`: reservar, liberar y descartar zonas en una dirección concreta; páginas a cero bajo demanda | `VirtualAlloc`, la imagen del `.exe` |
| Llamada 119: bases de `fs` y `gs` propias de cada hilo (se guardan y se ponen en cada cambio de tarea) | El TEB de Windows |
| Llamada 120: terminar solo el hilo actual | `ExitThread` |
| Segmento de código de usuario de 32 bits en la GDT (`0x1B`) | Programas de 32 bits |

Los programas normales de ZunzúnOS no notan nada: sin la llamada 119 no se tocan `fs` ni `gs`, y las
zonas de `z_vmem` solo existen si alguien las pide.

## Código

| Archivo | Qué hay |
|---|---|
| `user/apps/nectar.c` | Arranque: argumentos, unidad C:, línea de órdenes, hilo principal |
| `user/apps/nectar/puente.S` | Cabecera ZUNAPP02, puente 32 ↔ 64 bits, `setjmp`, funciones x87 |
| `user/apps/nectar/pe.c` | Cargador PE: secciones, reubicaciones, importaciones, exportaciones, TLS, recursos |
| `user/apps/nectar/mem.c` | Zonas de memoria, montón, códigos de página (1252, 850, 437), rutas |
| `user/apps/nectar/k32.c`, `k32b.c` | kernel32: proceso, hilos, memoria, archivos, consola, sincronización, hora, textos, INI |
| `user/apps/nectar/fmt.c` | `printf`/`scanf`/`strtod` al estilo de Microsoft (para 32 y 64 bits) |
| `user/apps/nectar/crt.c`, `crt2.c` | msvcrt y ucrt |
| `user/apps/nectar/consola.c` | La ventana de la consola |
| `user/apps/nectar/gdi.c` | gdi32 |
| `user/apps/nectar/u32.c`, `u32w.c`, `u32c.c` | user32: ventanas, mensajes, controles, menús, diálogos |
| `user/apps/nectar/varios.c` | shell32, comdlg32, comctl32, winmm, ole32, version… |
| `user/apps/nectar/tabla.c` | Qué funciones tiene cada DLL y cuántos argumentos de 32 bits recibe cada una |

**Añadir una función:** se escribe como `static TIPO WINAPI k_Nombre(...)` (o `u_`, `gd_`, `c_`…) y se
añade a su tabla en `tabla.c` con el número de casillas de 4 bytes que ocupan sus argumentos en 32 bits
(un `double` o un `__int64` ocupan dos). Si en 32 bits los argumentos no encajan (un `double`, un
`LARGE_INTEGER` por valor, argumentos variables), se añade también una versión `w_Nombre(u32 *a)` que los
lee de la pila. Las funciones de la biblioteca de C son `cdecl` (`F_CDECL`); las demás, `stdcall`.

## Pruebas

```
tools/nectar_test.py CARPETA [consola|ventanas|todo]
```

Compila en el Mac, con clang y lld-link y sin nada de Microsoft, ocho programas de Windows de prueba
(`tools/pruebas/nectar/`): consola con msvcrt y con ucrt en 32 y 64 bits, uno de 32 bits sin
reubicaciones en `0x400000`, uno de 64 bits que hay que reubicar y uno de ventanas en 32 y 64 bits con
menú y diálogo en sus recursos. Arranca ZunzúnOS en QEMU, los abre desde el Terminal, escribe, hace
clic en botones y menús, y comprueba las 66 líneas `OK` que escriben los programas. Forma parte de
`tools/regresion.sh`.
