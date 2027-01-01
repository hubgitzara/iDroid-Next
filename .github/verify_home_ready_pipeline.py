#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Static integration audit for the SpringBoard -> daemon -> Android panel ready signal."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
IOS = ROOT / "iDroid"

def read(path: str) -> str:
    p = IOS / path
    if not p.is_file():
        raise SystemExit(f"missing source file: {p}")
    return p.read_text()

def require(source: str, fragment: str, label: str) -> None:
    if fragment not in source:
        raise SystemExit(f"HomeReady pipeline audit failed: {label}")

daemon = read("guest/installer/idroid-installd.m")
home = read("app/src/dev/idroid/panel/HomeReady.java")
kernel = read("app/src/dev/idroid/panel/Kernel.java")
activity = read("app/src/dev/idroid/panel/MainActivity.java")
logshare = read("app/src/dev/idroid/panel/LogShare.java")
guest = read("app/src/dev/idroid/panel/GuestFiles.java")
fwprep = read("tools/fwprep/launchd.go")
pack = read("scripts/build-apk.sh")
workflow = (ROOT / ".github/workflows/apk.yml").read_text()

# 1) SpringBoard's documented finished-startup notification is the signal source.
require(daemon, '"/private/var/idroid/home-ready"', "guest marker path")
require(daemon, '"com.apple.springboard.finishedstartup"', "SpringBoard finished-startup notification")
require(daemon, "notify_register_dispatch", "notification observer registration")
require(daemon, 'rename(part, kHomeReady)', "atomic publish of ready marker")
require(daemon, "uint32_t status = notify_register_dispatch", "notification registration status is captured")
require(daemon, "if (status != 0)", "notification registration failures are logged")
require(daemon, 'notify_register_check("com.apple.springboard.finishedstartup", &checkToken)',
        "startup state is queried to recover a missed notification")
require(daemon, "notify_get_state(checkToken, &state)", "persisted SpringBoard startup state is read")
require(daemon, "if (state != 0)", "late-start catch-up only publishes on confirmed startup state")
require(daemon, "dispatch_queue_create(\"dev.idroid.home-ready\", DISPATCH_QUEUE_SERIAL)",
        "notification and catch-up writes are serialized")
main = daemon[daemon.index("int main("):]
require(main, "watchHome();  // subscribe before other daemon setup", "SpringBoard observer is registered first")
if main.index("watchHome();") > main.index("watchControls();") or main.index("watchHome();") > main.index("watchOrientationLock();"):
    raise SystemExit("HomeReady pipeline audit failed: SpringBoard observer is not registered first")

# 2) Android watches the same guest path, checks after installing the observer,
#    and forwards readiness to PanelView from the activity.
require(home, '"root/private/var/idroid"', "Android observes the guest marker directory")
require(home, "FileObserver.MOVED_TO | FileObserver.CLOSE_WRITE | FileObserver.CREATE",
        "Android watches atomic marker publication")
require(home, "observer.startWatching();", "Android observer starts")
require(home, "check();", "Android checks an already-published marker after starting watch")
require(home, "panel.onReady(ready, stamp);", "ready reaches PanelView")
require(activity, "homeReady.start();", "activity starts HomeReady after boot")
require(logshare, 'new File(root, "usr/libexec/idroid-installd")',
        "diagnostics report whether the HomeReady sender exists in the guest")
require(logshare, 'new File(root, "private/var/idroid/home-ready")',
        "diagnostics report whether SpringBoard published the HomeReady marker")
require(logshare, "launchd cache:", "diagnostics report whether the launchd cache exists")

# 3) Every boot clears stale state, installs the daemon before ikernel starts,
#    and registers its launchd job with RunAtLoad + KeepAlive.
require(kernel, "HomeReady.forget(c);", "stale marker cleared before boot")
require(kernel, "GuestFiles.install(c, root", "guest files staged before ikernel")
require(guest, 'copyCached(c, "assets/daemons/", new File(root, "usr/libexec"))',
        "daemon asset copied into guest /usr/libexec")
require(guest, "daemonJobs(c, root", "guest launchd jobs refreshed")
install_block = guest[guest.index("static void install("):]
if install_block.index('copyCached(c, "assets/daemons/"') > install_block.index("daemonJobs(c, root, enableSileo"):
    raise SystemExit("HomeReady pipeline audit failed: daemon registration runs before daemon copy")
boot_block = kernel[kernel.index("private static State boot("):]
if boot_block.index("HomeReady.forget(c);") > boot_block.index("GuestFiles.install(c, root"):
    raise SystemExit("HomeReady pipeline audit failed: stale marker is not cleared before guest staging")
if boot_block.index("GuestFiles.install(c, root") > boot_block.index("new ProcessBuilder(cmd)"):
    raise SystemExit("HomeReady pipeline audit failed: guest daemon is not staged before ikernel launch")
require(kernel, "BootWait.joinUninterruptibly(prepThread)", "guest prep is joined before kernel launch")
require(fwprep, '"/usr/libexec/idroid-installd"', "launchd executes installed daemon")
require(fwprep, '"RunAtLoad":        true', "daemon starts at launchd boot")
require(fwprep, '"KeepAlive":        true', "daemon is restarted if it exits")

# 4) Build must produce, sign, transfer, and assert the exact daemon in the APK.
require(pack, "build/guest-installer/idroid-installd", "APK packaging source")
require(workflow, "guest-installer-daemon", "dedicated iOS-SDK build artifact")
require(workflow, "codesign --verify --strict", "guest daemon signature verification")
require(workflow, "test -s iDroid/build/guest-installer/idroid-installd",
        "daemon required before Android packaging")
require(workflow, "assets/daemons/idroid-installd", "final APK asset assertion")

print("HomeReady integration audit passed: SpringBoard notification -> atomic marker -> Android observer -> PanelView; daemon is required in APK.")
