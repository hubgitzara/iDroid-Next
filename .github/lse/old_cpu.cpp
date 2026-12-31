// SPDX-License-Identifier: GPL-3.0-or-later

#include "old_cpu.h"

#include <asm/hwcap.h>
#include <sys/auxv.h>

namespace idroid::old_cpu {
namespace {
bool g_needed = false;
}  // namespace

void init() {
  g_needed = (getauxval(AT_HWCAP) & HWCAP_ATOMICS) == 0;
}

bool needed() { return g_needed; }
const char* lacks() { return g_needed ? " LSE" : ""; }

bool emulate(mcontext_t& m, uint32_t insn, bool in_image) {
  if (!stubs::known(insn)) return loader::is_stubbed(m.pc, insn);
  const uint64_t to = loader::enter_stub(m.pc, insn, in_image);
  if (to) m.pc = to;
  return to != 0;
}

}  // namespace idroid::old_cpu
