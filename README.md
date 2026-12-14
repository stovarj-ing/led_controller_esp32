# ESP32-WROOM WS2811 LED Controller — ESP-IDF v5.5.3

Firmware modular para controlar **una tira WS2811 de 12 V** con ESP32-WROOM-32 mediante el periférico RMT y un panel web servido por el propio ESP32.

## Compatibilidad objetivo

- ESP-IDF: **v5.5.3**
- Target: `esp32`
- Componente: `espressif/led_strip` **3.1.1** (versión fijada)
- Backend: RMT TX
- GPIO DATA predeterminado: GPIO18
- DMA: desactivado para ESP32 clásico

El componente `espressif/led_strip` 3.1.1 soporta ESP-IDF moderno y contiene soporte para los modelos `LED_MODEL_WS2811` (400 kHz) y `LED_MODEL_WS2812` (800 kHz); el perfil se selecciona en `menuconfig`. La versión 3.1.1 requiere ESP-IDF v5.4.2 o posterior para una función específica de cambio dinámico de GPIO; esta aplicación no utiliza esa función.

## Arquitectura

- `main/main.c`: punto de entrada.
- `main/app/app_controller.*`: lógica de aplicación; inicializa driver, motor de efectos, Wi-Fi y servidor web.
- `main/drivers/led_strip_driver.*`: abstracción del componente `espressif/led_strip`.
- `main/services/led_effects.*`: motor de efectos con estado (Sólido, Arcoíris, Respiración, Persecución, Apagado), tarea de render y sincronización por mutex.
- `main/connectivity/wifi_sta.*`: conexión Wi-Fi en modo estación (STA) con reconexión automática.
- `main/web/web_server.*`: servidor HTTP (`esp_http_server`) en el puerto 80 con la API REST y el panel embebido.
- `main/www/index.html`: panel web de una sola página, embebido en el firmware con `EMBED_TXTFILES` (sin recursos externos).
- `main/Kconfig.projbuild`: configuración de GPIO, cantidad de píxeles, orden de color y Wi-Fi.
- `main/idf_component.yml`: dependencia fijada a `3.1.1`.

La lógica de aplicación y los efectos no dependen directamente de la implementación RMT. El driver es el único módulo que conoce `led_strip`, y la tarea del motor de efectos es la única que invoca sus funciones en tiempo de ejecución.

## Hardware

- ESP32-WROOM-32.
- Tira WS2811 de 12 V, entrada `DI`.
- GPIO18 -> entrada de un buffer 74AHCT125.
- Salida del 74AHCT125 -> resistencia serie 220–470 ohm -> `DI`.
- GND común entre ESP32, buffer y fuente/tira.
- Fuente de 12 V dimensionada según el consumo real de la tira.

El ESP32 no alimenta la tira. No conectes 12 V a ningún GPIO.

## Requisitos

Instala y activa ESP-IDF v5.5.3 mediante el ESP-IDF Installation Manager o tu instalación oficial. Verifica:

```bash
idf.py --version
```

Debe indicar ESP-IDF v5.5.3.

## Configuración y compilación

Desde la carpeta raíz del proyecto:

```bash
idf.py set-target esp32
idf.py reconfigure
idf.py menuconfig
idf.py build
idf.py -p COMx flash monitor
```

En `menuconfig`:

**`LED Strip Configuration`**
- GPIO de datos: predeterminado 18.
- Píxeles direccionables: predeterminado **400** (20 m × 20 píxeles/m, tira de 60 LED/m con 3 LEDs por chip). Ajustar si tu tira tiene otra densidad o longitud.
- Orden de color: GRB predeterminado; opciones GRB, RGB, BRG, BGR, RBG y GBR. Si al elegir rojo puro la tira muestra otro color, cambiá el orden hasta que coincida.
- Perfil de temporización: **800 kHz** predeterminado (WS2811 moderno / WS2812); cambiar a **400 kHz** si tu tira es un WS2811 clásico y no responde. La línea de log indica el perfil activo (`timing=800kHz` o `timing=400kHz`).

**`Wi-Fi Configuration`**
- SSID (2.4 GHz): vacío por defecto; escribí el nombre de tu red. El ESP32 solo admite redes de **2.4 GHz**; no puede conectarse a redes de 5 GHz.
- Contraseña: vacía por defecto; escribí la clave WPA2 (al menos 8 caracteres) o dejala vacía para una red abierta. Las credenciales reales quedan en `sdkconfig`, que está ignorado por git y no se sube al repositorio.

Las credenciales no se imprimen en los logs, no aparecen en el panel web y no se exponen en la API JSON.

El Component Manager descargará automáticamente `espressif/led_strip` 3.1.1 a partir de `main/idf_component.yml`. No hace falta ejecutar `idf.py add-dependency` otra vez.

## Uso

1. Después de flashear, abre el monitor serie (`idf.py -p COMx monitor`).
2. Espera la línea de log `Dashboard ready at http://<IP>/` (por ejemplo `http://192.168.1.50/`).
3. Desde un navegador conectado a la misma red Wi-Fi, abre esa dirección. El panel se sirve desde el ESP32 en el puerto 80 y no requiere Internet.

Si las credenciales Wi-Fi están vacías o son inválidas (SSID vacío o contraseña de menos de 8 caracteres), el firmware registra el aviso, no inicializa Wi-Fi y continúa sin red. Si la conexión no se establece (contraseña incorrecta, red fuera de alcance, router apagado), la tira sigue funcionando con su efecto local, la reconexión se reintenta cada 3 segundos sin bloquear el sistema y el servidor web queda disponible en cuanto se obtiene una IP. La aplicación no se reinicia ni entra en pánico.

## Panel web

Estado inicial tras el arranque: **Sólido**, color blanco, brillo 40 % y velocidad 50 %. El panel web muestra el estado real de la tira y permite:

- **Encendido**: interruptor para encender o apagar la tira sin perder los ajustes.
- **Efecto**: Sólido, Arcoíris, Respiración o Persecución.
- **Color**: selector de color y muestras rápidas (rojo, verde, azul, blanco, ámbar, violeta y cian). Se aplica a Sólido, Respiración y Persecución.
- **Brillo**: 0–100 %. Es un escalado digital de los valores RGB.
- **Velocidad**: 0–100. En 0 las animaciones quedan estáticas.
- **Estado de conexión**: indicador «Conectado» / «Sin conexión». Si se pierde la conexión, el panel reintenta cada 2 segundos y vuelve a sincronizar los controles al recuperarla.
- **Información de la tira**: cantidad de píxeles direccionables informada por la API.

El panel es un único archivo HTML con CSS y JavaScript embebidos; no carga fuentes, scripts ni imágenes externas.

## API REST

El servidor escucha en el puerto 80. Todas las respuestas de la API son JSON (`Content-Type: application/json`).

### `GET /api/state`

Devuelve el estado actual:

```bash
curl http://<IP>/api/state
```

```json
{"power":true,"mode":"solid","color":[255,255,255],"brightness":40,"speed":50,"pixels":100}
```

- `mode`: `off`, `solid`, `rainbow`, `breathing` o `chase`.
- `color`: `[r, g, b]` con enteros de 0 a 255.
- `brightness` y `speed`: enteros de 0 a 100.
- `pixels`: cantidad de píxeles direccionables configurada (solo lectura).

### `POST /api/state`

Acepta un objeto JSON con cualquier subconjunto de `power`, `mode`, `color`, `brightness` y `speed`. Los campos omitidos conservan su valor actual. Responde `200` con el estado completo actualizado.

```bash
# Encender / apagar
curl -X POST http://<IP>/api/state -H "Content-Type: application/json" -d '{"power":true}'

# Cambiar de efecto
curl -X POST http://<IP>/api/state -H "Content-Type: application/json" -d '{"mode":"rainbow"}'

# Color, brillo y velocidad
curl -X POST http://<IP>/api/state -H "Content-Type: application/json" -d '{"color":[255,80,0],"brightness":70,"speed":60}'
```

El cuerpo máximo es de 512 bytes. Un JSON inválido, un tipo incorrecto, un valor fuera de rango o un modo desconocido devuelven `400 Bad Request` con `{"error":"..."}`; un cuerpo mayor que 512 bytes devuelve `413 Payload Too Large`.

## Notas de ingeniería

- `pixel_count` representa segmentos direccionables, no LED físicos. En muchas tiras WS2811 de 12 V, un píxel controla tres LED físicos.
- Configuración para 20 m de tira WS2811 12 V de 60 LED/m: 20 píxeles/m × 20 m = **400 píxeles**. La configuración predeterminada del proyecto es 400.
- **Alimentación para 20 m**: a plena potencia (blanco, 100 %) esta tira puede consumir ~14 W/m (~288 W, ~24 A a 12 V). El brillo del firmware es un escalado digital y no limita corriente. Usá una fuente de 12 V dimensionada para al menos ese consumo (con margen, p. ej. ≥30 A) e **inyectá alimentación cada ~5 m** (idealmente en cada tramo de 5 m) con cables gruesos; si no, hay caída de tensión y el color se degrada hacia el final. El GND de todas las secciones y el del ESP32 deben estar unidos.
- El firmware mantiene ~50 fps con 400 píxeles usando un periodo fijo de 20 ms (`vTaskDelayUntil`) que compensa los ~12 ms de transmisión RMT a 800 kHz.
- El perfil de temporización debe validarse con la referencia exacta del WS2811 de la tira. El firmware permite elegir por `menuconfig` entre 800 kHz (por defecto; `LED_MODEL_WS2812`: t0h 300 ns, t1h 900 ns) y 400 kHz (`LED_MODEL_WS2811`: t0h 500 ns, t1h 1200 ns). Si la tira no responde con un perfil, probá el otro.
- En ESP32 clásico se deja DMA deshabilitado. El canal RMT usa `mem_block_symbols = 512` (los 8 bloques RMT del ESP32): con bloques chicos el rellenado por interrupciones ocurre cada ~40 us a 800 kHz y las interrupciones de Wi-Fi pueden cortar la trama y producir destellos. Con 512 símbolos cada mitad del ping-pong cubre ~320 us. Esto ocupa toda la memoria RMT disponible; para habilitar un segundo canal RMT habría que reducir el tamaño de bloque.
- La conexión directa de GPIO18 (3.3 V) a `DI` es marginal a 800 kHz; para mayor estabilidad usar el buffer 74AHCT125 alimentado a 5 V y resistencia serie de 220–470 ohm.
- La prueba de una tira debe completarse antes de habilitar un segundo canal RMT.
- El controlador es propietario del handle de la tira. La tarea `led_effects` es la única que llama al driver en tiempo de ejecución; los modos estáticos solo se refrescan cuando cambia el estado y el mutex del estado nunca se mantiene durante el refresco RMT.
- El brillo es un escalado digital de los valores RGB; no sustituye una limitación eléctrica de corriente ni el dimensionamiento de la fuente.
- El servidor HTTP no tiene autenticación: debe usarse solo en una red local de confianza.
- La compilación se verifica con `idf.py build` en ESP-IDF v5.5.3 para el target `esp32`.
