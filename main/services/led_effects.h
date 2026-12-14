#pragma once

#include <stdint.h>
#include "esp_err.h"

/**
 * @brief Color uniforme. brightness va de 0 a 100 (%).
 */
esp_err_t led_effects_solid(
    uint8_t red,
    uint8_t green,
    uint8_t blue,
    uint8_t brightness
);

/**
 * @brief Efecto de rueda de color. frame_delay_ms controla la velocidad.
 */
esp_err_t led_effects_color_wheel(uint32_t frame_delay_ms);
