#pragma once

#include "esp_err.h"

/**
 * @brief Inicia el servidor HTTP del panel web en el puerto 80.
 */
esp_err_t web_server_start(void);
