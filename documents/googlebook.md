# Googlebook OS (Phase 9 P9.7)

**Status:** see [`status.md`](status.md) for canonical phase state, test/artifact counts, open
audit items, and deferred external checks. P9.7 targets **Googlebook OS**, the Android-based desktop
operating system that replaces consumer ChromeOS (codenamed Aluminium OS). Voyabon supports it
through the **Terminal app's Debian Linux VM** with the manylinux_2_28 x86_64 `.deb` and tarball.
The P9.6 Debian 12 userland proxy exercises those packages; P9.7 is complete for Phase 9 exit
(EV-122) without actual Googlebook OS hardware/Terminal VM validation, which has **not** been run
and is deferred as best-effort external validation. Do not cite this document as hardware
verification.

Per the 2026-12-16 user decision (EV-118), ChromeOS/Crostini is **no longer a Phase 9 target**;
existing ChromeOS devices are outside the support matrix.

Related documents: [`platforms.md`](platforms.md) (support matrix and limits),
[`status.md`](status.md) (current state/counts), [`roadmap.md`](roadmap.md) (Phase 9),
[`AIWorkflow.md`](AIWorkflow.md) (EV-118), [`service-security.md`](service-security.md)
(platform limits), and [`../packaging/linux/googlebook-verify.sh`](../packaging/linux/googlebook-verify.sh)
(the on-device smoke script).

---

## 1. Platform landscape and decision (EV-118)

Google merged ChromeOS and Android under one desktop platform. Verified public reporting and
Google's documentation (accessed 2026-12-16) record the following:

- **Googlebook OS (codenamed Aluminium OS)** is the Android-based desktop operating system for
  Googlebook laptops and the consumer successor to ChromeOS. It was announced in May 2026, named
  Googlebook OS in September 2026, and released on 2026-10-04. It supports ARM64 and x86_64.
- **Linux is provided by the Terminal app.** Googlebook OS ships a **Terminal** app that installs a
  Debian Linux virtual machine for developer tools and Linux applications. Graphical Linux apps
  launch in the Terminal app's graphics screen.
- **ChromeOS continues on existing devices for enterprise/education**, but per the 2026-12-16 user
  decision it is not a Voyabon Phase 9 target. The Debian userland mechanics are similar to the old
  Crostini container, which is why the manylinux packaging path carries over, but Voyabon makes no
  ChromeOS support claim.

### Decision

1. **Support Googlebook OS through its Terminal Debian Linux VM.** The P9.7 target is
   Googlebook OS x86_64 `.deb`/tarball support using the same manylinux_2_28 packages
   (`voyabon_1.0.0_amd64.deb`, `voyabon-1.0.0-Linux-x86_64.tar.gz`). There is no Googlebook-specific
   build and no new mutation path: the same CLI, MCP, service, vault, and GUI binaries are exercised
   by the same smoke checks and determinism boundaries.
2. **Drop ChromeOS/Crostini from the Phase 9 target matrix.** The P9.6 Debian 12 userland proxy is
   retained as the pre-hardware CI proxy for the Googlebook OS Terminal Debian VM (the `crostini`
   distro mode/job is renamed `googlebook`). Existing ChromeOS devices and Crostini are legacy and
   unsupported.
3. **No native Android editor APK in Phase 9 (and none scheduled).** A native Android build would be
   a separate port, not a build flag: it needs the Android NDK/Gradle and SDL3 integration,
   touch/lifecycle handling, storage/permission mapping, and on-device validation, and it belongs to
   the M8.5 mobile path (Phase 8a) rather than the 1.0 desktop editor. M8.5's first slice is
   delivered locally in EV-135 (SDL-free mobile profile/safe-area/touch/lifecycle and ASTC policy,
   platform identity, player wiring, Android NDK preset/toolchain foundation; see
   [`mobile.md`](mobile.md)), and EV-136 adds the Android Gradle/SDLActivity wrapper + APK
   packaging/staging script locally (`packaging/android/`, `VoyabonActivity`, `build-apk.sh`),
   and EV-138 verifies the real Android arm64 native build + debug Gradle APK compile locally
   (APK not installed/launched); the iOS Xcode project/build and device validation have not run
   yet. A native Android editor APK (and a native Googlebook OS APK) remains Tier C
   future/unscheduled; starting either requires an explicit user decision and a new EV entry; the
   M8.5 Android player APK path is delivered/verified separately (EV-135/EV-136/EV-138).
4. **Record the hardware-validation gap honestly.** P9.6 verified the `.deb`/tarball in a Debian 12
   container as the Linux userland proxy. P9.7 adds the on-device procedure and
   `packaging/linux/googlebook-verify.sh`; actual Googlebook OS Terminal VM/device runs are
   deferred as best-effort external validation (EV-122) and are not claimed verified until recorded
   in `AIWorkflow.md`.

### Limits

- The P9.6 packages are **x86_64 only** (`Voyabon-1.0.0-x86_64.AppImage`). ARM64 Googlebook OS
  devices are not covered until an arm64 Linux build exists (Tier B best effort, not started).
- The exact Debian release and glibc version inside the Googlebook OS Terminal VM are not yet
  recorded; the current proxy is Debian 12 (glibc 2.36) and the packages require glibc 2.28+.
- The graphics bridge exposed by the Terminal app to Linux VMs is not yet verified for Voyabon. The
  manylinux build enables SDL's Wayland, X11, and Vulkan backends; record the selected backend and
  GPU/software-rendering behavior on the device.
- The GUI is editor-only and hardware-GPU rendering is not claimed for this target. The Flatpak
  manifest was built locally in EV-125 but is not built in hosted CI and is not required for the
  `.deb`/tarball path.

---

## 2. Package compatibility

| Item | Value |
|---|---|
| Artifacts | `voyabon_<version>_amd64.deb`, `voyabon-<version>-Linux-x86_64.tar.gz` (also `.rpm`/AppImage for other Linux targets) |
| Target userland | Googlebook OS Terminal app Debian Linux VM (x86_64; Debian/glibc version to record on device) |
| CI proxy | Debian 12 container (glibc 2.36, x86_64) via `verify-manylinux.sh --distro googlebook` |
| Package glibc floor | 2.28 (`libc6 (>= 2.28)`); statically linked `libstdc++`/`libgcc`, SDL3, libsodium, and QuickJS |
| Graphics/runtime | SDL3 built with `SDL_WAYLAND=ON`, `SDL_X11=ON`, `SDL_VULKAN=ON` |
| Install prefix | `/usr` for the `.deb`; the tarball contains `usr/` under a top-level versioned directory |

Do not build from source inside the Terminal VM for release testing; use the manylinux artifacts.

---

## 3. Install and test on Googlebook OS

### 3.1 Prepare the Terminal Linux VM

1. On Googlebook OS, open the **Terminal** app and choose **Install** when prompted to create the
   Debian Linux VM image.
2. Update the base userland inside the Terminal:
   ```sh
   sudo apt update && sudo apt upgrade -y
   ```
3. Copy the `.deb` or `.tar.gz` into the VM (for example via the Files app's **Linux VM** folder or
   a shared folder), then work from a writable directory.

### 3.2 Install the `.deb` (recommended)

```sh
cd ~
sudo apt install -y ./voyabon_1.0.0_amd64.deb
```

The package declares only `libc6 (>= 2.28)`; if you install with `dpkg -i` directly, follow it with
`sudo apt-get -f install` if apt reports a missing dependency.

### 3.3 Or extract the tarball (no package manager)

```sh
cd ~
tar -xzf voyabon-1.0.0-Linux-x86_64.tar.gz
./voyabon-1.0.0-Linux-x86_64/usr/bin/voyabon --help
```

The tarball is self-contained apart from glibc and the dynamically loaded SDL runtime libraries in
the Debian userland.

### 3.4 Run the packaged smoke checks

From a checkout of this repository inside the Terminal VM (with the artifact path adjusted):

```sh
# Installed .deb (/usr/bin, /usr/share):
packaging/linux/googlebook-verify.sh

# Extracted tarball:
packaging/linux/googlebook-verify.sh --tarball ~/voyabon-1.0.0-Linux-x86_64.tar.gz

# Install a .deb through the script (uses sudo when not root):
packaging/linux/googlebook-verify.sh --deb ~/voyabon_1.0.0_amd64.deb
```

If you do not have the repository checkout in the VM, run the equivalent packaged smoke manually:

```sh
cd /tmp
voyabon --help >/dev/null
voyabon check /usr/share/voyabon/projects/cardforge --no-compile | grep -q '"valid": true'
voyabon skills validate --root /usr/share/doc/voyabon/skills | grep -q '"valid": true'
voyabon-service --help >/dev/null
voyabon-mcp </dev/null >/dev/null
voyabon-gui --smoke /usr/share/voyabon/projects/cardforge >/dev/null
```

(`voyabon-mcp </dev/null` writes its default audit log relative to the current directory, so run it
from a writable directory such as `/tmp`.)

### 3.5 Launch the editor

```sh
voyabon-gui /usr/share/voyabon/projects/cardforge
```

- Graphical Linux apps on Googlebook OS launch in the Terminal app's graphics screen.
- The manylinux build enables SDL's Wayland, X11, and Vulkan backends; record which backend the
  Terminal VM exposes and whether rendering is accelerated.
- `voyabon-gui --smoke` is the headless check and does not require a display. `SDL_VIDEODRIVER=x11`
  can be tried to distinguish a display-bridge issue from a binary issue, but SDL's default
  selection is the supported path.
- Windowed rendering in the Terminal VM has not been hardware-verified yet (deferred external
  validation, EV-122); treat GUI issues on Googlebook OS as a device-validation finding, not a
  passed check.

---

## 4. Googlebook OS validation checklist

This checklist is deferred as best-effort external validation (EV-122), not a Phase 9 exit gate.
Run it when a real Googlebook OS device (or a Googlebook OS VM with the Terminal app) is
available, record the results in a new `AIWorkflow.md` EV entry, and update `platforms.md` and
this document.

1. Record the device model, Googlebook OS version, CPU architecture (x86_64 required for current
   packages), Terminal VM Debian version (`cat /etc/os-release`), and glibc version (`ldd --version`).
2. Record `WAYLAND_DISPLAY`, `DISPLAY`, and `/dev/dri` contents, plus the SDL video/GPU driver
   selected by the editor.
3. Install the `.deb` and run `packaging/linux/googlebook-verify.sh`; confirm the CLI `check`, skills
   validation, service help, MCP stdio smoke, and GUI `--smoke` all pass. Repeat with the tarball
   extraction.
4. Launch `voyabon-gui` in the Terminal app's graphics screen and record whether the window opens
   and any GPU/software-rendering limits. Do not claim hardware-GPU performance without profiling.
5. Confirm the package installed without network access beyond the base userland (the `.deb` has
   only the `libc6` dependency; no download is needed for Voyabon itself).
6. Record any Terminal VM limitation explicitly instead of treating it as a Voyabon failure.

### Verification evidence so far

- **P9.6 Debian 12 userland proxy (green):** local `./verify-manylinux.sh --matrix-only` and the
  hosted `linux-manylinux.yml` run 49642468803 at `2da9ca4` installed the `.deb` and extracted the
  tarball in the Debian 12 userland container, running the same packaged smoke checks. At that time
  the job was named `crostini`; EV-118 renames the distro mode/job to `googlebook` (same Debian 12
  container image and smoke script), and the renamed `googlebook-debian-12` job passed in hosted
  run 49650429872 at `5bfb2d2`.
- **EV-118 local script check:** `packaging/linux/googlebook-verify.sh --tarball` verified the
  existing manylinux tarball on the host userland; see `AIWorkflow.md` EV-118 for the exact run.
- **Deferred (EV-122), not claimed verified:** actual Googlebook OS Terminal VM/device, windowed
  GUI in the Terminal graphics screen, and ARM64 Linux builds.

---

## 5. Sources (accessed 2026-12-16)

- Wikipedia, *Googlebook OS*: <https://en.wikipedia.org/wiki/Googlebook_OS> (Aluminium OS,
  2026-10-04 release, Android base, ARM64/x64, Debian Terminal, ChromeOS relationship).
- The Verge, *Google announces its Chromebook successor: the Googlebook* (2026-05-12):
  <https://www.theverge.com/tech/928479/google-googlebook-laptops-android-tease-aluminium-chromebook>
  (Googlebook/ChromeOS coexistence, Aluminium codename).
- Googlebook Help, *Use the Terminal app on Googlebook*:
  <https://support.google.com/googlebook/answer/18119222?hl=en> (Debian Linux VM, package install,
  graphical Linux app screen, shared folders).
- Wikipedia, *ChromeOS*: <https://en.wikipedia.org/wiki/ChromeOS> (merger with Android, legacy
  ChromeOS support context).
