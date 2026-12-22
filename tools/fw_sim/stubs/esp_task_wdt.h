#pragma once
#include <cstdint>
struct esp_task_wdt_config_t { uint32_t timeout_ms, idle_core_mask; bool trigger_panic; };
inline int esp_task_wdt_reconfigure(esp_task_wdt_config_t*) { return 0; }
inline int esp_task_wdt_init(esp_task_wdt_config_t*) { return 0; }
inline void esp_task_wdt_add(void*) {}
inline void esp_task_wdt_reset() {}
