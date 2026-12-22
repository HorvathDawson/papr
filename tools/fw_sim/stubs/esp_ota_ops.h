#pragma once
#include "Arduino.h"
struct esp_partition_t { uint32_t address, size; const char* label; };
constexpr int ESP_OK = 0;
inline esp_partition_t P0{0x10000, 0x140000, "app0"}, P1{0x150000, 0x140000, "app1"};
inline const esp_partition_t* esp_ota_get_running_partition() { return &P0; }
inline const esp_partition_t* esp_ota_get_next_update_partition(void*) { return &P1; }
inline const esp_partition_t* esp_ota_get_boot_partition() { return &P0; }
inline int esp_ota_set_boot_partition(const esp_partition_t*) { return 0; }
inline void esp_ota_mark_app_valid_cancel_rollback() {}
