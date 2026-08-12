import pathlib
import unittest


ROOT = pathlib.Path(__file__).resolve().parents[1]


class ReadOnlyBuildPolicyTests(unittest.TestCase):
    def read(self, relative: str) -> str:
        return (ROOT / relative).read_text(encoding="utf-8")

    def test_environment_is_compile_time_locked_and_versioned(self):
        ini = self.read("platformio.ini")
        section = ini.split("[env:esp32-c3-brink-readonly]", 1)[1]
        self.assertIn(
            "custom_firmware_version = v8.0-brink-standalone.3-homey-readonly",
            section,
        )
        self.assertIn("-DBRINK_STANDALONE=1", section)
        self.assertIn("-DBRINK_READ_ONLY=1", section)

    def test_policy_excludes_unrestricted_commands_and_writes(self):
        policy = self.read("include/BrinkSafety.hpp")
        self.assertIn("kAllowlistedReadsEnabled = kReadOnly", policy)
        self.assertIn("kActiveBusCommandsEnabled = !kPassiveOnly && !kReadOnly", policy)
        self.assertIn("kWriteCommandsEnabled = !kPassiveOnly && !kReadOnly", policy)
        self.assertIn("kReadOnlySourceAddress = 0x31", policy)

    def test_only_exact_known_read_vectors_are_allowlisted(self):
        schedule = self.read("src/Schedule.cpp")
        catalog = self.read("include/BrinkReadCatalog.hpp")
        for vector in (
            '{"FanMode", {brink::kTargetSlave, 0x40, 0x22, 0x01, 0x01}}',
            '{"BypassStatus", {brink::kTargetSlave, 0x40, 0x22, 0x01, 0x0e}}',
            '{"OutsideTemperature", {brink::kTargetSlave, 0x40, 0x22, 0x01, 0x08}}',
        ):
            self.assertIn(vector, schedule)
        self.assertIn("command[0] != kTargetSlave", catalog)
        self.assertIn("if (!allowedRead && !allowedWrite)", schedule)

    def test_diagnostic_catalog_is_compile_time_gated_and_complete(self):
        ini = self.read("platformio.ini")
        policy = self.read("include/BrinkSafety.hpp")
        catalog = self.read("include/BrinkReadCatalog.hpp")
        self.assertIn("[env:esp32-c3-brink-diag]", ini)
        self.assertIn("-DBRINK_DIAGNOSTIC_READS=1", ini)
        self.assertIn("BRINK_DIAGNOSTIC_READS requires BRINK_READ_ONLY", policy)
        self.assertIn("#if defined(BRINK_DIAGNOSTIC_READS)", catalog)
        self.assertEqual(catalog.count('{"'), 91)
        self.assertIn('{"ErrorHistory", 0x40, 0x90, 0x00, false}', catalog)

    def test_read_errors_are_not_retried(self):
        schedule = self.read("src/Schedule.cpp")
        self.assertIn("Allowlisted transaction bus request failed; no retry", schedule)
        self.assertIn("Allowlisted transaction failed; no retry", schedule)
        self.assertIn('allowedReadState = "timed-out"', schedule)
        self.assertIn("Allowlisted read timed out; no retry", schedule)

    def test_write_diagnostics_are_named_bounded_and_non_retrying(self):
        ini = self.read("platformio.ini")
        policy = self.read("include/BrinkSafety.hpp")
        catalog = self.read("include/BrinkWriteCatalog.hpp")
        schedule = self.read("src/Schedule.cpp")
        http = self.read("src/http.cpp")
        self.assertIn("[env:esp32-c3-brink-wr]", ini)
        self.assertIn("BRINK_DIAGNOSTIC_WRITES requires BRINK_READ_ONLY", policy)
        diagnostic_catalog = catalog.split(
            "kDiagnosticWriteCatalog[]", 1
        )[1].split("};", 1)[0]
        self.assertEqual(diagnostic_catalog.count('{"'), 11)
        self.assertIn(
            '{"AirFlowRateMode1", WriteEncoding::parameter, 0x01, 50, 400, 5}',
            catalog,
        )
        self.assertNotIn('{"FactoryReset"', catalog)
        self.assertIn('allowedWriteState = "timed-out"', schedule)
        self.assertIn('RegisterUri("/api/v1/brink/write", HTTP_POST', http)

    def test_passive_errors_cannot_fail_an_active_read(self):
        schedule = self.read("src/Schedule.cpp")
        correlation = schedule.index("belongsToActiveTransaction")
        active_prefix = schedule.index('rfind("errorActive", 0)', correlation)
        ignore = schedule.index("if (!belongsToActiveTransaction) break;", correlation)
        readonly_failure = schedule.index("Allowlisted transaction failed; no retry", ignore)
        self.assertLess(correlation, active_prefix)
        self.assertLess(active_prefix, ignore)
        self.assertLess(ignore, readonly_failure)

    def test_automatic_polling_is_bounded_and_round_robin(self):
        schedule = self.read("src/Schedule.cpp")
        header = self.read("include/Schedule.hpp")
        self.assertIn(
            '"FanMode", "BypassStatus", "OutsideTemperature"', schedule
        )
        self.assertIn("automaticReadInterval = 15 * 1000", header)
        self.assertIn("enqueueAutomaticRead(currentMillis)", schedule)
        self.assertIn("activeCommand != nullptr || !commandQueue.empty()", schedule)

    def test_readable_cached_status_endpoint_exists(self):
        schedule = self.read("src/Schedule.cpp")
        http = self.read("src/http.cpp")
        for field in (
            '"fan_mode"',
            '"bypass_status"',
            '"outside_temperature_c"',
            '"poll_interval_ms"',
        ):
            self.assertIn(field, schedule)
        self.assertIn(
            'RegisterUri("/api/v1/brink/status", HTTP_GET, handleBrinkStatus)',
            http,
        )

    def test_reactive_and_incidental_responses_are_disabled(self):
        schedule = self.read("src/Schedule.cpp")
        self.assertIn("!defined(BRINK_READ_ONLY)", schedule)
        self.assertIn("if (brink::kActiveBusCommandsEnabled &&", schedule)

    def test_general_http_routes_remain_blocked(self):
        http = self.read("src/http.cpp")
        self.assertGreaterEqual(
            http.count("defined(BRINK_PASSIVE_ONLY) || defined(BRINK_READ_ONLY)"),
            3,
        )
        self.assertIn('RegisterUri("/api/v1/brink/read", HTTP_POST', http)

    def test_runtime_source_address_is_forced_to_31(self):
        main = self.read("src/main.cpp")
        self.assertGreaterEqual(main.count("brink::kReadOnlySourceAddress"), 2)
        self.assertIn("Effective_eBUS_Source_Address", main)


if __name__ == "__main__":
    unittest.main()
