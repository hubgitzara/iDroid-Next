# iDroid-Next LSE fallback

The LSE decoder and ARM64 stub emitter are adapted from the GPL-3.0-or-later
IpaEngine overlay at commit
`20ffc52ae016d493e7329ec7ee683aae627dd31c`.

This integration is intentionally limited to FEAT_LSE (LD<op>, SWP, CAS and
CASP). It does not import IpaEngine's app-mode launcher, FP16 emulation, or
other overlay changes.

The stubs use Armv8.0 exclusive load/store instructions and are emitted into
executable guest mappings near the trapped instruction. Missing FEAT_LSE is
detected from `AT_HWCAP & HWCAP_ATOMICS`; devices that expose the
feature do not enter the fallback path.
