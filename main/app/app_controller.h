#pragma once

#include "esp_err.h"

/**
 * @brief Inicializa el driver LED, el motor de efectos, Wi-Fi en modo
 *        estación y el servidor web del panel de control.
 */
esp_err_t app_controller_start(void);
