#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Keep every FP16 opcode observed in the device logs covered by both test layers."""
from pathlib import Path

root = Path(__file__).resolve().parent
unit = (root / "test.cpp").read_text()
signal = (root / "sigill_test.cpp").read_text()
decoder = (root / "fp16.cpp").read_text()

# Exact SIGILL words from the latest and previous iDroid diagnostic archives.
observed = {
    "0x2ef8f800": "SpringBoard FNEG 4H",
    "0x1ee11001": "audiomxd scalar FMOV #3.0",
    "0x1eee1001": "backboardd scalar FMOV #1.0",
    "0x0e402500": "widget FCMEQ 4H",
    "0x0e402420": "iconservicesagent FCMEQ 4H",
    "0x0e412400": "iconservicesagent FCMEQ 4H",
    "0x2eca2580": "previously reported FCMGT 4H",
}
for opcode, label in observed.items():
    if opcode not in unit:
        raise SystemExit(f"{label}: {opcode} missing from unit tests")
    if opcode not in signal:
        raise SystemExit(f"{label}: {opcode} missing from real-SIGILL tests")

# Check the widened Q=1 forms too, so the same decoder path is covered for 8 lanes.
for opcode in ("0x6ef8f800", "0x4e402500", "0x6eca2580"):
    if opcode not in unit or opcode not in signal:
        raise SystemExit(f"8-lane FP16 opcode {opcode} is not covered in both test layers")


# Test source coverage is not enough: verify that the decoder itself retains the
# exact instruction families, including Q=0/Q=1 and variable register fields.
decoder_patterns = (
    ("0xffe01fe0u", "0x1ee01000u", "scalar FP16 FMOV immediate"),
    ("0xbffffc00u", "0x2ef8f800u", "AdvSIMD FNEG FP16"),
    ("0xbfe0fc00u", "0x0e402400u", "AdvSIMD FCMEQ FP16"),
    ("0xbfe0fc00u", "0x2ec02400u", "AdvSIMD FCMGT FP16"),
)
for mask, value, label in decoder_patterns:
    pattern = f"(insn & {mask}) == {value}"
    if pattern not in decoder:
        raise SystemExit(f"{label}: decoder pattern missing: {pattern}")

print("all device-observed FP16 SIGILL opcodes are implemented and covered by unit and signal tests")
