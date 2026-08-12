#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "BrinkTarget.hpp"

namespace brink {

#if defined(BRINK_DIAGNOSTIC_WRITES) || defined(BRINK_SEMANTIC_API)
enum class WriteEncoding { fanMode, fanModeAlternative, parameter };

struct WriteDefinition {
  const char* key;
  WriteEncoding encoding;
  uint8_t id;
  int32_t minimum;
  int32_t maximum;
  int32_t step;
};

inline constexpr WriteDefinition kDiagnosticWriteCatalog[] = {
    {"FanMode", WriteEncoding::fanMode, 0x00, 0, 3, 1},
    {"FanModeAlternative", WriteEncoding::fanModeAlternative, 0x00, 0, 3, 1},
    {"AirFlowRateMode1", WriteEncoding::parameter, 0x01, 50, 400, 5},
    {"AirFlowRateMode2", WriteEncoding::parameter, 0x02, 50, 400, 5},
    {"AirFlowRateMode3", WriteEncoding::parameter, 0x03, 50, 400, 5},
    {"BypassTemperature", WriteEncoding::parameter, 0x04, 150, 350, 5},
    {"BypassHysteresis", WriteEncoding::parameter, 0x30, 0, 50, 5},
    {"OperationBypassValve", WriteEncoding::parameter, 0x1b, 0, 2, 1},
    {"ImbalancePermissible", WriteEncoding::parameter, 0x08, 0, 1, 1},
    {"FixedImbalance", WriteEncoding::parameter, 0x09, -100, 100, 1},
    {"FlowCorrection", WriteEncoding::parameter, 0x3f, 90, 110, 1},
};

inline constexpr WriteDefinition kSemanticWriteCatalog[] = {
    {"FanModeAlternative", WriteEncoding::fanModeAlternative, 0x00, 0, 3, 1},
    {"AirFlowRateMode1", WriteEncoding::parameter, 0x01, 50, 400, 5},
    {"AirFlowRateMode2", WriteEncoding::parameter, 0x02, 50, 400, 5},
    {"AirFlowRateMode3", WriteEncoding::parameter, 0x03, 50, 400, 5},
    {"BypassTemperature", WriteEncoding::parameter, 0x04, 150, 350, 5},
    {"BypassHysteresis", WriteEncoding::parameter, 0x30, 0, 50, 5},
    {"OperationBypassValve", WriteEncoding::parameter, 0x1b, 0, 2, 1},
};

template <size_t N>
inline bool boundedWriteCommand(const WriteDefinition (&catalog)[N],
                                const std::string& key,
                                const int32_t rawValue,
                                std::vector<uint8_t>* command) {
  for (const auto& definition : catalog) {
    if (key != definition.key) continue;
    if (rawValue < definition.minimum || rawValue > definition.maximum ||
        (rawValue - definition.minimum) % definition.step != 0)
      return false;

    const uint16_t word = static_cast<uint16_t>(rawValue);
    switch (definition.encoding) {
      case WriteEncoding::fanMode: {
        const uint32_t value = rawValue == 0
                                   ? 0
                                   : (static_cast<uint32_t>(rawValue) << 16) |
                                         static_cast<uint32_t>(rawValue);
        *command = {kTargetSlave,
                    0x40,
                    0xa1,
                    0x04,
                    static_cast<uint8_t>(value >> 24),
                    static_cast<uint8_t>(value >> 16),
                    static_cast<uint8_t>(value >> 8),
                    static_cast<uint8_t>(value)};
        return true;
      }
      case WriteEncoding::fanModeAlternative:
        *command = {kTargetSlave, 0x40, 0xcb, 0x04, 0x01, 0x01,
                    static_cast<uint8_t>(word >> 8),
                    static_cast<uint8_t>(word)};
        return true;
      case WriteEncoding::parameter:
        *command = {kTargetSlave, 0x40, 0x80, 0x03, definition.id,
                    static_cast<uint8_t>(word >> 8),
                    static_cast<uint8_t>(word)};
        return true;
    }
  }
  return false;
}

inline bool diagnosticWriteCommand(const std::string& key,
                                   const int32_t rawValue,
                                   std::vector<uint8_t>* command) {
  return boundedWriteCommand(kDiagnosticWriteCatalog, key, rawValue, command);
}

inline bool semanticWriteCommand(const std::string& key,
                                 const int32_t rawValue,
                                 std::vector<uint8_t>* command) {
  return boundedWriteCommand(kSemanticWriteCatalog, key, rawValue, command);
}

inline bool isDiagnosticWriteCommand(const std::vector<uint8_t>& command) {
  if (command.size() != 7 && command.size() != 8) return false;
  if (command[0] != kTargetSlave || command[1] != 0x40) return false;
  if (command[2] == 0xa1 && command.size() == 8 && command[3] == 0x04) {
    const uint32_t value = (static_cast<uint32_t>(command[4]) << 24) |
                           (static_cast<uint32_t>(command[5]) << 16) |
                           (static_cast<uint32_t>(command[6]) << 8) |
                           command[7];
    return value == 0x00000000 || value == 0x00010001 ||
           value == 0x00020002 || value == 0x00030003;
  }
  if (command[2] == 0xcb && command.size() == 8 && command[3] == 0x04 &&
      command[4] == 0x01 && command[5] == 0x01 && command[6] == 0x00)
    return command[7] <= 3;
  if (command[2] != 0x80 || command.size() != 7 || command[3] != 0x03)
    return false;
  for (const auto& definition : kDiagnosticWriteCatalog) {
    if (definition.encoding != WriteEncoding::parameter ||
        definition.id != command[4])
      continue;
    const uint16_t word =
        (static_cast<uint16_t>(command[5]) << 8) | command[6];
    const int32_t value = definition.id == 0x09
                              ? static_cast<int16_t>(word)
                              : static_cast<int32_t>(word);
    return value >= definition.minimum && value <= definition.maximum &&
           (value - definition.minimum) % definition.step == 0;
  }
  return false;
}


inline bool isSemanticWriteCommand(const std::vector<uint8_t>& command) {
  for (const auto& definition : kSemanticWriteCatalog) {
    std::vector<uint8_t> expected;
    for (int32_t value = definition.minimum; value <= definition.maximum;
         value += definition.step) {
      if (boundedWriteCommand(kSemanticWriteCatalog, definition.key, value,
                              &expected) && expected == command)
        return true;
    }
  }
  return false;
}
#endif

}  // namespace brink
