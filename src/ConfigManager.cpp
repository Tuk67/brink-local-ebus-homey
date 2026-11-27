#include "ConfigManager.hpp"
#include "BrinkAuth.hpp"
#include "LegacyWifi.hpp"

#include <cstdio>
#include <cstdlib>
#include <cJSON.h>
#include <esp_err.h>
#include <nvs.h>
#include <nvs_flash.h>
#include <string>
#include <vector>

#include "HttpUtils.hpp"
#include "http.hpp"

extern ConfigManager configManager;

namespace {

constexpr const char* kNvsNamespace = "esp-ebus";

bool ensureNvsReady() {
  static bool nvsReady = false;
  if (nvsReady) return true;

  esp_err_t err = nvs_flash_init();
  // Never erase stored Wi-Fi or pairing credentials to recover an init error.
  if (err != ESP_OK) return false;

  nvsReady = true;
  return true;
}

std::string readString(nvs_handle_t handle, const char* key,
                       const char* fallback = "") {
  size_t required = 0;
  esp_err_t err = nvs_get_str(handle, key, nullptr, &required);
  if (err == ESP_ERR_NVS_NOT_FOUND) return std::string(fallback);
  if (err != ESP_OK || required == 0) return std::string(fallback);

  std::vector<char> buffer(required, '\0');
  err = nvs_get_str(handle, key, buffer.data(), &required);
  if (err != ESP_OK) return std::string(fallback);
  return std::string(buffer.data());
}

bool writeString(nvs_handle_t handle, const char* key,
                 const std::string& value, std::string& error) {
  const esp_err_t err = nvs_set_str(handle, key, value.c_str());
  if (err != ESP_OK) {
    error = std::string("Failed to write key '") + key + "': " +
            esp_err_to_name(err);
    return false;
  }
  return true;
}

bool parseStoredBool(const std::string& value) {
  return value == "selected" || value == "true" || value == "1" ||
         value == "on";
}

bool readEntryValueAsString(nvs_handle_t handle, const nvs_entry_info_t& info,
                            std::string& out) {
  switch (info.type) {
    case NVS_TYPE_STR: {
      out = readString(handle, info.key);
      return true;
    }
    case NVS_TYPE_I8: {
      int8_t value = 0;
      if (nvs_get_i8(handle, info.key, &value) != ESP_OK) return false;
      out = std::to_string(value);
      return true;
    }
    case NVS_TYPE_U8: {
      uint8_t value = 0;
      if (nvs_get_u8(handle, info.key, &value) != ESP_OK) return false;
      out = std::to_string(value);
      return true;
    }
    case NVS_TYPE_I16: {
      int16_t value = 0;
      if (nvs_get_i16(handle, info.key, &value) != ESP_OK) return false;
      out = std::to_string(value);
      return true;
    }
    case NVS_TYPE_U16: {
      uint16_t value = 0;
      if (nvs_get_u16(handle, info.key, &value) != ESP_OK) return false;
      out = std::to_string(value);
      return true;
    }
    case NVS_TYPE_I32: {
      int32_t value = 0;
      if (nvs_get_i32(handle, info.key, &value) != ESP_OK) return false;
      out = std::to_string(value);
      return true;
    }
    case NVS_TYPE_U32: {
      uint32_t value = 0;
      if (nvs_get_u32(handle, info.key, &value) != ESP_OK) return false;
      out = std::to_string(value);
      return true;
    }
    case NVS_TYPE_I64: {
      int64_t value = 0;
      if (nvs_get_i64(handle, info.key, &value) != ESP_OK) return false;
      out = std::to_string(static_cast<long long>(value));
      return true;
    }
    case NVS_TYPE_U64: {
      uint64_t value = 0;
      if (nvs_get_u64(handle, info.key, &value) != ESP_OK) return false;
      out = std::to_string(static_cast<unsigned long long>(value));
      return true;
    }
    default:
      return false;
  }
}

void fillJsonFromNvs(cJSON* configNode, nvs_handle_t handle) {
  nvs_iterator_t it = nullptr;
  if (nvs_entry_find("nvs", kNvsNamespace, NVS_TYPE_ANY, &it) != ESP_OK) {
    return;
  }
  while (it != nullptr) {
    nvs_entry_info_t info{};
    nvs_entry_info(it, &info);

    std::string value;
    if (readEntryValueAsString(handle, info, value)) {
      cJSON_AddStringToObject(configNode, info.key, value.c_str());
    }

    if (nvs_entry_next(&it) != ESP_OK) {
      break;
    }
  }
  nvs_release_iterator(it);
}

bool writeFromFlatPayload(cJSON* bodyDoc, nvs_handle_t handle,
                          std::string& error, bool& dirty) {
  if (!cJSON_IsObject(bodyDoc)) {
    error = "JSON root must be an object";
    return false;
  }

  for (cJSON* item = bodyDoc->child; item != nullptr; item = item->next) {
    if (cJSON_IsString(item) && item->valuestring != nullptr) {
      if (!writeString(handle, item->string,
                       std::string(item->valuestring), error)) {
        return false;
      }
      dirty = true;
    } else {
      error = std::string("Unsupported value type for key '") + item->string +
              "'";
      return false;
    }
  }

  return true;
}

}  // namespace

std::string ConfigManager::readString(const char* key, const char* fallback) {
  if (!ensureNvsReady()) return std::string(fallback);

  nvs_handle_t handle = 0;
  const esp_err_t openErr = nvs_open(kNvsNamespace, NVS_READONLY, &handle);
  if (openErr != ESP_OK) return std::string(fallback);

  std::string value = ::readString(handle, key, fallback);
  nvs_close(handle);
  return value;
}

int32_t ConfigManager::readInt(const char* key, int32_t fallback) {
  if (!ensureNvsReady()) return fallback;

  nvs_handle_t handle = 0;
  const esp_err_t openErr = nvs_open(kNvsNamespace, NVS_READONLY, &handle);
  if (openErr != ESP_OK) return fallback;

  int32_t value = fallback;
  esp_err_t err = nvs_get_i32(handle, key, &value);
  if (err == ESP_OK) {
    nvs_close(handle);
    return value;
  }

  // Backward compatibility for values stored as strings.
  std::string strValue = ::readString(handle, key);
  nvs_close(handle);
  if (strValue.empty()) return fallback;

  char* end = nullptr;
  const long parsed = std::strtol(strValue.c_str(), &end, 10);
  if (end == strValue.c_str() || *end != '\0') return fallback;
  return static_cast<int32_t>(parsed);
}

bool ConfigManager::readBool(const char* key, bool fallback) {
  return parseStoredBool(readString(key, fallback ? "selected" : ""));
}

bool ConfigManager::writeString(const char* key, const std::string& value) {
  if (!ensureNvsReady()) return false;

  nvs_handle_t handle = 0;
  const esp_err_t openErr = nvs_open(kNvsNamespace, NVS_READWRITE, &handle);
  if (openErr != ESP_OK) return false;

  std::string error;
  const bool ok = ::writeString(handle, key, value, error);
  if (!ok) {
    nvs_close(handle);
    return false;
  }

  const esp_err_t commitErr = nvs_commit(handle);
  nvs_close(handle);
  return commitErr == ESP_OK;
}

bool ConfigManager::migrateLegacyWifi() {
  if (!ensureNvsReady()) return false;
  nvs_handle_t target = 0;
  if (nvs_open(kNvsNamespace, NVS_READWRITE, &target) != ESP_OK) return false;
  uint8_t skip = 0;
  size_t length = 0;
  const auto existing = nvs_get_str(target, "wifiSsid", nullptr, &length);
  const auto marker = nvs_get_u8(target, "legacyWifiSkip", &skip);
  if (existing == ESP_OK || (marker == ESP_OK && skip)) {
    nvs_close(target);
    return true;
  }
  if (existing != ESP_ERR_NVS_NOT_FOUND ||
      (marker != ESP_OK && marker != ESP_ERR_NVS_NOT_FOUND)) {
    nvs_close(target);
    return false;
  }
  nvs_handle_t legacy = 0;
  if (nvs_open("eeprom", NVS_READONLY, &legacy) != ESP_OK) {
    nvs_close(target);
    return false;
  }
  size_t size = 0;
  auto err = nvs_get_blob(legacy, "eeprom", nullptr, &size);
  std::vector<unsigned char> data;
  if (err == ESP_OK && size >= 136 && size <= 4096) {
    data.resize(size);
    err = nvs_get_blob(legacy, "eeprom", data.data(), &size);
  }
  nvs_close(legacy);
  brink::LegacyWifi settings;
  if (err != ESP_OK || !brink::decodeLegacyWifi(data.data(), data.size(), settings)) {
    nvs_close(target);
    return false;
  }
  // Read the old signal calibration before creating its differently named key.
  uint32_t pwm = 130;
  const auto pwmErr = nvs_get_u32(target, "pwm_value", &pwm);
  if ((pwmErr != ESP_OK && pwmErr != ESP_ERR_NVS_NOT_FOUND) || pwm < 1 || pwm > 255) {
    nvs_close(target);
    return false;
  }
  // SSID is written last: after a power interruption, repeat the import until
  // all preceding values are present. Never copy credentials into logs.
  err = nvs_set_str(target, "wifiPassword", settings.password.c_str());
  if (err == ESP_OK && !settings.hostname.empty())
    err = nvs_set_str(target, "thingName", settings.hostname.c_str());
  if (err == ESP_OK && !settings.apPassword.empty())
    err = nvs_set_str(target, "apModePassword", settings.apPassword.c_str());
  if (err == ESP_OK) err = nvs_set_i32(target, "pwmValue", static_cast<int32_t>(pwm));
  if (err == ESP_OK) err = nvs_set_str(target, "wifiSsid", settings.ssid.c_str());
  if (err == ESP_OK) err = nvs_commit(target);
  nvs_close(target);
  return err == ESP_OK;
}

void ConfigManager::resetConfig() {
  if (!ensureNvsReady()) return;

  nvs_handle_t handle = 0;
  const esp_err_t openErr = nvs_open(kNvsNamespace, NVS_READWRITE, &handle);
  if (openErr != ESP_OK) return;

  const esp_err_t eraseErr = nvs_erase_all(handle);
  if (eraseErr == ESP_OK) {
    // An explicit user reset must not silently restore the old Wi-Fi settings.
    nvs_set_u8(handle, "legacyWifiSkip", 1);
    nvs_commit(handle);
  }

  nvs_close(handle);
}

namespace {
esp_err_t handleConfigGet(httpd_req_t* req) {
  return configManager.handleGet(req);
}

esp_err_t handleConfigSet(httpd_req_t* req) {
  return configManager.handleSet(req);
}

esp_err_t handleConfigReset(httpd_req_t* req) {
  return configManager.handleReset(req);
}
}  // namespace

void ConfigManager::begin() {
  ensureNvsReady();

  RegisterUri("/api/v1/config", HTTP_GET, handleConfigGet);
  RegisterUri("/api/v1/config", HTTP_POST, handleConfigSet);
  RegisterUri("/api/v1/config/reset", HTTP_POST, handleConfigReset);
}

std::string ConfigManager::readConfigJson() {
  if (!ensureNvsReady()) return "{}";

  nvs_handle_t handle = 0;
  const esp_err_t openErr = nvs_open(kNvsNamespace, NVS_READONLY, &handle);
  if (openErr != ESP_OK) return "{}";

  cJSON* root = cJSON_CreateObject();
  cJSON* config = cJSON_AddObjectToObject(root, "config");
  fillJsonFromNvs(config, handle);
  nvs_close(handle);

  char* printed = cJSON_PrintUnformatted(root);
  std::string payload = printed != nullptr ? printed : "{}";
  if (printed != nullptr) cJSON_free(printed);
  cJSON_Delete(root);
  return payload;
}

bool ConfigManager::writeConfigJson(const std::string& body,
                                    std::string& error) {
  if (!ensureNvsReady()) {
    error = "Failed to initialize NVS";
    return false;
  }

  cJSON* bodyDoc = cJSON_Parse(body.c_str());
  if (bodyDoc == nullptr) {
    const char* parseError = cJSON_GetErrorPtr();
    error =
        std::string("Invalid JSON: ") + (parseError != nullptr ? parseError : "");
    return false;
  }

  nvs_handle_t handle = 0;
  const esp_err_t openErr = nvs_open(kNvsNamespace, NVS_READWRITE, &handle);
  if (openErr != ESP_OK) {
    cJSON_Delete(bodyDoc);
    error = std::string("Failed to open NVS: ") + esp_err_to_name(openErr);
    return false;
  }

  bool dirty = false;
  bool ok = writeFromFlatPayload(bodyDoc, handle, error, dirty);
  if (!ok) {
    cJSON_Delete(bodyDoc);
    nvs_close(handle);
    return false;
  }

  if (dirty) {
    const esp_err_t commitErr = nvs_commit(handle);
    if (commitErr != ESP_OK) {
      cJSON_Delete(bodyDoc);
      nvs_close(handle);
      error = std::string("Failed to commit NVS: ") + esp_err_to_name(commitErr);
      return false;
    }
  }
  cJSON_Delete(bodyDoc);
  nvs_close(handle);
  return true;
}

esp_err_t ConfigManager::handleGet(httpd_req_t* req) {
  if (!requireMutationAuth(req)) return ESP_OK;
  HttpUtils::sendResponse(req, "200 OK", "application/json;charset=utf-8",
                          readConfigJson());
  return ESP_OK;
}

esp_err_t ConfigManager::handleSet(httpd_req_t* req) {
  if (!requireMutationAuth(req)) return ESP_OK;
  std::string error;
  const std::string body = HttpUtils::readBody(req);
  if (!writeConfigJson(body, error)) {
    HttpUtils::sendResponse(req, "400 Bad Request", "text/plain", error);
    return ESP_OK;
  }

  HttpUtils::sendResponse(req, "200 OK", "text/plain", "Config saved to NVS");
  return ESP_OK;
}

esp_err_t ConfigManager::handleReset(httpd_req_t* req) {
  if (!requireMutationAuth(req)) return ESP_OK;
  resetConfig();
  HttpUtils::sendResponse(req, "200 OK", "text/plain", "Config reset");
  return ESP_OK;
}
