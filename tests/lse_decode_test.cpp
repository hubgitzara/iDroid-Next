#include "lse_decode.h"

#include <cstdio>
#include <cstdlib>

namespace {
using idroid::lse::AtomicOp;
using idroid::lse::Decoded;
using idroid::lse::Kind;
using idroid::lse::RmwOp;

int failures = 0;

void expect(bool condition, const char* label) {
  if (!condition) {
    std::fprintf(stderr, "FAIL: %s\n", label);
    ++failures;
  }
}

void expect_decode(uint32_t insn, Kind kind, unsigned size, unsigned rs,
                   unsigned rt, unsigned rn, bool acquire, bool release,
                   const char* label) {
  Decoded d{};
  const bool ok = idroid::lse::decode(insn, &d);
  expect(ok, label);
  if (!ok) return;
  expect(d.kind == kind, "decoded kind");
  expect(d.element_size == size, "element size");
  expect(d.rs == rs && d.rt == rt && d.rn == rn, "register fields");
  expect(d.acquire == acquire && d.release == release, "ordering bits");
}
}  // namespace

int main() {
  // Encodings assembled with clang for AArch64 +FEAT_LSE.
  expect_decode(0x38200041u, Kind::kAtomicRmw, 1, 0, 1, 2, false, false, "LDADDB");
  expect_decode(0x782300a4u, Kind::kAtomicRmw, 2, 3, 4, 5, false, false, "LDADDH");
  expect_decode(0xb8260107u, Kind::kAtomicRmw, 4, 6, 7, 8, false, false, "LDADD W");
  expect_decode(0xf829016au, Kind::kAtomicRmw, 8, 9, 10, 11, false, false, "LDADD X");
  expect_decode(0xf8a310a4u, Kind::kAtomicRmw, 8, 3, 4, 5, true, false, "LDCLRA X");
  expect_decode(0xf8662107u, Kind::kAtomicRmw, 8, 6, 7, 8, false, true, "LDEORL X");
  expect_decode(0xf8e9816au, Kind::kAtomicRmw, 8, 9, 10, 11, true, true, "SWPAL X");
  expect_decode(0xf8a0005fu, Kind::kAtomicRmw, 8, 0, 31, 2, false, false, "LDADDA XZR destination has no acquire");

  Decoded rmw{};
  expect(idroid::lse::decode(0xf8200041u, &rmw) && rmw.rmw_op == RmwOp::kAdd, "LDADD op");
  expect(idroid::lse::decode(0xf8a310a4u, &rmw) && rmw.rmw_op == RmwOp::kClear, "LDCLR op");
  expect(idroid::lse::decode(0xf8662107u, &rmw) && rmw.rmw_op == RmwOp::kXor, "LDEOR op");
  expect(idroid::lse::decode(0xf8203041u, &rmw) && rmw.rmw_op == RmwOp::kSet, "LDSET op");
  expect(idroid::lse::decode(0xf8204041u, &rmw) && rmw.rmw_op == RmwOp::kSignedMax, "LDSMAX op");
  expect(idroid::lse::decode(0xf8205041u, &rmw) && rmw.rmw_op == RmwOp::kSignedMin, "LDSMIN op");
  expect(idroid::lse::decode(0xf8206041u, &rmw) && rmw.rmw_op == RmwOp::kUnsignedMax, "LDUMAX op");
  expect(idroid::lse::decode(0xf8207041u, &rmw) && rmw.rmw_op == RmwOp::kUnsignedMin, "LDUMIN op");
  expect(idroid::lse::decode(0xf8e9816au, &rmw) && rmw.atomic_op == AtomicOp::kSwap, "SWP op");

  expect_decode(0x08a07c41u, Kind::kCompareSwap, 1, 0, 1, 2, false, false, "CASB");
  expect_decode(0x48a37ca4u, Kind::kCompareSwap, 2, 3, 4, 5, false, false, "CASH");
  expect_decode(0x88a67d07u, Kind::kCompareSwap, 4, 6, 7, 8, false, false, "CAS W");
  expect_decode(0xc8e9fd6au, Kind::kCompareSwap, 8, 9, 10, 11, true, true, "CASAL X");
  expect_decode(0xc8ff7c41u, Kind::kCompareSwap, 8, 31, 1, 2, false, false, "CASA XZR compare has no acquire");
  expect_decode(0x08207c82u, Kind::kCompareSwapPair, 4, 0, 2, 4, false, false, "CASP W pair");
  expect_decode(0x4864fd06u, Kind::kCompareSwapPair, 8, 4, 6, 8, true, true, "CASPAL X pair");
  expect_decode(0x487e7c1cu, Kind::kCompareSwapPair, 8, 30, 28, 0, true, false, "CASPA X pair ending in XZR");
  expect_decode(0x483efc1cu, Kind::kCompareSwapPair, 8, 30, 28, 0, false, true, "CASPL X pair ending in XZR");
  expect_decode(0x0828fd8au, Kind::kCompareSwapPair, 4, 8, 10, 12, false, true, "CASPL W pair");

  Decoded untouched{};
  untouched.element_size = 99;
  expect(!idroid::lse::decode(0xd503201fu, &untouched), "reject NOP");
  expect(untouched.element_size == 99, "failure leaves output untouched");
  expect(!idroid::lse::decode(0xf8209041u, &untouched), "reject reserved atomic opcode");
  expect(!idroid::lse::decode(0x08217c82u, &untouched), "reject odd CASP compare pair");
  expect(!idroid::lse::decode(0x08207c83u, &untouched), "reject odd CASP replacement pair");
  expect(!idroid::lse::decode(0x88207c82u, &untouched), "reject invalid CASP fixed bit");
  expect(!idroid::lse::decode(0xf8200041u, nullptr), "reject null output");

  if (failures != 0) {
    std::fprintf(stderr, "%d LSE decoder test(s) failed\n", failures);
    return EXIT_FAILURE;
  }
  std::puts("LSE decoder tests passed");
  return EXIT_SUCCESS;
}
