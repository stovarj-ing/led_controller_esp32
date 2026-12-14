#include "led_effects.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "led_strip_driver.h"

static uint8_t scale_percent(uint8_t value, uint8_t percent)
{
    if (percent > 100) percent = 100;
    return (uint8_t)(((uint16_t)value * percent) / 100U);
}

esp_err_t led_effects_solid(
    uint8_t red,
    uint8_t green,
    uint8_t blue,
    uint8_t brightness)
{
    if (brightness > 100) return ESP_ERR_INVALID_ARG;

    return led_strip_driver_set_all(
        scale_percent(red, brightness),
        scale_percent(green, brightness),
        scale_percent(blue, brightness)
    );
}

static void wheel(uint8_t position,
                  uint8_t *red,
                  uint8_t *green,
                  uint8_t *blue)
{
    if (position < 85) {
        *red = (uint8_t)(255 - position * 3);
        *green = (uint8_t)(position * 3);
        *blue = 0;
    } else if (position < 170) {
        position = (uint8_t)(position - 85);
        *red = 0;
        *green = (uint8_t)(255 - position * 3);
        *blue = (uint8_t)(position * 3);
    } else {
        position = (uint8_t)(position - 170);
        *red = (uint8_t)(position * 3);
        *green = 0;
        *blue = (uint8_t)(255 - position * 3);
    }
}

esp_err_t led_effects_color_wheel(uint32_t frame_delay_ms)
{
    const uint32_t count = led_strip_driver_pixel_count();

    if (count == 0) return ESP_ERR_INVALID_STATE;

    for (uint16_t offset = 0; offset < 256; ++offset) {
        for (uint32_t i = 0; i < count; ++i) {
            uint8_t red, green, blue;
            uint8_t hue = (uint8_t)((i * 256U / count + offset) & 0xFFU);

            wheel(hue, &red, &green, &blue);

            esp_err_t err = led_strip_driver_set_pixel(
                i, red, green, blue
            );
            if (err != ESP_OK) return err;
        }

        esp_err_t err = led_strip_driver_refresh();
        if (err != ESP_OK) return err;

        vTaskDelay(pdMS_TO_TICKS(frame_delay_ms));
    }

    return ESP_OK;
}
