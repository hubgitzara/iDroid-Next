#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Keep every FP16 opcode observed in the device logs covered by both test layers."""
from pathlib import Path

root = Path(__file__).resolve().parent
unit = (root / "test.cpp").read_text()
signal = (root / "sigill_test.cpp").read_text()

# Exact SIGILL words from the latest and previous iDroid diagnostic archives.
observed = {
    "0x2ef8f800": "SpringBoard FNEG 4H",
    "0x0e402500": "widget FCMEQ 4H",
    "0x0e402420": "iconservicesagent FCMEQ 4H",
    "0x0e412400": "iconservicesagent FCMEQ 4H",
}
for opcode, label in observed.items():
    if opcode not in unit:
        raise SystemExit(f"{label}: {opcode} missing from unit tests")
    if opcode not in signal:
        raise SystemExit(f"{label}: {opcode} missing from real-SIGILL tests")

# Check the widened Q=1 forms too, so the same decoder path is covered for 8 lanes.
for opcode in ("0x6ef8f800", "0x4e402500"):
    if opcode not in unit or opcode not in signal:
        raise SystemExit(f"8-lane FP16 opcode {opcode} is not covered in both test layers")

print("all device-observed FP16 SIGILL opcodes are covered by unit and signal tests")
