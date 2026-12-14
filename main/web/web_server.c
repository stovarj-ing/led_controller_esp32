#include "web_server.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

#include "cJSON.h"
#include "esp_http_server.h"
#include "esp_log.h"

#include "led_effects.h"
#include "led_strip_driver.h"

#define WEB_SERVER_PORT   80
#define WEB_MAX_BODY_SIZE 512
#define WEB_RECV_RETRIES  3
#define WEB_STATE_BUF_LEN 256

#define WEB_STATUS_OK       "200 OK"
#define WEB_STATUS_BAD_REQ  "400 Bad Request"
#define WEB_STATUS_TOO_BIG  "413 Payload Too Large"
#define WEB_STATUS_ERROR    "500 Internal Server Error"

static const char *TAG = "WEB_SERVER";

/* Recurso embebido con EMBED_TXTFILES "www/index.html". */
extern const char index_html_start[] asm("_binary_index_html_start");

static httpd_handle_t s_server = NULL;

static int format_state_json(const led_effects_state_t *state, char *buf, size_t buf_size)
{
    const char *mode_name = led_effects_mode_name(state->mode);
    if (mode_name == NULL) {
        mode_name = "off";
    }

    return snprintf(buf, buf_size,
                    "{\"power\":%s,\"mode\":\"%s\",\"color\":[%u,%u,%u],"
                    "\"brightness\":%u,\"speed\":%u,\"pixels\":%" PRIu32 "}",
                    state->power ? "true" : "false",
                    mode_name,
                    (unsigned)state->red,
                    (unsigned)state->green,
                    (unsigned)state->blue,
                    (unsigned)state->brightness,
                    (unsigned)state->speed,
                    led_strip_driver_pixel_count());
}

static esp_err_t send_json(httpd_req_t *req, const char *status, const char *body)
{
    httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, body, HTTPD_RESP_USE_STRLEN);
}

/* Los mensajes de error son literales estáticos sin comillas ni escapes. */
static esp_err_t send_error_json(httpd_req_t *req, const char *status, const char *message)
{
    char body[160];
    snprintf(body, sizeof(body), "{\"error\":\"%s\"}", message);
    return send_json(req, status, body);
}

static esp_err_t send_current_state(httpd_req_t *req)
{
    led_effects_state_t state;
    led_effects_get_state(&state);

    char body[WEB_STATE_BUF_LEN];
    int len = format_state_json(&state, body, sizeof(body));
    if (len <= 0 || (size_t)len >= sizeof(body)) {
        return send_error_json(req, WEB_STATUS_ERROR, "failed to serialize state");
    }

    return send_json(req, WEB_STATUS_OK, body);
}

static esp_err_t root_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, index_html_start, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t get_state_handler(httpd_req_t *req)
{
    return send_current_state(req);
}

/* Lee un número entero dentro de [min, max] desde un nodo cJSON. */
static bool parse_int_in_range(const cJSON *item, int min, int max, int *out)
{
    if (!cJSON_IsNumber(item)) {
        return false;
    }

    double value = item->valuedouble;
    if (value < (double)min || value > (double)max) {
        return false;
    }
    if (value != (double)(int)value) {
        return false;
    }

    *out = (int)value;
    return true;
}

static esp_err_t post_state_handler(httpd_req_t *req)
{
    const size_t content_len = req->content_len;

    if (content_len == 0) {
        return send_error_json(req, WEB_STATUS_BAD_REQ, "empty request body");
    }
    if (content_len > WEB_MAX_BODY_SIZE) {
        return send_error_json(req, WEB_STATUS_TOO_BIG, "request body exceeds 512 bytes");
    }

    char body[WEB_MAX_BODY_SIZE + 1];
    size_t received = 0;
    int timeout_retries = 0;

    while (received < content_len) {
        int ret = httpd_req_recv(req, body + received, content_len - received);
        if (ret == HTTPD_SOCK_ERR_TIMEOUT) {
            if (++timeout_retries > WEB_RECV_RETRIES) {
                return send_error_json(req, WEB_STATUS_BAD_REQ, "request body receive timeout");
            }
            continue;
        }
        if (ret <= 0) {
            return send_error_json(req, WEB_STATUS_BAD_REQ, "incomplete request body");
        }
        received += (size_t)ret;
        timeout_retries = 0;
    }
    body[content_len] = '\0';

    cJSON *root = cJSON_Parse(body);
    if (root == NULL) {
        return send_error_json(req, WEB_STATUS_BAD_REQ, "invalid JSON");
    }
    if (!cJSON_IsObject(root)) {
        cJSON_Delete(root);
        return send_error_json(req, WEB_STATUS_BAD_REQ, "JSON body must be an object");
    }

    led_effects_state_t state;
    led_effects_get_state(&state);
    esp_err_t err;

    const cJSON *item = cJSON_GetObjectItemCaseSensitive(root, "power");
    if (item != NULL) {
        if (!cJSON_IsBool(item)) {
            goto invalid;
        }
        state.power = cJSON_IsTrue(item);
    }

    item = cJSON_GetObjectItemCaseSensitive(root, "mode");
    if (item != NULL) {
        led_effect_mode_t mode;
        if (!cJSON_IsString(item) || item->valuestring == NULL ||
            !led_effects_mode_from_name(item->valuestring, &mode)) {
            goto invalid_mode;
        }
        state.mode = mode;
    }

    item = cJSON_GetObjectItemCaseSensitive(root, "color");
    if (item != NULL) {
        if (!cJSON_IsArray(item) || cJSON_GetArraySize(item) != 3) {
            goto invalid_color;
        }
        int channels[3];
        for (int i = 0; i < 3; ++i) {
            if (!parse_int_in_range(cJSON_GetArrayItem(item, i), 0, 255, &channels[i])) {
                goto invalid_color;
            }
        }
        state.red = (uint8_t)channels[0];
        state.green = (uint8_t)channels[1];
        state.blue = (uint8_t)channels[2];
    }

    item = cJSON_GetObjectItemCaseSensitive(root, "brightness");
    if (item != NULL) {
        int brightness;
        if (!parse_int_in_range(item, 0, 100, &brightness)) {
            goto invalid_brightness;
        }
        state.brightness = (uint8_t)brightness;
    }

    item = cJSON_GetObjectItemCaseSensitive(root, "speed");
    if (item != NULL) {
        int speed;
        if (!parse_int_in_range(item, 0, 100, &speed)) {
            goto invalid_speed;
        }
        state.speed = (uint8_t)speed;
    }

    cJSON_Delete(root);

    err = led_effects_set_state(&state);
    if (err != ESP_OK) {
        return send_error_json(req, WEB_STATUS_ERROR, "failed to apply state");
    }

    return send_current_state(req);

invalid_mode:
    cJSON_Delete(root);
    return send_error_json(req, WEB_STATUS_BAD_REQ, "mode must be one of off, solid, rainbow, breathing, chase");

invalid_color:
    cJSON_Delete(root);
    return send_error_json(req, WEB_STATUS_BAD_REQ, "color must be an array of 3 integers in 0..255");

invalid_brightness:
    cJSON_Delete(root);
    return send_error_json(req, WEB_STATUS_BAD_REQ, "brightness must be an integer in 0..100");

invalid_speed:
    cJSON_Delete(root);
    return send_error_json(req, WEB_STATUS_BAD_REQ, "speed must be an integer in 0..100");

invalid:
    cJSON_Delete(root);
    return send_error_json(req, WEB_STATUS_BAD_REQ, "power must be a boolean");
}

static const httpd_uri_t s_uri_root = {
    .uri = "/",
    .method = HTTP_GET,
    .handler = root_handler,
    .user_ctx = NULL,
};

static const httpd_uri_t s_uri_state_get = {
    .uri = "/api/state",
    .method = HTTP_GET,
    .handler = get_state_handler,
    .user_ctx = NULL,
};

static const httpd_uri_t s_uri_state_post = {
    .uri = "/api/state",
    .method = HTTP_POST,
    .handler = post_state_handler,
    .user_ctx = NULL,
};

esp_err_t web_server_start(void)
{
    if (s_server != NULL) {
        return ESP_OK;
    }

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.stack_size = 8192;
    config.max_uri_handlers = 8;
    config.lru_purge_enable = true;
    config.server_port = WEB_SERVER_PORT;

    esp_err_t err = httpd_start(&s_server, &config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "httpd_start failed: %s", esp_err_to_name(err));
        s_server = NULL;
        return err;
    }

    err = httpd_register_uri_handler(s_server, &s_uri_root);
    if (err == ESP_OK) {
        err = httpd_register_uri_handler(s_server, &s_uri_state_get);
    }
    if (err == ESP_OK) {
        err = httpd_register_uri_handler(s_server, &s_uri_state_post);
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register URI handlers: %s", esp_err_to_name(err));
        httpd_stop(s_server);
        s_server = NULL;
        return err;
    }

    ESP_LOGI(TAG, "Web server started on port %d", WEB_SERVER_PORT);
    return ESP_OK;
}
