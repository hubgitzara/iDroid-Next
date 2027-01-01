// SPDX-License-Identifier: GPL-3.0-or-later
//
// Per-process management of LSE replacement stubs.
// Adapted from Ma7moud3ly/IpaEngine overlay/kernel/stubs.cpp
// at 20ffc52ae016d493e7329ec7ee683aae627dd31c.
#include "stubs.h"

#include "pacga.h"

namespace idroid::stubs {

size_t emit(uint32_t* out, uint64_t at, uint64_t site, uint32_t insn) {
  return lse::is_lse(insn) ? lse::emit_stub(out, at, site, insn) : 0;
}

bool known(uint32_t insn) { return lse::is_lse(insn); }

void Sites::reset() {
  count_.store(0, std::memory_order_relaxed);
  for (Kept& k : kept_)
    if (k.site) k = {};
  nkept_ = 0;
  rewritten_ = 0;
}

void Sites::reset_images() {
  int n = 0;
  const int count = regions();
  while (n < count && regions_[n].cache) ++n;
  count_.store(n, std::memory_order_relaxed);
  for (Kept& k : kept_)
    if (k.site) k = {};
  nkept_ = 0;
}

bool Sites::add(uint64_t lo, uint64_t hi, bool cache) {
  const int n = regions();
  if (n >= kMaxRegions || lo >= hi) return false;
  Region& r = regions_[n];
  r.lo = lo;
  r.hi = hi;
  r.cache = cache;
  r.used.store(0, std::memory_order_relaxed);
  count_.store(n + 1, std::memory_order_release);
  return true;
}

Sites::Kept& Sites::slot(uint64_t site) {
  uint64_t i = (site >> 2) * 0x9e3779b97f4a7c15ull >> 32;
  for (;; ++i) {
    Kept& k = kept_[i & (kMaxKept - 1)];
    if (!k.site || k.site == site) return k;
  }
}

uint64_t Sites::place(uint64_t site, uint32_t insn, bool cache) {
  uint32_t stub[kStubBytes / 4], there;
  for (int i = 0; i < regions(); ++i) {
    Region& r = regions_[i];
    if (r.cache != cache) continue;
    const uint64_t used = r.used.load(std::memory_order_relaxed);
    const uint64_t capacity = r.hi > r.lo ? r.hi - r.lo : 0;
    if (used > capacity || capacity - used < kStubBytes) continue;
    const uint64_t at = r.lo + used;
    if (!pacga::encode_b(site, at, &there)) continue;
    const size_t size = emit(stub, at, site, insn);
    if (!size) continue;
    if (!hooks_.write(at, stub, size, cache)) return 0;
    r.used.store(used + size, std::memory_order_release);
    return at;
  }
  return 0;
}

uint64_t Sites::enter(uint64_t site, uint32_t insn, bool rewrite, bool cache) {
  // The instruction may have changed after the SIGILL was raised. Returning
  // site would report success while leaving PC unchanged, causing the same SIGILL
  // to repeat forever. Let the caller treat this trap as unhandled instead.
  if (*reinterpret_cast<const uint32_t*>(site) != insn) return 0;
  Kept& known_site = slot(site);
  const bool again = known_site.site && known_site.insn == insn;
  if (again && !rewrite) return known_site.stub;
  uint64_t at = again ? known_site.stub : place(site, insn, cache);
  if (!at && !cache) {
    const uint64_t lo = hooks_.near(site, kNearBytes);
    if (lo && add(lo, lo + kNearBytes, false)) at = place(site, insn, false);
  }
  if (!at) return 0;
  uint32_t branch;
  if (rewrite && pacga::encode_b(site, at, &branch) && hooks_.write(site, &branch, 4, cache)) {
    ++rewritten_;
    return at;
  }
  if (known_site.site) {
    known_site.insn = insn;
    known_site.stub = at;
  } else if (nkept_ < kMaxKept * 3 / 4) {
    known_site = {site, at, insn};
    ++nkept_;
  }
  return at;
}

bool Sites::is_ours(uint64_t site, uint32_t insn) const {
  uint64_t to = 0;
  if (!pacga::decode_b(site, insn, &to) || (to & 3u)) return false;
  const int n = count_.load(std::memory_order_acquire);
  for (int i = 0; i < n; ++i) {
    const Region& r = regions_[i];
    const uint64_t used = r.used.load(std::memory_order_acquire);
    if (to >= r.lo && to < r.lo + used) return true;
  }
  return false;
}

}  // namespace idroid::stubs
