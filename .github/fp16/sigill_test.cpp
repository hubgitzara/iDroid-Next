// SPDX-License-Identifier: GPL-3.0-or-later
// End-to-end SIGILL dispatch test for AdvSIMD FP16 on an ARMv8.0 CPU model.
#include "fp16.h"

#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ucontext.h>
#include <unistd.h>

namespace {
volatile sig_atomic_t handled_sigills = 0;

void handle_sigill(int, siginfo_t*, void* context) {
  auto* uc = static_cast<ucontext_t*>(context);
  auto& m = uc->uc_mcontext;
  uint32_t instruction = 0;
  std::memcpy(&instruction, reinterpret_cast<const void*>(m.pc), sizeof instruction);
  if (!idroid::fp16::emulate(m, instruction)) _exit(90);
  ++handled_sigills;
}

__attribute__((noinline)) uint16_t run_fmov_1() {
  uint32_t value = 0;
  asm volatile(
      ".inst 0x1eee1001\\n"  // fmov h1, #1.0
      "umov %w0, v1.h[0]\\n"
      : "=r"(value)
      :
      : "v1");
  return static_cast<uint16_t>(value);
}

__attribute__((noinline)) uint16_t run_fmov_3() {
  uint32_t value = 0;
  asm volatile(
      ".inst 0x1ee11001\\n"  // fmov h1, #3.0
      "umov %w0, v1.h[0]\\n"
      : "=r"(value)
      :
      : "v1");
  return static_cast<uint16_t>(value);
}

__attribute__((noinline)) void run_fcmgt4(
    const uint16_t* lhs, const uint16_t* rhs, uint16_t* result) {
  asm volatile(
      "ldr q12, [%0]\n"
      "ldr q10, [%1]\n"
      ".inst 0x2eca2580\n"  // fcmgt v0.4h, v12.4h, v10.4h
      "str q0, [%2]\n"
      :
      : "r"(lhs), "r"(rhs), "r"(result)
      : "v0", "v10", "v12", "memory");
}

__attribute__((noinline)) void run_fcmgt8(
    const uint16_t* lhs, const uint16_t* rhs, uint16_t* result) {
  asm volatile(
      "ldr q12, [%0]\n"
      "ldr q10, [%1]\n"
      ".inst 0x6eca2580\n"  // fcmgt v0.8h, v12.8h, v10.8h
      "str q0, [%2]\n"
      :
      : "r"(lhs), "r"(rhs), "r"(result)
      : "v0", "v10", "v12", "memory");
}

__attribute__((noinline)) void run_fneg4(const uint16_t* source, uint16_t* result) {
  asm volatile(
      "ldr q0, [%0]\n"
      ".inst 0x2ef8f800\n"  // fneg v0.4h, v0.4h (SpringBoard)
      "str q0, [%1]\n"
      :
      : "r"(source), "r"(result)
      : "v0", "memory");
}

__attribute__((noinline)) void run_fneg8(const uint16_t* source, uint16_t* result) {
  asm volatile(
      "ldr q0, [%0]\n"
      ".inst 0x6ef8f800\n"  // fneg v0.8h, v0.8h
      "str q0, [%1]\n"
      :
      : "r"(source), "r"(result)
      : "v0", "memory");
}

__attribute__((noinline)) void run_fcmeq8(
    const uint16_t* lhs, const uint16_t* rhs, uint16_t* result) {
  asm volatile(
      "ldr q8, [%0]\n"
      "ldr q0, [%1]\n"
      ".inst 0x4e402500\n"  // fcmeq v0.8h, v8.8h, v0.8h
      "str q0, [%2]\n"
      :
      : "r"(lhs), "r"(rhs), "r"(result)
      : "v0", "v8", "memory");
}

__attribute__((noinline)) void run_fcmeq_v0_v0_v1(
    const uint16_t* lhs, const uint16_t* rhs, uint16_t* result) {
  asm volatile(
      "ldr q0, [%0]\n"
      "ldr q1, [%1]\n"
      ".inst 0x0e412400\n"  // fcmeq v0.4h, v0.4h, v1.4h
      "str q0, [%2]\n"
      :
      : "r"(lhs), "r"(rhs), "r"(result)
      : "v0", "v1", "memory");
}

__attribute__((noinline)) void run_fcmeq_v0_v1_v0(
    const uint16_t* lhs, const uint16_t* rhs, uint16_t* result) {
  asm volatile(
      "ldr q1, [%0]\n"
      "ldr q0, [%1]\n"
      ".inst 0x0e402420\n"  // fcmeq v0.4h, v1.4h, v0.4h
      "str q0, [%2]\n"
      :
      : "r"(lhs), "r"(rhs), "r"(result)
      : "v0", "v1", "memory");
}

__attribute__((noinline)) void run_fcmeq_v0_v8_v0(
    const uint16_t* lhs, const uint16_t* rhs, uint16_t* result) {
  asm volatile(
      "ldr q8, [%0]\n"
      "ldr q0, [%1]\n"
      ".inst 0x0e402500\n"  // fcmeq v0.4h, v8.4h, v0.4h
      "str q0, [%2]\n"
      :
      : "r"(lhs), "r"(rhs), "r"(result)
      : "v0", "v8", "memory");
}

}  // namespace

int main() {
  struct sigaction action {};
  action.sa_sigaction = handle_sigill;
  action.sa_flags = SA_SIGINFO;
  sigemptyset(&action.sa_mask);
  if (sigaction(SIGILL, &action, nullptr) != 0) return 1;

  // Exact scalar FP16 FMOV immediates observed in audiomxd/backboardd logs.
  if (run_fmov_1() != 0x3c00u || handled_sigills != 1) {
    std::fprintf(stderr, "FMOV #1.0 SIGILL emulation failed (handled=%d)\\n",
                 static_cast<int>(handled_sigills));
    return 12;
  }
  if (run_fmov_3() != 0x4200u || handled_sigills != 2) {
    std::fprintf(stderr, "FMOV #3.0 SIGILL emulation failed (handled=%d)\\n",
                 static_cast<int>(handled_sigills));
    return 13;
  }

  alignas(16) const uint16_t lhs4[8] = {
      0x4000u, 0x3c00u, 0x4200u, 0x7e01u, 0u, 0u, 0u, 0u};
  alignas(16) const uint16_t rhs4[8] = {
      0x3c00u, 0x4000u, 0x4200u, 0x3c00u, 0u, 0u, 0u, 0u};
  alignas(16) uint16_t out4[8]{};
  run_fcmgt4(lhs4, rhs4, out4);
  if (handled_sigills != 3 || out4[0] != 0xffffu || out4[1] != 0u ||
      out4[2] != 0u || out4[3] != 0u || out4[4] != 0u ||
      out4[5] != 0u || out4[6] != 0u || out4[7] != 0u) {
    std::fprintf(stderr, "4H SIGILL emulation failed (handled=%d)\n",
                 static_cast<int>(handled_sigills));
    return 2;
  }

  alignas(16) const uint16_t lhs8[8] = {
      0x4000u, 0x3c00u, 0x4200u, 0x4400u, 0x4500u, 0x4600u, 0x4700u, 0x4800u};
  alignas(16) const uint16_t rhs8[8] = {
      0x3c00u, 0x4000u, 0x4200u, 0x4200u, 0x4400u, 0x4500u, 0x4600u, 0x4700u};
  alignas(16) uint16_t out8[8]{};
  run_fcmgt8(lhs8, rhs8, out8);
  if (handled_sigills != 4 || out8[0] != 0xffffu || out8[1] != 0u ||
      out8[2] != 0u || out8[3] != 0xffffu || out8[4] != 0xffffu ||
      out8[5] != 0xffffu || out8[6] != 0xffffu || out8[7] != 0xffffu) {
    std::fprintf(stderr, "8H SIGILL emulation failed (handled=%d)\n",
                 static_cast<int>(handled_sigills));
    return 3;
  }


  alignas(16) const uint16_t fneg_in[8] = {
      0x3c00u, 0xbc00u, 0x0000u, 0x7c00u, 0u, 0u, 0u, 0u};
  alignas(16) uint16_t fneg_out[8]{};
  run_fneg4(fneg_in, fneg_out);
  if (handled_sigills != 5 || fneg_out[0] != 0xbc00u ||
      fneg_out[1] != 0x3c00u || fneg_out[2] != 0x8000u ||
      fneg_out[3] != 0xfc00u || fneg_out[4] != 0u ||
      fneg_out[5] != 0u || fneg_out[6] != 0u || fneg_out[7] != 0u) {
    std::fprintf(stderr, "SpringBoard FNEG SIGILL emulation failed (handled=%d)\n",
                 static_cast<int>(handled_sigills));
    return 4;
  }

  alignas(16) const uint16_t eq_lhs[8] = {
      0x3c00u, 0x4000u, 0x8000u, 0x7e01u, 0u, 0u, 0u, 0u};
  alignas(16) const uint16_t eq_rhs[8] = {
      0x3c00u, 0x3c00u, 0x0000u, 0x7e01u, 0u, 0u, 0u, 0u};
  alignas(16) uint16_t eq_out[8]{};
  run_fcmeq_v0_v0_v1(eq_lhs, eq_rhs, eq_out);
  if (handled_sigills != 8 || eq_out[0] != 0xffffu ||
      eq_out[1] != 0u || eq_out[2] != 0xffffu || eq_out[3] != 0u ||
      eq_out[4] != 0u || eq_out[5] != 0u || eq_out[6] != 0u || eq_out[7] != 0u) {
    std::fprintf(stderr, "iconservicesagent FCMEQ v0,v0,v1 failed (handled=%d)\n",
                 static_cast<int>(handled_sigills));
    return 5;
  }

  alignas(16) const uint16_t eq_lhs2[8] = {
      0x4000u, 0x3c00u, 0x4200u, 0x4400u, 0u, 0u, 0u, 0u};
  alignas(16) const uint16_t eq_rhs2[8] = {
      0x4000u, 0x4000u, 0x4200u, 0x4200u, 0u, 0u, 0u, 0u};
  run_fcmeq_v0_v1_v0(eq_lhs2, eq_rhs2, eq_out);
  if (handled_sigills != 7 || eq_out[0] != 0xffffu ||
      eq_out[1] != 0u || eq_out[2] != 0xffffu || eq_out[3] != 0u ||
      eq_out[4] != 0u || eq_out[5] != 0u || eq_out[6] != 0u || eq_out[7] != 0u) {
    std::fprintf(stderr, "iconservicesagent FCMEQ v0,v1,v0 failed (handled=%d)\n",
                 static_cast<int>(handled_sigills));
    return 6;
  }

  alignas(16) const uint16_t eq_lhs3[8] = {
      0x3c00u, 0x4000u, 0x4200u, 0x4400u, 0u, 0u, 0u, 0u};
  alignas(16) const uint16_t eq_rhs3[8] = {
      0x3c00u, 0x4000u, 0x4000u, 0x4400u, 0u, 0u, 0u, 0u};
  run_fcmeq_v0_v8_v0(eq_lhs3, eq_rhs3, eq_out);
  if (handled_sigills != 6 || eq_out[0] != 0xffffu ||
      eq_out[1] != 0xffffu || eq_out[2] != 0u || eq_out[3] != 0xffffu ||
      eq_out[4] != 0u || eq_out[5] != 0u || eq_out[6] != 0u || eq_out[7] != 0u) {
    std::fprintf(stderr, "iconservicesagent FCMEQ v0,v8,v0 failed (handled=%d)\n",
                 static_cast<int>(handled_sigills));
    return 7;
  }

  alignas(16) const uint16_t fneg8_in[8] = {
      0x3c00u, 0xbc00u, 0x0000u, 0x7c00u, 0x7e01u, 0xfe01u, 0x0001u, 0x8001u};
  alignas(16) uint16_t fneg8_out[8]{};
  run_fneg8(fneg8_in, fneg8_out);
  for (unsigned i = 0; i < 8; ++i) {
    if (fneg8_out[i] != (fneg8_in[i] ^ 0x8000u)) {
      std::fprintf(stderr, "8H FNEG SIGILL emulation failed (handled=%d)\n",
                   static_cast<int>(handled_sigills));
      return 8;
    }
  }
  if (handled_sigills != 9) return 9;

  alignas(16) const uint16_t eq_lhs8[8] = {
      0x3c00u, 0x4000u, 0x4200u, 0x4400u, 0x8000u, 0x7e01u, 0x7c01u, 0x0001u};
  alignas(16) const uint16_t eq_rhs8[8] = {
      0x3c00u, 0x4000u, 0x4000u, 0x4400u, 0x0000u, 0x7e01u, 0x7c01u, 0x0001u};
  alignas(16) uint16_t eq_out8[8]{};
  run_fcmeq8(eq_lhs8, eq_rhs8, eq_out8);
  const uint16_t eq_expected8[8] = {0xffffu, 0xffffu, 0u, 0xffffu,
                                    0xffffu, 0u, 0u, 0xffffu};
  if (handled_sigills != 10) return 10;
  for (unsigned i = 0; i < 8; ++i) {
    if (eq_out8[i] != eq_expected8[i]) {
      std::fprintf(stderr, "8H FCMEQ SIGILL emulation failed (handled=%d)\n",
                   static_cast<int>(handled_sigills));
      return 11;
    }
  }

  std::puts("real SIGILL -> FP16 emulation dispatch passed on Cortex-A53 (FMOV, FCMGT, FNEG, FCMEQ; 4H/8H)");
  return 0;
}
