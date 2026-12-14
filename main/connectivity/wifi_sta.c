#include "wifi_sta.h"

#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/timers.h"

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "esp_wifi_default.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

#define WIFI_CONNECT_TIMEOUT_MS 15000
#define WIFI_RETRY_DELAY_MS     3000

#define WIFI_CONNECTED_BIT BIT0

static const char *TAG = "WIFI_STA";

static EventGroupHandle_t s_event_group = NULL;
static TimerHandle_t s_retry_timer = NULL;
static volatile bool s_connected = false;
static bool s_started = false;
static esp_event_handler_instance_t s_wifi_instance = NULL;
static esp_event_handler_instance_t s_ip_instance = NULL;

static void wifi_retry_cb(TimerHandle_t timer)
{
    (void)timer;

    if (s_connected) {
        return;
    }

    ESP_LOGI(TAG, "Retrying Wi-Fi connection");
    esp_err_t err = esp_wifi_connect();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Wi-Fi reconnect request failed: %s", esp_err_to_name(err));
        xTimerReset(s_retry_timer, 0);
    }
}

static void wifi_event_handler(void *arg, esp_event_base_t event_base,
                               int32_t event_id, void *event_data)
{
    (void)arg;

    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_err_t err = esp_wifi_connect();
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "Initial Wi-Fi connect failed: %s", esp_err_to_name(err));
            if (s_retry_timer != NULL) {
                xTimerReset(s_retry_timer, 0);
            }
        }
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        const wifi_event_sta_disconnected_t *disc =
            (const wifi_event_sta_disconnected_t *)event_data;
        uint8_t reason = (disc != NULL) ? disc->reason : 0;

        s_connected = false;
        if (s_event_group != NULL) {
            xEventGroupClearBits(s_event_group, WIFI_CONNECTED_BIT);
        }

        ESP_LOGW(TAG, "Disconnected from Wi-Fi (reason %u); retrying in %d ms",
                 (unsigned)reason, WIFI_RETRY_DELAY_MS);

        if (s_retry_timer != NULL) {
            xTimerReset(s_retry_timer, 0);
        }
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *event = (const ip_event_got_ip_t *)event_data;
        char ip_str[IP4ADDR_STRLEN_MAX];

        if (event == NULL) {
            return;
        }

        esp_ip4addr_ntoa(&event->ip_info.ip, ip_str, sizeof(ip_str));
        s_connected = true;
        if (s_event_group != NULL) {
            xEventGroupSetBits(s_event_group, WIFI_CONNECTED_BIT);
        }

        ESP_LOGI(TAG, "Dashboard ready at http://%s/", ip_str);
    }
}

esp_err_t wifi_sta_start(void)
{
    if (s_started) {
        return ESP_OK;
    }

    const char *ssid = CONFIG_ESP_WIFI_SSID;
    const char *password = CONFIG_ESP_WIFI_PASSWORD;
    const size_t ssid_len = strlen(ssid);
    const size_t password_len = strlen(password);

    if (ssid_len == 0) {
        ESP_LOGW(TAG, "Wi-Fi SSID is empty; configure it via menuconfig. Continuing without Wi-Fi");
        return ESP_ERR_INVALID_ARG;
    }
    if (ssid_len > 32) {
        ESP_LOGE(TAG, "Wi-Fi SSID too long (%u bytes, max 32)", (unsigned)ssid_len);
        return ESP_ERR_INVALID_ARG;
    }
    if (password_len > 0 && password_len < 8) {
        ESP_LOGE(TAG, "Wi-Fi password must be at least 8 characters or empty for an open network");
        return ESP_ERR_INVALID_ARG;
    }
    if (password_len > 64) {
        ESP_LOGE(TAG, "Wi-Fi password too long (%u bytes, max 64)", (unsigned)password_len);
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS partition requires erase, reinitializing");
        err = nvs_flash_erase();
        if (err == ESP_OK) {
            err = nvs_flash_init();
        }
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "NVS initialization failed: %s", esp_err_to_name(err));
        return err;
    }

    s_event_group = xEventGroupCreate();
    if (s_event_group == NULL) {
        ESP_LOGE(TAG, "Failed to create Wi-Fi event group");
        return ESP_ERR_NO_MEM;
    }

    s_retry_timer = xTimerCreate("wifi_retry",
                                 pdMS_TO_TICKS(WIFI_RETRY_DELAY_MS),
                                 pdFALSE,
                                 NULL,
                                 wifi_retry_cb);
    if (s_retry_timer == NULL) {
        ESP_LOGE(TAG, "Failed to create Wi-Fi retry timer");
        vEventGroupDelete(s_event_group);
        s_event_group = NULL;
        return ESP_ERR_NO_MEM;
    }

    err = esp_netif_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_netif_init failed: %s", esp_err_to_name(err));
        return err;
    }

    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "Default event loop creation failed: %s", esp_err_to_name(err));
        return err;
    }

    esp_netif_t *netif = esp_netif_create_default_wifi_sta();
    if (netif == NULL) {
        ESP_LOGE(TAG, "Failed to create default Wi-Fi STA interface");
        return ESP_FAIL;
    }

    wifi_init_config_t init_config = WIFI_INIT_CONFIG_DEFAULT();
    err = esp_wifi_init(&init_config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_wifi_init failed: %s", esp_err_to_name(err));
        return err;
    }

    err = esp_event_handler_instance_register(WIFI_EVENT,
                                              ESP_EVENT_ANY_ID,
                                              wifi_event_handler,
                                              NULL,
                                              &s_wifi_instance);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register Wi-Fi event handler: %s", esp_err_to_name(err));
        return err;
    }

    err = esp_event_handler_instance_register(IP_EVENT,
                                              IP_EVENT_STA_GOT_IP,
                                              wifi_event_handler,
                                              NULL,
                                              &s_ip_instance);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register IP event handler: %s", esp_err_to_name(err));
        return err;
    }

    wifi_config_t wifi_config = { 0 };
    strlcpy((char *)wifi_config.sta.ssid, ssid, sizeof(wifi_config.sta.ssid));
    strlcpy((char *)wifi_config.sta.password, password, sizeof(wifi_config.sta.password));
    wifi_config.sta.threshold.authmode = (password_len == 0) ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA2_PSK;
    wifi_config.sta.pmf_cfg.capable = true;
    wifi_config.sta.pmf_cfg.required = false;
    wifi_config.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;

    err = esp_wifi_set_mode(WIFI_MODE_STA);
    if (err == ESP_OK) {
        err = esp_wifi_set_config(WIFI_IF_STA, &wifi_config);
    }
    if (err == ESP_OK) {
        err = esp_wifi_start();
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Wi-Fi station start failed: %s", esp_err_to_name(err));
        return err;
    }

    s_started = true;

    err = esp_wifi_set_ps(WIFI_PS_NONE);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Could not disable Wi-Fi power save: %s", esp_err_to_name(err));
    }

    ESP_LOGI(TAG, "Connecting to configured Wi-Fi network");

    EventBits_t bits = xEventGroupWaitBits(s_event_group,
                                           WIFI_CONNECTED_BIT,
                                           pdFALSE,
                                           pdFALSE,
                                           pdMS_TO_TICKS(WIFI_CONNECT_TIMEOUT_MS));
    if (bits & WIFI_CONNECTED_BIT) {
        return ESP_OK;
    }

    ESP_LOGW(TAG, "Wi-Fi connection not established after %d ms; retrying in background",
             WIFI_CONNECT_TIMEOUT_MS);
    return ESP_ERR_TIMEOUT;
}

bool wifi_sta_is_connected(void)
{
    return s_connected;
}
