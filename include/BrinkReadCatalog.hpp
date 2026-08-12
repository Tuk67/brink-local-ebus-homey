#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "BrinkTarget.hpp"

namespace brink {

struct ReadDefinition {
  const char* key;
  uint8_t pb;
  uint8_t sb;
  uint8_t id;
  bool indexed;
};

#if defined(BRINK_DIAGNOSTIC_READS)
inline constexpr std::array<ReadDefinition, 91> kDiagnosticReadCatalog = {{
    {"ErrorHistory", 0x40, 0x90, 0x00, false},
    {"FilterMaximumFlow", 0x40, 0x50, 0x1c, true},
    {"FilterUsageDays", 0x40, 0x50, 0x22, true},
    {"FilterUsage", 0x40, 0x50, 0x23, true},
    {"OperatingTime", 0x40, 0x50, 0x24, true},
    {"TotalFlow", 0x40, 0x50, 0x25, true},
    {"FanMode", 0x40, 0x22, 0x01, true},
    {"InletFlowSetting", 0x40, 0x22, 0x09, true},
    {"ExhaustFlowSetting", 0x40, 0x22, 0x0a, true},
    {"ActualInletFlow", 0x40, 0x22, 0x0b, true},
    {"ActualExhaustFlow", 0x40, 0x22, 0x0c, true},
    {"ActualInletfanSpeed", 0x40, 0x22, 0x02, true},
    {"ActualExhaustfanSpeed", 0x40, 0x22, 0x03, true},
    {"PerilexPosition", 0x40, 0x22, 0x05, true},
    {"SwitchPosition", 0x40, 0x22, 0x06, true},
    {"Contact1Position", 0x40, 0x22, 0x1b, true},
    {"Contact2Position", 0x40, 0x22, 0x1c, true},
    {"DipswitchValue", 0x40, 0x22, 0x04, true},
    {"SoftwareVersion", 0x40, 0x22, 0x00, true},
    {"BypassStatus", 0x40, 0x22, 0x0e, true},
    {"BypassCurrent", 0x40, 0x22, 0x0d, true},
    {"PreheaterStatus", 0x40, 0x22, 0x0f, true},
    {"PreheaterPower", 0x40, 0x22, 0x10, true},
    {"PostheaterStatus", 0x40, 0x22, 0x1d, true},
    {"PostheaterPower", 0x40, 0x22, 0x1e, true},
    {"EWTStatus", 0x40, 0x22, 0x1f, true},
    {"FrostStatus", 0x40, 0x22, 0x16, true},
    {"FanStatus", 0x40, 0x22, 0x11, true},
    {"InsideTemperature", 0x40, 0x22, 0x07, true},
    {"OutsideTemperature", 0x40, 0x22, 0x08, true},
    {"OptionTemperature", 0x40, 0x22, 0x1a, true},
    {"FilterNotification", 0x40, 0x22, 0x18, true},
    {"RelativeHumidity", 0x40, 0x22, 0x20, true},
    {"HumidityBoostState", 0x40, 0x22, 0x21, true},
    {"ActualInletPressure", 0x40, 0x22, 0x14, true},
    {"ActualExhaustPressure", 0x40, 0x22, 0x15, true},
    {"EBusSyncGenErrors", 0x40, 0x22, 0x64, true},
    {"CO2Sensor1Status", 0x40, 0x22, 0x28, true},
    {"CO2Sensor1Level", 0x40, 0x22, 0x29, true},
    {"CO2Sensor2Status", 0x40, 0x22, 0x2a, true},
    {"CO2Sensor2Level", 0x40, 0x22, 0x2b, true},
    {"CO2Sensor3Status", 0x40, 0x22, 0x2c, true},
    {"CO2Sensor3Level", 0x40, 0x22, 0x2d, true},
    {"CO2Sensor4Status", 0x40, 0x22, 0x2e, true},
    {"CO2Sensor4Level", 0x40, 0x22, 0x2f, true},
    {"AirFlowRateMode0", 0x40, 0x50, 0x21, true},
    {"AirFlowRateMode1", 0x40, 0x50, 0x01, true},
    {"AirFlowRateMode2", 0x40, 0x50, 0x02, true},
    {"AirFlowRateMode3", 0x40, 0x50, 0x03, true},
    {"BypassTemperature", 0x40, 0x50, 0x04, true},
    {"BypassHysteresis", 0x40, 0x50, 0x30, true},
    {"OperationBypassValve", 0x40, 0x50, 0x1b, true},
    {"CentralHeatingHeatRecovery", 0x40, 0x50, 0x07, true},
    {"ImbalancePermissible", 0x40, 0x50, 0x08, true},
    {"FixedImbalance", 0x40, 0x50, 0x09, true},
    {"ExtraHeaterType", 0x40, 0x50, 0x0a, true},
    {"TemperaturePostheater", 0x40, 0x50, 0x0b, true},
    {"SelectionInput1", 0x40, 0x50, 0x0c, true},
    {"MinimumVoltageInput1", 0x40, 0x50, 0x0d, true},
    {"MaximumVoltageInput1", 0x40, 0x50, 0x0e, true},
    {"ConditionsSwInput1", 0x40, 0x50, 0x0f, true},
    {"SupplyFanModeSwInput1", 0x40, 0x50, 0x10, true},
    {"ExtractFanModeSwInput1", 0x40, 0x50, 0x11, true},
    {"SelectionInput2", 0x40, 0x50, 0x12, true},
    {"MinimumVoltageInput2", 0x40, 0x50, 0x13, true},
    {"MaximumVoltageInput2", 0x40, 0x50, 0x14, true},
    {"ConditionsSwInput2", 0x40, 0x50, 0x15, true},
    {"SupplyFanModeSwInput2", 0x40, 0x50, 0x16, true},
    {"ExtractFanModeSwInput2", 0x40, 0x50, 0x17, true},
    {"GeoHeatExchanger", 0x40, 0x50, 0x18, true},
    {"MinTempGeoHeatExchanger", 0x40, 0x50, 0x19, true},
    {"MaxTempGeoHeatExchanger", 0x40, 0x50, 0x1a, true},
    {"RHSensorPresent", 0x40, 0x50, 0x32, true},
    {"RHSensorSensitivity", 0x40, 0x50, 0x33, true},
    {"BacklightLevel", 0x40, 0x50, 0x1d, true},
    {"CO2Sensor1LowerLimit", 0x40, 0x50, 0x34, true},
    {"CO2Sensor1UpperLimit", 0x40, 0x50, 0x35, true},
    {"CO2Sensor2LowerLimit", 0x40, 0x50, 0x36, true},
    {"CO2Sensor2UpperLimit", 0x40, 0x50, 0x37, true},
    {"CO2Sensor3LowerLimit", 0x40, 0x50, 0x38, true},
    {"CO2Sensor3UpperLimit", 0x40, 0x50, 0x39, true},
    {"CO2Sensor4LowerLimit", 0x40, 0x50, 0x3a, true},
    {"CO2Sensor4UpperLimit", 0x40, 0x50, 0x3b, true},
    {"CO2SensorsActivated", 0x40, 0x50, 0x3c, true},
    {"FlowCorrection", 0x40, 0x50, 0x3f, true},
    {"DefaultPositionSwitch", 0x40, 0x50, 0x40, true},
    {"FilterDaysBeforeWarning", 0x40, 0x50, 0x45, true},
    {"ModbusInterface", 0x40, 0x50, 0x41, true},
    {"ModbusSlaveAddress", 0x40, 0x50, 0x42, true},
    {"ModbusSpeed", 0x40, 0x50, 0x43, true},
    {"ModbusParity", 0x40, 0x50, 0x44, true},
}};

inline bool diagnosticReadCommand(const std::string& key,
                                  std::vector<uint8_t>* command) {
  for (const auto& definition : kDiagnosticReadCatalog) {
    if (key != definition.key) continue;
    *command = {kTargetSlave, definition.pb, definition.sb};
    if (definition.indexed) {
      command->push_back(0x01);
      command->push_back(definition.id);
    } else {
      command->push_back(0x00);
    }
    return true;
  }
  return false;
}

inline bool isDiagnosticReadCommand(const std::vector<uint8_t>& command) {
  for (const auto& definition : kDiagnosticReadCatalog) {
    if (command.size() < 4 || command[0] != kTargetSlave ||
        command[1] != definition.pb || command[2] != definition.sb)
      continue;
    if (!definition.indexed)
      return command.size() == 4 && command[3] == 0x00;
    if (command.size() == 5 && command[3] == 0x01 &&
        command[4] == definition.id)
      return true;
  }
  return false;
}
#endif

}  // namespace brink
