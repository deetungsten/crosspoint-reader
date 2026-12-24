#pragma once

#include <cstddef>
#include <string>

namespace obfuscation {

inline std::string obfuscateToBase64(const std::string& plaintext) { return plaintext; }

inline std::string deobfuscateFromBase64(const char* encoded, bool* ok = nullptr) {
  if (ok != nullptr) *ok = true;
  return encoded != nullptr ? std::string(encoded) : std::string();
}

inline std::string deobfuscateFromBase64(const char* encoded, size_t, bool* ok, bool* tooLong) {
  if (ok != nullptr) *ok = true;
  if (tooLong != nullptr) *tooLong = false;
  return encoded != nullptr ? std::string(encoded) : std::string();
}

}  // namespace obfuscation
