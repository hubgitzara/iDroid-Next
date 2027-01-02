// SPDX-License-Identifier: GPL-3.0-or-later
// Scalar FEAT_FP16 fallback for ARMv8.0 hosts without HWCAP_FPHP.
// Uses FP64 arithmetic only; no host FP16 instructions are emitted.
#include "fp16.h"

#include <asm/sigcontext.h>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

namespace idroid::fp16 {
namespace {
constexpr uint32_t kFpsrIoc = 1u << 0;
constexpr uint32_t kFpsrDzc = 1u << 1;
constexpr uint32_t kFpsrOfc = 1u << 2;
constexpr uint32_t kFpsrUfc = 1u << 3;
constexpr uint32_t kFpsrIxc = 1u << 4;
constexpr uint32_t kFpsrIdc = 1u << 7;
constexpr uint32_t kFpcrDn = 1u << 25;
constexpr uint32_t kFpcrFz16 = 1u << 19;

fpsimd_context* get_fp_context(mcontext_t& m) {
  auto* p = m.__reserved;
  auto* end = p + sizeof m.__reserved;
  while (static_cast<size_t>(end - p) >= sizeof(_aarch64_ctx)) {
    auto* h = reinterpret_cast<_aarch64_ctx*>(p);
    if (h->size < sizeof *h || (h->size & 15) || h->size > end - p) break;
    if (h->magic == FPSIMD_MAGIC && h->size == sizeof(fpsimd_context))
      return reinterpret_cast<fpsimd_context*>(p);
    p += h->size;
  }
  return nullptr;
}

uint16_t get_h(const fpsimd_context& fp, unsigned r) {
  uint16_t v = 0;
  memcpy(&v, &fp.vregs[r & 31], sizeof v);
  return v;
}
uint64_t get_d(const fpsimd_context& fp, unsigned r) {
  uint64_t v = 0;
  memcpy(&v, &fp.vregs[r & 31], sizeof v);
  return v;
}
void put_h(fpsimd_context& fp, unsigned r, uint16_t v) {
  uint64_t q[2] = {v, 0};
  memcpy(&fp.vregs[r & 31], q, sizeof q);
}
uint64_t read_x(const mcontext_t& m, unsigned r) {
  return r == 31 ? 0 : m.regs[r];
}
void write_x(mcontext_t& m, unsigned r, uint64_t v, bool is64) {
  if (r == 31) return;
  m.regs[r] = is64 ? v : static_cast<uint32_t>(v);
}

uint16_t default_nan(uint32_t fpcr) {
  return (fpcr & kFpcrDn) ? 0x7e00 : 0x7e00;
}
bool is_nan_h(uint16_t h) { return (h & 0x7c00u) == 0x7c00u && (h & 0x03ffu); }
bool is_snan_h(uint16_t h) { return is_nan_h(h) && !(h & 0x0200u); }

double half_to_double(uint16_t h, uint32_t fpcr, uint32_t* flags = nullptr) {
  const bool neg = (h & 0x8000u) != 0;
  const unsigned e = (h >> 10) & 31u;
  const unsigned f = h & 1023u;
  double v;
  if (e == 31) {
    if (f) {
      if (flags && is_snan_h(h)) *flags |= kFpsrIoc;
      v = std::numeric_limits<double>::quiet_NaN();
    } else {
      v = std::numeric_limits<double>::infinity();
    }
  } else if (e == 0) {
    if (!f) {
      v = 0.0;
    } else if (fpcr & kFpcrFz16) {
      v = 0.0;
      if (flags) *flags |= kFpsrIdc;
    } else {
      v = std::ldexp(static_cast<double>(f), -24);
    }
  } else {
    v = std::ldexp(static_cast<double>(1024u + f), static_cast<int>(e) - 25);
  }
  return neg ? -v : v;
}

uint32_t round_unsigned(double x, bool neg, uint32_t mode, bool& inexact) {
  const double base = std::floor(x);
  const double frac = x - base;
  inexact = frac != 0.0;
  double out = base;
  switch (mode & 3u) {
    case 1: if (!neg && inexact) out += 1.0; break;       // +infinity
    case 2: if (neg && inexact) out += 1.0; break;        // -infinity
    case 3: break;                                        // toward zero
    default:
      if (frac > 0.5 || (frac == 0.5 && std::fmod(base, 2.0) != 0.0)) out += 1.0;
      break;                                              // nearest-even
  }
  return out < 0.0 ? 0u : static_cast<uint32_t>(out);
}

uint16_t double_to_half(double value, uint32_t fpcr, uint32_t& flags) {
  const bool neg = std::signbit(value);
  const uint16_t sign = neg ? 0x8000u : 0;
  if (std::isnan(value)) return default_nan(fpcr);
  if (std::isinf(value)) return static_cast<uint16_t>(sign | 0x7c00u);
  const double a = std::fabs(value);
  if (a == 0.0) return sign;

  const uint32_t mode = (fpcr >> 22) & 3u;
  auto overflow = [&]() -> uint16_t {
    flags |= kFpsrOfc | kFpsrIxc;
    bool to_inf = mode == 0 || (mode == 1 && !neg) || (mode == 2 && neg);
    return static_cast<uint16_t>(sign | (to_inf ? 0x7c00u : 0x7bffu));
  };

  int exp2 = 0;
  (void)std::frexp(a, &exp2);
  int e = exp2 - 1;
  if (e > 15) return overflow();

  bool inexact = false;
  if (e >= -14) {
    const double scaled = std::ldexp(a, 10 - e);
    uint32_t mant = round_unsigned(scaled, neg, mode, inexact);
    if (inexact) flags |= kFpsrIxc;
    if (mant >= 2048u) {
      mant = 1024u;
      ++e;
      if (e > 15) return overflow();
    }
    return static_cast<uint16_t>(sign | (static_cast<uint16_t>(e + 15) << 10) |
                                 static_cast<uint16_t>(mant - 1024u));
  }

  const double scaled = std::ldexp(a, 24);
  uint32_t mant = round_unsigned(scaled, neg, mode, inexact);
  if (inexact) flags |= kFpsrIxc | kFpsrUfc;
  if (fpcr & kFpcrFz16) {
    if (mant) flags |= kFpsrUfc;
    return sign;
  }
  if (mant >= 1024u) return static_cast<uint16_t>(sign | 0x0400u);
  return static_cast<uint16_t>(sign | mant);
}

double round_integral(double x, uint32_t mode) {
  const bool neg = std::signbit(x);
  const double a = std::fabs(x);
  const double base = std::floor(a);
  const double frac = a - base;
  double out = base;
  switch (mode & 7u) {
    case 1: if (!neg && frac != 0.0) out += 1.0; break;
    case 2: if (neg && frac != 0.0) out += 1.0; break;
    case 3: break;
    case 4: if (frac >= 0.5) out += 1.0; break;
    default:
      if (frac > 0.5 || (frac == 0.5 && std::fmod(base, 2.0) != 0.0)) out += 1.0;
      break;
  }
  return neg ? -out : out;
}

bool cond_holds(uint64_t pstate, unsigned cond) {
  const bool n = (pstate >> 31) & 1, z = (pstate >> 30) & 1;
  const bool c = (pstate >> 29) & 1, v = (pstate >> 28) & 1;
  bool result;
  switch ((cond >> 1) & 7u) {
    case 0: result = z; break;
    case 1: result = c; break;
    case 2: result = n; break;
    case 3: result = v; break;
    case 4: result = c && !z; break;
    case 5: result = n == v; break;
    case 6: result = n == v && !z; break;
    default: result = true; break;
  }
  return (cond & 1u) && cond != 15u ? !result : result;
}

void set_nzcv(mcontext_t& m, uint64_t nzcv) {
  m.pstate = (m.pstate & ~(0xfull << 28)) | ((nzcv & 0xfu) << 28);
}
uint64_t compare_h(uint16_t ah, uint16_t bh, bool signal, uint32_t fpcr, uint32_t& flags) {
  if (is_snan_h(ah) || is_snan_h(bh) || (signal && (is_nan_h(ah) || is_nan_h(bh))))
    flags |= kFpsrIoc;
  if (is_nan_h(ah) || is_nan_h(bh)) return 3;  // unordered
  const double a = half_to_double(ah, fpcr, &flags), b = half_to_double(bh, fpcr, &flags);
  if (a == b) return 6;  // equal
  return a < b ? 8 : 2;  // less / greater
}

double minmax_h(uint16_t ah, uint16_t bh, bool maximum, bool number,
                uint32_t fpcr, uint32_t& flags) {
  const bool a_nan = is_nan_h(ah), b_nan = is_nan_h(bh);
  if (is_snan_h(ah) || is_snan_h(bh)) flags |= kFpsrIoc;
  if ((!number && (a_nan || b_nan)) || (a_nan && b_nan))
    return std::numeric_limits<double>::quiet_NaN();
  if (a_nan) return half_to_double(bh, fpcr, &flags);
  if (b_nan) return half_to_double(ah, fpcr, &flags);

  const double a = half_to_double(ah, fpcr, &flags), b = half_to_double(bh, fpcr, &flags);
  if (a == 0.0 && b == 0.0) {
    const bool negative = maximum ? (std::signbit(a) && std::signbit(b))
                                  : (std::signbit(a) || std::signbit(b));
    return std::copysign(0.0, negative ? -1.0 : 1.0);
  }
  return maximum ? (a > b ? a : b) : (a < b ? a : b);
}

uint16_t immediate_h(unsigned imm) {
  const unsigned b6 = (imm >> 6) & 1u;
  const unsigned exp = ((b6 ^ 1u) << 4) | (b6 ? 0xcu : 0u) | ((imm >> 4) & 3u);
  return static_cast<uint16_t>(((imm >> 7) << 15) | (exp << 10) | ((imm & 15u) << 6));
}

uint64_t to_integer(double x, bool is_unsigned, bool is64, uint32_t mode, uint32_t& flags) {
  if (std::isnan(x)) {
    flags |= kFpsrIoc;
    return 0;
  }
  if (std::isinf(x)) {
    flags |= kFpsrIoc;
    if (is_unsigned) return std::signbit(x) ? 0 : (is64 ? UINT64_MAX : UINT32_MAX);
    return std::signbit(x) ? (is64 ? (1ull << 63) : (1ull << 31))
                           : (is64 ? 0x7fffffffffffffffull : 0x7fffffffull);
  }
  double rounded = round_integral(x, mode);
  if (rounded != x) flags |= kFpsrIxc;
  const double upper = is64 ? (is_unsigned ? 18446744073709551616.0 : 9223372036854775808.0)
                            : (is_unsigned ? 4294967296.0 : 2147483648.0);
  const double lower = is_unsigned ? 0.0 : -upper;
  if (rounded < lower || rounded >= upper) {
    flags |= kFpsrIoc;
    if (is_unsigned) return rounded < 0 ? 0 : (is64 ? UINT64_MAX : UINT32_MAX);
    if (rounded < 0) return is64 ? (1ull << 63) : (1ull << 31);
    return is64 ? 0x7fffffffffffffffull : 0x7fffffffull;
  }
  if (is_unsigned) return is64 ? static_cast<uint64_t>(rounded) : static_cast<uint32_t>(rounded);
  if (is64) return static_cast<uint64_t>(static_cast<int64_t>(rounded));
  return static_cast<uint32_t>(static_cast<int32_t>(rounded));
}
}  // namespace

bool emulate(mcontext_t& m, uint32_t insn) {
  auto* fp = get_fp_context(m);
  if (!fp) return false;
  const unsigned rd = insn & 31u, rn = (insn >> 5) & 31u, rm = (insn >> 16) & 31u;
  const uint32_t fpcr = fp->fpcr;
  uint32_t flags = 0;

  // AdvSIMD FNEG Vd.4H / Vd.8H, Vn. SpringBoard reports 0x2ef8f800.
  if ((insn & 0xbffffc00u) == 0x2ef8f800u) {
    const unsigned lanes = (insn & (1u << 30)) ? 8u : 4u;
    uint16_t source[8]{};
    memcpy(source, &fp->vregs[rn], lanes * sizeof(uint16_t));
    for (unsigned i = 0; i < lanes; ++i) source[i] ^= 0x8000u;
    memcpy(&fp->vregs[rd], source, lanes * sizeof(uint16_t));
    if (lanes == 4) {
      const uint64_t zero = 0;
      memcpy(reinterpret_cast<uint8_t*>(&fp->vregs[rd]) + 8, &zero, sizeof zero);
    }
    m.pc += 4;
    return true;
  }

  // AdvSIMD FCMEQ Vd.4H / Vd.8H, Vn, Vm. Quiet NaNs compare false;
  // signaling NaNs raise IOC, and FZ16 input handling follows FPCR.
  if ((insn & 0xbfe0fc00u) == 0x0e402400u) {
    const unsigned lanes = (insn & (1u << 30)) ? 8u : 4u;
    uint16_t lhs[8]{}, rhs[8]{}, result[8]{};
    memcpy(lhs, &fp->vregs[rn], lanes * sizeof(uint16_t));
    memcpy(rhs, &fp->vregs[rm], lanes * sizeof(uint16_t));
    for (unsigned i = 0; i < lanes; ++i) {
      const double x = half_to_double(lhs[i], fpcr, &flags);
      const double y = half_to_double(rhs[i], fpcr, &flags);
      if (!is_nan_h(lhs[i]) && !is_nan_h(rhs[i]) && x == y)
        result[i] = 0xffffu;
    }
    memcpy(&fp->vregs[rd], result, lanes * sizeof(uint16_t));
    if (lanes == 4) {
      const uint64_t zero = 0;
      memcpy(reinterpret_cast<uint8_t*>(&fp->vregs[rd]) + 8, &zero, sizeof zero);
    }
    fp->fpsr |= flags;
    m.pc += 4;
    return true;
  }

  // AdvSIMD FCMGT Vd.4H / Vd.8H, Vn, Vm. The Q bit selects four or eight lanes.
  // This is the vector FP16 instruction reported by the iDroid guest SIGILL log.
  if ((insn & 0xbfe0fc00u) == 0x2ec02400u) {
    const unsigned lanes = (insn & (1u << 30)) ? 8u : 4u;
    uint16_t lhs[8]{}, rhs[8]{}, result[8]{};
    memcpy(lhs, &fp->vregs[rn], lanes * sizeof(uint16_t));
    memcpy(rhs, &fp->vregs[rm], lanes * sizeof(uint16_t));
    for (unsigned i = 0; i < lanes; ++i) {
      const double a = half_to_double(lhs[i], fpcr, &flags);
      const double b = half_to_double(rhs[i], fpcr, &flags);
      if (!is_nan_h(lhs[i]) && !is_nan_h(rhs[i]) && a > b)
        result[i] = 0xffffu;
    }
    memcpy(&fp->vregs[rd], result, lanes * sizeof(uint16_t));
    if (lanes == 4) {
      const uint64_t zero = 0;
      memcpy(reinterpret_cast<uint8_t*>(&fp->vregs[rd]) + 8, &zero, sizeof zero);
    }
    fp->fpsr |= flags;
    m.pc += 4;
    return true;
  }

  // FMOV Hd, #imm8
  if ((insn & 0xffe01fe0u) == 0x1ee01000u) {
    put_h(*fp, rd, immediate_h((insn >> 13) & 0xffu));
    m.pc += 4;
    return true;
  }

  // FCMP / FCMPE Hn, Hm or #0.0
  if ((insn & 0xffe0fc07u) == 0x1ee02000u) {
    const unsigned opc = (insn >> 3) & 3u;
    const uint16_t a = get_h(*fp, rn);
    const uint16_t b = (opc & 1u) ? 0 : get_h(*fp, rm);
    set_nzcv(m, compare_h(a, b, (opc & 2u) != 0, fpcr, flags));
    fp->fpsr |= flags;
    m.pc += 4;
    return true;
  }

  // FCCMP / FCCMPE Hn, Hm, #nzcv, cond
  if ((insn & 0xffe00c00u) == 0x1ee00400u) {
    const uint64_t nzcv = cond_holds(m.pstate, (insn >> 12) & 15u)
        ? compare_h(get_h(*fp, rn), get_h(*fp, rm), ((insn >> 4) & 1u) != 0, fpcr, flags)
        : static_cast<uint64_t>(insn & 15u);
    set_nzcv(m, nzcv);
    fp->fpsr |= flags;
    m.pc += 4;
    return true;
  }

  // Scalar one-source operations: FMOV, FABS, FNEG, FSQRT and FRINT.
  if ((insn & 0xffe07c00u) == 0x1ee04000u) {
    const uint16_t raw = get_h(*fp, rn);
    const unsigned op = (insn >> 15) & 0x3fu;
    const double a = op <= 2 ? 0.0 : half_to_double(raw, fpcr, &flags);
    uint16_t result;
    switch (op) {
      case 0: result = raw; break;
      case 1: result = raw & 0x7fffu; break;
      case 2: result = raw ^ 0x8000u; break;
      case 3:
        if (a < 0.0) flags |= kFpsrIoc;
        result = double_to_half(std::sqrt(a), fpcr, flags); break;
      case 8: case 9: case 10: case 11: case 12: case 14: case 15: {
        uint32_t mode = (op == 8 || op == 14 || op == 15) ? ((op == 8) ? 0u : (fpcr >> 22) & 3u)
                       : (op == 9 ? 1u : op == 10 ? 2u : op == 11 ? 3u : 0u);
        double rounded = (op == 12) ? std::copysign(std::floor(std::fabs(a) + 0.5), a)
                                    : round_integral(a, mode);
        // FRINTX (op 14) signals inexact; FRINTI (op 15) does not.
        if (op == 14 && rounded != a) flags |= kFpsrIxc;
        result = double_to_half(rounded, fpcr, flags); break;
      }
      default: return false;
    }
    put_h(*fp, rd, result);
    fp->fpsr |= flags;
    m.pc += 4;
    return true;
  }

  // Scalar two-source operations.
  if ((insn & 0xffe00c00u) == 0x1ee00800u) {
    const uint16_t raw_a = get_h(*fp, rn), raw_b = get_h(*fp, rm);
    const bool input_nan = is_nan_h(raw_a) || is_nan_h(raw_b);
    if (is_snan_h(raw_a) || is_snan_h(raw_b)) flags |= kFpsrIoc;
    const double a = half_to_double(raw_a, fpcr, &flags);
    const double b = half_to_double(raw_b, fpcr, &flags);
    const unsigned op = (insn >> 12) & 15u;
    double result;
    switch (op) {
      case 0: result = a * b; break;
      case 1:
        if (b == 0.0 && a != 0.0 && std::isfinite(a)) flags |= kFpsrDzc;
        if (a == 0.0 && b == 0.0) flags |= kFpsrIoc;
        result = a / b; break;
      case 2: result = a + b; break;
      case 3: result = a - b; break;
      case 4: result = minmax_h(get_h(*fp, rn), get_h(*fp, rm), true, false, fpcr, flags); break;
      case 5: result = minmax_h(get_h(*fp, rn), get_h(*fp, rm), false, false, fpcr, flags); break;
      case 6: result = minmax_h(get_h(*fp, rn), get_h(*fp, rm), true, true, fpcr, flags); break;
      case 7: result = minmax_h(get_h(*fp, rn), get_h(*fp, rm), false, true, fpcr, flags); break;
      case 8: result = -(a * b); break;
      default: return false;
    }
    if (std::isnan(result) && !input_nan) flags |= kFpsrIoc;
    put_h(*fp, rd, double_to_half(result, fpcr, flags));
    fp->fpsr |= flags;
    m.pc += 4;
    return true;
  }

  // FCSEL Hd, Hn, Hm, cond
  if ((insn & 0xffe00c00u) == 0x1ee00c00u) {
    put_h(*fp, rd, cond_holds(m.pstate, (insn >> 12) & 15u) ? get_h(*fp, rn) : get_h(*fp, rm));
    m.pc += 4;
    return true;
  }

  // FMADD/FMSUB/FNMADD/FNMSUB Hd, Hn, Hm, Ha
  if ((insn & 0xffc00000u) == 0x1fc00000u) {
    const unsigned ra = (insn >> 10) & 31u;
    const uint16_t raw_n = get_h(*fp, rn), raw_m = get_h(*fp, rm), raw_a = get_h(*fp, ra);
    const bool input_nan = is_nan_h(raw_n) || is_nan_h(raw_m) || is_nan_h(raw_a);
    if (is_snan_h(raw_n) || is_snan_h(raw_m) || is_snan_h(raw_a)) flags |= kFpsrIoc;
    const bool o1 = (insn >> 21) & 1u, o0 = (insn >> 15) & 1u;
    double x = half_to_double(raw_n, fpcr, &flags);
    const double y = half_to_double(raw_m, fpcr, &flags);
    double addend = half_to_double(raw_a, fpcr, &flags);
    if (o0) addend = -addend;
    if (o1) x = -x;
    const double result = std::fma(x, y, addend);
    if (std::isnan(result) && !input_nan) flags |= kFpsrIoc;
    put_h(*fp, rd, double_to_half(result, fpcr, flags));
    fp->fpsr |= flags;
    m.pc += 4;
    return true;
  }

  // Integer <-> scalar FP16 and FMOV between GPR and H register.
  if ((insn & 0x7fe0fc00u) == 0x1ee00000u) {
    const bool is64 = (insn >> 31) != 0;
    const unsigned rmode = (insn >> 19) & 3u, opc = (insn >> 16) & 7u;
    const uint16_t h = get_h(*fp, rn);
    if (opc <= 1) {
      const uint32_t mode = rmode;
      const uint64_t value = to_integer(half_to_double(h, fpcr, &flags), (opc & 1u) != 0, is64, mode, flags);
      write_x(m, rd, value, is64);
      fp->fpsr |= flags;
      m.pc += 4;
      return true;
    }
    if (rmode == 0) {
      switch (opc) {
        case 2: case 3: {
          const uint64_t raw = read_x(m, rn);
          const double value = opc == 2
              ? static_cast<double>(is64 ? static_cast<int64_t>(raw) : static_cast<int32_t>(raw))
              : static_cast<double>(is64 ? raw : static_cast<uint32_t>(raw));
          put_h(*fp, rd, double_to_half(value, fpcr, flags));
          fp->fpsr |= flags;
          m.pc += 4;
          return true;
        }
        case 4: case 5: {
          const uint64_t value = to_integer(half_to_double(h, fpcr, &flags), (opc & 1u) != 0, is64, 4u, flags);
          write_x(m, rd, value, is64);
          fp->fpsr |= flags;
          m.pc += 4;
          return true;
        }
        case 6:
          write_x(m, rd, h, is64);
          m.pc += 4;
          return true;
        case 7:
          put_h(*fp, rd, static_cast<uint16_t>(read_x(m, rn)));
          m.pc += 4;
          return true;
      }
    }
    return false;
  }

  // Fixed-point <-> scalar FP16 conversions (SCVTF/UCVTF/FCVTZ{S,U}).
  if ((insn & 0x7fe00000u) == 0x1ec00000u) {
    const bool is64 = (insn >> 31) != 0;
    const unsigned rmode = (insn >> 19) & 3u, opc = (insn >> 16) & 7u;
    const unsigned scale = (insn >> 10) & 63u;
    if (!is64 && scale < 32u) return false;
    const int fbits = 64 - static_cast<int>(scale);
    if (rmode == 0 && (opc == 2 || opc == 3)) {
      const uint64_t raw = read_x(m, rn);
      const double integer = opc == 2
          ? static_cast<double>(is64 ? static_cast<int64_t>(raw) : static_cast<int32_t>(raw))
          : static_cast<double>(is64 ? raw : static_cast<uint32_t>(raw));
      put_h(*fp, rd, double_to_half(std::ldexp(integer, -fbits), fpcr, flags));
      fp->fpsr |= flags;
      m.pc += 4;
      return true;
    }
    if (rmode == 3 && (opc == 0 || opc == 1)) {
      const double scaled = std::ldexp(half_to_double(get_h(*fp, rn), fpcr, &flags), fbits);
      const uint64_t value = to_integer(scaled, opc == 1, is64, 3u, flags);
      write_x(m, rd, value, is64);
      fp->fpsr |= flags;
      m.pc += 4;
      return true;
    }
    return false;
  }

  return false;
}
}  // namespace idroid::fp16
