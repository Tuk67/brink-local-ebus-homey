#!/usr/bin/env python3
"""Build a reviewable Markdown capability list from matrix and live results."""

import argparse
import csv
import json
from pathlib import Path


def safety_class(row):
    if row["type"] == "r":
        return "R1" if row["evidence"] == "proven_read" else "R2"
    if row["name"] == "FactoryReset":
        return "X3"
    if row["name"] == "ResetNotifications" or row["name"].startswith("Modbus"):
        return "X2"
    if row["name"] == "FanMode":
        return "W2"
    if row["applicability"] in {
        "hardware_or_installation_dependent",
        "accessory_absent",
        "air_control_panel_not_confirmed",
        "not_applicable_do_not_probe",
        "fixed_watch_anticondensation_mode",
        "unknown_or_conditional",
    }:
        return "X1"
    return "W1"


def parse_number(raw, signed):
    value = int.from_bytes(raw, "big", signed=signed)
    return value


def enum_label(mapping, value):
    for item in mapping.split(";"):
        if "=" not in item:
            continue
        key, label = item.split("=", 1)
        try:
            if int(key, 0) == value:
                return label
        except ValueError:
            pass
    return None


def format_value(value, row):
    mapping = row["values_or_divider"]
    label = enum_label(mapping, value)
    if label is not None:
        return f"{label} ({value})"
    try:
        divider = float(mapping)
    except ValueError:
        divider = 1
    if divider < 0:
        value = value * -divider
        return str(int(value)) if float(value).is_integer() else f"{value:.3f}".rstrip("0").rstrip(".")
    if divider not in (0, 1):
        value = value / divider
        return str(int(value)) if float(value).is_integer() else f"{value:.3f}".rstrip("0").rstrip(".")
    return str(value)


def decode_read(row, result):
    if result is None:
        return "niet uitgevoerd"
    if result["state"] != "complete":
        return f"geen antwoord ({result['state']})"
    slave_hex = result.get("slave", "")
    try:
        slave = bytes.fromhex(slave_hex)
    except ValueError:
        return f"compleet; raw `{slave_hex}`"
    if not slave:
        return "compleet; leeg antwoord"
    payload = slave[1 : 1 + slave[0]]
    signed = row["datatype"] == "SIR"
    if len(payload) == 2:
        value = parse_number(payload, signed)
        decoded = format_value(value, row)
    elif len(payload) == 10:
        values = [
            format_value(parse_number(payload[i : i + 2], signed), row)
            for i in range(0, 10, 2)
        ]
        decoded = "/".join(values) + " (act/min/max/stap/std)"
    else:
        decoded = f"{len(payload)} bytes"
    unit = f" {row['unit']}" if row["unit"] else ""
    return f"{decoded}{unit}; raw `{slave_hex}`"


def write_result(row, klass, live_writes):
    if row["name"] in live_writes:
        return "LIVE OK: " + live_writes[row["name"]]
    if klass.startswith("X"):
        return "bewust niet uitgevoerd"
    evidence = row["evidence"]
    if evidence in {"proven_write", "user_confirmed_write"}:
        return "nog niet opnieuw; eerder reversibel bewezen"
    return "nog niet uitgevoerd"


def esc(value):
    return (
        str(value)
        .replace("Â", "")
        .replace("|", "\\|")
        .replace("\n", " ")
    )


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--matrix", required=True, type=Path)
    parser.add_argument("--reads", required=True, type=Path)
    parser.add_argument("--writes", type=Path)
    parser.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()

    with args.matrix.open(newline="", encoding="utf-8-sig") as handle:
        matrix = list(csv.DictReader(handle))
    live = json.loads(args.reads.read_text(encoding="utf-8"))
    read_results = {item["name"]: item for item in live["results"]}
    live_writes = {}
    if args.writes:
        live_writes = json.loads(args.writes.read_text(encoding="utf-8"))["results"]

    write_summary = (
        f"Van de writes zijn {len(live_writes)} begrensde operationele functies "
        "live gewijzigd en naar de oorspronkelijke waarde hersteld. De overige "
        "writes zijn niet uitgevoerd."
        if live_writes
        else "Writes zijn in deze read-only ronde niet uitgevoerd."
    )
    lines = [
        "# Brink Excellent400: volledige capabilitylijst",
        "",
        "Live leesronde: 2026-08-11. Totaal: 141 definities (91 lezen, 50 "
        "schrijven). Van de reads antwoordden 83 compleet en 8 niet. " + write_summary,
        "",
        "Klassen: R1 = bekende read; R2 = conditionele/onzekere read; W1 = "
        "reversibel operationeel; W2 = tijdelijk operationeel; X1 = fysieke "
        "installatie/accessoire; X2 = reset/service/communicatie; X3 = destructief.",
        "",
        "Vul in de laatste kolom bijvoorbeeld `ja`, `nee` of `later` in. De "
        "Homey-laag wordt daarna alleen voor de gekozen nuttige functies gebouwd.",
        "",
        "| # | R/W | Mogelijkheid | Klasse | Waarde/keuzes | Live test | Gebruiken? |",
        "|---:|:---:|---|:---:|---|---|:---:|",
    ]
    for index, row in enumerate(matrix, start=1):
        klass = safety_class(row)
        possibilities = row["values_or_divider"] or row["unit"] or "-"
        if row["type"] == "r":
            test = decode_read(row, read_results.get(row["name"]))
        else:
            test = write_result(row, klass, live_writes)
        lines.append(
            "| {index} | {kind} | {name} | {klass} | {possibilities} | {test} | [ ] |".format(
                index=index,
                kind="Lezen" if row["type"] == "r" else "Schrijven",
                name=esc(row["name"]),
                klass=klass,
                possibilities=esc(possibilities),
                test=esc(test),
            )
        )

    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text("\n".join(lines) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
