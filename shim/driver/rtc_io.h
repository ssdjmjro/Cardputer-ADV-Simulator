#pragma once
#include "gpio.h"
inline bool rtc_gpio_is_valid_gpio(gpio_num_t g) { return g >= 0 && g <= 21; }
esp_err_t rtc_gpio_pullup_en(gpio_num_t);
esp_err_t rtc_gpio_pullup_dis(gpio_num_t);
esp_err_t rtc_gpio_pulldown_en(gpio_num_t);
esp_err_t rtc_gpio_pulldown_dis(gpio_num_t);
