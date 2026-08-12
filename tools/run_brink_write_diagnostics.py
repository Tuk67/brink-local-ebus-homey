#!/usr/bin/env python3
"""Exercise only the bounded operational writes and restore every setting."""

import argparse
import json
import time
import urllib.error
import urllib.request
from datetime import datetime, timezone
from pathlib import Path


TERMINAL = {
    "complete",
    "timed-out",
    "bus-request-failed",
    "send-failed",
    "send-rejected",
}


def http_json(url, method="GET", payload=None, timeout=5):
    data = None if payload is None else json.dumps(payload).encode()
    headers = {} if payload is None else {"Content-Type": "application/json"}
    request = urllib.request.Request(url, data=data, headers=headers, method=method)
    try:
        with urllib.request.urlopen(request, timeout=timeout) as response:
            return response.status, json.loads(response.read().decode())
    except urllib.error.HTTPError as error:
        body = error.read().decode()
        try:
            body = json.loads(body)
        except json.JSONDecodeError:
            body = {"raw": body}
        return error.code, body


class Brink:
    def __init__(self, host):
        self.base = f"http://{host}/api/v1/brink"

    def _wait(self, operation, key):
        for _ in range(100):
            time.sleep(0.1)
            status, result = http_json(f"{self.base}/{operation}")
            if status != 200:
                raise RuntimeError(f"{operation} result HTTP {status}")
            if result.get("key") == key and result.get("state") in TERMINAL:
                return result
        raise RuntimeError(f"{operation} result timeout for {key}")

    def read(self, key):
        for _ in range(100):
            status, result = http_json(
                f"{self.base}/read", "POST", {"key": key}
            )
            if status == 202:
                return self._wait("read", key)
            if status != 403:
                raise RuntimeError(f"read {key} HTTP {status}: {result}")
            time.sleep(0.2)
        raise RuntimeError(f"read busy timeout for {key}")

    def write(self, key, raw_value):
        status, result = http_json(
            f"{self.base}/write",
            "POST",
            {"key": key, "raw_value": raw_value},
        )
        if status != 202:
            raise RuntimeError(f"write {key}={raw_value} HTTP {status}: {result}")
        return self._wait("write", key)


def current_word(result, signed=False):
    slave = bytes.fromhex(result.get("slave", ""))
    if len(slave) < 3 or slave[0] < 2:
        raise RuntimeError(f"invalid read response: {result}")
    return int.from_bytes(slave[1:3], "big", signed=signed)


def require_complete(result, label):
    if result.get("state") != "complete":
        raise RuntimeError(f"{label}: {result}")


def parameter_test(brink, key, delta, signed=False):
    record = {"key": key, "kind": "parameter", "restored": False}
    before = brink.read(key)
    require_complete(before, f"read-before {key}")
    original = current_word(before, signed)
    target = original + delta
    record.update(read_before=before, original=original, target=target)
    change_accepted = False
    try:
        change = brink.write(key, target)
        change_accepted = True
        record["write_change"] = change
        require_complete(change, f"write-change {key}")
        changed = brink.read(key)
        record["readback_change"] = changed
        require_complete(changed, f"readback-change {key}")
        record["changed_value"] = current_word(changed, signed)
        if record["changed_value"] != target:
            raise RuntimeError(f"change readback mismatch for {key}")
    finally:
        if change_accepted:
            restore = brink.write(key, original)
            record["write_restore"] = restore
            require_complete(restore, f"write-restore {key}")
            restored = brink.read(key)
            record["readback_restore"] = restored
            require_complete(restored, f"readback-restore {key}")
            record["restored_value"] = current_word(restored, signed)
            record["restored"] = record["restored_value"] == original
            if not record["restored"]:
                raise RuntimeError(f"restore readback mismatch for {key}")
    return record


def fan_test(brink, write_key):
    record = {"key": write_key, "kind": "fan", "restored": False}
    before = brink.read("FanMode")
    require_complete(before, "fan read-before")
    original = current_word(before)
    target = 2 if original != 2 else 1
    record.update(read_before=before, original=original, target=target)
    change_accepted = False
    try:
        change = brink.write(write_key, target)
        change_accepted = True
        record["write_change"] = change
        require_complete(change, f"fan change {write_key}")
        changed = brink.read("FanMode")
        record["readback_change"] = changed
        require_complete(changed, "fan readback-change")
        record["changed_value"] = current_word(changed)
    finally:
        if change_accepted:
            # Persistent alternative is the canonical way to restore the mode.
            restore = brink.write("FanModeAlternative", original)
            record["write_restore"] = restore
            require_complete(restore, "fan restore")
            restored = brink.read("FanMode")
            record["readback_restore"] = restored
            require_complete(restored, "fan readback-restore")
            record["restored_value"] = current_word(restored)
            record["restored"] = record["restored_value"] == original
            if not record["restored"]:
                raise RuntimeError(f"fan restore mismatch after {write_key}")
    return record


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--host", required=True)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--only", nargs="*")
    args = parser.parse_args()
    brink = Brink(args.host)

    status_code, device_before = http_json(f"http://{args.host}/api/v1/status")
    runtime = device_before.get("Runtime_Mode", {})
    if status_code != 200 or device_before.get("Firmware", {}).get("Version") != (
        "v8.0-brink-standalone.6-diagnostic-write"
    ):
        raise SystemExit("unexpected diagnostic target")
    if runtime.get("Write_Commands_Enabled") or not runtime.get(
        "Allowlisted_Writes_Enabled"
    ):
        raise SystemExit("write safety policy mismatch")

    tests = [
        ("AirFlowRateMode1", 5, False),
        ("AirFlowRateMode2", 5, False),
        ("AirFlowRateMode3", -5, False),
        ("BypassTemperature", 5, True),
        ("BypassHysteresis", 5, True),
        ("ImbalancePermissible", -1, False),
        ("FixedImbalance", 1, True),
        ("FlowCorrection", 1, False),
    ]
    results = []
    try:
        for key, delta, signed in tests:
            if args.only and key not in args.only:
                continue
            result = parameter_test(brink, key, delta, signed)
            results.append(result)
            print(f"{key}: change verified, restore verified", flush=True)
        for key in ("FanMode", "FanModeAlternative"):
            if args.only and key not in args.only:
                continue
            result = fan_test(brink, key)
            results.append(result)
            print(
                f"{key}: write complete, observed {result['changed_value']}, restored",
                flush=True,
            )
    finally:
        report = {
            "schema": "brink-write-diagnostics/v1",
            "created_utc": datetime.now(timezone.utc).isoformat(),
            "target": args.host,
            "device_before": device_before,
            "results": results,
        }
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_text(
            json.dumps(report, indent=2, ensure_ascii=False) + "\n",
            encoding="utf-8",
        )


if __name__ == "__main__":
    main()
