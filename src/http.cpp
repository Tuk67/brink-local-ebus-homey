#include "http.hpp"

#include <cJSON.h>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <esp_timer.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <string>
#include <vector>
#include "Adc.hpp"

#include "BrinkSafety.hpp"
#include "BrinkAuth.hpp"
#include "BrinkTarget.hpp"
#include "ConfigManager.hpp"
#include "Cron.hpp"
#include "DeviceManager.hpp"
#include "HttpUtils.hpp"
#include "Logger.hpp"
#include "MqttHA.hpp"
#include "Schedule.hpp"
#include "Store.hpp"
#include "WifiNetworkManager.hpp"
#include "main.hpp"

static httpd_handle_t configServer = nullptr;
static bool fallbackHandlersRegistered = false;

namespace {
extern const char common_css_start[] asm("_binary_common_css_start");
extern const char common_js_start[] asm("_binary_common_js_start");

extern const char root_html_start[] asm("_binary_root_html_start");
extern const char status_html_start[] asm("_binary_status_html_start");
extern const char adc_html_start[] asm("_binary_adc_html_start");
extern const char config_html_start[] asm("_binary_config_html_start");
extern const char upgrade_html_start[] asm("_binary_upgrade_html_start");
extern const char commands_html_start[] asm("_binary_commands_html_start");
extern const char cron_html_start[] asm("_binary_cron_html_start");
extern const char values_html_start[] asm("_binary_values_html_start");
extern const char devices_html_start[] asm("_binary_devices_html_start");
extern const char statistics_html_start[] asm("_binary_statistics_html_start");
extern const char logs_html_start[] asm("_binary_logs_html_start");

void sendStatic(httpd_req_t* req, const char* contentType, const char* data) {
  HttpUtils::sendResponse(req, "200 OK", contentType, std::string(data));
}

uint32_t parseAdcArg(httpd_req_t* req, const char* key, uint32_t fallback) {
  if (req == nullptr || key == nullptr) return fallback;

  char query[256] = {};
  if (httpd_req_get_url_query_str(req, query, sizeof(query)) != ESP_OK)
    return fallback;

  char value[32] = {};
  if (httpd_query_key_value(query, key, value, sizeof(value)) != ESP_OK)
    return fallback;

  char* end = nullptr;
  unsigned long parsed = std::strtoul(value, &end, 10);
  if (end == value || *end != '\0') return fallback;
  return static_cast<uint32_t>(parsed);
}

uint32_t parseAdcChannelMask(httpd_req_t* req) {
  if (req == nullptr) return 0x03;  // default GPIO0, GPIO1

  char query[256] = {};
  if (httpd_req_get_url_query_str(req, query, sizeof(query)) != ESP_OK)
    return 0x03;

  char value[128] = {};
  if (httpd_query_key_value(query, "channels", value, sizeof(value)) != ESP_OK)
    return 0x03;

  uint32_t mask = 0;
  const char* p = value;
  while (*p != '\0') {
    char* end = nullptr;
    long ch = std::strtol(p, &end, 10);
    if (end == p) break;
    if (ch >= 0 && ch <= 4) mask |= (1U << ch);
    if (*end == ',')
      p = end + 1;
    else
      break;
  }

  return mask == 0 ? 0x03 : mask;
}

esp_err_t handleRoot(httpd_req_t* req) {
  sendStatic(req, "text/html", root_html_start);
  return ESP_OK;
}

esp_err_t handleStatusPage(httpd_req_t* req) {
  sendStatic(req, "text/html", status_html_start);
  return ESP_OK;
}

esp_err_t handleAdcPage(httpd_req_t* req) {
  sendStatic(req, "text/html", adc_html_start);
  return ESP_OK;
}

esp_err_t handleAdcRaw(httpd_req_t* req) {
  if (!requireMutationAuth(req)) return ESP_OK;
  if (!adc.isRunning() && !adc.begin()) {
    HttpUtils::sendResponse(req, "500 Internal Server Error",
                            "application/json;charset=utf-8",
                            "{\"error\":\"adc not running\"}");
    return ESP_OK;
  }

  const uint32_t sampleRate = parseAdcArg(req, "sample_rate", 30000);
  const uint32_t samplesPerChannel =
      parseAdcArg(req, "samples_per_channel", parseAdcArg(req, "sample_count", 2400));
  const uint32_t channelMask = parseAdcChannelMask(req);
    const uint32_t effectivePerChannelRate =
      adc.effectivePerChannelSampleRate(sampleRate, channelMask);
    const uint32_t activeChannelCount =
      static_cast<uint32_t>(__builtin_popcount(channelMask & 0x1F));
    const uint32_t controllerRate =
      effectivePerChannelRate * (activeChannelCount == 0 ? 1U : activeChannelCount);

  const uint64_t captureStartMillis =
      static_cast<uint64_t>(esp_timer_get_time() / 1000ULL);

  char tmp1[32], tmp2[32], tmp3[32], tmp4[32], tmp5[32], tmp6[32];
  httpd_resp_set_status(req, "200 OK");
  httpd_resp_set_type(req, "application/octet-stream");
  httpd_resp_set_hdr(req, "Cache-Control", "no-cache");
  httpd_resp_set_hdr(req, "X-ADC-Format", "esp32c3-ch12c3-le16");
  
  std::snprintf(tmp1, sizeof(tmp1), "%u",
                static_cast<unsigned>(effectivePerChannelRate));
  httpd_resp_set_hdr(req, "X-ADC-Sample-Rate", tmp1);
  
  std::snprintf(tmp2, sizeof(tmp2), "%u",
                static_cast<unsigned>(samplesPerChannel));
  httpd_resp_set_hdr(req, "X-ADC-Samples", tmp2);
  
  std::snprintf(tmp3, sizeof(tmp3), "%u", static_cast<unsigned>(channelMask));
  httpd_resp_set_hdr(req, "X-ADC-Channel-Mask", tmp3);
  
  std::snprintf(tmp4, sizeof(tmp4), "%u",
                static_cast<unsigned>(Adc::RESULT_BYTES));
  httpd_resp_set_hdr(req, "X-ADC-Result-Bytes", tmp4);
  std::snprintf(tmp5, sizeof(tmp5), "%llu",
                static_cast<unsigned long long>(captureStartMillis));
  httpd_resp_set_hdr(req, "X-ADC-Capture-Start-Millis", tmp5);
  std::snprintf(tmp6, sizeof(tmp6), "%u", static_cast<unsigned>(controllerRate));
  httpd_resp_set_hdr(req, "X-ADC-Controller-Sample-Rate", tmp6);

  if (!adc.streamRaw(req, sampleRate, samplesPerChannel, channelMask))
    return ESP_FAIL;
  httpd_resp_send_chunk(req, nullptr, 0);
  return ESP_OK;
}

esp_err_t handleAdcEnable(httpd_req_t* req) {
  if (!requireMutationAuth(req)) return ESP_OK;
  const bool started = adc.begin();
  if (started)
    HttpUtils::sendResponse(req, "200 OK", "text/plain", "ADC enabled");
  else
    HttpUtils::sendResponse(req, "500 Internal Server Error", "text/plain",
                            "ADC enable failed");
  return ESP_OK;
}

esp_err_t handleAdcDisable(httpd_req_t* req) {
  if (!requireMutationAuth(req)) return ESP_OK;
  adc.stop();
  HttpUtils::sendResponse(req, "200 OK", "text/plain", "ADC disabled");
  return ESP_OK;
}

esp_err_t handleAdcState(httpd_req_t* req) {
  cJSON* root = cJSON_CreateObject();
  cJSON_AddBoolToObject(root, "running", adc.isRunning());
  char* out = cJSON_PrintUnformatted(root);
  cJSON_Delete(root);
  if (out == nullptr) {
    HttpUtils::sendResponse(req, "500 Internal Server Error",
                            "application/json;charset=utf-8",
                            "{\"error\":\"json allocation failed\"}");
    return ESP_OK;
  }

  HttpUtils::sendResponse(req, "200 OK", "application/json;charset=utf-8", out);
  free(out);
  return ESP_OK;
}

esp_err_t handleStatusApi(httpd_req_t* req) {
  HttpUtils::sendResponse(req, "200 OK", "application/json;charset=utf-8",
                          getStatusJson());
  return ESP_OK;
}

esp_err_t handleConfigPage(httpd_req_t* req) {
  sendStatic(req, "text/html", config_html_start);
  return ESP_OK;
}

esp_err_t handleUpgradePage(httpd_req_t* req) {
  sendStatic(req, "text/html", upgrade_html_start);
  return ESP_OK;
}

esp_err_t handleCommonCss(httpd_req_t* req) {
  sendStatic(req, "text/css", common_css_start);
  return ESP_OK;
}

esp_err_t handleCommonJs(httpd_req_t* req) {
  sendStatic(req, "application/javascript", common_js_start);
  return ESP_OK;
}

esp_err_t handleRestart(httpd_req_t* req) {
  if (!requireMutationAuth(req)) return ESP_OK;
  HttpUtils::sendResponse(req, "200 OK", "text/html", "Restarting...");
  vTaskDelay(pdMS_TO_TICKS(500));
  restart();
  return ESP_OK;
}

esp_err_t handleWifiScan(httpd_req_t* req) {
  if (!requireMutationAuth(req)) return ESP_OK;
  // Start WiFi scan
  wifi_scan_config_t scanConfig = {
    .ssid = nullptr,
    .bssid = nullptr,
    .channel = 0,
    .show_hidden = true,
    .scan_type = WIFI_SCAN_TYPE_ACTIVE,
    .scan_time = {
      .active = {
        .min = 0,
        .max = 0
      },
      .passive = 100
    }
  };

  esp_err_t err = esp_wifi_scan_start(&scanConfig, true);
  if (err != ESP_OK) {
    HttpUtils::sendResponse(req, "500 Internal Server Error", "application/json",
                           "{\"error\":\"WiFi scan failed\"}");
    return ESP_OK;
  }

  // Get scan results
  uint16_t apCount = 0;
  esp_wifi_scan_get_ap_num(&apCount);

  if (apCount == 0) {
    HttpUtils::sendResponse(req, "200 OK", "application/json", "[]");
    return ESP_OK;
  }

  std::vector<wifi_ap_record_t> aps(apCount);
  esp_wifi_scan_get_ap_records(&apCount, aps.data());

  // Build JSON response
  cJSON* root = cJSON_CreateArray();

  for (uint16_t i = 0; i < apCount; ++i) {
    const wifi_ap_record_t& ap = aps[i];
    
    cJSON* item = cJSON_CreateObject();
    
    // SSID
    std::string ssid(reinterpret_cast<const char*>(ap.ssid),
                    strnlen(reinterpret_cast<const char*>(ap.ssid), 32));
    cJSON_AddStringToObject(item, "ssid", ssid.c_str());
    
    // BSSID (MAC address)
    char bssidStr[18];
    snprintf(bssidStr, sizeof(bssidStr), "%02x:%02x:%02x:%02x:%02x:%02x",
             ap.bssid[0], ap.bssid[1], ap.bssid[2],
             ap.bssid[3], ap.bssid[4], ap.bssid[5]);
    cJSON_AddStringToObject(item, "bssid", bssidStr);
    
    // Signal strength (RSSI)
    cJSON_AddNumberToObject(item, "rssi", ap.rssi);
    
    // Channel
    cJSON_AddNumberToObject(item, "channel", ap.primary);
    
    // Security type
    const char* authMode = "UNKNOWN";
    switch (ap.authmode) {
      case WIFI_AUTH_OPEN: authMode = "OPEN"; break;
      case WIFI_AUTH_WEP: authMode = "WEP"; break;
      case WIFI_AUTH_WPA_PSK: authMode = "WPA_PSK"; break;
      case WIFI_AUTH_WPA2_PSK: authMode = "WPA2_PSK"; break;
      case WIFI_AUTH_WPA_WPA2_PSK: authMode = "WPA_WPA2_PSK"; break;
      case WIFI_AUTH_WPA2_ENTERPRISE: authMode = "WPA2_ENTERPRISE"; break;
      case WIFI_AUTH_WPA3_PSK: authMode = "WPA3_PSK"; break;
      case WIFI_AUTH_WPA2_WPA3_PSK: authMode = "WPA2_WPA3_PSK"; break;
      default: break;
    }
    cJSON_AddStringToObject(item, "authMode", authMode);
    
    cJSON_AddItemToArray(root, item);
  }

  // Convert JSON to string and send response
  char* jsonString = cJSON_Print(root);
  HttpUtils::sendResponse(req, "200 OK", "application/json", jsonString);
  
  cJSON_Delete(root);
  free(jsonString);
  
  esp_wifi_clear_ap_list();

  return ESP_OK;
}

#if defined(EBUS_INTERNAL)
esp_err_t handleCommandsPage(httpd_req_t* req) {
  sendStatic(req, "text/html", commands_html_start);
  return ESP_OK;
}

esp_err_t handleCommands(httpd_req_t* req) {
  HttpUtils::sendResponse(req, "200 OK", "application/json;charset=utf-8",
                          store.getCommandsJson());
  return ESP_OK;
}

esp_err_t handleCommandsEvaluate(httpd_req_t* req) {
  if (!requireMutationAuth(req)) return ESP_OK;
  cJSON* doc = cJSON_Parse(HttpUtils::readBody(req).c_str());
  if (!cJSON_IsArray(doc)) {
    HttpUtils::sendResponse(req, "403 Forbidden", "text/html", "Json invalid");
  } else {
    cJSON* command = nullptr;
    cJSON_ArrayForEach(command, doc) {
      std::string evalError = Command::evaluate(command);
      if (!evalError.empty()) {
        cJSON_Delete(doc);
        HttpUtils::sendResponse(req, "403 Forbidden", "text/html", evalError.c_str());
        return ESP_OK;
      }
    }
    HttpUtils::sendResponse(req, "200 OK", "text/html", "Ok");
  }
  if (doc) cJSON_Delete(doc);
  return ESP_OK;
}

esp_err_t handleCommandsInsert(httpd_req_t* req) {
  if (!requireMutationAuth(req)) return ESP_OK;
  cJSON* doc = cJSON_Parse(HttpUtils::readBody(req).c_str());
  if (!cJSON_IsArray(doc)) {
    HttpUtils::sendResponse(req, "403 Forbidden", "text/html", "Json invalid");
  } else {
    cJSON* command = nullptr;
    cJSON_ArrayForEach(command, doc) {
      std::string evalError = Command::evaluate(command);
      if (evalError.empty()) {
        store.insertCommand(Command::fromJson(command));
      } else {
        cJSON_Delete(doc);
        HttpUtils::sendResponse(req, "403 Forbidden", "text/html", evalError.c_str());
        return ESP_OK;
      }
    }
    if (mqttha.isEnabled()) mqttha.publishComponents();
    HttpUtils::sendResponse(req, "200 OK", "text/html", "Ok");
  }
  if (doc) cJSON_Delete(doc);
  return ESP_OK;
}

esp_err_t handleCommandsRemove(httpd_req_t* req) {
  if (!requireMutationAuth(req)) return ESP_OK;
  cJSON* doc = cJSON_Parse(HttpUtils::readBody(req).c_str());
  if (!cJSON_IsObject(doc)) {
    HttpUtils::sendResponse(req, "403 Forbidden", "text/html", "Json invalid");
  } else {
    cJSON* keys = cJSON_GetObjectItemCaseSensitive(doc, "keys");
    if (cJSON_IsArray(keys) && cJSON_GetArraySize(keys) > 0) {
      cJSON* key = nullptr;
      cJSON_ArrayForEach(key, keys) {
        if (!cJSON_IsString(key) || key->valuestring == nullptr) continue;
        const Command* cmd = store.findCommand(key->valuestring);
        if (cmd) {
          if (mqttha.isEnabled()) mqttha.publishComponent(cmd, true);
          store.removeCommand(key->valuestring);
        }
      }
      HttpUtils::sendResponse(req, "200 OK", "text/html", "Ok");
    } else if (store.getActiveCommands() + store.getPassiveCommands() > 0) {
      for (const Command* cmd : store.getCommands()) {
        if (mqttha.isEnabled()) mqttha.publishComponent(cmd, true);
        store.removeCommand(cmd->getKey());
      }
      HttpUtils::sendResponse(req, "200 OK", "text/html", "Ok");
    } else {
      HttpUtils::sendResponse(req, "403 Forbidden", "text/html", "No commands");
    }
  }
  if (doc) cJSON_Delete(doc);
  return ESP_OK;
}

esp_err_t handleCommandsLoad(httpd_req_t* req) {
  if (!requireMutationAuth(req)) return ESP_OK;
  int64_t bytes = store.loadCommands();
  if (bytes > 0)
    HttpUtils::sendResponse(req, "200 OK", "text/html",
                            std::to_string(bytes) + " bytes loaded");
  else if (bytes < 0)
    HttpUtils::sendResponse(req, "200 OK", "text/html", "Loading failed");
  else
    HttpUtils::sendResponse(req, "200 OK", "text/html", "No data loaded");

  if (mqttha.isEnabled()) mqttha.publishComponents();
  return ESP_OK;
}

esp_err_t handleCommandsSave(httpd_req_t* req) {
  if (!requireMutationAuth(req)) return ESP_OK;
  int64_t bytes = store.saveCommands();
  if (bytes > 0)
    HttpUtils::sendResponse(req, "200 OK", "text/html",
                            std::to_string(bytes) + " bytes saved");
  else if (bytes < 0)
    HttpUtils::sendResponse(req, "200 OK", "text/html", "Saving failed");
  else
    HttpUtils::sendResponse(req, "200 OK", "text/html", "No data saved");
  return ESP_OK;
}

esp_err_t handleCommandsWipe(httpd_req_t* req) {
  if (!requireMutationAuth(req)) return ESP_OK;
  int64_t bytes = store.wipeCommands();
  if (bytes > 0)
    HttpUtils::sendResponse(req, "200 OK", "text/html",
                            std::to_string(bytes) + " bytes wiped");
  else if (bytes < 0)
    HttpUtils::sendResponse(req, "200 OK", "text/html", "Wiping failed");
  else
    HttpUtils::sendResponse(req, "200 OK", "text/html", "No data wiped");
  return ESP_OK;
}

esp_err_t handleCronPage(httpd_req_t* req) {
  sendStatic(req, "text/html", cron_html_start);
  return ESP_OK;
}

esp_err_t handleCron(httpd_req_t* req) {
  HttpUtils::sendResponse(req, "200 OK", "application/json;charset=utf-8",
                          cron.getRulesJson());
  return ESP_OK;
}

esp_err_t handleCronEvaluate(httpd_req_t* req) {
  cJSON* doc = cJSON_Parse(HttpUtils::readBody(req).c_str());
  if (!cJSON_IsArray(doc)) {
    HttpUtils::sendResponse(req, "403 Forbidden", "text/html", "Json invalid");
  } else {
    cJSON* rule = nullptr;
    cJSON_ArrayForEach(rule, doc) {
      std::string evalError = Cron::evaluate(rule);
      if (!evalError.empty()) {
        cJSON_Delete(doc);
        HttpUtils::sendResponse(req, "403 Forbidden", "text/html", evalError.c_str());
        return ESP_OK;
      }
    }
    HttpUtils::sendResponse(req, "200 OK", "text/html", "Ok");
  }
  if (doc) cJSON_Delete(doc);
  return ESP_OK;
}

esp_err_t handleCronSave(httpd_req_t* req) {
  cJSON* doc = cJSON_Parse(HttpUtils::readBody(req).c_str());
  if (!cJSON_IsArray(doc)) {
    HttpUtils::sendResponse(req, "403 Forbidden", "text/html", "Json invalid");
  } else {
    cJSON* rule = nullptr;
    cJSON_ArrayForEach(rule, doc) {
      std::string evalError = Cron::evaluate(rule);
      if (!evalError.empty()) {
        cJSON_Delete(doc);
        HttpUtils::sendResponse(req, "403 Forbidden", "text/html", evalError.c_str());
        return ESP_OK;
      }
    }
    int64_t bytes = cron.replaceRules(doc);
    if (bytes >= 0) {
      HttpUtils::sendResponse(req, "200 OK", "text/html",
                              std::to_string(bytes) + " bytes saved");
    } else {
      HttpUtils::sendResponse(req, "500 Internal Server Error", "text/html",
                              "Saving failed");
    }
  }
  if (doc) cJSON_Delete(doc);
  return ESP_OK;
}

esp_err_t handleCronLoad(httpd_req_t* req) {
  int64_t bytes = cron.loadRules();
  if (bytes > 0)
    HttpUtils::sendResponse(req, "200 OK", "text/html",
                            std::to_string(bytes) + " bytes loaded");
  else if (bytes < 0)
    HttpUtils::sendResponse(req, "200 OK", "text/html", "Loading failed");
  else
    HttpUtils::sendResponse(req, "200 OK", "text/html", "No data loaded");
  return ESP_OK;
}

esp_err_t handleValuesPage(httpd_req_t* req) {
  sendStatic(req, "text/html", values_html_start);
  return ESP_OK;
}

esp_err_t handleValues(httpd_req_t* req) {
  HttpUtils::sendResponse(req, "200 OK", "application/json;charset=utf-8",
                          store.getValuesJson());
  return ESP_OK;
}

esp_err_t handleValuesWrite(httpd_req_t* req) {
  cJSON* doc = cJSON_Parse(HttpUtils::readBody(req).c_str());
  if (!cJSON_IsObject(doc)) {
    HttpUtils::sendResponse(req, "403 Forbidden", "text/html", "Json invalid");
  } else {
    cJSON* keyNode = cJSON_GetObjectItemCaseSensitive(doc, "key");
    std::string key =
        (cJSON_IsString(keyNode) && keyNode->valuestring != nullptr)
            ? keyNode->valuestring
            : "";
    Command* command = store.findCommand(key);
    if (command != nullptr) {
      std::vector<uint8_t> valueBytes = command->getVectorFromJson(doc);
      if (!valueBytes.empty()) {
        std::vector<uint8_t> writeCmd = command->getWriteCmd();
        writeCmd.insert(writeCmd.end(), valueBytes.begin(), valueBytes.end());
        schedule.handleWrite(writeCmd);
        HttpUtils::sendResponse(req, "200 OK", "text/html", "Ok");
      } else {
        HttpUtils::sendResponse(
            req, "403 Forbidden", "text/html",
            std::string("Invalid value for key '") + key + "'");
      }
    } else {
      HttpUtils::sendResponse(
          req, "403 Forbidden", "text/html",
          std::string("Key '") + key + "' not found");
    }
  }
  if (doc) cJSON_Delete(doc);
  return ESP_OK;
}

esp_err_t handleActiveBusCommandBlocked(httpd_req_t* req) {
  HttpUtils::sendResponse(
      req, "403 Forbidden", "application/json;charset=utf-8",
      "{\"status\":\"blocked\",\"reason\":\"firmware safety policy\"}");
  return ESP_OK;
}

esp_err_t handleBrinkAllowedRead(httpd_req_t* req) {
  cJSON* doc = cJSON_Parse(HttpUtils::readBody(req).c_str());
  cJSON* keyNode =
      cJSON_IsObject(doc) ? cJSON_GetObjectItemCaseSensitive(doc, "key")
                          : nullptr;
  const std::string key =
      cJSON_IsString(keyNode) && keyNode->valuestring != nullptr
          ? keyNode->valuestring
          : "";
  const bool queued = schedule.handleAllowedRead(key);
  if (doc != nullptr) cJSON_Delete(doc);

  if (!queued) {
    HttpUtils::sendResponse(
        req, "403 Forbidden", "application/json;charset=utf-8",
        "{\"status\":\"rejected\",\"reason\":\"not allowlisted or busy\"}");
    return ESP_OK;
  }
  HttpUtils::sendResponse(req, "202 Accepted",
                          "application/json;charset=utf-8",
                          "{\"status\":\"queued\"}");
  return ESP_OK;
}

esp_err_t handleBrinkAllowedReadResult(httpd_req_t* req) {
  HttpUtils::sendResponse(req, "200 OK", "application/json;charset=utf-8",
                          schedule.getAllowedReadResultJson());
  return ESP_OK;
}

esp_err_t handleBrinkAllowedWrite(httpd_req_t* req) {
  cJSON* doc = cJSON_Parse(HttpUtils::readBody(req).c_str());
  cJSON* keyNode =
      cJSON_IsObject(doc) ? cJSON_GetObjectItemCaseSensitive(doc, "key")
                          : nullptr;
  cJSON* valueNode =
      cJSON_IsObject(doc) ? cJSON_GetObjectItemCaseSensitive(doc, "raw_value")
                          : nullptr;
  const std::string key =
      cJSON_IsString(keyNode) && keyNode->valuestring != nullptr
          ? keyNode->valuestring
          : "";
  const bool integerValue =
      cJSON_IsNumber(valueNode) && valueNode->valuedouble == valueNode->valueint;
  const bool queued = integerValue &&
                      schedule.handleAllowedWrite(key, valueNode->valueint);
  if (doc != nullptr) cJSON_Delete(doc);
  if (!queued) {
    HttpUtils::sendResponse(
        req, "403 Forbidden", "application/json;charset=utf-8",
        "{\"status\":\"rejected\",\"reason\":\"not allowlisted, invalid value or busy\"}");
    return ESP_OK;
  }
  HttpUtils::sendResponse(req, "202 Accepted",
                          "application/json;charset=utf-8",
                          "{\"status\":\"queued\"}");
  return ESP_OK;
}

esp_err_t handleBrinkAllowedWriteResult(httpd_req_t* req) {
  HttpUtils::sendResponse(req, "200 OK", "application/json;charset=utf-8",
                          schedule.getAllowedWriteResultJson());
  return ESP_OK;
}

esp_err_t handleBrinkStatus(httpd_req_t* req) {
  HttpUtils::sendResponse(req, "200 OK", "application/json;charset=utf-8",
                          schedule.getBrinkStatusJson());
  return ESP_OK;
}

#if defined(BRINK_SEMANTIC_API)
esp_err_t sendSemanticWrite(httpd_req_t* req, const std::string& key,
                            const int32_t rawValue) {
  if (!schedule.handleAllowedWrite(key, rawValue)) {
    HttpUtils::sendResponse(
        req, "409 Conflict", "application/json;charset=utf-8",
        "{\"status\":\"rejected\",\"reason\":\"invalid value or transaction busy\"}");
    return ESP_OK;
  }
  HttpUtils::sendResponse(req, "202 Accepted",
                          "application/json;charset=utf-8",
                          "{\"status\":\"queued\"}");
  return ESP_OK;
}

esp_err_t handleBrinkSemanticMode(httpd_req_t* req) {
  if (!requireMutationAuth(req)) return ESP_OK;
  cJSON* doc = cJSON_Parse(HttpUtils::readBody(req).c_str());
  cJSON* mode = cJSON_IsObject(doc)
                    ? cJSON_GetObjectItemCaseSensitive(doc, "mode")
                    : nullptr;
  int32_t raw = -1;
  if (cJSON_IsString(mode) && mode->valuestring != nullptr) {
    const std::string value = mode->valuestring;
    if (value == "holiday") raw = 0;
    if (value == "reduced") raw = 1;
    if (value == "normal") raw = 2;
    if (value == "high") raw = 3;
  }
  if (doc != nullptr) cJSON_Delete(doc);
  if (raw < 0) {
    HttpUtils::sendResponse(
        req, "400 Bad Request", "application/json;charset=utf-8",
        "{\"status\":\"rejected\",\"reason\":\"mode must be holiday, reduced, normal or high\"}");
    return ESP_OK;
  }
  return sendSemanticWrite(req, "FanModeAlternative", raw);
}

esp_err_t handleBrinkSemanticProfile(httpd_req_t* req) {
  if (!requireMutationAuth(req)) return ESP_OK;
  cJSON* doc = cJSON_Parse(HttpUtils::readBody(req).c_str());
  cJSON* profile = cJSON_IsObject(doc)
                       ? cJSON_GetObjectItemCaseSensitive(doc, "profile")
                       : nullptr;
  cJSON* flow = cJSON_IsObject(doc)
                    ? cJSON_GetObjectItemCaseSensitive(doc, "flow_m3h")
                    : nullptr;
  const bool integers = cJSON_IsNumber(profile) && cJSON_IsNumber(flow) &&
                        profile->valuedouble == profile->valueint &&
                        flow->valuedouble == flow->valueint;
  const int32_t profileNumber = integers ? profile->valueint : -1;
  const int32_t flowValue = integers ? flow->valueint : -1;
  if (doc != nullptr) cJSON_Delete(doc);
  if (profileNumber < 1 || profileNumber > 3) {
    HttpUtils::sendResponse(
        req, "400 Bad Request", "application/json;charset=utf-8",
        "{\"status\":\"rejected\",\"reason\":\"profile must be 1, 2 or 3; profile 0 is fixed\"}");
    return ESP_OK;
  }
  return sendSemanticWrite(
      req, "AirFlowRateMode" + std::to_string(profileNumber), flowValue);
}

esp_err_t handleBrinkSemanticBypass(httpd_req_t* req) {
  if (!requireMutationAuth(req)) return ESP_OK;
  cJSON* doc = cJSON_Parse(HttpUtils::readBody(req).c_str());
  cJSON* mode = cJSON_IsObject(doc)
                    ? cJSON_GetObjectItemCaseSensitive(doc, "mode")
                    : nullptr;
  int32_t raw = -1;
  if (cJSON_IsString(mode) && mode->valuestring != nullptr) {
    const std::string value = mode->valuestring;
    if (value == "auto") raw = 0;
    if (value == "closed") raw = 1;
    if (value == "open") raw = 2;
  }
  if (doc != nullptr) cJSON_Delete(doc);
  if (raw < 0) {
    HttpUtils::sendResponse(
        req, "400 Bad Request", "application/json;charset=utf-8",
        "{\"status\":\"rejected\",\"reason\":\"mode must be auto, closed or open\"}");
    return ESP_OK;
  }
  return sendSemanticWrite(req, "OperationBypassValve", raw);
}

esp_err_t handleBrinkSemanticScaledSetting(httpd_req_t* req,
                                            const char* jsonKey,
                                            const char* writeKey) {
  if (!requireMutationAuth(req)) return ESP_OK;
  cJSON* doc = cJSON_Parse(HttpUtils::readBody(req).c_str());
  cJSON* value = cJSON_IsObject(doc)
                     ? cJSON_GetObjectItemCaseSensitive(doc, jsonKey)
                     : nullptr;
  const double scaled = cJSON_IsNumber(value) ? value->valuedouble * 10.0 : -1;
  const int32_t raw = static_cast<int32_t>(std::lround(scaled));
  const bool exactHalfDegree = cJSON_IsNumber(value) &&
                               std::fabs(scaled - raw) < 0.0001 && raw % 5 == 0;
  if (doc != nullptr) cJSON_Delete(doc);
  if (!exactHalfDegree) {
    HttpUtils::sendResponse(
        req, "400 Bad Request", "application/json;charset=utf-8",
        "{\"status\":\"rejected\",\"reason\":\"value must use 0.5 degree steps\"}");
    return ESP_OK;
  }
  return sendSemanticWrite(req, writeKey, raw);
}

esp_err_t handleBrinkSemanticBypassTemperature(httpd_req_t* req) {
  return handleBrinkSemanticScaledSetting(req, "temperature_c",
                                          "BypassTemperature");
}

esp_err_t handleBrinkSemanticBypassHysteresis(httpd_req_t* req) {
  return handleBrinkSemanticScaledSetting(req, "hysteresis_c",
                                          "BypassHysteresis");
}

esp_err_t handleBrinkSemanticCapabilities(httpd_req_t* req) {
  const std::string payload =
      std::string("{\"schema_version\":1,\"target_slave\":\"") +
      brink::kTargetSlaveHex + "\",\"target_family\":\"" +
      brink::kTargetFamily +
      "\",\"authentication\":{\"type\":\"bearer\",\"pairing\":\"client_generated_tofu\",\"pairing_window_ms\":300000},\"actions\":{\"set_mode\":[\"holiday\",\"reduced\",\"normal\",\"high\"],\"set_profile_flow\":{\"profiles\":[1,2,3],\"minimum_m3h\":50,\"maximum_m3h\":400,\"step_m3h\":5},\"set_bypass\":[\"auto\",\"closed\",\"open\"],\"set_bypass_temperature\":{\"minimum_c\":15,\"maximum_c\":35,\"step_c\":0.5},\"set_bypass_hysteresis\":{\"minimum_c\":0,\"maximum_c\":5,\"step_c\":0.5}},\"unsupported_selection\":[\"AirFlowRateMode0.write\",\"OperationBypassValve.read\",\"FilterDaysBeforeWarning.read_write\"]}";
  HttpUtils::sendResponse(
      req, "200 OK", "application/json;charset=utf-8", payload);
  return ESP_OK;
}

esp_err_t handleBrinkSemanticCommand(httpd_req_t* req) {
  HttpUtils::sendResponse(req, "200 OK", "application/json;charset=utf-8",
                          schedule.getBrinkSemanticCommandJson());
  return ESP_OK;
}
#endif

esp_err_t handleValuesRead(httpd_req_t* req) {
  cJSON* doc = cJSON_Parse(HttpUtils::readBody(req).c_str());
  if (!cJSON_IsObject(doc)) {
    cJSON* errDoc = cJSON_CreateObject();
    cJSON_AddStringToObject(errDoc, "id", "read");
    cJSON_AddStringToObject(errDoc, "status", "invalid json payload");
    char* printed = cJSON_PrintUnformatted(errDoc);
    std::string payload = printed != nullptr ? printed : "{}";
    if (printed != nullptr) cJSON_free(printed);
    cJSON_Delete(errDoc);
    HttpUtils::sendResponse(req, "200 OK", "application/json;charset=utf-8", payload.c_str());
  } else {
    cJSON* keyNode = cJSON_GetObjectItemCaseSensitive(doc, "key");
    std::string key =
        (cJSON_IsString(keyNode) && keyNode->valuestring != nullptr)
            ? keyNode->valuestring
            : "";
    Command* command = store.findCommand(key);
    if (command != nullptr) {
      command->setLast(0);
      cJSON* resp = cJSON_CreateObject();
      cJSON_AddStringToObject(resp, "id", "read");
      cJSON_AddStringToObject(resp, "status", "requested");
      char* printed = cJSON_PrintUnformatted(resp);
      std::string payload = printed != nullptr ? printed : "{}";
      if (printed != nullptr) cJSON_free(printed);
      cJSON_Delete(resp);
      HttpUtils::sendResponse(req, "200 OK", "application/json;charset=utf-8", payload.c_str());
    } else {
      cJSON* errDoc = cJSON_CreateObject();
      cJSON_AddStringToObject(errDoc, "id", "read");
      cJSON_AddStringToObject(errDoc, "status",
                              (std::string("Key '") + key + "' not found").c_str());
      char* printed = cJSON_PrintUnformatted(errDoc);
      std::string payload = printed != nullptr ? printed : "{}";
      if (printed != nullptr) cJSON_free(printed);
      cJSON_Delete(errDoc);
      HttpUtils::sendResponse(req, "200 OK", "application/json;charset=utf-8", payload.c_str());
    }
  }
  if (doc) cJSON_Delete(doc);
  return ESP_OK;
}

esp_err_t handleDevicesPage(httpd_req_t* req) {
  sendStatic(req, "text/html", devices_html_start);
  return ESP_OK;
}

esp_err_t handleDevices(httpd_req_t* req) {
  HttpUtils::sendResponse(req, "200 OK", "application/json;charset=utf-8",
                          deviceManager.getDevicesJson());
  return ESP_OK;
}

esp_err_t handleDevicesScan(httpd_req_t* req) {
  schedule.handleScan();
  HttpUtils::sendResponse(req, "200 OK", "text/html", "Scan initiated");
  return ESP_OK;
}

esp_err_t handleDevicesScanFull(httpd_req_t* req) {
  schedule.handleScanFull();
  HttpUtils::sendResponse(req, "200 OK", "text/html", "Full scan initiated");
  return ESP_OK;
}

esp_err_t handleDevicesScanVendor(httpd_req_t* req) {
  schedule.handleScanVendor();
  HttpUtils::sendResponse(req, "200 OK", "text/html", "Vendor scan initiated");
  return ESP_OK;
}

esp_err_t handleStatisticsPage(httpd_req_t* req) {
  sendStatic(req, "text/html", statistics_html_start);
  return ESP_OK;
}

esp_err_t handleStatisticsCounter(httpd_req_t* req) {
  HttpUtils::sendResponse(req, "200 OK", "application/json;charset=utf-8",
                          schedule.getCounterJson());
  return ESP_OK;
}

esp_err_t handleStatisticsTiming(httpd_req_t* req) {
  HttpUtils::sendResponse(req, "200 OK", "application/json;charset=utf-8",
                          schedule.getTimingJson());
  return ESP_OK;
}

esp_err_t handleStatisticsReset(httpd_req_t* req) {
  if (!requireMutationAuth(req)) return ESP_OK;
  deviceManager.resetAddresses();
  schedule.resetCounter();
  schedule.resetTiming();
  HttpUtils::sendResponse(req, "200 OK", "text/html", "Statistics reset");
  return ESP_OK;
}

esp_err_t handleLogsPage(httpd_req_t* req) {
  sendStatic(req, "text/html", logs_html_start);
  return ESP_OK;
}

esp_err_t handleLogs(httpd_req_t* req) {
  uint64_t sinceMillis = 0;

  const size_t queryLen = httpd_req_get_url_query_len(req);
  if (queryLen > 0) {
    std::vector<char> query(queryLen + 1, '\0');
    if (httpd_req_get_url_query_str(req, query.data(), query.size()) == ESP_OK) {
      char sinceBuffer[32] = {'\0'};
      if (httpd_query_key_value(query.data(), "since", sinceBuffer,
                                sizeof(sinceBuffer)) == ESP_OK) {
        char* end = nullptr;
        const unsigned long long parsed =
            std::strtoull(sinceBuffer, &end, 10);
        if (end != sinceBuffer && *end == '\0') {
          sinceMillis = static_cast<uint64_t>(parsed);
        }
      }
    }
  }

  HttpUtils::sendResponse(req, "200 OK", "application/json;charset=utf-8",
                          logger.getLogs(sinceMillis));
  return ESP_OK;
}

esp_err_t handleLogsTimeRelation(httpd_req_t* req) {
  HttpUtils::sendResponse(req, "200 OK", "application/json;charset=utf-8",
                          logger.getTimeRelation());
  return ESP_OK;
}
#endif

esp_err_t handleNotFound(httpd_req_t* req) {
  if (!WifiNetworkManager::isStaConnected() &&
      WifiNetworkManager::getMode() != WIFI_MODE_STA) {
    httpd_resp_set_status(req, "302 Found");
    httpd_resp_set_type(req, "text/plain");
    httpd_resp_set_hdr(req, "Location", "/config");
    httpd_resp_send(req, "", 0);
    return ESP_OK;
  }

  HttpUtils::sendResponse(req, "404 Not Found", "text/plain", "Not found");
  return ESP_OK;
}

}  // namespace

httpd_handle_t GetHttpServer() { return configServer; }

bool RegisterUri(const char* uri, httpd_method_t method,
                 esp_err_t (*handler)(httpd_req_t*)) {
  if (configServer == nullptr) {
    logger.error(std::string("HTTP server not started; cannot register ") + uri);
    return false;
  }
  return HttpUtils::registerRoute(configServer, uri, method, handler);
}

void SetupHttpHandlers() {
  if (configServer != nullptr) return;

  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.server_port = 80;
  config.uri_match_fn = httpd_uri_match_wildcard;
  config.max_uri_handlers = 64;
  config.stack_size = 16384;

  if (httpd_start(&configServer, &config) != ESP_OK) {
    logger.error("Failed to start HTTP server");
    return;
  }

  RegisterUri("/common.css", HTTP_GET, handleCommonCss);
  RegisterUri("/common.js", HTTP_GET, handleCommonJs);
  RegisterUri("/", HTTP_GET, handleRoot);
  RegisterUri("/config", HTTP_GET, handleConfigPage);
  RegisterUri("/status", HTTP_GET, handleStatusPage);
  RegisterUri("/adc", HTTP_GET, handleAdcPage);
  RegisterUri("/api/v1/status", HTTP_GET, handleStatusApi);
  RegisterUri("/api/v1/adc/raw", HTTP_GET, handleAdcRaw);
  RegisterUri("/api/v1/adc/enable", HTTP_POST, handleAdcEnable);
  RegisterUri("/api/v1/adc/disable", HTTP_POST, handleAdcDisable);
  RegisterUri("/api/v1/adc/state", HTTP_GET, handleAdcState);
  RegisterUri("/api/v1/wifi/scan", HTTP_POST, handleWifiScan);
  RegisterUri("/upgrade", HTTP_GET, handleUpgradePage);

#if defined(EBUS_INTERNAL)
  RegisterUri("/commands", HTTP_GET, handleCommandsPage);
  RegisterUri("/api/v1/commands", HTTP_GET, handleCommands);
  RegisterUri("/api/v1/commands/evaluate", HTTP_POST, handleCommandsEvaluate);
  RegisterUri("/api/v1/commands/insert", HTTP_POST, handleCommandsInsert);
  RegisterUri("/api/v1/commands/remove", HTTP_POST, handleCommandsRemove);
  RegisterUri("/api/v1/commands/load", HTTP_POST, handleCommandsLoad);
  RegisterUri("/api/v1/commands/save", HTTP_POST, handleCommandsSave);
  RegisterUri("/api/v1/commands/wipe", HTTP_POST, handleCommandsWipe);

  RegisterUri("/cron", HTTP_GET, handleCronPage);
  RegisterUri("/api/v1/cron", HTTP_GET, handleCron);
#if defined(BRINK_PASSIVE_ONLY) || defined(BRINK_READ_ONLY)
  RegisterUri("/api/v1/cron", HTTP_POST, handleActiveBusCommandBlocked);
  RegisterUri("/api/v1/cron/evaluate", HTTP_POST,
              handleActiveBusCommandBlocked);
#else
  RegisterUri("/api/v1/cron", HTTP_POST, handleCronSave);
  RegisterUri("/api/v1/cron/evaluate", HTTP_POST, handleCronEvaluate);
#endif

  RegisterUri("/values", HTTP_GET, handleValuesPage);
  RegisterUri("/api/v1/values", HTTP_GET, handleValues);
#if defined(BRINK_PASSIVE_ONLY) || defined(BRINK_READ_ONLY)
  RegisterUri("/api/v1/values/write", HTTP_POST,
              handleActiveBusCommandBlocked);
  RegisterUri("/api/v1/values/read", HTTP_POST,
              handleActiveBusCommandBlocked);
#else
  RegisterUri("/api/v1/values/write", HTTP_POST, handleValuesWrite);
  RegisterUri("/api/v1/values/read", HTTP_POST, handleValuesRead);
#endif

#if defined(BRINK_READ_ONLY)
#if !defined(BRINK_SEMANTIC_API)
  RegisterUri("/api/v1/brink/read", HTTP_POST, handleBrinkAllowedRead);
  RegisterUri("/api/v1/brink/read", HTTP_GET, handleBrinkAllowedReadResult);
#endif
  RegisterUri("/api/v1/brink/status", HTTP_GET, handleBrinkStatus);
#if defined(BRINK_DIAGNOSTIC_WRITES)
  RegisterUri("/api/v1/brink/write", HTTP_POST, handleBrinkAllowedWrite);
  RegisterUri("/api/v1/brink/write", HTTP_GET,
              handleBrinkAllowedWriteResult);
#endif
#if defined(BRINK_SEMANTIC_API)
  RegisterUri("/api/v1/brink/capabilities", HTTP_GET,
              handleBrinkSemanticCapabilities);
  RegisterUri("/api/v1/brink/command", HTTP_GET,
              handleBrinkSemanticCommand);
  RegisterUri("/api/v1/brink/mode", HTTP_POST, handleBrinkSemanticMode);
  RegisterUri("/api/v1/brink/profile", HTTP_POST, handleBrinkSemanticProfile);
  RegisterUri("/api/v1/brink/bypass", HTTP_POST, handleBrinkSemanticBypass);
  RegisterUri("/api/v1/brink/bypass/temperature", HTTP_POST,
              handleBrinkSemanticBypassTemperature);
  RegisterUri("/api/v1/brink/bypass/hysteresis", HTTP_POST,
              handleBrinkSemanticBypassHysteresis);
#endif
#endif

  RegisterUri("/devices", HTTP_GET, handleDevicesPage);
  RegisterUri("/api/v1/devices", HTTP_GET, handleDevices);
#if defined(BRINK_PASSIVE_ONLY) || defined(BRINK_READ_ONLY)
  RegisterUri("/api/v1/devices/scan", HTTP_POST,
              handleActiveBusCommandBlocked);
  RegisterUri("/api/v1/devices/scan/full", HTTP_POST,
              handleActiveBusCommandBlocked);
  RegisterUri("/api/v1/devices/scan/vendor", HTTP_POST,
              handleActiveBusCommandBlocked);
#else
  RegisterUri("/api/v1/devices/scan", HTTP_POST, handleDevicesScan);
  RegisterUri("/api/v1/devices/scan/full", HTTP_POST, handleDevicesScanFull);
  RegisterUri("/api/v1/devices/scan/vendor", HTTP_POST, handleDevicesScanVendor);
#endif

  RegisterUri("/statistics", HTTP_GET, handleStatisticsPage);
  RegisterUri("/api/v1/statistics/counter", HTTP_GET, handleStatisticsCounter);
  RegisterUri("/api/v1/statistics/timing", HTTP_GET, handleStatisticsTiming);
  RegisterUri("/api/v1/statistics/reset", HTTP_POST, handleStatisticsReset);

  RegisterUri("/logs", HTTP_GET, handleLogsPage);
  RegisterUri("/api/v1/logs", HTTP_GET, handleLogs);
  RegisterUri("/api/v1/logs/time-relation", HTTP_GET, handleLogsTimeRelation);
#endif

  RegisterUri("/restart", HTTP_GET, handleRestart);
}

void SetupHttpFallbackHandlers() {
  if (configServer == nullptr || fallbackHandlersRegistered) return;
  RegisterUri("/*", HTTP_GET, handleNotFound);
  RegisterUri("/*", HTTP_POST, handleNotFound);
  fallbackHandlersRegistered = true;
}
