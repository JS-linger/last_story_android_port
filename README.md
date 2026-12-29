<img src="android/res/drawable-nodpi/tls_emblem.png" alt="Sword and crescent emblem" width="90" align="right">

# The Last Story Native for Android

**Unofficial Android preview · 0.44 · ARM64**

**Work in progress.** Expect bugs and unfinished features.

Modified for Android on 29 December 2026 from [thebradshaw/laststory-native](https://github.com/thebradshaw/laststory-native). Distributed under [GNU GPL v3](LICENSE).

Android port and additional engineering by [JS-linger](https://github.com/JS-linger).

Run *The Last Story* natively on an Android phone or handheld. Install the APK, select your US Wii RVZ and let the app compile the game on the device. Setup and play work offline without a PC.

**You need your own copy of the game.** Neither the APK nor this source ZIP includes the game, its assets or a precompiled translation of its executable.

[Getting started](#getting-started) · [Device testing](#device-testing) · [Controls and saves](#controls-and-saves) · [Smooth 60](#smooth-60) · [Developer guide](#developer-guide)

## Built on the PC port

This port builds directly on **[thebradshaw/laststory-native](https://github.com/thebradshaw/laststory-native)** by **Vibe Slop Studios** and its contributors. The PC team developed the native runtime, renderer and frame interpolation that make this Android version possible. Visit their [original repository](https://github.com/thebradshaw/laststory-native) for the desktop releases and the history of that work.

Special thanks to **Samuele Voltan** for [pc-thelaststory](https://github.com/vs-sr-dev/pc-thelaststory), which supplied the game layer, function names and hooks, and [WiiKit](https://github.com/vs-sr-dev/wiikit), the Wii recompilation toolkit and runtime.

## Getting started

You need a 64-bit ARM device running **Android 9 or newer**, **OpenGL ES 3.2** and roughly **6 GB of free internal storage** in addition to your RVZ. The supported game is the unmodified **US Wii release** with disc ID `SLSEXJ`.

1. Install the signed `The-Last-Story-Native-0.44-arm64-v8a.apk`. If you have the source kit or an unsigned installer, see [Building and signing](SIGNING.md).
2. Tap **Choose RVZ** and select your dump from internal storage or a microSD card. Copy cloud files to the device first. The file picker must support random access.
3. Keep the launcher open while it checks the disc and executable, extracts the files and compiles the game. Allow extra time for this first launch.
4. Choose **Settings → Graphics → 1080p+ / 60 → Save** to match the tested setup, then tap **Play**.

You can also **Choose folder** for a complete extraction containing `sys/`, `files/`, `ticket.bin` and `tmd.bin`. Raw ISO, WBFS, WIA and ZIP files are unsupported.

### What happens on your device

WiiKit translates the game’s PowerPC code to C++. The bundled Clang 21 compiler generates ARM64 code and LLD links it with the Android runtime. The app keeps the extracted files, compiled library and saves in private storage. Your RVZ stays untouched.

The app reuses the compiled library on later launches. Compatible updates can relink cached objects. A change to the compiler or game inputs can require a full rebuild.

**Coming from 0.43 or earlier?** The 0.44 release installs alongside the previous test version. Back up your saves in the old app, import the game in 0.44, then restore your backup. Keep the old app installed until you have checked your progress. The new installation needs its own storage and one full compile. See [installation and migration](android/device/README.md#installation).

## Device testing

Across the earlier Android previews, the first hour was playtested at the **1080p / 60 FPS target** on both devices. Smooth 60 runs the game at 30 updates per second and interpolates an extra picture between updates.

| Device | Tested preset | Result |
| --- | --- | --- |
| Samsung Galaxy S25 Ultra | 1080p+ / 60 · 3× · Smooth 60 | First hour played |
| AYN Odin 3 | 1080p+ / 60 · 3× · Smooth 60 | First hour played. Version 0.43 resolved distortion on the built-in speakers. |

At 3× the renderer draws a 1920 × 1344 image, then fits it to a 16:9 viewport. That gives 1920 × 1080 on a 1080p display. Output size follows Android’s display settings.

The 0.44 installer has been tested on a physical Android device. Full-game completion and a sustained 60 FPS lock remain unverified. Fast-forwarding cutscenes, returning to gameplay and encountering new shaders can still cause brief dips. The app caches shaders and prepares known ones before play.

## Controls and saves

| Action | How to do it |
| --- | --- |
| Use a handheld or gamepad | Leave **Settings → Touch controls** on **Auto** to hide the overlay when a controller connects. |
| Play by touch | Adjust size, opacity and haptics under **Touch controls**. Tap the eye to hide the overlay and tap the screen to bring it back. |
| Pause | Press Android Back, swipe in from the edge, tap the pause icon or click both sticks together. |
| Navigate menus | Use the D-pad and A to select, B to go back, or tap the fixed **Back** button in Settings and Advanced. |
| Exit safely | Save in the game, pause, then choose **Return to launcher** and confirm. Pausing does not create a save state. |
| Move to another device | Use **Manage saves → Back up saves**. Import the game on the other device, then **Restore from backup**. [Save transfer guide](android/SAVES.md) |

**Back up your saves before uninstalling or clearing app data.** Both actions remove the installed game and its local saves.

### Audio

Start with **Balanced**, the 48 kHz default introduced in 0.43. If the speakers crackle or screen recording distorts the sound, try **Settings → Audio → Compatibility**, save and relaunch the game. This switches to OpenSL ES with a larger buffer. **Original** restores the earlier low-latency settings. Changing audio modes requires no recompilation.

## Smooth 60

The PC renderer tracks motion between game updates and draws an intermediate frame. Android adapts that renderer to OpenGL ES and uses a dedicated presentation thread with display timing feedback to space frames evenly.

A steady FPS counter can hide an interpolation error. If a character’s hand moves halfway through a stride while the sword jumps straight to its next position, the grip appears to vibrate. Three changes address this kind of mismatch.

- **Fast movement.** The renderer checks for steady travel so a long stride is less likely to be mistaken for a teleport.
- **Characters and equipment.** Related joints share a consistent pose across material passes. The renderer checks that the sword, grip and other moving attachments follow a consistent pivot.
- **Scenery and lights.** Extra checks keep stationary geometry separate from moving parts and reject unreliable matches when the camera cuts.

Android 0.43 includes all three changes. Each slow-motion loop pairs two development recordings of the vault animation, using consecutive frames aligned by pose.

**Sword.** Watch the bright edge of the blade. On the left, it jumps up and then barely moves for a frame. On the right, it rises more evenly.

![The blade rises in abrupt steps with baseline interpolation and more evenly with the fixes included in 0.43.](docs/smooth-60/sword-interpolation-0.43.webp)

**Hilt.** On the left, the fingers lift clear of the hilt on alternate frames. On the right, the hand stays on the grip.

![The hand lifts off the hilt with baseline interpolation and stays on it with the fixes included in 0.43.](docs/smooth-60/hilt-interpolation-0.43.webp)

Some errors also appeared in the [PC revision used for this port](https://github.com/thebradshaw/laststory-native/tree/6d0d6e52b1106e3023b72117ee125711361c5a50). In one [synthetic fast-motion test](android/device/MOTION-032.md), all 48 midpoint positions in that revision missed their targets by more than 0.6 internal pixels. Android 0.32 brought all 48 within tolerance. Other fixes addressed regressions introduced during Android development.

For a closer look, see [joint matching](android/device/SHARED.md), [weapon motion replay](android/device/WEAPON.md) and [scenery tests](android/device/SCENERY.md).

Turn off **Settings → Advanced → Performance → Improved motion interpolation** to compare against Android 0.23 matching. **Original 30** disables intermediate frames. The separate [Test Native 60](android/README.md#test-native-60) experiment changes game timing and uses temporary saves. **Use regular Play to keep progress.**

## Reporting a problem

Open **Settings → Advanced → Last performance** before starting another session. Include your device, app and Android versions, settings and steps to reproduce the issue. For stutters, include display gaps and shader timings. For distorted sound, include the driver, underruns and dropped blocks.

**Settings → Advanced → Benchmark** runs a short route with cutscenes, fast-forwarding and a return to gameplay. Optional visual traces can contain game images, player names and dialogue. Keep them private. Please leave game files, compiled libraries, keys and saves out of bug reports.

## Developer guide

This source snapshot uses [laststory-native at `6d0d6e5`](https://github.com/thebradshaw/laststory-native/tree/6d0d6e52b1106e3023b72117ee125711361c5a50) and [WiiKit at `241ab87`](https://github.com/vs-sr-dev/wiikit/tree/241ab87091571df299196d1064eb2791d111eeed). The build applies the [PC runtime patch](patches/wiikit-local.patch) before the Android patches.

The 0.44 installer builds directly from this repository with standard Android development tools and pinned third-party packages. A prior APK and a game dump are unnecessary. The player supplies the game when using the installed app.

- [Sign the supplied 0.44 APK on Windows](SIGNING.md#portable-signing-on-windows). Put [the portable signer](Sign-LastStory-0.44.cmd) beside the unsigned APK and double-click it. It downloads and verifies its own tools.
- [Build and sign the ARM64 installer](SIGNING.md). On Linux x86-64 or Ubuntu under WSL2, prepare the SDK and run `python3 android/device/build_device.py`. Sign the resulting aligned APK with your own key. Release signing is separate from compilation.
- [On-device compiler](android/device/README.md#rebuilding-the-preview). All project-specific code, including the Java compiler driver, native launcher and 32 link objects, builds from source. The installer bundles [pinned LLVM and Python tools](android/device/toolchain/README.md) so the phone can compile offline.
- [Run the host and renderer tests](android/device/README.md#verification). Start with `bash android/tests/source.sh`. The optional ARM64 test runs the packaged translator, compiler and linker on a synthetic example.
- [Other developer variants](android/README.md#optional-developer-builds-on-a-pc). The older desktop-compiled and [hybrid preview](android/PUBLIC.md) workflows produce different packages. Keep personal static builds private.

The Android file picker, diagnostics and private storage design drew inspiration from [freefrank/LostOdysseyRecomp](https://github.com/freefrank/LostOdysseyRecomp).

## Licence and acknowledgements

See [distribution notes and corresponding source](DISTRIBUTION.md) before redistributing a build. The Android additions follow the project’s [GNU GPL v3 licence](LICENSE). The original [pc-thelaststory](licenses/pc-thelaststory-MIT.txt) and [WiiKit](licenses/wiikit-MIT.txt) notices are preserved. See the [third-party notices](licenses/) and [dependency notes](android/README.md#licence) for SDL, the RVZ codecs and other components.

This independent fan project is unaffiliated with Mistwalker, AQ Interactive, Nintendo or XSEED. The game, artwork and trademarks belong to their respective owners.
