#include "led_strip_driver.h"

#include "sdkconfig.h"
#include "esp_log.h"
#include "led_strip.h"
#include "led_strip_rmt.h"

#define RMT_RESOLUTION_HZ (10 * 1000 * 1000)

static const char *TAG = "LED_DRIVER";
static led_strip_handle_t s_strip = NULL;

static led_color_component_format_t get_color_format(void)
{
#if CONFIG_LED_COLOR_ORDER_RGB
    return LED_STRIP_COLOR_COMPONENT_FMT_RGB;
#else
    return LED_STRIP_COLOR_COMPONENT_FMT_GRB;
#endif
}

esp_err_t led_strip_driver_init(void)
{
    if (s_strip != NULL) {
        return ESP_OK;
    }

    led_strip_config_t strip_config = {
        .strip_gpio_num = CONFIG_LED_DATA_GPIO,
        .max_leds = CONFIG_LED_PIXEL_COUNT,
        .led_model = LED_MODEL_WS2811,
        .color_component_format = get_color_format(),
        .flags = {
            .invert_out = false,
        },
    };

    led_strip_rmt_config_t rmt_config = {
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = RMT_RESOLUTION_HZ,
        .mem_block_symbols = 64,
        .flags = {
            .with_dma = false,
        },
    };

    esp_err_t err = led_strip_new_rmt_device(
        &strip_config,
        &rmt_config,
        &s_strip
    );

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "led_strip_new_rmt_device failed: %s",
                 esp_err_to_name(err));
        s_strip = NULL;
        return err;
    }

    ESP_LOGI(TAG, "WS2811 ready: GPIO=%d, pixels=%d, format=%s",
             CONFIG_LED_DATA_GPIO,
             CONFIG_LED_PIXEL_COUNT,
#if CONFIG_LED_COLOR_ORDER_RGB
             "RGB"
#else
             "GRB"
#endif
    );

    return led_strip_driver_clear();
}

esp_err_t led_strip_driver_set_pixel(
    uint32_t index,
    uint8_t red,
    uint8_t green,
    uint8_t blue)
{
    if (s_strip == NULL) return ESP_ERR_INVALID_STATE;
    if (index >= CONFIG_LED_PIXEL_COUNT) return ESP_ERR_INVALID_ARG;

    return led_strip_set_pixel(s_strip, index, red, green, blue);
}

esp_err_t led_strip_driver_refresh(void)
{
    if (s_strip == NULL) return ESP_ERR_INVALID_STATE;
    return led_strip_refresh(s_strip);
}

esp_err_t led_strip_driver_set_all(
    uint8_t red,
    uint8_t green,
    uint8_t blue)
{
    if (s_strip == NULL) return ESP_ERR_INVALID_STATE;

    for (uint32_t i = 0; i < CONFIG_LED_PIXEL_COUNT; ++i) {
        esp_err_t err = led_strip_set_pixel(s_strip, i, red, green, blue);
        if (err != ESP_OK) return err;
    }

    return led_strip_refresh(s_strip);
}

esp_err_t led_strip_driver_clear(void)
{
    if (s_strip == NULL) return ESP_ERR_INVALID_STATE;
    return led_strip_clear(s_strip);
}

uint32_t led_strip_driver_pixel_count(void)
{
    return CONFIG_LED_PIXEL_COUNT;
}
