#pragma once

#include <string>

// Keeps the calibre-web per-user auth token out of serial logs while preserving
// the scheme, host, and route suffix for debugging.
inline std::string redactUrlForLog(const std::string& url) {
  constexpr const char* KOBO_MARKER = "/kobo/";
  const size_t marker = url.find(KOBO_MARKER);
  if (marker == std::string::npos) return url;
  const size_t tokenStart = marker + 6;
  if (tokenStart >= url.size()) return url;
  size_t tokenEnd = url.find_first_of("/?#", tokenStart);
  if (tokenEnd == std::string::npos) tokenEnd = url.size();
  if (tokenEnd == tokenStart) return url;
  std::string redacted;
  redacted.reserve(url.size() - (tokenEnd - tokenStart) + 10);
  redacted.append(url, 0, tokenStart);
  redacted += "<redacted>";
  redacted.append(url, tokenEnd, std::string::npos);
  return redacted;
}
