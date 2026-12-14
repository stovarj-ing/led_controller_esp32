#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

/**
 * @brief Modos de efecto disponibles.
 */
typedef enum {
    LED_EFFECT_OFF = 0,
    LED_EFFECT_SOLID,
    LED_EFFECT_RAINBOW,
    LED_EFFECT_BREATHING,
    LED_EFFECT_CHASE,
    LED_EFFECT_MODE_COUNT
} led_effect_mode_t;

/**
 * @brief Estado completo del motor de efectos.
 */
typedef struct {
    led_effect_mode_t mode;
    uint8_t red;
    uint8_t green;
    uint8_t blue;
    uint8_t brightness; /* 0..100 %, escalado digital */
    uint8_t speed;      /* 0..100, velocidad de animación */
    bool power;         /* false apaga la tira y conserva la configuración */
} led_effects_state_t;

/**
 * @brief Crea la tarea del motor de efectos.
 *
 * El driver LED debe estar inicializado antes de llamar a esta función.
 * La tarea es la única que invoca al driver en tiempo de ejecución.
 */
esp_err_t led_effects_start(void);

/**
 * @brief Copia el estado actual del motor de efectos.
 */
void led_effects_get_state(led_effects_state_t *state);

/**
 * @brief Valida y aplica un nuevo estado al motor de efectos.
 */
esp_err_t led_effects_set_state(const led_effects_state_t *state);

/**
 * @brief Devuelve el nombre del modo ("off", "solid", "rainbow", ...).
 *
 * Devuelve NULL si el modo no es válido.
 */
const char *led_effects_mode_name(led_effect_mode_t mode);

/**
 * @brief Convierte un nombre de modo a su valor de enumeración.
 *
 * @return true si el nombre es válido y se escribió *mode; false en caso contrario.
 */
bool led_effects_mode_from_name(const char *name, led_effect_mode_t *mode);
