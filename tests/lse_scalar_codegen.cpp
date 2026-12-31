// SPDX-License-Identifier: GPL-3.0-or-later
//
// Compile-only code-generation checks for the scalar LL/SC fallback used by LSE emulation.
// Build for baseline ARMv8-A with outline atomics disabled. The generated assembly must
// not contain FEAT_LSE mnemonics.

using uint8_t = unsigned char;
using uint16_t = unsigned short;
using uint32_t = unsigned int;
using uint64_t = unsigned long long;
using int8_t = signed char;
using int16_t = signed short;
using int32_t = signed int;
using int64_t = signed long long;

template <typename T> struct signed_type;
template <> struct signed_type<uint8_t> { using type = int8_t; };
template <> struct signed_type<uint16_t> { using type = int16_t; };
template <> struct signed_type<uint32_t> { using type = int32_t; };
template <> struct signed_type<uint64_t> { using type = int64_t; };

namespace {
enum : unsigned { kAdd, kClear, kXor, kSet, kSMax, kSMin, kUMax, kUMin, kSwap };

template <typename T>
T apply(T old_value, T operand, unsigned op) {
  using S = typename signed_type<T>::type;
  switch (op) {
    case kAdd: return static_cast<T>(old_value + operand);
    case kClear: return static_cast<T>(old_value & static_cast<T>(~operand));
    case kXor: return static_cast<T>(old_value ^ operand);
    case kSet: return static_cast<T>(old_value | operand);
    case kSMax: return static_cast<S>(old_value) > static_cast<S>(operand) ? old_value : operand;
    case kSMin: return static_cast<S>(old_value) < static_cast<S>(operand) ? old_value : operand;
    case kUMax: return old_value > operand ? old_value : operand;
    case kUMin: return old_value < operand ? old_value : operand;
    default: return operand;  // SWP
  }
}

template <typename T, int SuccessOrder, int FailureOrder>
__attribute__((noinline)) T rmw(T* address, T operand, unsigned op) {
  T expected = __atomic_load_n(address, FailureOrder);
  for (;;) {
    const T desired = apply(expected, operand, op);
    if (__atomic_compare_exchange_n(address, &expected, desired, false,
                                    SuccessOrder, FailureOrder))
      return expected;
  }
}

template <typename T, int SuccessOrder, int FailureOrder>
__attribute__((noinline)) T cas(T* address, T compare, T desired) {
  __atomic_compare_exchange_n(address, &compare, desired, false,
                              SuccessOrder, FailureOrder);
  return compare;
}
}  // namespace

#define EXPORT_RMW(name, type, success, failure) \
  extern "C" __attribute__((used)) type name(type* p, type v, unsigned op) { \
    return rmw<type, success, failure>(p, v, op); \
  }
#define EXPORT_CAS(name, type, success, failure) \
  extern "C" __attribute__((used)) type name(type* p, type compare, type desired) { \
    return cas<type, success, failure>(p, compare, desired); \
  }

EXPORT_RMW(lse_test_rmw8_relaxed, uint8_t, __ATOMIC_RELAXED, __ATOMIC_RELAXED)
EXPORT_RMW(lse_test_rmw16_acquire, uint16_t, __ATOMIC_ACQUIRE, __ATOMIC_ACQUIRE)
EXPORT_RMW(lse_test_rmw32_release, uint32_t, __ATOMIC_RELEASE, __ATOMIC_RELAXED)
EXPORT_RMW(lse_test_rmw64_acqrel, uint64_t, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)
EXPORT_CAS(lse_test_cas8_relaxed, uint8_t, __ATOMIC_RELAXED, __ATOMIC_RELAXED)
EXPORT_CAS(lse_test_cas16_acquire, uint16_t, __ATOMIC_ACQUIRE, __ATOMIC_ACQUIRE)
EXPORT_CAS(lse_test_cas32_release, uint32_t, __ATOMIC_RELEASE, __ATOMIC_RELAXED)
EXPORT_CAS(lse_test_cas64_acqrel, uint64_t, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)
