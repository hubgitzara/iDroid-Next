#!/usr/bin/env python3
from pathlib import Path

def replace_once(path, old, new):
    p = Path(path)
    data = p.read_text()
    count = data.count(old)
    if count != 1:
        raise SystemExit(f"{path}: expected one match, found {count}")
    p.write_text(data.replace(old, new, 1))

# Keep the original update UI and launch-time update check. Only point updates
# at the iDroid-Next repository so the upstream app remains functionally intact.
replace_once(
    "iDroid/app/src/dev/idroid/panel/UpdateSite.java",
    'static final String REPO = "tiann/iDroid";',
    'static final String REPO = "hubgitzara/iDroid-Next";'
)

replace_once(
    "iDroid/app/src/dev/idroid/panel/Setup.java",
    '    private static final String[] CPU_REQUIRED = {"atomics"};',
    '    private static final String[] CPU_REQUIRED = {};'
)
replace_once(
    "iDroid/app/src/dev/idroid/panel/Setup.java",
    '    private static final String[] CPU_EMULATED = {"lrcpc", "jscvt", "paca", "pacg", "sha3"};',
    '    private static final String[] CPU_EMULATED = {"atomics", "lrcpc", "jscvt", "paca", "pacg", "sha3"};'
)

print("iDroid-Next: original update UI retained; update source points to iDroid-Next.")


# iDroid-Next: install the Armv8.0 LSE compatibility layer into the pinned iDroid source.
for name in (
    "lse.h",
    "lse.cpp",
    "stubs.h",
    "stubs.cpp",
    "old_cpu.h",
    "old_cpu.cpp",
    "old_cpu_loader.inc",
):
    src = Path(".github/lse") / name
    dst = Path("iDroid/kernel") / name
    if not src.is_file():
        raise SystemExit(f"Missing LSE source template: {src}")
    dst.write_text(src.read_text())

replace_once(
    "iDroid/CMakeLists.txt",
    'set_source_files_properties(kernel/avc.cpp PROPERTIES COMPILE_OPTIONS "-ffixed-x18;-mno-outline-atomics")',
    """set_source_files_properties(kernel/avc.cpp PROPERTIES COMPILE_OPTIONS "-ffixed-x18;-mno-outline-atomics")
# Keep the SIGILL path and generated-stub manager on the Armv8.0 baseline.
set_source_files_properties(kernel/isa_compat.cpp kernel/loader.cpp kernel/old_cpu.cpp kernel/stubs.cpp kernel/lse.cpp PROPERTIES COMPILE_OPTIONS "-march=armv8-a;-mno-outline-atomics")"""
)
replace_once(
    "iDroid/CMakeLists.txt",
    "  kernel/isa_compat.cpp\n",
    "  kernel/isa_compat.cpp\n  kernel/old_cpu.cpp\n  kernel/stubs.cpp\n  kernel/lse.cpp\n"
)
replace_once(
    "iDroid/kernel/loader.cpp",
    '#include "pacga.h"\n',
    '#include "pacga.h"\n#include "old_cpu.h"\n'
)
replace_once(
    "iDroid/kernel/loader.cpp",
    "}  // namespace\n\nnamespace {\nstruct KnownFile",
    "}  // namespace\n\n#include " + '"old_cpu_loader.inc"' + "\n\nnamespace {\nstruct KnownFile"
)
replace_once(
    "iDroid/kernel/loader.cpp",
    "  reserve_pacga_regions();\n  if (g_cache.dynamic_offset && g_cache.dynamic_size) {",
    "  reserve_pacga_regions();\n  reserve_stub_regions();\n  if (g_cache.dynamic_offset && g_cache.dynamic_size) {"
)
replace_once(
    "iDroid/kernel/isa_compat.cpp",
    '#include "pacga.h"\n',
    '#include "pacga.h"\n#include "old_cpu.h"\n'
)
replace_once(
    "iDroid/kernel/isa_compat.cpp",
    "  if (pacga_stubs() && loader::is_pacga_branch(m.pc, insn)) return true;\n  if (!g_jscvt && !g_address_pac && !g_generic_pac && !g_rcpc && !g_sha3) return false;",
    """  if (pacga_stubs() && loader::is_pacga_branch(m.pc, insn)) return true;
  if (old_cpu::needed()) {
    Hold hold(g_ranges_lock);
    if (old_cpu::emulate(m, insn, g_ranges.contains(m.pc))) return true;
  }
  if (!g_jscvt && !g_address_pac && !g_generic_pac && !g_rcpc && !g_sha3) return false;"""
)
replace_once(
    "iDroid/kernel/isa_compat.cpp",
    "void reset_after_fork() { new (&g_ranges_lock) Lock(); }  // (the lock may be another thread's, not here)\n\nvoid forget_all() {\n  reset_after_fork();\n  g_ranges.count = 0;\n}",
    """void reset_after_fork() {
  new (&g_ranges_lock) Lock();
  loader::reset_code_lock();
}

void forget_all() {
  reset_after_fork();
  loader::forget_image_stubs();
  g_ranges.count = 0;
}"""
)

print("iDroid-Next: LSE compatibility added; original SpringBoard and app UI retained.")


# Keep the development updater inside the pinned upstream 0.11.x version line.
# A release from another series (for example 14.1) must never be offered by this build.
replace_once(
    "iDroid/app/src/dev/idroid/panel/UpdateCheck.java",
    """            android.util.Log.i("iDroid", "update check: " + (newer == null ? "the latest" : newer.version + " is newer")
                    + (ofApi ? " (asked of the API)" : " (asked of the site)"));""",
    """            if (newer != null && !newer.version.startsWith("0.11.")) {
                android.util.Log.w("iDroid", "update check: ignoring out-of-track version " + newer.version);
                newer = null;
            }
            android.util.Log.i("iDroid", "update check: " + (newer == null ? "the latest" : newer.version + " is newer")
                    + (ofApi ? " (asked of the API)" : " (asked of the site)"));"""
)
