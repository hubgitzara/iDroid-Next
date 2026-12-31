#pragma once
#include <stdint.h>

struct _aarch64_ctx {
  uint32_t magic;
  uint32_t size;
};

#define FPSIMD_MAGIC 0x46508001u

struct fpsimd_context {
  struct _aarch64_ctx head;
  uint32_t fpsr;
  uint32_t fpcr;
  __uint128_t vregs[32];
};
