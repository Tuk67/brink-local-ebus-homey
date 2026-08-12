#pragma once

#include <cstdint>

#ifndef BRINK_TARGET_SLAVE
#define BRINK_TARGET_SLAVE 0x7c
#endif

namespace brink {

inline constexpr uint8_t kTargetSlave = BRINK_TARGET_SLAVE;

static_assert(kTargetSlave == 0x3c || kTargetSlave == 0x7c,
              "Unsupported Brink target slave");

#if BRINK_TARGET_SLAVE == 0x3c
inline constexpr const char* kTargetSlaveHex = "3c";
inline constexpr const char* kTargetFamily = "Excellent300";
#elif BRINK_TARGET_SLAVE == 0x7c
inline constexpr const char* kTargetSlaveHex = "7c";
inline constexpr const char* kTargetFamily = "Excellent400";
#endif

}  // namespace brink
