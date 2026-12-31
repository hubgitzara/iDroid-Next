#!/usr/bin/env python3
from pathlib import Path
from shutil import copyfile

def replace_once(path, old, new):
    p = Path(path)
    data = p.read_text()
    count = data.count(old)
    if count != 1:
        raise SystemExit(f"{path}: expected one match, found {count}")
    p.write_text(data.replace(old, new, 1))

replace_once(
    "iDroid/app/src/dev/idroid/panel/MainActivity.java",
    "UpdateCheck.onLaunch(this);  // a newer release on GitHub: offered in a dialog",
    "// iDroid-Next: upstream update checks are disabled."
)
replace_once(
    "iDroid/app/src/dev/idroid/panel/SettingsActivity.java",
    """        updateDetail = row(g, getString(R.string.settings_update), getString(R.string.settings_version, version()), v -> checkUpdate());
        if (checking) updateDetail.setText(R.string.update_checking);
        ui.switchRow(g, getString(R.string.settings_beta), getString(R.string.settings_beta_detail), UpdateCheck.beta(this),
                (button, checked) -> {
                    UpdateCheck.setBeta(this, checked);
                    if (checked) button.post(this::checkUpdate);  // what turning it on is for
                });
        ui.footer(g, getString(R.string.settings_beta_note));
""",
    """        // iDroid-Next: upstream update controls removed.
"""
)
replace_once(
    "iDroid/app/src/dev/idroid/panel/UpdateSite.java",
    'static final String REPO = "tiann/iDroid";',
    'static final String REPO = "hubgitzara/iDroid-Next";'
)

replace_once(
    "iDroid/scripts/build-apk.sh",
    'JAR="$SDK/platforms/android-37.0/android.jar"\n[ -f "$JAR" ] || JAR="$SDK/platforms/android-37/android.jar"',
    'JAR="$SDK/platforms/android-36/android.jar"'
)

print("iDroid-Next: upstream update prompt disabled; Android SDK platform path normalized.")


# Copy the reviewed FEAT_LSE implementation into the pinned upstream submodule.
for name in ("lse.h", "lse.cpp", "stubs.h", "stubs.cpp", "old_cpu.h", "old_cpu.cpp", "old_cpu_loader.inc"):
    copyfile(Path(".github/lse") / name, Path("iDroid/kernel") / name)

replace_once(
    "iDroid/CMakeLists.txt",
    "set_source_files_properties(kernel/avc.cpp PROPERTIES COMPILE_OPTIONS \"-ffixed-x18;-mno-outline-atomics\")",
    "set_source_files_properties(kernel/avc.cpp PROPERTIES COMPILE_OPTIONS \"-ffixed-x18;-mno-outline-atomics\")\n"
    "set_source_files_properties(kernel/stubs.cpp PROPERTIES COMPILE_OPTIONS \"-mno-outline-atomics\")"
)
replace_once(
    "iDroid/CMakeLists.txt",
    "  kernel/isa_compat.cpp\n  kernel/entry.S",
    "  kernel/isa_compat.cpp\n  kernel/lse.cpp\n  kernel/stubs.cpp\n  kernel/old_cpu.cpp\n  kernel/entry.S"
)
replace_once(
    "iDroid/kernel/loader.cpp",
    '#include "pacga.h"\n#include "path.h"',
    '#include "pacga.h"\n#include "old_cpu.h"\n#include "path.h"'
)
replace_once(
    "iDroid/kernel/loader.cpp",
    '}  // namespace\n\nnamespace {\nstruct KnownFile',
    '}  // namespace\n\n#include "old_cpu_loader.inc"\n\nnamespace {\nstruct KnownFile'
)
replace_once(
    "iDroid/kernel/loader.cpp",
    "  reserve_pacga_regions();",
    "  reserve_pacga_regions();\n  reserve_stub_regions();"
)
replace_once(
    "iDroid/kernel/isa_compat.cpp",
    '#include "loader.h"\n#include "lock.h"',
    '#include "loader.h"\n#include "old_cpu.h"\n#include "lock.h"'
)
replace_once(
    "iDroid/kernel/isa_compat.cpp",
    "void reset_after_fork() { new (&g_ranges_lock) Lock(); }  // (the lock may be another thread's, not here)",
    "void reset_after_fork() { new (&g_ranges_lock) Lock(); loader::reset_code_lock(); }  // (the lock may be another thread's, not here)"
)
replace_once(
    "iDroid/kernel/isa_compat.cpp",
    "void forget_all() {\n  reset_after_fork();\n  g_ranges.count = 0;\n}",
    "void forget_all() {\n  reset_after_fork();\n  loader::forget_image_stubs();\n  g_ranges.count = 0;\n}"
)
replace_once(
    "iDroid/kernel/isa_compat.cpp",
    "void init() {\n  const unsigned long hwcap = getauxval(AT_HWCAP);",
    "void init() {\n  old_cpu::init();\n  const unsigned long hwcap = getauxval(AT_HWCAP);"
)
replace_once(
    "iDroid/kernel/isa_compat.cpp",
    "  if (pacga_stubs() && loader::is_pacga_branch(m.pc, insn)) return true;\n  if (!g_jscvt",
    "  if (pacga_stubs() && loader::is_pacga_branch(m.pc, insn)) return true;\n"
    "  if (old_cpu::needed()) {\n"
    "    Hold hold(g_ranges_lock);\n"
    "    if (old_cpu::emulate(m, insn, g_ranges.contains(m.pc))) return true;\n"
    "  }\n"
    "  if (!g_jscvt"
)
replace_once(
    "iDroid/app/src/dev/idroid/panel/Setup.java",
    'private static final String[] CPU_REQUIRED = {"atomics"};\n'
    '    /** Those it can do without: rewritten in the shared cache, the rest done in software. */\n'
    '    private static final String[] CPU_EMULATED = {"lrcpc", "jscvt", "paca", "pacg", "sha3"};',
    'private static final String[] CPU_REQUIRED = {};  // iDroid-Next: FEAT_LSE is emulated.\n'
    '    /** Those it can do without: rewritten in the shared cache, the rest done in software. */\n'
    '    private static final String[] CPU_EMULATED = {"atomics", "lrcpc", "jscvt", "paca", "pacg", "sha3"};'
)

print("iDroid-Next: upstream updates disabled; SDK adjusted; FEAT_LSE stubs installed and wired to SIGILL.")
