#include "led_strip_driver.h"

#include "sdkconfig.h"
#include "esp_log.h"
#include "led_strip.h"
#include "led_strip_rmt.h"

#define RMT_RESOLUTION_HZ (10 * 1000 * 1000)

/*
 * En ESP32 clásico (sin DMA) el driver RMT usa ping-pong de dos mitades del
 * bloque: con 512 símbolos cada mitad es de 256 símbolos (~320 us a 800 kHz).
 * Con bloques chicos (64) cada mitad dura ~40 us y una interrupción de Wi-Fi
 * puede retrasar el rellenado, cortar la trama WS2811 y causar destellos.
 * 512 símbolos usa los 8 bloques RMT del ESP32 (un solo canal).
 */
#define RMT_MEM_BLOCK_SYMBOLS 512

static const char *TAG = "LED_DRIVER";
static led_strip_handle_t s_strip = NULL;

static led_color_component_format_t get_color_format(void)
{
#if CONFIG_LED_COLOR_ORDER_RGB
    /* Bytes en orden R, G, B. */
    return LED_STRIP_COLOR_COMPONENT_FMT_RGB;
#elif CONFIG_LED_COLOR_ORDER_BRG
    /* Bytes en orden B, R, G. */
    return (led_color_component_format_t){.format = {.r_pos = 1, .g_pos = 2, .b_pos = 0, .w_pos = 3, .bytes_per_color = 1, .num_components = 3}};
#elif CONFIG_LED_COLOR_ORDER_BGR
    /* Bytes en orden B, G, R. */
    return (led_color_component_format_t){.format = {.r_pos = 2, .g_pos = 1, .b_pos = 0, .w_pos = 3, .bytes_per_color = 1, .num_components = 3}};
#elif CONFIG_LED_COLOR_ORDER_RBG
    /* Bytes en orden R, B, G. */
    return (led_color_component_format_t){.format = {.r_pos = 0, .g_pos = 2, .b_pos = 1, .w_pos = 3, .bytes_per_color = 1, .num_components = 3}};
#elif CONFIG_LED_COLOR_ORDER_GBR
    /* Bytes en orden G, B, R. */
    return (led_color_component_format_t){.format = {.r_pos = 2, .g_pos = 0, .b_pos = 1, .w_pos = 3, .bytes_per_color = 1, .num_components = 3}};
#else
    /* GRB (predeterminado): bytes en orden G, R, B. */
    return LED_STRIP_COLOR_COMPONENT_FMT_GRB;
#endif
}

static const char *get_color_order_name(void)
{
#if CONFIG_LED_COLOR_ORDER_RGB
    return "RGB";
#elif CONFIG_LED_COLOR_ORDER_BRG
    return "BRG";
#elif CONFIG_LED_COLOR_ORDER_BGR
    return "BGR";
#elif CONFIG_LED_COLOR_ORDER_RBG
    return "RBG";
#elif CONFIG_LED_COLOR_ORDER_GBR
    return "GBR";
#else
    return "GRB";
#endif
}

static led_model_t get_led_model(void)
{
#if CONFIG_LED_TIMING_400K
    /* Perfil clásico de 400 kHz (t0h 500 ns, t1h 1200 ns). */
    return LED_MODEL_WS2811;
#else
    /* Perfil de 800 kHz (t0h 300 ns, t1h 900 ns). */
    return LED_MODEL_WS2812;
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
        .led_model = get_led_model(),
        .color_component_format = get_color_format(),
        .flags = {
            .invert_out = false,
        },
    };

    led_strip_rmt_config_t rmt_config = {
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = RMT_RESOLUTION_HZ,
        .mem_block_symbols = RMT_MEM_BLOCK_SYMBOLS,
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

    ESP_LOGI(TAG, "WS2811 ready: GPIO=%d, pixels=%d, format=%s, timing=%s",
             CONFIG_LED_DATA_GPIO,
             CONFIG_LED_PIXEL_COUNT,
             get_color_order_name(),
#if CONFIG_LED_TIMING_400K
             "400kHz"
#else
             "800kHz"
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
