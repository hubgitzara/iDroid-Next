#pragma once
#include <stdint.h>

typedef struct {
  uint64_t regs[31];
  uint64_t sp;
  uint64_t pc;
  uint64_t pstate;
  alignas(16) unsigned char __reserved[4096];
} mcontext_t;
