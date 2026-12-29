<img src="android/res/drawable-nodpi/tls_emblem.png" alt="Sword and crescent emblem" width="90" align="right">

# The Last Story Native for Android

**Unofficial Android port · 0.45 pre-release · ARM64**

Android port, renderer improvements and frame pacing by [JS-linger](https://github.com/JS-linger).

Run *The Last Story* natively on an Android phone or handheld. The app compiles the game on your device. Setup and play work offline without a PC.

**You need your own US Wii copy of the game.** Neither the APK nor the source ZIP includes the game, its assets or a precompiled translation of its executable.

**New in 0.45** · [Japanese voices (UNDUB)](#japanese-voices-undub) are available as an experimental option. English remains the default.

**[Download the signed APK (0.45 · ARM64)](https://github.com/JS-linger/last_story_android_port/releases/download/v0.45/The-Last-Story-Native-0.45-arm64-v8a.apk)** · [Release notes and checksum](https://github.com/JS-linger/last_story_android_port/releases/tag/v0.45)

[Smooth 60](#smooth-60) · [Getting started](#getting-started) · [Device testing](#device-testing) · [Controls and saves](#controls-and-saves) · [Developer guide](#developer-guide)

## Built on the PC port

The native runtime, renderer and frame interpolation come from **[thebradshaw/laststory-native](https://github.com/thebradshaw/laststory-native)** by **Vibe Slop Studios** and its contributors. See their repository for desktop releases and development history.

Special thanks to **Samuele Voltan** for [pc-thelaststory](https://github.com/vs-sr-dev/pc-thelaststory), which supplied the game layer, function names and hooks, and [WiiKit](https://github.com/vs-sr-dev/wiikit), the Wii recompilation toolkit and runtime.

Modified for Android on 30 December 2026. Distributed under [GNU GPL v3](LICENSE).

## Smooth 60

Smooth 60 builds on the PC renderer’s frame interpolation. It keeps the game at **30 updates per second** and draws an extra frame between updates to target **60 FPS**.

The Android port adds adaptive frame pacing and improves GPU scheduling to deliver frames more evenly. It also corrects how the renderer tracks fast movement, character joints and equipment. Several fixes address [interpolation errors present in the PC revision used for this port](android/device/MOTION-032.md).

**Sword** — Follow the bright edge of the blade. It jumps and pauses on the left. On the right, it rises more evenly.

![The blade rises in abrupt steps with baseline interpolation and more evenly with the fixes included in 0.43.](docs/smooth-60/sword-interpolation-0.43.webp)

**Hilt** — On the left, the fingers lift off the grip every other frame. On the right, they stay wrapped around it.

![The hand lifts off the hilt with baseline interpolation and stays on it with the fixes included in 0.43.](docs/smooth-60/hilt-interpolation-0.43.webp)

*Each loop shows consecutive frames from two development recordings of the vault, aligned by pose and played in slow motion.*

The **1080p+ / 60** preset selects Smooth 60. **Use regular Play to keep your progress.** The separate [Test Native 60](android/README.md#test-native-60) experiment uses temporary saves.

[How the interpolation fixes work](#interpolation-fixes-and-tests) · [Compare motion modes](#comparing-motion-modes)

## Getting started

**Updating from 0.44?** Install 0.45 over **The Last Story Native** without uninstalling or clearing app data. Your existing saves and settings carry over automatically. No manual backup or restore is required. Open the launcher and wait for **Play**. With a valid [ARM64 cache](android/device/README.md#arm64-cache), you can skip the full compile.

### First installation

- **Device** — 64-bit ARM, Android 9 or newer and OpenGL ES 3.2.
- **Storage** — About 6 GB of free internal storage in addition to your RVZ.
- **Game** — An RVZ of the unmodified US Wii release, disc ID `SLSEXJ`.

1. Install a signed **The Last Story Native** APK. If you have the source kit or an unsigned installer, see [Building and signing](SIGNING.md).
2. Tap **Choose RVZ** and select your file from internal storage or a microSD card. Copy cloud files to the device first. The file picker must support random access.
3. **Keep the launcher open** while it checks the disc and executable, extracts the files and compiles the game. The first launch takes longer.
4. For the tested setup, choose **Settings → Graphics → 1080p+ / 60 → Save**, then tap **Play**.

You can also **Choose folder** for a complete extraction containing `sys/`, `files/`, `ticket.bin` and `tmd.bin`. Raw ISO, WBFS, WIA and ZIP files are unsupported.

### What happens on your device

WiiKit translates the game’s PowerPC code to C++. The bundled Clang 21 compiler generates ARM64 code and LLD links it with the Android runtime. The app keeps the extracted files, compiled library and saves in private storage. Your RVZ stays untouched.

The app reuses the compiled library on later launches. Compatible updates can relink cached objects. A change to the compiler or game inputs can require a full rebuild.

**Coming from the separate Undub Preview or 0.43 and earlier?** These are separate apps. If you only have one of them, import and compile the game once in 0.45, then [transfer your saves](android/SAVES.md). Keep the old app until you’ve checked your progress.

## Japanese voices (UNDUB)

Play with Japanese voices and English subtitles. The patch also changes some character names. Both languages use the same regular saves.

1. Once **Play** is available, open **Settings → Japanese voices · Experimental → Choose folder**.
2. Select your unpacked **UNDUB v1.2** folder containing `data`, or the complete `undub` folder from PC SETUP. Allow about **2.5 GB** of extra internal storage.
3. When the import finishes, tap **Play**. Switch languages under **Settings → Japanese voices** before your next session. No recompilation is needed.

You supply the patch separately. [Patch setup and supported folders](android/undub/README.md)

Thanks to the creators of *The Last Story UNDUB v1.2* for the original Wii patch. **Vibe Slop Studios** and contributors added the [SETUP installer](https://github.com/thebradshaw/laststory-native/blob/6d0d6e52b1106e3023b72117ee125711361c5a50/setup/work.cpp#L301-L359) and [file overlay](https://github.com/thebradshaw/laststory-native/blob/6d0d6e52b1106e3023b72117ee125711361c5a50/docs/60fps.md#build-55-the-undub-patch-and-the-battle-start-label) to the PC port. **JS-linger** adapted that work for Android so you can install the patch directly on your device.

## Device testing

Testing on earlier Android previews targeted **1080p at 60 FPS**.

| Device | Tested preset | Result |
| --- | --- | --- |
| Samsung Galaxy S25 Ultra | 1080p+ / 60 · 3× · Smooth 60 | First hour played |
| AYN Odin 3 | 1080p+ / 60 · 3× · Smooth 60 | First hour played. Version 0.43 resolved distortion on the built-in speakers. |

At 3× the renderer draws a 1920 × 1344 image, then fits it to a 16:9 viewport. That gives 1920 × 1080 on a 1080p display. Output size follows Android’s display settings.

The 0.44 installer has been tested on a physical Android device. The separate Undub Preview has had about five minutes of playtesting. The 0.45 upgrade still needs a device test. Full-game completion and a sustained 60 FPS lock remain unverified. Fast-forwarding cutscenes, returning to gameplay and encountering new shaders can still cause brief dips. The app caches shaders and prepares known ones before play.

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

## Reporting a problem

Open **Settings → Advanced → Last performance** before starting another session. Include your device, app and Android versions, settings and steps to reproduce the issue. For stutters, include display gaps and shader timings. For distorted sound, include the driver, underruns and dropped blocks.

**Settings → Advanced → Benchmark** runs a short route with cutscenes, fast-forwarding and a return to gameplay. Optional visual traces can contain game images, player names and dialogue. Keep them private. Please leave game files, compiled libraries, keys and saves out of bug reports.

## Developer guide

This source snapshot uses [laststory-native at `6d0d6e5`](https://github.com/thebradshaw/laststory-native/tree/6d0d6e52b1106e3023b72117ee125711361c5a50) and [WiiKit at `241ab87`](https://github.com/vs-sr-dev/wiikit/tree/241ab87091571df299196d1064eb2791d111eeed). The build applies the [PC runtime patch](patches/wiikit-local.patch) before the Android patches.

The 0.45 installer builds directly from this repository with standard Android development tools and pinned third-party packages. A prior APK and a game dump are unnecessary. The player supplies the game when using the installed app.

- [Sign the supplied 0.45 update on Windows](SIGNING.md). Put [the portable signer](Sign-LastStory-0.45.cmd) beside the unsigned APK and double-click it. Updates to the public 0.44 app require the original release key.
- [Build and sign the ARM64 installer](SIGNING.md). On Linux x86-64 or Ubuntu under WSL2, prepare the SDK and run `python3 android/device/build_device.py`. Sign the resulting aligned APK with your own key. Release signing is separate from compilation.
- [On-device compiler](android/device/README.md#rebuilding-the-preview). All project-specific code, including the Java compiler driver, native launcher and 32 link objects, builds from source. The installer bundles [pinned LLVM and Python tools](android/device/toolchain/README.md) so the phone can compile offline.
- [Run the host and renderer tests](android/device/README.md#verification). Start with `bash android/tests/source.sh`. The optional ARM64 test runs the packaged translator, compiler and linker on a synthetic example.
- [Other developer variants](android/README.md#optional-developer-builds-on-a-pc). The older desktop-compiled and [hybrid preview](android/PUBLIC.md) workflows produce different packages. Keep personal static builds private.

The Android file picker, diagnostics and private storage design drew inspiration from [freefrank/LostOdysseyRecomp](https://github.com/freefrank/LostOdysseyRecomp).

### Interpolation fixes and tests

The Android port adapts the PC renderer to OpenGL ES. A dedicated thread uses timing feedback from the display to space frames evenly. Android 0.43 includes three fixes for the motion you see between game updates.

- **Fast movement.** The renderer checks for steady travel so it can distinguish a long stride from a teleport.
- **Characters and equipment.** Related joints use the same pose across material passes. The renderer checks that the sword, grip and other attachments rotate around a consistent pivot.
- **Scenery and lights.** The renderer separates stationary objects from moving parts and rejects unreliable matches when the camera cuts.

Some interpolation errors also affected the PC revision used for this port. Others arose during Android development.

The [fast vertical motion test](android/device/MOTION-032.md) uses synthetic geometry. It checks the positions of two parts in each of 24 intermediate frames. A position passes if it lands within 0.6 pixels of its target at the internal rendering resolution.

| Renderer | Positions within tolerance |
| --- | ---: |
| [PC revision `6d0d6e5`](https://github.com/thebradshaw/laststory-native/tree/6d0d6e52b1106e3023b72117ee125711361c5a50) | 0 of 48 |
| Android 0.31 | 0 of 48 |
| Android 0.32 | 48 of 48 |

See [joint matching](android/device/SHARED.md), [weapon motion replay](android/device/WEAPON.md) and [scenery tests](android/device/SCENERY.md) for details.

### Comparing motion modes

- **Smooth 60** targets 30 game updates and 60 displayed frames per second.
- **Original 30** disables intermediate frames.
- **[Test Native 60](android/README.md#test-native-60)** targets 60 game updates per second without interpolation. This experiment uses a temporary copy of your saves. **Use regular Play to keep progress.**

**Improved motion interpolation** is on by default. To compare with the older Android 0.23 matching, keep **Smooth 60** selected. Turn off **Settings → Advanced → Performance → Improved motion interpolation**, save and start **Play** again. This disables the newer weapon and joint corrections while keeping intermediate frames.

## Licence and acknowledgements

See [distribution notes and corresponding source](DISTRIBUTION.md) before redistributing a build. The Android additions follow the project’s [GNU GPL v3 licence](LICENSE). The original [pc-thelaststory](licenses/pc-thelaststory-MIT.txt) and [WiiKit](licenses/wiikit-MIT.txt) notices are preserved. See the [third-party notices](licenses/) and [dependency notes](android/README.md#licence) for SDL, the RVZ codecs and other components.

This independent fan project is unaffiliated with Mistwalker, AQ Interactive, Nintendo or XSEED. The game, artwork and trademarks belong to their respective owners.
