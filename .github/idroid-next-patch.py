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


# iDroid-Next: install scalar FEAT_FP16 fallback for ARMv8.0 hosts without FPHP.
for name in ("fp16.h", "fp16.cpp"):
    src = Path(".github/fp16") / name
    dst = Path("iDroid/kernel") / name
    if not src.is_file():
        raise SystemExit(f"Missing FP16 source template: {src}")
    dst.write_text(src.read_text())

replace_once(
    "iDroid/app/src/dev/idroid/panel/Setup.java",
    'CPU_EMULATED = {"atomics", "lrcpc", "jscvt", "paca", "pacg", "sha3"};',
    'CPU_EMULATED = {"atomics", "fphp", "asimdhp", "lrcpc", "jscvt", "paca", "pacg", "sha3"};'
)
replace_once(
    "iDroid/CMakeLists.txt",
    'set_source_files_properties(kernel/isa_compat.cpp kernel/loader.cpp kernel/old_cpu.cpp kernel/stubs.cpp kernel/lse.cpp PROPERTIES COMPILE_OPTIONS "-march=armv8-a;-mno-outline-atomics")',
    'set_source_files_properties(kernel/isa_compat.cpp kernel/loader.cpp kernel/old_cpu.cpp kernel/stubs.cpp kernel/lse.cpp kernel/fp16.cpp PROPERTIES COMPILE_OPTIONS "-march=armv8-a;-mno-outline-atomics")'
)
replace_once(
    "iDroid/CMakeLists.txt",
    "  kernel/isa_compat.cpp\n",
    "  kernel/isa_compat.cpp\n  kernel/fp16.cpp\n"
)
replace_once(
    "iDroid/kernel/isa_compat.cpp",
    '#include <asm/sigcontext.h>\n',
    '#include <asm/hwcap.h>\n#include <asm/sigcontext.h>\n'
)
replace_once(
    "iDroid/kernel/isa_compat.cpp",
    '#include "pacga.h"\n',
    '#include "pacga.h"\n#include "fp16.h"\n'
)
replace_once(
    "iDroid/kernel/isa_compat.cpp",
    "bool g_jscvt, g_address_pac, g_generic_pac, g_rcpc, g_sha3;",
    "bool g_jscvt, g_address_pac, g_generic_pac, g_rcpc, g_sha3, g_fp16;"
)
replace_once(
    "iDroid/kernel/isa_compat.cpp",
    '  g_sha3 = !(hwcap & HWCAP_SHA3);\n',
    '  g_sha3 = !(hwcap & HWCAP_SHA3);\n  g_fp16 = !(hwcap & HWCAP_FPHP) || !(hwcap & HWCAP_ASIMDHP);\n'
)
replace_once(
    "iDroid/kernel/isa_compat.cpp",
    '  if (g_jscvt || g_address_pac || g_generic_pac || g_rcpc || g_sha3)\n    ILOG(kLoad, "software ARM64 instructions:%s%s%s%s%s", g_jscvt ? " JSCVT" : "",\n         g_address_pac ? " address PAuth" : "", g_generic_pac ? " PACGA" : "",\n         g_rcpc ? " RCpc" : "", g_sha3 ? " SHA3" : "");',
    '  if (g_jscvt || g_address_pac || g_generic_pac || g_rcpc || g_sha3 || g_fp16)\n    ILOG(kLoad, "software ARM64 instructions:%s%s%s%s%s%s", g_jscvt ? " JSCVT" : "",\n         g_address_pac ? " address PAuth" : "", g_generic_pac ? " PACGA" : "",\n         g_rcpc ? " RCpc" : "", g_sha3 ? " SHA3" : "", g_fp16 ? " FP16" : "");'
)
replace_once(
    "iDroid/kernel/isa_compat.cpp",
    '  if (old_cpu::needed()) {\n    Hold hold(g_ranges_lock);\n    if (old_cpu::emulate(m, insn, g_ranges.contains(m.pc))) return true;\n  }\n  if (!g_jscvt && !g_address_pac && !g_generic_pac && !g_rcpc && !g_sha3) return false;',
    '  if (old_cpu::needed()) {\n    Hold hold(g_ranges_lock);\n    if (old_cpu::emulate(m, insn, g_ranges.contains(m.pc))) return true;\n  }\n  // HWCAP can be inconsistent on hybrid cores or vendor kernels. Always attempt the\n  // FP16 decoder for a trapped instruction before the feature-based fast path.\n  // Non-FP16 instructions return false without changing the guest context.\n  if (fp16::emulate(m, insn)) return true;\n  if (!g_jscvt && !g_address_pac && !g_generic_pac && !g_rcpc && !g_sha3 && !g_fp16) return false;'
)


# Make the HomeReady signal edge-safe: subscribe first, then query Darwin's
# persisted notification state so a daemon started just after SpringBoard still catches up.
replace_once(
    "iDroid/guest/installer/idroid-installd.m",
    """// kHomeReady once SpringBoard says it has finished starting (written whole: the app sees it
// appear by its name).
static void watchHome(void) {
  static int token;
  notify_register_dispatch("com.apple.springboard.finishedstartup", &token,
                           dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^(int t) {
    (void)t;
    mkdir("/private/var/idroid", 0755);
    char part[sizeof kHomeReady + 5];
    snprintf(part, sizeof part, "%s.part", kHomeReady);
    int fd = open(part, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    bool written = fd >= 0 && write(fd, "1\\n", 2) == 2;
    if (fd >= 0 && close(fd) != 0) written = false;
    if (!written || rename(part, kHomeReady) != 0)
      NSLog(@"%s: %s", kHomeReady, strerror(errno));
    else {
      NSLog(@"the Home Screen is up");
      dispatch_async(orientationLockQueue(), ^{
        gSpringBoardReady = YES;
        publishOrientationLock(YES);  // a new SpringBoard: what it has now
      });
    }
  });
}""",
    """// A serial queue prevents a live notification racing the persisted-state catch-up write.
static dispatch_queue_t homeReadyQueue(void) {
  static dispatch_queue_t q;
  static dispatch_once_t once;
  dispatch_once(&once, ^{
    q = dispatch_queue_create("dev.idroid.home-ready", DISPATCH_QUEUE_SERIAL);
  });
  return q;
}

static void publishHomeReady(void) {
  if (mkdir("/private/var/idroid", 0755) != 0 && errno != EEXIST) {
    int err = errno;
    NSLog(@"cannot create HomeReady directory: %s", strerror(err));
    return;
  }
  char part[sizeof kHomeReady + 5];
  snprintf(part, sizeof part, "%s.part", kHomeReady);
  int fd = open(part, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
  bool written = fd >= 0;
  int err = written ? 0 : errno;
  if (fd >= 0) {
    if (write(fd, "1\\n", 2) != 2) {
      written = false;
      err = errno;
    }
    if (close(fd) != 0) {
      written = false;
      err = errno;
    }
  }
  if (!written) {
    unlink(part);
    NSLog(@"cannot write HomeReady marker: %s", strerror(err));
    return;
  }
  if (rename(part, kHomeReady) != 0) {
    err = errno;
    unlink(part);
    NSLog(@"cannot publish HomeReady marker: %s", strerror(err));
    return;
  }
  NSLog(@"the Home Screen is up");
  dispatch_async(orientationLockQueue(), ^{
    gSpringBoardReady = YES;
    publishOrientationLock(YES);  // a new SpringBoard: what it has now
  });
}

// kHomeReady once SpringBoard says it has finished starting (written whole: the app sees it
// appear by its name). Subscribe before setup, then check the persistent state to close the
// race where launchd starts this daemon just after SpringBoard's one-shot notification.
static void watchHome(void) {
  static int token;
  dispatch_queue_t q = homeReadyQueue();
  uint32_t status = notify_register_dispatch("com.apple.springboard.finishedstartup", &token,
                                              q, ^(int t) {
    (void)t;
    publishHomeReady();
  });
  if (status != 0) {
    NSLog(@"cannot register SpringBoard finished-startup notification: status %u", status);
    return;
  }
  NSLog(@"watching SpringBoard finished-startup notification");

  int checkToken = 0;
  uint64_t state = 0;
  status = notify_register_check("com.apple.springboard.finishedstartup", &checkToken);
  if (status != 0) {
    NSLog(@"cannot check SpringBoard startup state: status %u", status);
    return;
  }
  status = notify_get_state(checkToken, &state);
  notify_cancel(checkToken);
  if (status != 0) {
    NSLog(@"cannot read SpringBoard startup state: status %u", status);
    return;
  }
  if (state != 0) {
    NSLog(@"SpringBoard had already finished starting; publishing HomeReady");
    dispatch_async(q, ^{ publishHomeReady(); });
  }
}"""
)
replace_once(
    "iDroid/guest/installer/idroid-installd.m",
    """    watchControls();
    watchOrientationLock();
    watchHome();  // first: SpringBoard may finish while the inbox is scanned""",
    """    watchHome();  // subscribe before other daemon setup can delay SpringBoard's event
    watchControls();
    watchOrientationLock();"""
)


# Include the actual guest HomeReady sender and marker state in every diagnostic ZIP.
# This distinguishes a missing LaunchDaemon executable from a missed notification.
replace_once(
    "iDroid/app/src/dev/idroid/panel/LogShare.java",
    "    private LogShare() {}\\n\\n    /** Writes the archive",
    """    private LogShare() {}

    private static String readinessFile(File file) {
        if (!file.exists()) return "absent";
        return "present (file=" + file.isFile()
                + ", bytes=" + (file.isFile() ? file.length() : 0)
                + ", executable=" + file.canExecute()
                + ", modified=" + file.lastModified() + ")";
    }

    /** Writes the archive"""
)
replace_once(
    "iDroid/app/src/dev/idroid/panel/LogShare.java",
    """            File home = Kernel.home(c);
            text(out, "device.txt", "Collected " + new Date() + "\\n\\n" + SettingsActivity.device(c)
                    + "- Saved IPv4 default route: " + NetworkSummary.ipv4(new File(home, "network-v4"))
                    + "\\n\\n" + listing(home));""",
    """            File home = Kernel.home(c);
            File root = new File(home, "root");
            text(out, "device.txt", "Collected " + new Date() + "\\n\\n" + SettingsActivity.device(c)
                    + "- Saved IPv4 default route: " + NetworkSummary.ipv4(new File(home, "network-v4"))
                    + "\\n\\n--- HomeReady diagnostics ---\\n"
                    + "idroid-installd: " + readinessFile(new File(root, "usr/libexec/idroid-installd")) + "\\n"
                    + "home-ready: " + readinessFile(new File(root, "private/var/idroid/home-ready")) + "\\n"
                    + "launchd cache: " + readinessFile(new File(root, "System/Library/xpc/launchd.plist"))
                    + "\\n\\n" + listing(home));"""
)
print("iDroid-Next: scalar FP16 fallback added beside the existing LSE compatibility layer.")
