// SPDX-License-Identifier: GPL-3.0-or-later
//
// Detect missing FEAT_LSE and route its SIGILL traps to the generated stubs.
// Adapted from Ma7moud3ly/IpaEngine overlay/kernel/old_cpu.cpp
// at 20ffc52ae016d493e7329ec7ee683aae627dd31c.
#include "old_cpu.h"

#include <asm/hwcap.h>
#include <sys/auxv.h>

namespace idroid::old_cpu {

bool needed() {
  static const bool missing = (getauxval(AT_HWCAP) & HWCAP_ATOMICS) == 0;
  return missing;
}

const char* lacks() { return needed() ? " LSE" : ""; }

bool emulate(mcontext_t& m, uint32_t insn, bool in_image) {
  if (!stubs::known(insn)) return loader::is_stubbed(m.pc, insn);
  const uint64_t to = loader::enter_stub(m.pc, insn, in_image);
  if (to) m.pc = to;
  return to != 0;
}

}  // namespace idroid::old_cpu
