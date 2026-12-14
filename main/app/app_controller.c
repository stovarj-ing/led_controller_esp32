#include "app_controller.h"

#include "esp_log.h"

#include "led_strip_driver.h"
#include "led_effects.h"
#include "web_server.h"
#include "wifi_sta.h"

static const char *TAG = "APP";

esp_err_t app_controller_start(void)
{
    esp_err_t err = led_strip_driver_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "LED driver initialization failed: %s", esp_err_to_name(err));
        return err;
    }

    err = led_effects_start();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "LED effects task start failed: %s", esp_err_to_name(err));
        return err;
    }

    ESP_LOGI(TAG, "LED effects engine started");

    /* Wi-Fi no es fatal: la tira sigue funcionando aunque no haya red. */
    err = wifi_sta_start();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Wi-Fi not ready (%s); strip keeps running and Wi-Fi retries in background",
                 esp_err_to_name(err));
    }

    err = web_server_start();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Web server start failed: %s", esp_err_to_name(err));
        return err;
    }

    return ESP_OK;
}
