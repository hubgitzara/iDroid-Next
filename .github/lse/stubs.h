// SPDX-License-Identifier: GPL-3.0-or-later
//
// Per-process management of LSE replacement stubs.
// Adapted from Ma7moud3ly/IpaEngine overlay/kernel/stubs.h
// at 20ffc52ae016d493e7329ec7ee683aae627dd31c.
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

#include "lse.h"

namespace idroid::stubs {

constexpr size_t kStubBytes = lse::kStubBytes;

size_t emit(uint32_t* out, uint64_t at, uint64_t site, uint32_t insn);
bool known(uint32_t insn);

struct Hooks {
  bool (*write)(uint64_t addr, const void* bytes, size_t n, bool cache);
  uint64_t (*near)(uint64_t site, size_t bytes);
};

class Sites {
 public:
  static constexpr int kMaxRegions = 128;
  static constexpr int kMaxKept = 1024;
  static constexpr size_t kNearBytes = 0x10000;

  explicit constexpr Sites(Hooks hooks) : hooks_(hooks) {}
  void reset();
  void reset_images();
  bool add_cache_region(uint64_t lo, uint64_t hi) { return add(lo, hi, true); }
  int regions() const { return count_.load(std::memory_order_relaxed); }
  uint64_t enter(uint64_t site, uint32_t insn, bool rewrite, bool cache);
  bool is_ours(uint64_t site, uint32_t insn) const;
  uint64_t rewritten() const { return rewritten_; }
  int kept() const { return nkept_; }

 private:
  struct Region {
    uint64_t lo, hi;
    std::atomic<uint64_t> used;
    bool cache;
  };
  struct Kept {
    uint64_t site, stub;
    uint32_t insn;
  };

  bool add(uint64_t lo, uint64_t hi, bool cache);
  uint64_t place(uint64_t site, uint32_t insn, bool cache);
  Kept& slot(uint64_t site);

  Hooks hooks_;
  Region regions_[kMaxRegions] = {};
  std::atomic<int> count_{0};
  Kept kept_[kMaxKept] = {};
  int nkept_ = 0;
  uint64_t rewritten_ = 0;
};

}  // namespace idroid::stubs
