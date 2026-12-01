#pragma once
#include "esp_err.h"
#include "driver/gpio.h"
#include <stdint.h>
typedef enum { ESP_SLEEP_WAKEUP_UNDEFINED, ESP_SLEEP_WAKEUP_ALL, ESP_SLEEP_WAKEUP_EXT0, ESP_SLEEP_WAKEUP_EXT1, ESP_SLEEP_WAKEUP_TIMER,
               ESP_SLEEP_WAKEUP_TOUCHPAD, ESP_SLEEP_WAKEUP_ULP, ESP_SLEEP_WAKEUP_GPIO, ESP_SLEEP_WAKEUP_UART } esp_sleep_wakeup_cause_t;
typedef esp_sleep_wakeup_cause_t esp_sleep_source_t;
esp_err_t esp_sleep_enable_timer_wakeup(uint64_t us);
inline esp_err_t esp_sleep_enable_ext0_wakeup(gpio_num_t, int) { return ESP_OK; }
inline esp_err_t esp_sleep_enable_gpio_wakeup() { return ESP_OK; }
esp_err_t esp_sleep_disable_wakeup_source(esp_sleep_source_t);
esp_err_t esp_light_sleep_start();
[[noreturn]] void esp_deep_sleep_start();
esp_sleep_wakeup_cause_t esp_sleep_get_wakeup_cause();
