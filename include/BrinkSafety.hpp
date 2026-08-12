#pragma once

// Build-time safety policy for the Brink standalone firmware. These flags are
// deliberately compile-time: a retained or malformed NVS setting must never
// be able to turn a passive validation image into an active bus participant.

#if defined(BRINK_PASSIVE_ONLY) && !defined(BRINK_STANDALONE)
#error "BRINK_PASSIVE_ONLY requires BRINK_STANDALONE"
#endif

#if defined(BRINK_READ_ONLY) && !defined(BRINK_STANDALONE)
#error "BRINK_READ_ONLY requires BRINK_STANDALONE"
#endif

#if defined(BRINK_PASSIVE_ONLY) && defined(BRINK_READ_ONLY)
#error "BRINK_PASSIVE_ONLY and BRINK_READ_ONLY are mutually exclusive"
#endif

#if defined(BRINK_DIAGNOSTIC_READS) && !defined(BRINK_READ_ONLY)
#error "BRINK_DIAGNOSTIC_READS requires BRINK_READ_ONLY"
#endif

#if defined(BRINK_DIAGNOSTIC_WRITES) && !defined(BRINK_READ_ONLY)
#error "BRINK_DIAGNOSTIC_WRITES requires BRINK_READ_ONLY"
#endif

#if defined(BRINK_SEMANTIC_API) && !defined(BRINK_READ_ONLY)
#error "BRINK_SEMANTIC_API requires BRINK_READ_ONLY"
#endif

namespace brink {

#if defined(BRINK_STANDALONE)
constexpr bool kStandalone = true;
#else
constexpr bool kStandalone = false;
#endif

#if defined(BRINK_PASSIVE_ONLY)
constexpr bool kPassiveOnly = true;
#else
constexpr bool kPassiveOnly = false;
#endif

#if defined(BRINK_READ_ONLY)
constexpr bool kReadOnly = true;
#else
constexpr bool kReadOnly = false;
#endif

#if defined(BRINK_DIAGNOSTIC_WRITES) || defined(BRINK_SEMANTIC_API)
constexpr bool kAllowlistedWrites = true;
#else
constexpr bool kAllowlistedWrites = false;
#endif

constexpr bool kBridgeWritePortsEnabled = !kStandalone;
constexpr bool kAllowlistedReadsEnabled = kReadOnly;
constexpr bool kActiveBusCommandsEnabled = !kPassiveOnly && !kReadOnly;
constexpr bool kWriteCommandsEnabled = !kPassiveOnly && !kReadOnly;
constexpr uint8_t kReadOnlySourceAddress = 0x31;

#if defined(BRINK_SEMANTIC_API)
constexpr const char* kAllowlistedWriteBuildMode = "standalone-semantic";
#else
constexpr const char* kAllowlistedWriteBuildMode =
    "standalone-diagnostic-write";
#endif

constexpr const char* buildMode() {
  return kPassiveOnly ? "standalone-passive"
                      : (kAllowlistedWrites
                             ? kAllowlistedWriteBuildMode
                             : (kReadOnly
                                    ? "standalone-read-only"
                                    : (kStandalone ? "standalone-active"
                                                   : "bridge")));
}

static_assert(!kPassiveOnly || kStandalone,
              "passive validation builds must also be standalone builds");
static_assert(!kPassiveOnly || !kBridgeWritePortsEnabled,
              "passive validation builds may not expose bridge write ports");
static_assert(!kPassiveOnly || !kActiveBusCommandsEnabled,
              "passive validation builds may not initiate bus traffic");
static_assert(!kReadOnly || !kBridgeWritePortsEnabled,
              "read-only builds may not expose bridge write ports");
static_assert(!kReadOnly || !kWriteCommandsEnabled,
              "read-only builds may not expose write commands");
static_assert(!kReadOnly || !kActiveBusCommandsEnabled,
              "read-only builds may not expose unrestricted bus commands");

}  // namespace brink
