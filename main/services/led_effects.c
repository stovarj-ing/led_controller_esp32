#include "led_effects.h"

#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#include "led_strip_driver.h"

#define EFFECT_TASK_STACK_SIZE 4096
#define EFFECT_TASK_PRIORITY   5
#define EFFECT_FRAME_MS        20

#define EFFECT_DEFAULT_BRIGHTNESS 40
#define EFFECT_DEFAULT_SPEED      50

#define CHASE_TAIL_LENGTH 6

static const char *const s_mode_names[LED_EFFECT_MODE_COUNT] = {
    [LED_EFFECT_OFF] = "off",
    [LED_EFFECT_SOLID] = "solid",
    [LED_EFFECT_RAINBOW] = "rainbow",
    [LED_EFFECT_BREATHING] = "breathing",
    [LED_EFFECT_CHASE] = "chase",
};

static SemaphoreHandle_t s_state_mutex = NULL;
static TaskHandle_t s_task = NULL;

static led_effects_state_t s_state = {
    .mode = LED_EFFECT_SOLID,
    .red = 255,
    .green = 255,
    .blue = 255,
    .brightness = EFFECT_DEFAULT_BRIGHTNESS,
    .speed = EFFECT_DEFAULT_SPEED,
    .power = true,
};

/* Se incrementa en cada set_state para detectar cambios en modos estáticos. */
static uint32_t s_state_version = 1;

static uint8_t scale_percent(uint8_t value, uint8_t percent)
{
    return (uint8_t)(((uint16_t)value * percent) / 100U);
}

static void wheel(uint8_t position, uint8_t *red, uint8_t *green, uint8_t *blue)
{
    if (position < 85) {
        *red = (uint8_t)(255 - position * 3);
        *green = (uint8_t)(position * 3);
        *blue = 0;
    } else if (position < 170) {
        position = (uint8_t)(position - 85);
        *red = 0;
        *green = (uint8_t)(255 - position * 3);
        *blue = (uint8_t)(position * 3);
    } else {
        position = (uint8_t)(position - 170);
        *red = (uint8_t)(position * 3);
        *green = 0;
        *blue = (uint8_t)(255 - position * 3);
    }
}

static void render_solid(const led_effects_state_t *state)
{
    led_strip_driver_set_all(
        scale_percent(state->red, state->brightness),
        scale_percent(state->green, state->brightness),
        scale_percent(state->blue, state->brightness));
}

static void render_rainbow(const led_effects_state_t *state, uint32_t count, uint16_t phase)
{
    if (count == 0) {
        return;
    }

    const uint8_t offset = (uint8_t)(phase >> 8);

    for (uint32_t i = 0; i < count; ++i) {
        uint8_t hue = (uint8_t)((((uint32_t)i * 256U) / count + offset) & 0xFFU);
        uint8_t red, green, blue;

        wheel(hue, &red, &green, &blue);

        led_strip_driver_set_pixel(
            i,
            scale_percent(red, state->brightness),
            scale_percent(green, state->brightness),
            scale_percent(blue, state->brightness));
    }

    led_strip_driver_refresh();
}

static void render_breathing(const led_effects_state_t *state, uint16_t phase)
{
    /* Onda triangular de 256 pasos: 0..254..0. */
    const uint8_t step = (uint8_t)(phase >> 8);
    const uint8_t factor = (step < 128U)
                               ? (uint8_t)(step * 2U)
                               : (uint8_t)((255U - step) * 2U);
    const uint8_t effective =
        (uint8_t)(((uint32_t)state->brightness * factor) / 255U);

    led_strip_driver_set_all(
        scale_percent(state->red, effective),
        scale_percent(state->green, effective),
        scale_percent(state->blue, effective));
}

static void render_chase(const led_effects_state_t *state, uint32_t count, uint32_t position)
{
    if (count == 0) {
        return;
    }

    const uint32_t head = (position >> 16) % count;
    const uint32_t tail = (count < CHASE_TAIL_LENGTH) ? count : CHASE_TAIL_LENGTH;

    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t dist = (head + count - i) % count;

        if (dist < tail) {
            /* La intensidad decrece desde la cabeza hacia el final de la cola. */
            const uint32_t factor = ((tail - dist) * 255U) / tail;
            const uint8_t effective =
                (uint8_t)(((uint32_t)state->brightness * factor) / 255U);

            led_strip_driver_set_pixel(
                i,
                scale_percent(state->red, effective),
                scale_percent(state->green, effective),
                scale_percent(state->blue, effective));
        } else {
            led_strip_driver_set_pixel(i, 0, 0, 0);
        }
    }

    led_strip_driver_refresh();
}

static void effects_task(void *arg)
{
    (void)arg;

    uint32_t last_version = 0;
    led_effect_mode_t last_mode = LED_EFFECT_MODE_COUNT;
    bool last_off = false;

    /* Fases de animación en punto fijo (los 8 bits altos son el ángulo 0..255). */
    uint16_t rainbow_phase = 0;
    uint16_t breath_phase = 0;
    uint32_t chase_position = 0; /* 16.16: parte entera = píxel, fracción = avance */
    TickType_t last_wake = xTaskGetTickCount();

    while (true) {
        led_effects_state_t state;
        uint32_t version;

        /* Instantánea del estado bajo mutex; el render ocurre sin el mutex. */
        xSemaphoreTake(s_state_mutex, portMAX_DELAY);
        state = s_state;
        version = s_state_version;
        xSemaphoreGive(s_state_mutex);

        const uint32_t count = led_strip_driver_pixel_count();
        const bool state_changed = (version != last_version);
        const bool is_off = !state.power || state.mode == LED_EFFECT_OFF;

        if (state_changed && state.mode != last_mode) {
            /* Reinicio limpio de las animaciones al cambiar de modo. */
            rainbow_phase = 0;
            /* Fase inicial a media intensidad para que speed=0 no quede apagado. */
            breath_phase = 0x4000;
            chase_position = 0;
        }
        last_version = version;
        last_mode = state.mode;

        if (is_off) {
            if (!last_off) {
                led_strip_driver_clear();
                last_off = true;
            }
        } else {
            last_off = false;

            switch (state.mode) {
            case LED_EFFECT_SOLID:
                if (state_changed) {
                    render_solid(&state);
                }
                break;

            case LED_EFFECT_RAINBOW:
                render_rainbow(&state, count, rainbow_phase);
                rainbow_phase = (uint16_t)(rainbow_phase +
                                           ((uint32_t)state.speed * 640U) / 100U);
                break;

            case LED_EFFECT_BREATHING:
                render_breathing(&state, breath_phase);
                breath_phase = (uint16_t)(breath_phase +
                                          ((uint32_t)state.speed * 256U) / 100U);
                break;

            case LED_EFFECT_CHASE:
                render_chase(&state, count, chase_position);
                if (count > 0) {
                    const uint32_t range = count << 16;
                    const uint32_t step = ((uint32_t)state.speed * 65536U) / 100U;

                    chase_position += step;
                    if (chase_position >= range) {
                        chase_position -= range;
                    }
                }
                break;

            default:
                led_strip_driver_clear();
                last_off = true;
                break;
            }
        }

        /*
         * Periodo fijo de 20 ms: compensa el tiempo de refresco RMT (a 400 px
         * son ~12 ms a 800 kHz) para mantener ~50 fps. Si el refresco tarda
         * más que el periodo, vTaskDelayUntil no espera y sigue al máximo.
         */
        vTaskDelayUntil(&last_wake, pdMS_TO_TICKS(EFFECT_FRAME_MS));
    }
}

esp_err_t led_effects_start(void)
{
    if (s_task != NULL) {
        return ESP_OK;
    }

    if (s_state_mutex == NULL) {
        s_state_mutex = xSemaphoreCreateMutex();
        if (s_state_mutex == NULL) {
            return ESP_ERR_NO_MEM;
        }
    }

    BaseType_t created = xTaskCreate(
        effects_task,
        "led_effects",
        EFFECT_TASK_STACK_SIZE,
        NULL,
        EFFECT_TASK_PRIORITY,
        &s_task);
    if (created != pdPASS) {
        s_task = NULL;
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}

void led_effects_get_state(led_effects_state_t *state)
{
    if (state == NULL) {
        return;
    }

    if (s_state_mutex != NULL) {
        xSemaphoreTake(s_state_mutex, portMAX_DELAY);
        *state = s_state;
        xSemaphoreGive(s_state_mutex);
    } else {
        *state = s_state;
    }
}

esp_err_t led_effects_set_state(const led_effects_state_t *state)
{
    if (state == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_task == NULL || s_state_mutex == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if ((unsigned)state->mode >= LED_EFFECT_MODE_COUNT) {
        return ESP_ERR_INVALID_ARG;
    }
    if (state->brightness > 100 || state->speed > 100) {
        return ESP_ERR_INVALID_ARG;
    }

    xSemaphoreTake(s_state_mutex, portMAX_DELAY);
    s_state = *state;
    s_state_version++;
    xSemaphoreGive(s_state_mutex);

    return ESP_OK;
}

const char *led_effects_mode_name(led_effect_mode_t mode)
{
    if ((unsigned)mode >= LED_EFFECT_MODE_COUNT) {
        return NULL;
    }

    return s_mode_names[mode];
}

bool led_effects_mode_from_name(const char *name, led_effect_mode_t *mode)
{
    if (name == NULL || mode == NULL) {
        return false;
    }

    for (unsigned i = 0; i < LED_EFFECT_MODE_COUNT; ++i) {
        if (strcmp(name, s_mode_names[i]) == 0) {
            *mode = (led_effect_mode_t)i;
            return true;
        }
    }

    return false;
}
