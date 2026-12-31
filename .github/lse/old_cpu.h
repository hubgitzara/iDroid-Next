// SPDX-License-Identifier: GPL-3.0-or-later
//
// iOS LSE fallback for Armv8.0 processors. The actual instruction stubs are in kernel/lse.cpp.
// Adapted from Ma7moud3ly/IpaEngine overlay/kernel/old_cpu.h
// at 20ffc52ae016d493e7329ec7ee683aae627dd31c.
#pragma once

#include <sched.h>
#include <ucontext.h>

#include <cstdint>

#include "stubs.h"

namespace idroid::old_cpu {

bool needed();
const char* lacks();
bool emulate(mcontext_t& m, uint32_t insn, bool in_image);

}  // namespace idroid::old_cpu

namespace idroid::loader {

uint64_t enter_stub(uint64_t site, uint32_t insn, bool in_image);
bool is_stubbed(uint64_t site, uint32_t insn);
void reset_code_lock();
void forget_image_stubs();

}  // namespace idroid::loader
