// SPDX-License-Identifier: GPL-3.0-or-later
// Host-side regression tests for the scalar FP16 signal-context emulator.
// The small headers in test_include provide the AArch64 context layout.
#include "fp16.h"

#include <asm/sigcontext.h>

#include <cassert>
#include <cstdint>
#include <cstring>
#include <iostream>

namespace {
void reset(mcontext_t& m) {
  std::memset(&m, 0, sizeof m);
  auto* fp = reinterpret_cast<fpsimd_context*>(m.__reserved);
  fp->head.magic = FPSIMD_MAGIC;
  fp->head.size = sizeof(*fp);
}

fpsimd_context& fp(mcontext_t& m) {
  return *reinterpret_cast<fpsimd_context*>(m.__reserved);
}

void put_h(mcontext_t& m, unsigned reg, uint16_t value) {
  std::memcpy(&fp(m).vregs[reg], &value, sizeof value);
}

uint16_t get_h(const mcontext_t& m, unsigned reg) {
  uint16_t value = 0;
  std::memcpy(&value, &reinterpret_cast<const fpsimd_context*>(m.__reserved)->vregs[reg],
              sizeof value);
  return value;
}

void run(mcontext_t& m, uint32_t instruction) {
  assert(idroid::fp16::emulate(m, instruction));
}
}  // namespace

int main() {
  // Scalar FMOV immediate coverage; the logged SIGILL is a separate AdvSIMD FP16 opcode.
  {
    mcontext_t m{};
    reset(m);
    m.pc = 0x1000;
    run(m, 0x1eee1001u);  // exact logged instruction: fmov h1, #1.0
    assert(get_h(m, 1) == 0x3c00u);
    assert(m.pc == 0x1004u);
  }
  {
    mcontext_t m{};
    reset(m);
    run(m, 0x1ee11001u);  // fmov h1, #3.0
    assert(get_h(m, 1) == 0x4200u);
  }

  // Exact SpringBoard SIGILL: FNEG v0.4h, v0.4h (0x2ef8f800).
  {
    mcontext_t m{};
    reset(m);
    m.pc = 0x3800u;
    const uint16_t source[4] = {0x3c00u, 0xbc00u, 0x0000u, 0x7c00u};
    std::memcpy(&fp(m).vregs[0], source, sizeof source);
    run(m, 0x2ef8f800u);
    uint16_t actual[4]{};
    std::memcpy(actual, &fp(m).vregs[0], sizeof actual);
    assert(actual[0] == 0xbc00u && actual[1] == 0x3c00u &&
           actual[2] == 0x8000u && actual[3] == 0xfc00u);
    assert((fp(m).vregs[0] >> 64) == 0u);
    assert(m.pc == 0x3804u);
  }

  // Exact iconservicesagent SIGILLs: FCMEQ with three logged register forms.
  {
    mcontext_t m{};
    reset(m);
    m.pc = 0x3900u;
    const uint16_t lhs[4] = {0x3c00u, 0x4000u, 0x8000u, 0x7e01u};
    const uint16_t rhs[4] = {0x3c00u, 0x3c00u, 0x0000u, 0x7e01u};
    std::memcpy(&fp(m).vregs[0], lhs, sizeof lhs);
    std::memcpy(&fp(m).vregs[1], rhs, sizeof rhs);
    run(m, 0x0e412400u);  // fcmeq v0.4h, v0.4h, v1.4h
    uint16_t actual[4]{};
    std::memcpy(actual, &fp(m).vregs[0], sizeof actual);
    assert(actual[0] == 0xffffu && actual[1] == 0u &&
           actual[2] == 0xffffu && actual[3] == 0u);
    assert((fp(m).vregs[0] >> 64) == 0u);
    assert(m.pc == 0x3904u);
  }
  {
    mcontext_t m{};
    reset(m);
    const uint16_t lhs[4] = {0x4000u, 0x3c00u, 0x4200u, 0x4400u};
    const uint16_t rhs[4] = {0x4000u, 0x4000u, 0x4200u, 0x4200u};
    std::memcpy(&fp(m).vregs[1], lhs, sizeof lhs);
    std::memcpy(&fp(m).vregs[0], rhs, sizeof rhs);
    run(m, 0x0e402420u);  // fcmeq v0.4h, v1.4h, v0.4h
    assert(get_h(m, 0) == 0xffffu);
    uint16_t actual[4]{};
    std::memcpy(actual, &fp(m).vregs[0], sizeof actual);
    assert(actual[1] == 0u && actual[2] == 0xffffu && actual[3] == 0u);
  }
  {
    mcontext_t m{};
    reset(m);
    const uint16_t lhs[4] = {0x3c00u, 0x4000u, 0x4200u, 0x4400u};
    const uint16_t rhs[4] = {0x3c00u, 0x4000u, 0x4000u, 0x4400u};
    std::memcpy(&fp(m).vregs[8], lhs, sizeof lhs);
    std::memcpy(&fp(m).vregs[0], rhs, sizeof rhs);
    run(m, 0x0e402500u);  // fcmeq v0.4h, v8.4h, v0.4h
    uint16_t actual[4]{};
    std::memcpy(actual, &fp(m).vregs[0], sizeof actual);
    assert(actual[0] == 0xffffu && actual[1] == 0xffffu &&
           actual[2] == 0u && actual[3] == 0xffffu);
  }

  // FCMEQ raises IOC for signaling NaNs but not for quiet NaNs.
  {
    mcontext_t m{};
    reset(m);
    const uint16_t lhs[4] = {0x7c01u, 0x7e01u, 0x3c00u, 0x3c00u};
    const uint16_t rhs[4] = {0x3c00u, 0x3c00u, 0x3c00u, 0x4000u};
    std::memcpy(&fp(m).vregs[0], lhs, sizeof lhs);
    std::memcpy(&fp(m).vregs[1], rhs, sizeof rhs);
    run(m, 0x0e412400u);
    assert((fp(m).fpsr & 1u) != 0);
  }

  // Exact guest SIGILL opcode: FCMGT v0.4h, v12.4h, v10.4h.
  {
    mcontext_t m{};
    reset(m);
    m.pc = 0x4000u;
    const uint16_t lhs[4] = {0x4000u, 0x3c00u, 0x4200u, 0x7e01u}; // 2, 1, 3, qNaN
    const uint16_t rhs[4] = {0x3c00u, 0x4000u, 0x4200u, 0x3c00u}; // 1, 2, 3, 1
    std::memcpy(&fp(m).vregs[12], lhs, sizeof lhs);
    std::memcpy(&fp(m).vregs[10], rhs, sizeof rhs);
    run(m, 0x2eca2580u);
    uint16_t actual[4]{};
    std::memcpy(actual, &fp(m).vregs[0], sizeof actual);
    assert(actual[0] == 0xffffu && actual[1] == 0u &&
           actual[2] == 0u && actual[3] == 0u);
    assert((fp(m).vregs[0] >> 64) == 0u); // 4H form clears the upper half.
    assert(m.pc == 0x4004u);
  }

  // The Q=1 form compares all eight FP16 lanes.
  {
    mcontext_t m{};
    reset(m);
    const uint16_t lhs[8] = {0x4000u, 0x3c00u, 0x4200u, 0x4400u,
                             0x4500u, 0x4600u, 0x4700u, 0x4800u};
    const uint16_t rhs[8] = {0x3c00u, 0x4000u, 0x4200u, 0x4200u,
                             0x4400u, 0x4500u, 0x4600u, 0x4700u};
    std::memcpy(&fp(m).vregs[12], lhs, sizeof lhs);
    std::memcpy(&fp(m).vregs[10], rhs, sizeof rhs);
    run(m, 0x6eca2580u);
    uint16_t actual[8]{};
    std::memcpy(actual, &fp(m).vregs[0], sizeof actual);
    assert(actual[0] == 0xffffu && actual[1] == 0u &&
           actual[2] == 0u && actual[3] == 0xffffu &&
           actual[4] == 0xffffu && actual[5] == 0xffffu &&
           actual[6] == 0xffffu && actual[7] == 0xffffu);
  }

  // A signaling NaN must set IOC during a vector comparison.
  {
    mcontext_t m{};
    reset(m);
    const uint16_t lhs[4] = {0x7c01u, 0x3c00u, 0x3c00u, 0x3c00u};
    const uint16_t rhs[4] = {0x0000u, 0x0000u, 0x0000u, 0x0000u};
    std::memcpy(&fp(m).vregs[12], lhs, sizeof lhs);
    std::memcpy(&fp(m).vregs[10], rhs, sizeof rhs);
    run(m, 0x2eca2580u);
    assert((fp(m).fpsr & 1u) != 0);
  }

  // Q=1 SpringBoard FNEG form: all eight FP16 lanes must be sign-flipped.
  {
    mcontext_t m{};
    reset(m);
    m.pc = 0x3810u;
    const uint16_t source[8] = {0x3c00u, 0xbc00u, 0x0000u, 0x7c00u,
                                0x7e01u, 0xfe01u, 0x0001u, 0x8001u};
    std::memcpy(&fp(m).vregs[0], source, sizeof source);
    run(m, 0x6ef8f800u);  // fneg v0.8h, v0.8h
    uint16_t actual[8]{};
    std::memcpy(actual, &fp(m).vregs[0], sizeof actual);
    for (unsigned i = 0; i < 8; ++i) assert(actual[i] == (source[i] ^ 0x8000u));
    assert(m.pc == 0x3814u);
  }

  // Q=1 FCMEQ form, including destination/source aliasing in v0.
  {
    mcontext_t m{};
    reset(m);
    m.pc = 0x3910u;
    const uint16_t lhs[8] = {0x3c00u, 0x4000u, 0x4200u, 0x4400u,
                             0x8000u, 0x7e01u, 0x7c01u, 0x0001u};
    const uint16_t rhs[8] = {0x3c00u, 0x4000u, 0x4000u, 0x4400u,
                             0x0000u, 0x7e01u, 0x7c01u, 0x0001u};
    std::memcpy(&fp(m).vregs[8], lhs, sizeof lhs);
    std::memcpy(&fp(m).vregs[0], rhs, sizeof rhs);
    run(m, 0x4e402500u);  // fcmeq v0.8h, v8.8h, v0.8h
    uint16_t actual[8]{};
    std::memcpy(actual, &fp(m).vregs[0], sizeof actual);
    const uint16_t expected[8] = {0xffffu, 0xffffu, 0u, 0xffffu,
                                  0xffffu, 0u, 0u, 0xffffu};
    for (unsigned i = 0; i < 8; ++i) assert(actual[i] == expected[i]);
    assert((fp(m).fpsr & 1u) != 0);  // Signaling NaN raises IOC.
    assert(m.pc == 0x3914u);
  }

  // A normal scalar operation still rounds back to the FP16 representation.
  {
    mcontext_t m{};
    reset(m);
    put_h(m, 7, 0x3c00u);  // 1.0
    put_h(m, 8, 0x4000u);  // 2.0
    run(m, 0x1ee828e6u);  // fadd h6, h7, h8
    assert(get_h(m, 6) == 0x4200u);
  }

  // FMSUB is (a * b) - c; FNMADD is -(a * b) + c.
  {
    mcontext_t m{};
    reset(m);
    put_h(m, 5, 0x4000u);  // 2.0
    put_h(m, 6, 0x4200u);  // 3.0
    put_h(m, 7, 0x4400u);  // 4.0
    run(m, 0x1fc69ca4u);  // fmsub h4, h5, h6, h7
    assert(get_h(m, 4) == 0x4000u);
  }
  {
    mcontext_t m{};
    reset(m);
    put_h(m, 9, 0x4000u);   // 2.0
    put_h(m, 10, 0x4200u);  // 3.0
    put_h(m, 11, 0x4800u);  // 8.0
    run(m, 0x1fea2d28u);  // fnmadd h8, h9, h10, h11
    assert(get_h(m, 8) == 0x4000u);
  }

  // FMAX propagates a quiet NaN; FMAXNM chooses the numeric operand.
  {
    mcontext_t m{};
    reset(m);
    put_h(m, 13, 0x7e01u);
    put_h(m, 14, 0x3c00u);
    run(m, 0x1eee49acu);  // fmax h12, h13, h14
    assert(get_h(m, 12) == 0x7e00u);
  }
  {
    mcontext_t m{};
    reset(m);
    put_h(m, 19, 0x7e01u);
    put_h(m, 20, 0x3c00u);
    run(m, 0x1ef46a72u);  // fmaxnm h18, h19, h20
    assert(get_h(m, 18) == 0x3c00u);
  }

  // IEEE signed-zero selection: max chooses +0, min chooses -0.
  {
    mcontext_t m{};
    reset(m);
    put_h(m, 13, 0x8000u);
    put_h(m, 14, 0x0000u);
    run(m, 0x1eee49acu);  // fmax h12, h13, h14
    assert(get_h(m, 12) == 0x0000u);
  }
  {
    mcontext_t m{};
    reset(m);
    put_h(m, 16, 0x8000u);
    put_h(m, 17, 0x0000u);
    run(m, 0x1ef15a0fu);  // fmin h15, h16, h17
    assert(get_h(m, 15) == 0x8000u);
  }

  // FRINTX raises IXC when it rounds; FRINTI leaves IXC clear.
  {
    mcontext_t m{};
    reset(m);
    put_h(m, 1, 0x3e00u);  // 1.5
    run(m, 0x1ee74020u);  // frintx h0, h1
    assert(get_h(m, 0) == 0x4000u);
    assert((fp(m).fpsr & (1u << 4)) != 0);
  }
  {
    mcontext_t m{};
    reset(m);
    put_h(m, 1, 0x3e00u);  // 1.5
    run(m, 0x1ee7c020u);  // frinti h0, h1
    assert(get_h(m, 0) == 0x4000u);
    assert((fp(m).fpsr & (1u << 4)) == 0);
  }

  // FZ16 flushes input subnormals to zero and records IDC.
  {
    mcontext_t m{};
    reset(m);
    put_h(m, 1, 0x0001u);
    fp(m).fpcr = 1u << 19;
    run(m, 0x1ee12820u);  // fadd h0, h1, h1
    assert(get_h(m, 0) == 0x0000u);
    assert((fp(m).fpsr & (1u << 7)) != 0);
  }

  // Signaling NaNs and invalid arithmetic raise IOC.
  {
    mcontext_t m{};
    reset(m);
    put_h(m, 1, 0x7c01u);  // signaling NaN
    put_h(m, 2, 0x3c00u);  // 1.0
    run(m, 0x1ee22820u);  // fadd h0, h1, h2
    assert((fp(m).fpsr & 1u) != 0);
  }
  {
    mcontext_t m{};
    reset(m);
    put_h(m, 1, 0x0000u);  // +0
    put_h(m, 2, 0x7c00u);  // +infinity
    run(m, 0x1ee20820u);  // fmul h0, h1, h2
    assert((fp(m).fpsr & 1u) != 0);
  }

  // Missing context and unsupported opcodes must not advance PC or mutate state.
  {
    mcontext_t m{};
    m.pc = 0x2000u;
    assert(!idroid::fp16::emulate(m, 0x1eee1001u));
    assert(m.pc == 0x2000u);
  }
  {
    mcontext_t m{};
    reset(m);
    m.pc = 0x3000u;
    put_h(m, 3, 0x3555u);
    assert(!idroid::fp16::emulate(m, 0xffffffffu));
    assert(m.pc == 0x3000u);
    assert(get_h(m, 3) == 0x3555u);
  }

  std::cout << "scalar FP16 regression tests passed\n";
  return 0;
}
