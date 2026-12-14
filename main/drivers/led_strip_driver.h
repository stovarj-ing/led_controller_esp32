#pragma once

#include <stdint.h>
#include "esp_err.h"

/**
 * @brief Inicializa el backend RMT y crea el handle de la tira.
 */
esp_err_t led_strip_driver_init(void);

/**
 * @brief Escribe el color de un segmento direccionable en el buffer.
 *        La transmisión ocurre al llamar led_strip_driver_refresh().
 */
esp_err_t led_strip_driver_set_pixel(
    uint32_t index,
    uint8_t red,
    uint8_t green,
    uint8_t blue
);

/**
 * @brief Transmite el buffer actual a la tira.
 */
esp_err_t led_strip_driver_refresh(void);

/**
 * @brief Escribe un color uniforme en todos los segmentos y transmite.
 */
esp_err_t led_strip_driver_set_all(
    uint8_t red,
    uint8_t green,
    uint8_t blue
);

/**
 * @brief Apaga todos los segmentos y transmite.
 */
esp_err_t led_strip_driver_clear(void);

/**
 * @brief Devuelve la cantidad configurada de píxeles direccionables.
 */
uint32_t led_strip_driver_pixel_count(void);
