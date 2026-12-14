#include "app_controller.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "esp_log.h"
#include "led_strip_driver.h"
#include "led_effects.h"

#define APP_TASK_STACK_SIZE 4096
#define APP_TASK_PRIORITY   5

static const char *TAG = "APP";

static void app_demo_task(void *arg)
{
    esp_err_t err;

    err = led_strip_driver_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "LED driver initialization failed: %s",
                 esp_err_to_name(err));
        vTaskDelete(NULL);
        return;
    }

    ESP_LOGI(TAG, "LED driver ready; starting demo");

    while (true) {
        ESP_LOGI(TAG, "Solid red");
        err = led_effects_solid(255, 0, 0, 80);
        if (err != ESP_OK) ESP_LOGE(TAG, "Red effect failed: %s", esp_err_to_name(err));
        vTaskDelay(pdMS_TO_TICKS(2000));

        ESP_LOGI(TAG, "Solid green");
        err = led_effects_solid(0, 255, 0, 80);
        if (err != ESP_OK) ESP_LOGE(TAG, "Green effect failed: %s", esp_err_to_name(err));
        vTaskDelay(pdMS_TO_TICKS(2000));

        ESP_LOGI(TAG, "Solid blue");
        err = led_effects_solid(0, 0, 255, 80);
        if (err != ESP_OK) ESP_LOGE(TAG, "Blue effect failed: %s", esp_err_to_name(err));
        vTaskDelay(pdMS_TO_TICKS(2000));

        ESP_LOGI(TAG, "Dim white");
        err = led_effects_solid(255, 255, 255, 25);
        if (err != ESP_OK) ESP_LOGE(TAG, "White effect failed: %s", esp_err_to_name(err));
        vTaskDelay(pdMS_TO_TICKS(2000));

        ESP_LOGI(TAG, "Color wheel");
        err = led_effects_color_wheel(30);
        if (err != ESP_OK) ESP_LOGE(TAG, "Color wheel failed: %s", esp_err_to_name(err));

        ESP_LOGI(TAG, "Clear");
        err = led_strip_driver_clear();
        if (err != ESP_OK) ESP_LOGE(TAG, "Clear failed: %s", esp_err_to_name(err));
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}

esp_err_t app_controller_start(void)
{
    BaseType_t result = xTaskCreate(
        app_demo_task,
        "led_demo",
        APP_TASK_STACK_SIZE,
        NULL,
        APP_TASK_PRIORITY,
        NULL
    );

    return (result == pdPASS) ? ESP_OK : ESP_ERR_NO_MEM;
}
