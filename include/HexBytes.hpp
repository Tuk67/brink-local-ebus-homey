#pragma once
#include <string_view>

// Same language as ^([0-9A-Fa-f]{2})+$, without the regex/locale runtime.
inline bool isHexBytes(std::string_view value) {
  if (value.empty() || value.size() % 2 != 0) return false;
  for (const unsigned char ch : value) {
    if (!((ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'F') ||
          (ch >= 'a' && ch <= 'f'))) return false;
  }
  return true;
}
