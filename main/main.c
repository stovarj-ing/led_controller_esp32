#include "app_controller.h"
#include "esp_err.h"
#include "esp_log.h"

static const char *TAG = "MAIN";

void app_main(void)
{
    ESP_LOGI(TAG, "Starting modular WS2811 controller");
    ESP_ERROR_CHECK(app_controller_start());
}
