#include "LegacyWifi.hpp"
#include <cassert>
#include <vector>
#include <algorithm>

int main() {
  std::vector<unsigned char> blob(177, 0);
  std::memcpy(blob.data(), "eea\0", 4);
  const char* values[] = {"test-adapter", "test-ap-pass", "test-network", "test-wifi-pass"};
  for (size_t i = 0; i < 4; ++i)
    std::memcpy(blob.data() + 4 + i * 33, values[i], std::strlen(values[i]));
  brink::LegacyWifi result;
  assert(brink::decodeLegacyWifi(blob.data(), blob.size(), result));
  assert(result.hostname == values[0] && result.apPassword == values[1]);
  assert(result.ssid == values[2] && result.password == values[3]);
  for (size_t n = 0; n < 136; ++n)
    assert(!brink::decodeLegacyWifi(blob.data(), n, result));
  auto invalid = blob;
  invalid[0] = 'x';
  assert(!brink::decodeLegacyWifi(invalid.data(), invalid.size(), result));
  for (size_t i = 0; i < 4; ++i) {
    invalid = blob;
    std::fill(invalid.begin() + 4 + i * 33, invalid.begin() + 4 + (i + 1) * 33, 'x');
    assert(!brink::decodeLegacyWifi(invalid.data(), invalid.size(), result));
  }
  invalid = blob; invalid[70] = 0;  // missing SSID
  assert(!brink::decodeLegacyWifi(invalid.data(), invalid.size(), result));
  invalid = blob; invalid[103] = 0; // open Wi-Fi network
  assert(brink::decodeLegacyWifi(invalid.data(), invalid.size(), result));
  assert(result.password.empty());
  invalid[103] = 'x'; invalid[104] = 0;
  assert(!brink::decodeLegacyWifi(invalid.data(), invalid.size(), result));
  invalid = blob;
  for (size_t i = 0; i < 4; ++i) {
    std::fill(invalid.begin() + 4 + i * 33, invalid.begin() + 4 + i * 33 + 32, 'x');
    invalid[4 + i * 33 + 32] = 0;
  }
  assert(brink::decodeLegacyWifi(invalid.data(), invalid.size(), result));
  assert(result.ssid.size() == 32 && result.password.size() == 32);
  assert(!brink::decodeLegacyWifi(nullptr, 177, result));
  assert(!brink::decodeLegacyWifi(blob.data(), 4097, result));
}
