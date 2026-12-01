#pragma once
#include "gpio.h"
// The simulated pins never toggle, so the counter stays at zero.
typedef struct SimPcnt* pcnt_unit_handle_t;
typedef struct SimPcnt* pcnt_channel_handle_t;
typedef struct { int low_limit, high_limit; int intr_priority; struct { uint32_t accum_count : 1; } flags; } pcnt_unit_config_t;
typedef struct { uint32_t max_glitch_ns; } pcnt_glitch_filter_config_t;
typedef struct { int edge_gpio_num, level_gpio_num; struct { uint32_t invert_edge_input : 1, invert_level_input : 1, virt_edge_io_level : 1, virt_level_io_level : 1, io_loop_back : 1; } flags; } pcnt_chan_config_t;
typedef enum { PCNT_CHANNEL_EDGE_ACTION_HOLD, PCNT_CHANNEL_EDGE_ACTION_INCREASE, PCNT_CHANNEL_EDGE_ACTION_DECREASE } pcnt_channel_edge_action_t;
inline esp_err_t pcnt_new_unit(const pcnt_unit_config_t*, pcnt_unit_handle_t* u) { *u = (pcnt_unit_handle_t)1; return ESP_OK; }
inline esp_err_t pcnt_unit_set_glitch_filter(pcnt_unit_handle_t, const pcnt_glitch_filter_config_t*) { return ESP_OK; }
inline esp_err_t pcnt_new_channel(pcnt_unit_handle_t, const pcnt_chan_config_t*, pcnt_channel_handle_t* c) { *c = (pcnt_channel_handle_t)1; return ESP_OK; }
inline esp_err_t pcnt_channel_set_edge_action(pcnt_channel_handle_t, pcnt_channel_edge_action_t, pcnt_channel_edge_action_t) { return ESP_OK; }
inline esp_err_t pcnt_unit_enable(pcnt_unit_handle_t) { return ESP_OK; }
inline esp_err_t pcnt_unit_disable(pcnt_unit_handle_t) { return ESP_OK; }
inline esp_err_t pcnt_unit_start(pcnt_unit_handle_t) { return ESP_OK; }
inline esp_err_t pcnt_unit_stop(pcnt_unit_handle_t) { return ESP_OK; }
inline esp_err_t pcnt_unit_clear_count(pcnt_unit_handle_t) { return ESP_OK; }
inline esp_err_t pcnt_unit_get_count(pcnt_unit_handle_t, int* v) { *v = 0; return ESP_OK; }
inline esp_err_t pcnt_del_channel(pcnt_channel_handle_t) { return ESP_OK; }
inline esp_err_t pcnt_del_unit(pcnt_unit_handle_t) { return ESP_OK; }
