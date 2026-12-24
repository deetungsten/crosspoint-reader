#pragma once

#include <cstdint>

struct IPAddress {
  uint8_t octets[4] = {};

  IPAddress() = default;
  IPAddress(const uint8_t a, const uint8_t b, const uint8_t c, const uint8_t d) : octets{a, b, c, d} {}

  bool fromString(const char*) { return false; }
};

inline uint32_t millis() { return 0; }
