import pathlib
import unittest


ROOT = pathlib.Path(__file__).resolve().parents[1]


class SemanticApiPolicyTests(unittest.TestCase):
    def read(self, relative: str) -> str:
        return (ROOT / relative).read_text(encoding="utf-8")

    def test_semantic_build_is_compile_time_locked(self):
        ini = self.read("platformio.ini")
        policy = self.read("include/BrinkSafety.hpp")
        section = ini.split("[env:esp32-c3-brink-semantic]", 1)[1].split(
            "[env:esp32-c3-brink-semantic-300]", 1
        )[0]
        self.assertIn("v8.0-brink-standalone.11-onboard2", section)
        self.assertIn("-DBRINK_STANDALONE=1", section)
        self.assertIn("-DBRINK_READ_ONLY=1", section)
        self.assertIn("-DBRINK_SEMANTIC_API=1", section)
        self.assertIn("-DBRINK_TARGET_SLAVE=0x7c", section)
        self.assertIn("BRINK_SEMANTIC_API requires BRINK_READ_ONLY", policy)

    def test_300_and_400_builds_have_explicit_distinct_targets(self):
        ini = self.read("platformio.ini")
        target = self.read("include/BrinkTarget.hpp")
        section_300 = ini.split("[env:esp32-c3-brink-semantic-300]", 1)[1].split(
            "[env:esp32-c3-internal-ota]", 1
        )[0]
        self.assertIn("v8.0-brink-standalone.11-onboard2-300", section_300)
        self.assertIn("-DBRINK_TARGET_SLAVE=0x3c", section_300)
        self.assertIn("kTargetSlave == 0x3c || kTargetSlave == 0x7c", target)
        self.assertIn('kTargetSlaveHex = "3c"', target)
        self.assertIn('kTargetSlaveHex = "7c"', target)

    def test_only_selected_proven_writes_are_in_semantic_catalog(self):
        catalog = self.read("include/BrinkWriteCatalog.hpp")
        semantic = catalog.split("kSemanticWriteCatalog[]", 1)[1].split("};", 1)[0]
        for key in (
            "FanModeAlternative",
            "AirFlowRateMode1",
            "AirFlowRateMode2",
            "AirFlowRateMode3",
            "BypassTemperature",
            "BypassHysteresis",
            "OperationBypassValve",
        ):
            self.assertIn(f'{{"{key}"', semantic)
        for blocked in (
            "FanMode\"",
            "AirFlowRateMode0",
            "FilterDaysBeforeWarning",
            "FactoryReset",
            "FlowCorrection",
        ):
            self.assertNotIn(blocked, semantic)

    def test_homey_facing_routes_are_semantic(self):
        http = self.read("src/http.cpp")
        for route in (
            "/api/v1/brink/capabilities",
            "/api/v1/brink/mode",
            "/api/v1/brink/profile",
            "/api/v1/brink/bypass",
            "/api/v1/brink/bypass/temperature",
            "/api/v1/brink/bypass/hysteresis",
            "/api/v1/brink/command",
        ):
            self.assertIn(route, http)
        self.assertIn('value == "reduced"', http)
        self.assertIn('\\"authentication\\":{\\"type\\":\\"bearer\\"', http)
        self.assertIn("profile 0 is fixed", http)
        self.assertIn("#if !defined(BRINK_SEMANTIC_API)", http)
        self.assertIn("handleBrinkSemanticCommand", http)

    def test_command_result_does_not_expose_raw_bus_data(self):
        schedule = self.read("src/Schedule.cpp")
        command = schedule.split(
            "Schedule::getBrinkSemanticCommandJson", 1
        )[1].split("Schedule::queueAllowedRead", 1)[0]
        self.assertIn('"set_profile_flow"', command)
        self.assertIn('"set_bypass_temperature"', command)
        self.assertNotIn('"master"', command)
        self.assertNotIn('"slave"', command)

    def test_http_uploader_matches_raw_binary_ota_contract(self):
        uploader = self.read("upload_http.py")
        self.assertIn("data=f", uploader)
        self.assertIn('"Content-Type": "application/octet-stream"', uploader)
        self.assertIn('"Authorization": f"Bearer {token}"', uploader)
        self.assertIn('BRINK_BEARER_TOKEN', uploader)
        self.assertNotIn("files=", uploader)

    def test_selected_reads_have_fast_and_slow_poll_groups(self):
        schedule = self.read("src/Schedule.cpp")
        header = self.read("include/Schedule.hpp")
        for key in (
            "ActualInletFlow",
            "ActualExhaustFlow",
            "SwitchPosition",
            "InsideTemperature",
            "FilterNotification",
            "DipswitchValue",
            "AirFlowRateMode0",
            "AirFlowRateMode3",
            "BypassTemperature",
            "BypassHysteresis",
        ):
            self.assertIn(f'"{key}"', schedule)
        self.assertIn("automaticReadInterval = 10 * 1000", header)
        self.assertIn("slowAutomaticReadInterval = 60 * 1000", header)
        self.assertIn("priorityReadKey", header)
        self.assertIn('allowedWriteKey == "FanModeAlternative"', schedule)
        self.assertIn('allowedWriteKey == "OperationBypassValve"', schedule)
        self.assertIn("+ 2 * 1000", schedule)

    def test_disconnect_preserves_hash_and_requires_authenticated_recovery(self):
        auth = self.read("src/BrinkAuth.cpp")
        disconnect = auth.split("esp_err_t BrinkAuth::handleDisconnect", 1)[1].split("esp_err_t BrinkAuth::handlePair", 1)[0]
        self.assertEqual(disconnect.count("requireBearer(req, true)"), 2)
        self.assertNotIn("clearCredential", disconnect)
        self.assertNotIn("resetConfig", disconnect)
        self.assertIn("storeDisconnected(true)", disconnect)
        self.assertIn("storeDisconnected(false)", disconnect)
        self.assertIn("if (!isPaired() && !isDisconnected())", auth)
        self.assertIn("!allowDisconnected && isDisconnected()", auth)
        pair = auth.split("esp_err_t BrinkAuth::handlePair", 1)[1]
        self.assertLess(pair.index("if (isDisconnected())"), pair.index("storeHash"))

    def test_semantic_mutations_require_tofu_bearer_pairing(self):
        auth = self.read("src/BrinkAuth.cpp")
        header = self.read("include/BrinkAuth.hpp")
        main = self.read("src/main.cpp")
        config = self.read("src/ConfigManager.cpp")
        upgrade = self.read("src/UpgradeManager.cpp")
        http = self.read("src/http.cpp")
        for expected in (
            'kNamespace[] = "brink-auth"',
            'kTokenHashKey[] = "token_hash"',
            '"Authorization"',
            '"Bearer "',
            "initialPairingAvailable_",
            '"/api/v1/brink/pair"',
            '"/api/v1/brink/auth/status"',
            '"Cache-Control", "no-store"',
        ):
            self.assertIn(expected, auth)
        self.assertIn("constantTimeEqual", auth)
        self.assertIn("extern BrinkAuth brinkAuth", header)
        self.assertIn("brinkAuth.clearCredential()", main)
        self.assertIn('cJSON_GetObjectItemCaseSensitive(doc, "token")', auth)
        self.assertIn("isValidToken", auth)
        self.assertIn("+ 5 * 60 * 1000", auth)
        self.assertIn("#if !defined(BRINK_SEMANTIC_API)", main)
        self.assertGreaterEqual(main.count("mqtt.setEnabled(false)"), 2)
        self.assertGreaterEqual(main.count("mqttha.setEnabled(false)"), 2)
        self.assertGreaterEqual(main.count("#if !defined(BRINK_SEMANTIC_API)"), 3)
        self.assertGreaterEqual(config.count("requireMutationAuth(req)"), 3)
        self.assertGreaterEqual(upgrade.count("requireMutationAuth(req)"), 2)
        self.assertGreaterEqual(http.count("requireMutationAuth(req)"), 14)

    def test_bypass_transition_refresh_is_read_only_and_bounded(self):
        schedule = self.read("src/Schedule.cpp")
        header = self.read("include/Schedule.hpp")
        self.assertIn("bypassRefreshReadsRemaining = 12", schedule)
        self.assertIn('queueAllowedRead("BypassStatus")', schedule)
        self.assertIn("bypassRefreshDue = now + 3 * 1000", schedule)
        self.assertIn("raw == 1 || raw == 2", schedule)
        self.assertIn("--bypassRefreshReadsRemaining", schedule)
        self.assertIn("bypassRefreshReadsRemaining", header)
        refresh = schedule.split("bypassRefreshReadsRemaining = 12", 1)[1]
        self.assertNotIn("handleAllowedWrite", refresh.split("#endif", 1)[0])

    def test_flow_refresh_is_bounded_and_only_queues_measurements(self):
        schedule = self.read("src/Schedule.cpp")
        refresh = schedule.split("// Three extra measured-flow reads", 1)[1].split("#endif", 1)[0]
        self.assertIn('queueAllowedRead("ActualInletFlow")', refresh)
        self.assertIn("--inletRefreshReadsRemaining", refresh)
        self.assertIn("inletRefreshDue = currentMillis + 10 * 1000", refresh)
        self.assertNotIn("handleAllowedWrite", refresh)
        self.assertIn("fanModeCache.valid && fanModeCache.raw != raw", schedule)
        self.assertIn("inletRefreshReadsRemaining = 3", schedule)

    def test_state_contract_exposes_selected_homey_values(self):
        schedule = self.read("src/Schedule.cpp")
        for field in (
            "schema_version",
            "target_slave",
            "target_family",
            "actual_inlet_flow_m3h",
            "actual_exhaust_flow_m3h",
            "switch_position",
            "inside_temperature_c",
            "filter_dirty",
            "device_model",
            "airflow_mode_1_m3h",
            "bypass_temperature_c",
            "bypass_hysteresis_c",
            "unsupported_selection",
        ):
            self.assertIn(f'"{field}"', schedule)


if __name__ == "__main__":
    unittest.main()
