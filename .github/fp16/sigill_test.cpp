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
}  // namespace

int main() {
  struct sigaction action {};
  action.sa_sigaction = handle_sigill;
  action.sa_flags = SA_SIGINFO;
  sigemptyset(&action.sa_mask);
  if (sigaction(SIGILL, &action, nullptr) != 0) return 1;

  alignas(16) const uint16_t lhs4[8] = {
      0x4000u, 0x3c00u, 0x4200u, 0x7e01u, 0u, 0u, 0u, 0u};
  alignas(16) const uint16_t rhs4[8] = {
      0x3c00u, 0x4000u, 0x4200u, 0x3c00u, 0u, 0u, 0u, 0u};
  alignas(16) uint16_t out4[8]{};
  run_fcmgt4(lhs4, rhs4, out4);
  if (handled_sigills != 1 || out4[0] != 0xffffu || out4[1] != 0u ||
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
  if (handled_sigills != 2 || out8[0] != 0xffffu || out8[1] != 0u ||
      out8[2] != 0u || out8[3] != 0xffffu || out8[4] != 0xffffu ||
      out8[5] != 0xffffu || out8[6] != 0xffffu || out8[7] != 0xffffu) {
    std::fprintf(stderr, "8H SIGILL emulation failed (handled=%d)\n",
                 static_cast<int>(handled_sigills));
    return 3;
  }

  std::puts("real SIGILL -> FP16 emulation dispatch passed on Cortex-A53");
  return 0;
}
