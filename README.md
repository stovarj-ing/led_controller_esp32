# ESP32-WROOM WS2811 LED Controller — ESP-IDF v5.5.3

Firmware modular para controlar **una tira WS2811 de 12 V** con ESP32-WROOM-32 mediante el periférico RMT.

## Compatibilidad objetivo

- ESP-IDF: **v5.5.3**
- Target: `esp32`
- Componente: `espressif/led_strip` **3.1.1** (versión fijada)
- Backend: RMT TX
- GPIO DATA predeterminado: GPIO18
- DMA: desactivado para ESP32 clásico

El componente `espressif/led_strip` 3.1.1 soporta ESP-IDF moderno y contiene soporte para el modelo `LED_MODEL_WS2811`. La versión 3.1.1 requiere ESP-IDF v5.4.2 o posterior para una función específica de cambio dinámico de GPIO; esta aplicación no utiliza esa función.

## Arquitectura

- `main/main.c`: punto de entrada.
- `main/app/app_controller.*`: lógica de aplicación y tarea de demostración.
- `main/drivers/led_strip_driver.*`: abstracción del componente `espressif/led_strip`.
- `main/services/led_effects.*`: efectos de iluminación.
- `main/Kconfig.projbuild`: configuración de GPIO, cantidad de píxeles y orden de color.
- `main/idf_component.yml`: dependencia fijada a `3.1.1`.

La lógica de aplicación y los efectos no dependen directamente de la implementación RMT. El driver es el único módulo que conoce `led_strip`.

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

En `menuconfig`, entra en `LED Strip Configuration`:
- GPIO de datos: predeterminado 18.
- Píxeles direccionables: predeterminado 100 (CAMBIAR por el número real de segmentos WS2811).
- Orden de color: GRB predeterminado; cambiar a RGB si la prueba de colores lo requiere.

El Component Manager descargará automáticamente `espressif/led_strip` 3.1.1 a partir de `main/idf_component.yml`. No hace falta ejecutar `idf.py add-dependency` otra vez.

## Prueba inicial

El firmware ejecuta un ciclo:
1. Rojo.
2. Verde.
3. Azul.
4. Blanco tenue.
5. Rueda de color.
6. Apagado.

La prueba sirve para comprobar el canal de datos y el orden RGB. El brillo es un escalado digital de los valores RGB; no sustituye una limitación eléctrica de corriente ni el dimensionamiento de la fuente.

## Notas de ingeniería

- `pixel_count` representa segmentos direccionables, no LED físicos. En muchas tiras WS2811 de 12 V, un píxel controla tres LED físicos.
- La longitud de 10 m no determina por sí sola el número de píxeles.
- El perfil de temporización `LED_MODEL_WS2811` debe validarse con la referencia exacta del WS2811 de la tira.
- En ESP32 clásico se deja DMA deshabilitado.
- La prueba de una tira debe completarse antes de habilitar un segundo canal RMT.
- El controlador es propietario del handle de la tira. No llamar a funciones del driver concurrentemente desde distintas tareas sin añadir sincronización.
- La compilación debe realizarse en el entorno local ESP-IDF v5.5.3; este paquete no se presenta como compilado físicamente en esa instalación.
