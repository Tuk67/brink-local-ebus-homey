#pragma once
#include <cstddef>
#include <cstring>
#include <string>
#include <utility>

namespace brink {
struct LegacyWifi {
  std::string hostname, apPassword, ssid, password;
};

// IotWebConf 3.2.1, CONFIG_VERSION="eea", default 33-byte text fields.
// The original EEPROM remains untouched so a failed migration can be retried.
inline bool decodeLegacyWifi(const unsigned char* data, size_t size, LegacyWifi& result) {
  if (!data || size < 136 || size > 4096 || std::memcmp(data, "eea\0", 4) != 0)
    return false;
  LegacyWifi parsed;
  std::string* fields[] = {&parsed.hostname, &parsed.apPassword, &parsed.ssid, &parsed.password};
  for (size_t i = 0; i < 4; ++i) {
    const char* field = reinterpret_cast<const char*>(data + 4 + i * 33);
    const char* end = static_cast<const char*>(std::memchr(field, 0, 33));
    if (!end) return false;
    fields[i]->assign(field, end);
  }
  if (parsed.ssid.empty() || (!parsed.password.empty() && parsed.password.size() < 8) ||
      (!parsed.apPassword.empty() && parsed.apPassword.size() < 8)) return false;
  result = std::move(parsed);
  return true;
}
}  // namespace brink
