import pathlib
import unittest


ROOT = pathlib.Path(__file__).resolve().parents[1]


class PassiveBuildPolicyTests(unittest.TestCase):
    def read(self, relative: str) -> str:
        return (ROOT / relative).read_text(encoding="utf-8")

    def test_passive_environment_is_compile_time_locked(self):
        ini = self.read("platformio.ini")
        section = ini.split("[env:esp32-c3-brink-passive]", 1)[1]
        self.assertIn("-DBRINK_STANDALONE=1", section)
        self.assertIn("-DBRINK_PASSIVE_ONLY=1", section)
        self.assertIn("-frandom-seed=esp-ebus-brink-standalone-v1", section)
        self.assertIn("-Wl,--build-id=none", section)

    def test_build_metadata_is_reproducible(self):
        sdkconfig = self.read("sdkconfig.defaults")
        self.assertIn("CONFIG_APP_COMPILE_TIME_DATE=n", sdkconfig)
        self.assertIn("CONFIG_BOOTLOADER_COMPILE_TIME_DATE=n", sdkconfig)
        self.assertIn("CONFIG_MBEDTLS_CERTIFICATE_BUNDLE=n", sdkconfig)

    def test_policy_header_disables_every_write_class(self):
        policy = self.read("include/BrinkSafety.hpp")
        self.assertIn("kBridgeWritePortsEnabled = !kStandalone", policy)
        self.assertIn("kActiveBusCommandsEnabled = !kPassiveOnly && !kReadOnly", policy)
        self.assertIn("kWriteCommandsEnabled = !kPassiveOnly && !kReadOnly", policy)
        self.assertIn("#error \"BRINK_PASSIVE_ONLY requires BRINK_STANDALONE\"", policy)

    def test_byte_bridge_write_ports_are_compile_time_excluded(self):
        manager = self.read("src/ClientManager.cpp")
        bind_guard = manager.index("#if !defined(BRINK_STANDALONE)")
        regular_bind = manager.index("createListenSocket(regularServer)")
        enhanced_bind = manager.index("createListenSocket(enhancedServer)")
        bind_end = manager.index("#else", bind_guard)
        self.assertLess(bind_guard, regular_bind)
        self.assertLess(regular_bind, enhanced_bind)
        self.assertLess(enhanced_bind, bind_end)

        accept_comment = manager.index(
            "A standalone image must never admit an external byte-level writer"
        )
        accept_guard = manager.index("#if !defined(BRINK_STANDALONE)", accept_comment)
        regular_accept = manager.index("make_unique<RegularClient>", accept_guard)
        enhanced_accept = manager.index("make_unique<EnhancedClient>", accept_guard)
        accept_end = manager.index("#endif", accept_guard)
        self.assertLess(accept_guard, regular_accept)
        self.assertLess(regular_accept, enhanced_accept)
        self.assertLess(enhanced_accept, accept_end)

    def test_all_schedule_transmit_paths_converge_on_passive_block(self):
        schedule = self.read("src/Schedule.cpp")
        enqueue = schedule.index("void Schedule::enqueueCommand")
        block = schedule.index("#if defined(BRINK_PASSIVE_ONLY)", enqueue)
        blocked_return = schedule.index("return;", block)
        queue_write = schedule.index("portENTER_CRITICAL(&commandMux)", enqueue)
        self.assertLess(block, blocked_return)
        self.assertLess(blocked_return, queue_write)
        self.assertIn(
            "#if !defined(BRINK_PASSIVE_ONLY) && !defined(BRINK_READ_ONLY)\n"
            "    ebusHandler->setReactive",
            schedule,
        )

    def test_hardware_uart_writes_have_a_final_passive_gate(self):
        bus = self.read("lib/ebus-brinkfix/src/Ebus/FreeRTOS/BusFreeRtos.cpp")
        write_byte = bus.index("void ebus::BusFreeRtos::writeByte")
        write_guard = bus.index("#if defined(BRINK_PASSIVE_ONLY)", write_byte)
        uart_write = bus.index("uart_write_bytes", write_byte)
        write_else = bus.index("#else", write_guard)
        self.assertLess(write_guard, write_else)
        self.assertLess(write_else, uart_write)

        timer = bus.index("bool ebus::BusFreeRtos::onBusIsrTimer")
        timer_guard = bus.index("#if defined(BRINK_PASSIVE_ONLY)", timer)
        timer_return = bus.index("return false;", timer_guard)
        direct_uart = bus.index("uart_ll_write_txfifo", timer)
        timer_else = bus.index("#else", timer_guard)
        self.assertLess(timer_guard, timer_return)
        self.assertLess(timer_return, timer_else)
        self.assertLess(timer_else, direct_uart)

    def test_http_active_routes_are_replaced_by_block_handler(self):
        http = self.read("src/http.cpp")
        for route in (
            "/api/v1/values/write",
            "/api/v1/values/read",
            "/api/v1/devices/scan",
            "/api/v1/devices/scan/full",
            "/api/v1/devices/scan/vendor",
        ):
            route_pos = http.index(f'RegisterUri("{route}"', http.index("#if defined(BRINK_PASSIVE_ONLY)"))
            handler_pos = http.index("handleActiveBusCommandBlocked", route_pos)
            self.assertLess(handler_pos - route_pos, 160, route)

    def test_cron_execution_is_not_started(self):
        main = self.read("src/main.cpp")
        guard = main.index("#if !defined(BRINK_PASSIVE_ONLY)", main.index("cron.loadRules"))
        start = main.index("cron.start()", guard)
        end = main.index("#else", guard)
        self.assertLess(guard, start)
        self.assertLess(start, end)

    def test_status_exposes_effective_safety_mode(self):
        main = self.read("src/main.cpp")
        for field in (
            "Runtime_Mode",
            "Passive_Only",
            "Bridge_Write_Ports_Enabled",
            "Active_Bus_Commands_Enabled",
            "Write_Commands_Enabled",
        ):
            self.assertIn(field, main)


if __name__ == "__main__":
    unittest.main()
