#pragma once
#include "esp_err.h"
#include <stdint.h>
#include <stddef.h>
typedef struct { uint32_t exc_pc; uint32_t exc_tcb; char exc_task[16]; struct { uint32_t depth; uint32_t bt[16]; bool corrupted; } exc_bt_info; uint32_t core_dump_version; uint8_t app_elf_sha256[65]; } esp_core_dump_summary_t;
inline esp_err_t esp_core_dump_get_summary(esp_core_dump_summary_t*) { return ESP_ERR_NOT_FOUND; }
inline esp_err_t esp_core_dump_get_panic_reason(char*, size_t) { return ESP_ERR_NOT_FOUND; }
inline esp_err_t esp_core_dump_image_erase() { return ESP_OK; }
