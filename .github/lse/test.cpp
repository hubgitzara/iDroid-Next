// SPDX-License-Identifier: GPL-3.0-or-later
// Host-side regression tests for LSE instruction recognition and stub generation.
#include "lse.h"
#include "pacga.h"
#include "stubs.h"

#include <cassert>
#include <cstdint>
#include <iostream>

namespace idroid::pacga {
bool encode_b(uint64_t from, uint64_t to, uint32_t* out) {
  const __int128 delta = static_cast<__int128>(to) - static_cast<__int128>(from);
  if ((delta & 3) != 0 || delta < -(static_cast<__int128>(1) << 27) ||
      delta >= (static_cast<__int128>(1) << 27))
    return false;
  *out = 0x14000000u | (static_cast<uint32_t>(delta >> 2) & 0x03ffffffu);
  return true;
}
}  // namespace idroid::pacga

namespace {
int32_t branch_target_word_offset(uint32_t insn) {
  int32_t imm = static_cast<int32_t>((insn >> 5) & 0x7ffffu);
  if (imm & (1 << 18)) imm |= ~0x7ffff;
  return imm;
}

void check_stub(uint32_t insn) {
  using namespace idroid;
  assert(lse::is_lse(insn));
  uint32_t words[lse::kStubBytes / sizeof(uint32_t)] = {};
  const uint64_t stub = 0x10000000ull;
  const uint64_t site = 0x10010000ull;
  const size_t bytes = lse::emit_stub(words, stub, site, insn);
  assert(bytes > 0);
  assert(bytes <= lse::kStubBytes);
  assert((bytes & 3u) == 0);

  uint64_t target = 0;
  assert(pacga::decode_b(stub + bytes - 4, words[bytes / 4 - 1], &target));
  assert(target == site + 4);
}
}  // namespace

int main() {
  using namespace idroid;
  // Representative 32-bit LDADD, SWP, CAS and 64-bit CASP instructions.
  constexpr uint32_t ldadd = 0xb8240046u;  // ldadd w4, w6, [x2]
  constexpr uint32_t swp   = 0xb8248046u;  // swp w4, w6, [x2]
  constexpr uint32_t cas   = 0x88a47c46u;  // cas w4, w6, [x2]
  constexpr uint32_t casp  = 0x48247c46u;  // casp x4, x5, x6, x7, [x2]

  assert(lse::is_ld_op(ldadd));
  assert(lse::is_swp(swp));
  assert(lse::is_cas(cas));
  assert(lse::is_casp(casp));
  check_stub(ldadd);
  check_stub(swp);
  check_stub(cas);
  check_stub(casp);

  // A failed CASP compare must branch around the one and only STXP. It must
  // never write the observed old pair back to memory on the mismatch path.
  {
    uint32_t words[lse::kStubBytes / sizeof(uint32_t)] = {};
    constexpr uint64_t stub = 0x10000000ull;
    constexpr uint64_t site = 0x10010000ull;
    const size_t bytes = lse::emit_stub(words, stub, site, casp);
    assert(bytes > 0 && bytes <= lse::kStubBytes);
    const size_t count = bytes / sizeof(uint32_t) - 1;  // omit final branch to site+4
    size_t ldxp_index = count;
    size_t mismatch_index = count;
    unsigned stxp_count = 0;
    for (size_t i = 0; i < count; ++i) {
      if ((words[i] & 0x3f7f0000u) == 0x087f0000u && ldxp_index == count)
        ldxp_index = i;
      if ((words[i] & 0x3f7f0000u) == 0x08200000u) ++stxp_count;
    }
    assert(ldxp_index < count);
    for (size_t i = ldxp_index + 1; i < count; ++i) {
      if ((words[i] & 0x7f000000u) == 0x35000000u) {
        mismatch_index = i;
        break;
      }
    }
    assert(mismatch_index < count);
    assert(branch_target_word_offset(words[mismatch_index]) == 3);
    assert(stxp_count == 1);
    assert(mismatch_index + 3 < count);
    assert((words[mismatch_index + 1] & 0x3f7f0000u) == 0x08200000u);
    assert((words[mismatch_index + 2] & 0x7f000000u) == 0x35000000u);
    // The mismatch branch lands on MOV X4, Xold (ORR X4, XZR, Xold).
    const uint32_t move = words[mismatch_index + 3];
    assert((move & 0xffe0fc00u) == 0xaa000000u);
    assert(((move >> 5) & 31u) == 31u);
    assert((move & 31u) == 4u);
  }

  // If the faulting instruction was replaced between the trap and lookup,
  // report it as unhandled rather than resuming at the same PC indefinitely.
  {
    alignas(4) uint32_t actual_instruction = 0xd503201fu;  // NOP, not LDADD
    stubs::Sites sites({nullptr, nullptr});
    const uint64_t site = reinterpret_cast<uint64_t>(&actual_instruction);
    assert(sites.enter(site, ldadd, false, false) == 0);
  }

  std::cout << "LSE stub regression tests passed\n";
  return 0;
}
