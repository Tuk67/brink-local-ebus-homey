#pragma once

#include <esp_http_server.h>
#include <cstdint>

class BrinkAuth {
 public:
  void begin();
  bool requireBearer(httpd_req_t* req, bool allowDisconnected = false) const;
  bool isDisconnected() const;
  bool isPaired() const;
  bool clearCredential() const;

  esp_err_t handleStatus(httpd_req_t* req) const;
  esp_err_t handlePair(httpd_req_t* req) const;
  esp_err_t handleDisconnect(httpd_req_t* req) const;
  esp_err_t handleReconnect(httpd_req_t* req) const;

 private:
  mutable bool initialPairingAvailable_ = false;
  mutable uint32_t initialPairingUntil_ = 0;
};

extern BrinkAuth brinkAuth;

// In non-semantic builds this deliberately remains a no-op so the upstream
// diagnostic firmware keeps its existing behavior.
bool requireMutationAuth(httpd_req_t* req);
