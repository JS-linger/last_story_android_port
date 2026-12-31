# Native 60 trials · Android 0.6.0-dev

The goal is 60 distinct game updates per second at the original game speed. This first build tests movement and camera timing. **Use 0.5.2 for normal play.** Combat windows, scripted events, gravity and collisions still need device testing. This build has no 120 Hz mode.

## Compare the same route

1. Install **The Last Story 0.6 Test** alongside the regular app. Import the US RVZ in the test app and let it finish compiling. To use an existing save, choose **Manage saves → Back up saves** in the regular app, then **Manage saves → Restore from backup** in the test app.
2. Choose a quiet, flat stretch with room to run. Load it once in the test app to warm up the shaders. Leave hybrid mode off. In **Settings → Graphics**, select a scale and effects and choose **Test Native 60 → Original 30**.
3. Load the save. Hold the stick fully forward for two seconds, release sharply and wait a second. Repeat three times without hitting anything. Pan the camera past a clear landmark and try a quick turn. Avoid menus and combat during the movement sample.
4. Pause and choose **Return to launcher**. Open **Settings → Advanced → Last performance → Export ticks**. **Export before starting another game.** The launcher replaces the trace on the next play.
5. Repeat with **Test Native 60 → Native 60** using the same save, route, scale and effects. Export the second ZIP. If 3× misses 60, a second pair at 1× helps isolate resolution-dependent costs.

Both runs use the original textures and voices, disable interpolation and start from a fresh copy of the test app's saves. **Trial progress is temporary.** Regular Play keeps the saved graphics settings and uses the test app's own saves.

## Read the captures

Run from the repository root with Python 3. The two ZIPs can also be shared directly for analysis.

```sh
python3 android/tools/compare_ticks.py TLS-Ticks-30-0.6.0-dev.zip TLS-Ticks-60-0.6.0-dev.zip
```

Look for roughly 30 and 60 updates/s and similar full-stick speed, remaining inertia and distance travelled after release. The motion measurements use nominal game time. Compare wall-clock update rates separately to detect slowdowns. The tool skips cutscenes, active events, missing player samples and leader changes. An unavailable metric means the trace lacked a qualifying sample.

The recorder takes one sample per game swap, up to 36,000 updates. The ZIP contains local timing, field and event flags, leader position, yaw, inertia, filtered controller input, device model, API level and build version. It excludes images, audio and save data. Work time spans the previous swap's return to the next swap's entry and includes internal waits. It can include pauses. The recorder itself can affect pacing.

## Timing changes

The [US executable reference](https://github.com/TheSoraHD/TheLastStoryDecomp/blob/d5f74f92752540395f63481e6b08ef76e303a099/docs/version-usa.md) identifies the matching revision. The Android app still translates the player's own game locally.

- [Character movement](https://github.com/TheSoraHD/TheLastStoryDecomp/blob/d5f74f92752540395f63481e6b08ef76e303a099/src/game/CharaTask.cpp#L2166-L2259) uses several per-update filters. The generator checks the address and instruction at 12 sites across the movement, sliding and alternate movement paths. For a fixed input to a filter updating velocity as `v' = A*v + B`, each half step uses `sqrt(A)*v + B/(1+sqrt(A))`. This preserves the decay and steady state over two updates. Turns with changing gain, snap thresholds and collision response can still differ.
- The [camera update](https://github.com/TheSoraHD/TheLastStoryDecomp/blob/d5f74f92752540395f63481e6b08ef76e303a099/src/game/GameCamera_unk.cpp#L553-L571) still runs every frame. Shake duration and target transitions advance on the 30 Hz clock. The hook also guards target and field-of-view history during blending. The game still samples random shake offsets each frame.
- The existing speed adjustments and 14 counter overrides remain in place. No new general rule halves arbitrary event or combat counters.

## Reproduce the checks

With the standard Android build prerequisites and WiiKit submodule available, run these commands on Linux. Host tests use synthetic inputs. The build produces an unsigned separate test variant in addition to the normal unsigned package. Use the **Test** package for side-by-side installation after signing it with a test key.

```sh
bash android/tests/source.sh
bash android/tests/native60.sh
python3 android/device/build_device.py --native60-test
```
