#pragma once

#include <stdbool.h>
#include "esp_err.h"

/**
 * @brief Inicia la conexión Wi-Fi en modo estación (STA).
 *
 * Valida las credenciales configuradas y arranca el stack Wi-Fi. Espera la
 * obtención de IP durante un tiempo acotado; si no llega, devuelve
 * ESP_ERR_TIMEOUT y la reconexión continúa en segundo plano.
 *
 * @return ESP_OK si se obtuvo IP, ESP_ERR_TIMEOUT si venció la espera,
 *         ESP_ERR_INVALID_ARG si las credenciales no son válidas o el error
 *         de inicialización correspondiente.
 */
esp_err_t wifi_sta_start(void);

/**
 * @brief Indica si la estación tiene IP asignada actualmente.
 */
bool wifi_sta_is_connected(void);
