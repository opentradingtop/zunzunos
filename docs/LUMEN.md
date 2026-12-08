# LUMEN — Chat IA para ZunzúnOS

Versión nativa de [LUMEN](https://tonyfluxa.top), el cliente de chat con los modelos de
[OpenRouter](https://openrouter.ai), NVIDIA, Qwen Cloud, DeepSeek y Lyceum, escrita en C para ZunzúnOS. El navegador de ZunzúnOS no ejecuta
JavaScript, así que LUMEN no es una página web: es un programa del sistema (`user/apps/lumen.c`) que
habla directamente con la API por HTTPS (TLS 1.3/1.2 con certificados verificados), usando el
cliente HTTP del propio sistema.

**Autor:** [tonyfluxa.top](https://tonyfluxa.top)

---

## Inicio rápido

1. Conecta el equipo a la red (Ethernet o anclaje USB del móvil) y comprueba que la **fecha y hora**
   son correctas (Configuración → Fecha y hora): sin ellas no se pueden verificar los certificados.
2. Crea una API key gratuita en <https://openrouter.ai/keys> (empieza por `sk-or-v1-`).
3. Abre **Inicio → Internet → LUMEN** y pulsa **Añadir API key**.
4. Pega la clave (botón **Pegar** o `Ctrl+V`) y pulsa **Guardar y comprobar**.
5. Escribe abajo y pulsa `Intro`.

La clave se guarda **solo en esta memoria** (`/sys/ZUNZUN/LUMEN.TXT`) y las peticiones van directamente
a `https://openrouter.ai/api/v1`. No hay intermediarios ni telemetría.

---

## Estado de la clave

| Estado | Significado |
|---|---|
| **Clave válida** | OpenRouter la acepta (se comprueba con `/api/v1/key` y, si ese punto falla, con una petición real de 1 token). Se muestra lo gastado y el límite. |
| **Clave no válida** | OpenRouter la rechaza (401/403). Se ve el código HTTP y el mensaje del servidor. |
| **Sin verificar** | No se pudo contactar con el servidor (red, DNS, certificado o fecha del equipo). **No** significa que la clave esté mal. |

La clave se limpia al guardarla (espacios, comillas, caracteres invisibles o un `Bearer` delante).

---

## Proveedores

En **Ajustes → Proveedor ▼** se elige con quién habla LUMEN. Cada proveedor guarda su propia clave y su modelo:

| Proveedor | Precio | DeepSeek y Qwen | Clave |
|---|---|---|---|
| **OpenRouter** | Muchos modelos gratis (con límites por minuto y por día) y de pago | DeepSeek V4.1 Flash (free), Qwen3.8 27B (free), Qwen4 35B A3B (de pago, muy barato) | <https://openrouter.ai/keys> (`sk-or-v1-...`) |
| **NVIDIA (gratis)** | Gratis con una cuenta del programa de desarrolladores, sin tarjeta; límites por minuto | DeepSeek V4.1 Flash, DeepSeek V4 Pro, Qwen 3.5 397B y 122B | <https://build.nvidia.com/settings/api-keys> (`nvapi-...`) |
| **Qwen Cloud** | De pago; las cuentas nuevas reciben una cuota gratis por modelo durante un tiempo | Qwen4-Max, Qwen3.8-Max y los demás de Alibaba | Consola de Alibaba Cloud Model Studio, región Singapur (`sk-...`) |
| **DeepSeek** | De pago por uso, muy barato (más fuera de las horas punta de China). El chat web es gratis, la API no | `deepseek-flash` (V4.1 Flash) y `deepseek-v4-pro` | <https://platform.deepseek.com/api_keys> (`sk-...`) |
| **Lyceum (UE)** | De pago por uso | DeepSeek V4.1 Flash, Qwen3.8 | <https://dashboard.lyceum.technology> (`lk_...`) |
| **Otro servidor** | El tuyo | Los que tenga (Ollama, LM Studio...) | Opcional |

- **Lyceum** funciona en servidores europeos (París y Finlandia) y, según Lyceum, no guarda los mensajes ni los usa para
  entrenar. Modelo por defecto `lyceum/router`, que elige el modelo y acepta imágenes.
- **NVIDIA** ofrece sus puntos gratis para pruebas, con servidores en EE. UU. **Qwen Cloud** (Singapur) y **DeepSeek**
  (China) son las empresas que hacen esos modelos. Para lo privado, Lyceum o un servidor propio.
- **Qwen Cloud**: activa *Free quota only* en la consola de Model Studio para que no cobre nada cuando se acabe la cuota
  gratis. Para usar la región de Fráncfort (UE), pon su dirección (`https://ESPACIO.eu-central-1.maas.aliyuncs.com/compatible-mode/v1`,
  con el identificador de tu espacio de trabajo) en **Servidor de la API**: queda como *Otro servidor*.
- Otros servicios compatibles con OpenAI (Google Gemini, Groq, Mistral...) se usan con **Otro servidor**.

## DeepSeek y Qwen en un clic

En **Modelo ▼**, el botón **DeepSeek y Qwen ▼** abre un menú con los modelos de DeepSeek y Qwen de todos los
proveedores, con «gratis» o su precio, y avisa si falta la clave de ese proveedor (al elegirlo se abre Ajustes para
añadirla). Los botones **DeepSeek** y **Qwen**, junto a **Gratis** y **Todos**, filtran la lista del proveedor activo.

## Salto automático entre modelos gratis

Los modelos gratis se saturan a menudo. Con **Salto automático: Sí** (Ajustes; viene activado), si el modelo elegido
responde 429 (saturado), 404 (ya no existe), un error del servidor (5xx), tarda demasiado o no devuelve texto, LUMEN
prueba otro gratis sin que tengas que hacer nada:

1. otro modelo gratis de la **misma familia** (DeepSeek o Qwen) en el mismo proveedor;
2. uno de la **otra familia** (si era DeepSeek, Qwen; y al revés);
3. `openrouter/free`, que elige él mismo un modelo gratis disponible;
4. el **otro proveedor gratuito** (OpenRouter o NVIDIA), si tiene su clave, empezando por la misma familia.

Como mucho 5 intentos en total (después de un tiempo agotado, solo uno más). Debajo de la respuesta queda escrito, por
ejemplo, *Salto automático: Qwen3.8 27B, en vez de DeepSeek V4.1 Flash (HTTP 429)*, y el chat sigue con el modelo que
elegiste. Si la respuesta ya había empezado a llegar no se salta: se queda lo recibido.

El salto **solo ocurre entre OpenRouter y NVIDIA**, los proveedores de modelos gratis públicos. Nunca sale de Lyceum, de un
servidor propio, de Qwen Cloud ni de DeepSeek: lo que mandas a un sitio privado o de pago no acaba en otro. Cada
proveedor recibe solo su propia clave.

## Imágenes

En **Archivos** se pueden elegir también imágenes (PNG, JPEG, GIF y BMP; hasta 4 por mensaje). Van con el próximo
mensaje, reducidas a 1280 px como mucho y en JPEG. Hace falta un modelo que acepte imágenes.

## Modelos

- **Modelo ▼** abre la lista: pestañas **Gratis** y **Todos**, búsqueda por nombre o identificador,
  precio por millón de tokens y tamaño del contexto. Se descarga de `/api/v1/models` y se guarda en
  `/sys/ZUNZUN/LUMEN-MODELOS.TXT` (se renueva cada pocas horas o con **Actualizar lista**).
- El modelo por defecto es **Free Models Router** (`openrouter/free`), que elige un modelo gratuito
  disponible. Cada respuesta muestra el modelo que contestó de verdad.
- Cada proveedor guarda su lista en `/sys/ZUNZUN/LUMEN-MODELOS-<proveedor>.TXT` (la de OpenRouter, en
  `LUMEN-MODELOS.TXT`). Si no hay conexión, se muestra una lista básica de ese proveedor.
- Sin conexión se muestra una lista básica para poder elegir igualmente.

---

## Funciones

**Chat**
- Respuestas en vivo (SSE), con **Detener** (`Esc`) y **Reintentar** (`Ctrl+R`).
- Markdown: títulos, negrita, código en línea, listas, citas, enlaces, separadores, **tablas con
  bordes** y bloques de código con **Copiar**.
- Bloque plegable de **razonamiento** (DeepSeek R1 y similares).
- Botón derecho en un mensaje: copiar, copiar el código, editar y reenviar, regenerar, borrar.
- Tokens de entrada/salida y tiempo en cada respuesta.
- Los emojis se quitan y los símbolos sin dibujo en la tipografía del sistema se sustituyen.

**Conversaciones**
- Se guardan solas en `/sys/ZUNZUN/LUMEN/` (un archivo de texto por chat), ordenadas por fecha.
- Botón derecho en la lista: renombrar, guardar como Markdown, copiar todo, borrar.
- **Exportar** (`Ctrl+S`) guarda el chat en Markdown en `/sys/DOCS` (se abre con Escritor o Editor).
- **Imprimir** (`Ctrl+P`) usa el diálogo de impresión del sistema (también "Guardar como PDF").

**Ajustes**
- Instrucciones de sistema para todos los chats y, aparte, solo para el chat abierto.
- Temperatura, máximo de tokens y respuesta en vivo (sí/no).
- **Salto automático** entre modelos gratis (sí/no; ver arriba).
- **Servidor de la API**: cualquier servidor compatible con la API de OpenAI, también en la red local
  (por ejemplo `http://192.168.1.20:11434/v1` para Ollama o `http://192.168.1.20:1234/v1` para
  LM Studio). Con servidores locales la clave es opcional.
- **Borrar todos los chats**.

**Sistema**
- Bilingüe ES / EN (EE. UU.): sigue el idioma de la bandera del panel.
- Ventana redimensionable; la lista de chats se oculta con **Chats** o en ventanas estrechas.
- Atajos: `Intro` enviar, `Mayús+Intro` nueva línea, `Esc` detener o cerrar panel, `Ctrl+N` nuevo
  chat, `Ctrl+L` elegir modelo, `Ctrl+R` reintentar, `Ctrl+S` exportar, `Ctrl+P` imprimir,
  `RePág`/`AvPág` y la rueda para desplazarse.

---

## Diferencias con la versión web

| Web (`index.html`) | ZunzúnOS |
|---|---|
| JavaScript en el navegador | Programa nativo en C, sin JavaScript |
| `localStorage` | Archivos de texto en `/sys/ZUNZUN` (se ven también desde Windows, macOS y Linux) |
| Imágenes adjuntas, dictado y lectura en voz alta | No disponibles |
| Tipografías web y emojis | Tipografía VGA del sistema (CP437) |
| Exportar/importar JSON | Exportar a Markdown, copiar e imprimir |

---

## Si algo falla

- **"certificado no fiable" / "certificado caducado"**: revisa la fecha y hora del equipo.
- **"No hay conexión con el servidor de la API"**: revisa la red (el icono del panel) y el servidor en Ajustes.
- **429**: el modelo gratuito está saturado o has llegado al límite por minuto; con el salto automático LUMEN prueba
  otro solo. Si dice *Ningún modelo gratis respondió*, espera un poco o añade la clave del otro proveedor gratuito.
- **403 con Qwen Cloud** (*AllocationQuota.FreeTierOnly*): se acabó la cuota gratis de ese modelo.
- **402**: el modelo es de pago y la cuenta no tiene saldo; usa la pestaña **Gratis**.
- Los errores también quedan en `DIAGNOST.TXT` (raíz de `/sys`) al apagar.

---

## Pruebas

`tools/lumen/prueba.sh` prueba LUMEN en Linux o macOS **sin arrancar el sistema**: compila el mismo `lumen.c` con la
biblioteca de ZunzúnOS, ventanas en memoria y la red del anfitrión, y lo hace hablar con
`tools/lumen/fake_proveedores.py`, que imita OpenRouter, NVIDIA, Qwen Cloud, DeepSeek y Lyceum en un solo puerto (y
puede fingir saturaciones, errores dentro del flujo, respuestas vacías o cortadas). Comprueba los ajustes (también los
de versiones anteriores), claves, listas de modelos, el salto automático, que ninguna clave vaya a otro proveedor y los
atajos, y deja capturas en `/tmp/lumen/capturas`.

`tools/fake_openrouter.py` imita la API de OpenRouter (modelos, clave, respuestas en vivo y de una vez,
error 429) y `tools/lumen_test.py` maneja LUMEN en QEMU de principio a fin; está incluida en
`tools/regresion.sh`.
