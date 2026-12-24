#pragma once

#include <cstddef>
#include <cstring>

inline void esp_fill_random(void* buffer, const size_t length) { std::memset(buffer, 0, length); }
