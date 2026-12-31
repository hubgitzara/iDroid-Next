// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <sys/ucontext.h>
#include <cstdint>

namespace idroid::fp16 {
bool emulate(mcontext_t& m, uint32_t insn);
}
