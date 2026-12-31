#pragma once

#include <cstdint>

namespace idroid::lse {

enum class Kind : uint8_t { kAtomicRmw, kCompareSwap, kCompareSwapPair };
enum class RmwOp : uint8_t { kAdd, kClear, kXor, kSet, kSignedMax, kSignedMin, kUnsignedMax, kUnsignedMin };
enum class AtomicOp : uint8_t { kNone, kSwap };

// Pure instruction decoder. It intentionally does not touch guest memory or registers.
// Keeping decode separate makes the bit layout independently testable before emulation
// is wired into the SIGILL path.
struct Decoded {
  Kind kind{};
  uint8_t element_size{};  // bytes: 1, 2, 4, or 8
  uint8_t rs{};
  uint8_t rt{};
  uint8_t rn{};
  bool acquire{};
  bool release{};
  RmwOp rmw_op{};
  AtomicOp atomic_op{};
};

[[nodiscard]] constexpr bool decode(uint32_t insn, Decoded* out) noexcept {
  if (out == nullptr) return false;

  Decoded d{};
  d.rs = static_cast<uint8_t>((insn >> 16) & 31u);
  d.rn = static_cast<uint8_t>((insn >> 5) & 31u);
  d.rt = static_cast<uint8_t>(insn & 31u);

  // CASP/CASPA/CASPAL/CASPL. Bit 31 is fixed to zero, bit 30 selects
  // a 32-bit or 64-bit element, and both register-pair starts must be even.
  if ((insn & 0xbfa07c00u) == 0x08207c00u) {
    if ((d.rs & 1u) != 0 || (d.rt & 1u) != 0) return false;
    d.kind = Kind::kCompareSwapPair;
    d.element_size = static_cast<uint8_t>(4u << ((insn >> 30) & 1u));
    d.acquire = (insn & (1u << 22)) != 0;
    d.release = (insn & (1u << 15)) != 0;
    *out = d;
    return true;
  }

  // CASB/CASH/CAS/CASL and their acquire/release variants.
  if ((insn & 0x3fa07c00u) == 0x08a07c00u) {
    d.kind = Kind::kCompareSwap;
    d.element_size = static_cast<uint8_t>(1u << ((insn >> 30) & 3u));
    // CAS acquire is suppressed when the compare/result register is WZR/XZR.
    d.acquire = (insn & (1u << 22)) != 0 && d.rs != 31;
    d.release = (insn & (1u << 15)) != 0;
    *out = d;
    return true;
  }

  // LD<OP>/ST<OP> and SWP families. Operation 0..7 is the LD<OP> family;
  // operation 8 is SWP. Other values are reserved and must not be accepted.
  if ((insn & 0x3f200c00u) == 0x38200000u) {
    const unsigned op = (insn >> 12) & 15u;
    if (op > 8u) return false;
    d.kind = Kind::kAtomicRmw;
    d.element_size = static_cast<uint8_t>(1u << ((insn >> 30) & 3u));
    // LD<OP>/SWP suppress acquire when the old-value destination is WZR/XZR.
    d.acquire = (insn & (1u << 23)) != 0 && d.rt != 31;
    d.release = (insn & (1u << 22)) != 0;
    if (op == 8u) {
      d.atomic_op = AtomicOp::kSwap;
    } else {
      d.rmw_op = static_cast<RmwOp>(op);
    }
    *out = d;
    return true;
  }

  return false;
}

}  // namespace idroid::lse
