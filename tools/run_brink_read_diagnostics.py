#!/usr/bin/env python3
"""Run the catalogued Brink reads sequentially against diagnostic firmware."""

import argparse
import csv
import json
import time
import urllib.error
import urllib.request
from datetime import datetime, timezone
from pathlib import Path


TERMINAL_STATES = {
    "complete",
    "timed-out",
    "bus-request-failed",
    "send-failed",
    "send-rejected",
}


def request_json(url: str, method: str = "GET", payload=None, timeout=5):
    data = None
    headers = {}
    if payload is not None:
        data = json.dumps(payload).encode("utf-8")
        headers["Content-Type"] = "application/json"
    request = urllib.request.Request(url, data=data, headers=headers, method=method)
    try:
        with urllib.request.urlopen(request, timeout=timeout) as response:
            return response.status, json.loads(response.read().decode("utf-8"))
    except urllib.error.HTTPError as error:
        body = error.read().decode("utf-8")
        try:
            decoded = json.loads(body)
        except json.JSONDecodeError:
            decoded = {"raw": body}
        return error.code, decoded


def load_reads(matrix_path: Path):
    with matrix_path.open(newline="", encoding="utf-8-sig") as handle:
        rows = [row for row in csv.DictReader(handle) if row["type"] == "r"]

    def order(row):
        if row["name"] == "ErrorHistory":
            return (2, row["name"])
        return (0 if row["evidence"] == "proven_read" else 1, row["name"])

    return sorted(rows, key=order)


def run_read(base_url: str, key: str):
    accepted_at = None
    busy_rejections = 0
    for _ in range(100):
        status, body = request_json(
            f"{base_url}/api/v1/brink/read", "POST", {"key": key}
        )
        if status == 202:
            accepted_at = time.monotonic()
            break
        if status != 403 or body.get("reason") != "not allowlisted or busy":
            return {
                "state": "http-rejected",
                "http_status": status,
                "response": body,
                "busy_rejections": busy_rejections,
            }
        busy_rejections += 1
        time.sleep(0.2)

    if accepted_at is None:
        return {"state": "busy-timeout", "busy_rejections": busy_rejections}

    for _ in range(80):
        status, body = request_json(f"{base_url}/api/v1/brink/read")
        if status != 200:
            return {
                "state": "result-http-error",
                "http_status": status,
                "response": body,
                "busy_rejections": busy_rejections,
            }
        if body.get("key") != key:
            return {
                "state": "result-key-mismatch",
                "response": body,
                "busy_rejections": busy_rejections,
            }
        if body.get("state") in TERMINAL_STATES:
            return {
                **body,
                "elapsed_ms": round((time.monotonic() - accepted_at) * 1000),
                "busy_rejections": busy_rejections,
            }
        time.sleep(0.1)

    return {"state": "result-timeout", "busy_rejections": busy_rejections}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--host", required=True)
    parser.add_argument("--matrix", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()

    base_url = f"http://{args.host}"
    status_code, device_before = request_json(f"{base_url}/api/v1/status")
    if status_code != 200:
        raise SystemExit(f"status endpoint returned HTTP {status_code}")
    firmware = device_before.get("Firmware", {}).get("Version")
    runtime = device_before.get("Runtime_Mode", {})
    if firmware != "v8.0-brink-standalone.5-diagnostic-readonly":
        raise SystemExit(f"unexpected firmware: {firmware}")
    if not runtime.get("Read_Only") or runtime.get("Write_Commands_Enabled"):
        raise SystemExit("diagnostic target is not locked read-only")

    results = []
    for index, definition in enumerate(load_reads(args.matrix), start=1):
        outcome = run_read(base_url, definition["name"])
        result = {
            "index": index,
            "name": definition["name"],
            "protocol": definition["protocol"],
            "id": definition["id"],
            "prior_evidence": definition["evidence"],
            "applicability": definition["applicability"],
            **outcome,
        }
        results.append(result)
        print(f"{index:02d}/91 {definition['name']}: {outcome['state']}", flush=True)

    _, device_after = request_json(f"{base_url}/api/v1/status")
    _, brink_after = request_json(f"{base_url}/api/v1/brink/status")
    report = {
        "schema": "brink-read-diagnostics/v1",
        "created_utc": datetime.now(timezone.utc).isoformat(),
        "target": args.host,
        "device_before": device_before,
        "device_after": device_after,
        "brink_after": brink_after,
        "summary": {
            state: sum(1 for item in results if item["state"] == state)
            for state in sorted({item["state"] for item in results})
        },
        "results": results,
    }
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(
        json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8"
    )
    print(json.dumps(report["summary"], sort_keys=True))


if __name__ == "__main__":
    main()
