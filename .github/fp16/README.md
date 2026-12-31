# iDroid-Next scalar FP16 fallback

This compatibility layer handles scalar ARMv8.2 FEAT_FP16 instructions reported as SIGILL on
hosts without the scalar FP16 HWCAP. It uses the existing guest FPSIMD signal frame, keeps
the upstream iDroid signal path, and executes only baseline FP64 operations on the host.

The implementation follows the AArch64 scalar FP16 instruction encodings and rounding model.
It does not claim to emulate AdvSIMD/vector FP16.

