// SPDX-License-Identifier: GPL-3.0-or-later
//
// Armv8.1 FEAT_LSE atomic instructions on an Armv8.0 processor.
// Adapted from Ma7moud3ly/IpaEngine overlay/kernel/lse.h
// at 20ffc52ae016d493e7329ec7ee683aae627dd31c.
#pragma once

#include <cstddef>
#include <cstdint>

namespace idroid::lse {

inline bool is_ld_op(uint32_t w) { return (w & 0x3f208c00u) == 0x38200000u; }
inline bool is_swp(uint32_t w) { return (w & 0x3f20fc00u) == 0x38208000u; }
inline bool is_cas(uint32_t w) { return (w & 0x3fa07c00u) == 0x08a07c00u; }
inline bool is_casp(uint32_t w) { return (w & 0xbfa17c01u) == 0x08207c00u; }
inline bool is_lse(uint32_t w) { return is_ld_op(w) || is_swp(w) || is_cas(w) || is_casp(w); }

constexpr size_t kStubBytes = 96;
size_t emit_stub(uint32_t* out, uint64_t at, uint64_t site, uint32_t insn);

}  // namespace idroid::lse
