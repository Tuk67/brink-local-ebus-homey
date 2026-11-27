#include "BrinkAuth.hpp"

#include <cJSON.h>
#include <esp_timer.h>
#include <mbedtls/sha256.h>
#include <nvs.h>

#include <array>
#include <string>

#include "HttpUtils.hpp"
#include "http.hpp"

namespace {
constexpr char kNamespace[] = "brink-auth";
constexpr char kTokenHashKey[] = "token_hash";
constexpr size_t kTokenHexLength = 64;
// Preserve the existing hash solely for authenticated recovery. A disconnected
// adapter never opens anonymous initial pairing, including after a reboot.
constexpr char kDisconnectedKey[] = "disconnected";

bool storeDisconnected(bool disconnected) {
  nvs_handle_t handle = 0;
  if (nvs_open(kNamespace, NVS_READWRITE, &handle) != ESP_OK) return false;
  const esp_err_t result = nvs_set_u8(handle, kDisconnectedKey, disconnected ? 1 : 0);
  const esp_err_t committed = result == ESP_OK ? nvs_commit(handle) : result;
  nvs_close(handle);
  return committed == ESP_OK;
}

bool loadHash(std::array<uint8_t, 32>& hash) {
  nvs_handle_t handle = 0;
  if (nvs_open(kNamespace, NVS_READONLY, &handle) != ESP_OK) return false;
  size_t length = hash.size();
  const esp_err_t result =
      nvs_get_blob(handle, kTokenHashKey, hash.data(), &length);
  nvs_close(handle);
  return result == ESP_OK && length == hash.size();
}

bool storeHash(const std::array<uint8_t, 32>& hash) {
  nvs_handle_t handle = 0;
  if (nvs_open(kNamespace, NVS_READWRITE, &handle) != ESP_OK) return false;
  const esp_err_t setResult =
      nvs_set_blob(handle, kTokenHashKey, hash.data(), hash.size());
  const esp_err_t commitResult = setResult == ESP_OK ? nvs_commit(handle)
                                                     : setResult;
  nvs_close(handle);
  return setResult == ESP_OK && commitResult == ESP_OK;
}

std::array<uint8_t, 32> sha256(const std::string& value) {
  std::array<uint8_t, 32> hash{};
  mbedtls_sha256(reinterpret_cast<const unsigned char*>(value.data()),
                 value.size(), hash.data(), 0);
  return hash;
}

bool constantTimeEqual(const std::array<uint8_t, 32>& left,
                       const std::array<uint8_t, 32>& right) {
  uint8_t difference = 0;
  for (size_t i = 0; i < left.size(); ++i) difference |= left[i] ^ right[i];
  return difference == 0;
}

bool isValidToken(const std::string& token) {
  if (token.size() != kTokenHexLength) return false;
  for (const char ch : token) {
    const bool digit = ch >= '0' && ch <= '9';
    const bool lower = ch >= 'a' && ch <= 'f';
    const bool upper = ch >= 'A' && ch <= 'F';
    if (!digit && !lower && !upper) return false;
  }
  return true;
}

void sendUnauthorized(httpd_req_t* req) {
  httpd_resp_set_hdr(req, "WWW-Authenticate", "Bearer");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  HttpUtils::sendResponse(req, "401 Unauthorized",
                          "application/json;charset=utf-8",
                          "{\"error\":\"valid bearer token required\"}");
}

esp_err_t handleAuthStatus(httpd_req_t* req) {
  return brinkAuth.handleStatus(req);
}

esp_err_t handlePairRequest(httpd_req_t* req) {
  return brinkAuth.handlePair(req);
}
}  // namespace

BrinkAuth brinkAuth;

void BrinkAuth::begin() {
#if defined(BRINK_SEMANTIC_API)
  if (!isPaired() && !isDisconnected()) {
    initialPairingAvailable_ = true;
    initialPairingUntil_ =
        (uint32_t)(esp_timer_get_time() / 1000ULL) + 5 * 60 * 1000;
  }
  RegisterUri("/api/v1/brink/auth/status", HTTP_GET, handleAuthStatus);
  RegisterUri("/api/v1/brink/pair", HTTP_POST, handlePairRequest);
  RegisterUri("/api/v1/brink/disconnect", HTTP_POST,
              [](httpd_req_t* req) { return brinkAuth.handleDisconnect(req); });
  RegisterUri("/api/v1/brink/reconnect", HTTP_POST,
              [](httpd_req_t* req) { return brinkAuth.handleReconnect(req); });
#endif
}

bool BrinkAuth::isPaired() const {
  std::array<uint8_t, 32> stored{};
  return loadHash(stored) && !isDisconnected();
}

bool BrinkAuth::isDisconnected() const {
  nvs_handle_t handle = 0;
  const esp_err_t opened = nvs_open(kNamespace, NVS_READONLY, &handle);
  if (opened == ESP_ERR_NVS_NOT_FOUND) return false;
  if (opened != ESP_OK) return true;  // Fail closed on storage errors.
  uint8_t value = 0;
  const esp_err_t result = nvs_get_u8(handle, kDisconnectedKey, &value);
  nvs_close(handle);
  return result == ESP_ERR_NVS_NOT_FOUND ? false : result != ESP_OK || value != 0;
}

bool BrinkAuth::clearCredential() const {
  nvs_handle_t handle = 0;
  const esp_err_t openResult = nvs_open(kNamespace, NVS_READWRITE, &handle);
  if (openResult == ESP_ERR_NVS_NOT_FOUND) return true;
  if (openResult != ESP_OK) return false;
  const esp_err_t eraseResult = nvs_erase_all(handle);
  const esp_err_t commitResult = eraseResult == ESP_OK ? nvs_commit(handle)
                                                       : eraseResult;
  nvs_close(handle);
  return eraseResult == ESP_OK && commitResult == ESP_OK;
}

bool BrinkAuth::requireBearer(httpd_req_t* req, bool allowDisconnected) const {
  if (!allowDisconnected && isDisconnected()) {
    sendUnauthorized(req);
    return false;
  }
  std::array<uint8_t, 32> stored{};
  if (!loadHash(stored)) {
    sendUnauthorized(req);
    return false;
  }

  const size_t headerLength =
      httpd_req_get_hdr_value_len(req, "Authorization");
  if (headerLength != 7 + kTokenHexLength) {
    sendUnauthorized(req);
    return false;
  }

  std::array<char, 7 + kTokenHexLength + 1> header{};
  if (httpd_req_get_hdr_value_str(req, "Authorization", header.data(),
                                  header.size()) != ESP_OK) {
    sendUnauthorized(req);
    return false;
  }

  const std::string value(header.data());
  if (value.compare(0, 7, "Bearer ") != 0) {
    sendUnauthorized(req);
    return false;
  }

  const auto supplied = sha256(value.substr(7));
  if (!constantTimeEqual(stored, supplied)) {
    sendUnauthorized(req);
    return false;
  }
  return true;
}

esp_err_t BrinkAuth::handleStatus(httpd_req_t* req) const {
  const bool paired = isPaired();
  const uint32_t now = (uint32_t)(esp_timer_get_time() / 1000ULL);
  const bool available = !paired && !isDisconnected() && initialPairingAvailable_ &&
                         now <= initialPairingUntil_;
  cJSON* doc = cJSON_CreateObject();
  cJSON_AddBoolToObject(doc, "paired", paired);
  cJSON_AddBoolToObject(doc, "disconnected", isDisconnected());
  cJSON_AddBoolToObject(doc, "reconnect_supported", true);
  cJSON_AddBoolToObject(doc, "initial_pairing_available", available);
  cJSON_AddNumberToObject(
      doc, "initial_pairing_remaining_ms",
      available ? initialPairingUntil_ - now : 0);
  char* printed = cJSON_PrintUnformatted(doc);
  HttpUtils::sendResponse(req, "200 OK", "application/json;charset=utf-8",
                          printed != nullptr ? printed : "{}");
  if (printed != nullptr) cJSON_free(printed);
  cJSON_Delete(doc);
  return ESP_OK;
}

esp_err_t BrinkAuth::handleDisconnect(httpd_req_t* req) const {
  if (!requireBearer(req, true)) return ESP_OK;
  if (!storeDisconnected(true)) {
    HttpUtils::sendResponse(req, "500 Internal Server Error", "application/json",
                            "{\"error\":\"credential storage failed\"}");
    return ESP_OK;
  }
  initialPairingAvailable_ = false;
  HttpUtils::sendResponse(req, "200 OK", "application/json", "{\"disconnected\":true}");
  return ESP_OK;
}

esp_err_t BrinkAuth::handleReconnect(httpd_req_t* req) const {
  if (!requireBearer(req, true)) return ESP_OK;
  if (!storeDisconnected(false)) {
    HttpUtils::sendResponse(req, "500 Internal Server Error", "application/json",
                            "{\"error\":\"credential storage failed\"}");
    return ESP_OK;
  }
  HttpUtils::sendResponse(req, "200 OK", "application/json", "{\"paired\":true}");
  return ESP_OK;
}

esp_err_t BrinkAuth::handlePair(httpd_req_t* req) const {
  if (isDisconnected()) {
    HttpUtils::sendResponse(req, "409 Conflict", "application/json",
                            "{\"error\":\"use authenticated reconnect\"}");
    return ESP_OK;
  }
  const bool paired = isPaired();
  if (paired && !requireBearer(req)) return ESP_OK;

  const uint32_t now = (uint32_t)(esp_timer_get_time() / 1000ULL);
  if (!paired &&
      (!initialPairingAvailable_ || now > initialPairingUntil_)) {
    initialPairingAvailable_ = false;
    HttpUtils::sendResponse(
        req, "409 Conflict", "application/json;charset=utf-8",
        "{\"error\":\"initial pairing window is closed\"}");
    return ESP_OK;
  }

  cJSON* doc = cJSON_Parse(HttpUtils::readBody(req).c_str());
  cJSON* tokenNode = cJSON_IsObject(doc)
                         ? cJSON_GetObjectItemCaseSensitive(doc, "token")
                         : nullptr;
  const std::string token =
      cJSON_IsString(tokenNode) && tokenNode->valuestring != nullptr
          ? tokenNode->valuestring
          : "";
  if (doc != nullptr) cJSON_Delete(doc);
  if (!isValidToken(token)) {
    HttpUtils::sendResponse(
        req, "400 Bad Request", "application/json;charset=utf-8",
        "{\"error\":\"token must be 64 hexadecimal characters\"}");
    return ESP_OK;
  }

  if (!storeHash(sha256(token))) {
    HttpUtils::sendResponse(req, "500 Internal Server Error",
                            "application/json;charset=utf-8",
                            "{\"error\":\"credential storage failed\"}");
    return ESP_OK;
  }

  initialPairingAvailable_ = false;
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  HttpUtils::sendResponse(req, "201 Created",
                          "application/json;charset=utf-8",
                          "{\"paired\":true}");
  return ESP_OK;
}

bool requireMutationAuth(httpd_req_t* req) {
#if defined(BRINK_SEMANTIC_API)
  return brinkAuth.requireBearer(req);
#else
  (void)req;
  return true;
#endif
}
