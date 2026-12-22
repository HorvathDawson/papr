#pragma once
#include <cstdlib>
inline int esp_reset_reason() { return 1; }
inline void esp_restart() { std::exit(3); }
