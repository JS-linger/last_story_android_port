# Android 0.49.3 · Player shadow interpolation

This private update addresses the missing body-shadow midpoints in the Odin 3 bridge capture. It keeps the 0.49.2 signature requirement, app ID and game-code cache format. The build contains the runtime and compiler. It includes no game or user recording.

## Install and check

1. Save and exit the game. Keep the installed app, game import and cache in place.
2. On your Windows PC, extract the kit and double-click **Sign-LastStory-0.49.3.cmd**. Use the same release key and keep the key and password private.
3. After signing and verification, transfer **The-Last-Story-Native-0.49.3-arm64-v8a.apk** and install it over the existing app. Version code 54 normally prevents an in-place downgrade. The app can relink a valid ARM64 object cache and may recompile if it is unavailable.
4. Use normal Play with your previous settings. Leave Smooth 60, improved motion, shadow interpolation and refinements enabled. Run along the bridge and watch whether the body shadow moves smoothly with the player and sword.
5. Only if the problem remains, pause during movement and choose **Return to launcher → End session**. Use **Settings → Advanced → Save shadow replay → Save ZIP** before starting another session. The ZIP contains numerical rendering data only. You choose where to save it.

## Evidence from the 0.49.2 recording

The original desktop replay reproduced every recorded caster decision and active matrix within its numerical tolerance. All 48 retained updates had the same pattern. The earlier experimental rule for alternating shape names changed no decisions.

| Observation | 0.49.2 recording | 0.49.3 replay of the same data |
| --- | ---: | ---: |
| Body draws using an interpolated midpoint | 0 / 144 | 144 / 144 |
| Rigid attachment draws using an interpolated midpoint | 192 / 192 | 192 / 192 |
| Rigid outputs changed by the correction | — | 0 / 192 |

Three body draws used an abbreviated skeleton. Two lacked a camera joint under the expected name. One reused joint names that gave an inconsistent light transform. All three fell back to estimating the light from other objects. Four valid rigid draws belonged to a single model. Their light estimates agreed, but the fallback required two distinct models. The body stayed at the next real pose on the intermediate frame while the camera and attachment moved halfway.

The receiving surfaces sampled the rebuilt midpoint map on all 624 recorded draws. At the actor root, the projected texture coordinates differed by less than 0.003 texel between the real and midpoint receiver transforms. This build leaves the receiver and frame pacing unchanged.

## Correction and safeguards

For each adjacent tick, the rigid model supplies a candidate world-to-light transform L. With V the camera view, a camera joint C predicts a shadow matrix S through S = L × inverse(V) × C. Two distinct body joints agreed with that prediction under different camera names at both endpoints. The largest observed component error was below 0.0005. One update also changed the light projection, which makes averaging raw light-space matrices unsafe.

The renderer now accepts one consistent rigid owner only after finding two distinct transforms on a different indexed body. Each match must use the same paired camera bone at both endpoints, with every matrix element within 0.002 of the predicted value. Exact duplicate names count once. Conflicting candidates, missing history, incompatible roots, jumps and conflicting light estimates still fail closed. The original two-owner path remains available.

A verified body can share the result across its draws within the same pair of light passes. Each draw still needs its own unique shadow mesh history. The renderer transforms the shadow joints back into world space, interpolates them there, then expresses the midpoint in the current light. The matching camera bones supply evidence only. The body retains its own movement.

The search is limited to 32,768 bone and row comparisons per real update across all passes. The captured case checks a 159-bone palette against seven rows once and reuses the result. No GPU readback, additional render pass or shader is required. The replay ring now favours body travel so idle wrist motion is less likely to overwrite the run.

## Verification and limits

The recording covers deceleration and idle animation. It contains 15 updates with root motion and 33 with a stationary root. There was no full-speed stretch in the retained portion. The CPU replay measures matrices, not final device pixels.

A separate controlled test added camera-following travel in both directions to the recorded pose pairs. Four variants used approximately one or two world units of displacement per real tick. All 576 body draw attempts interpolated. A projection check compared 912 joint origins per variant with the world-space midpoint on a flat ground plane at the actor's feet. At the larger displacement, the estimated vertical RMS deviation fell from roughly 16–17 pixels to below 0.01 pixel. These are analytical results using synthetic translation at 1080p. They do not measure a visible shadow edge on the Odin.

Offscreen GLES tests exercised a moving camera and light, multiple shapes of one attachment, duplicate camera aliases, a body part drawn before the matching sibling and six rejection cases. The two positive cases kept the tracked marker stationary on all interpolated and real frames. No physical-device confirmation or device performance result is available for this revision.

## Source and replay

Apply **Shadow-0.49.3.patch** once to a clean [v0.47 tree](https://github.com/JS-linger/last_story_android_port/releases/tag/v0.47). It includes the cumulative runtime, launcher and test changes. After staging the portable host runtime, run the following from the source root on Linux.

```sh
bash android/tests/shadow_replay.sh /tmp/tls-replay
python3 android/tools/shadow_zip.py TLS-Shadow-0.49.2.zip /tmp/tls-replay --receivers receivers.json > draws.csv
```

The host compares each new result with the recorded version. Replaying the original Odin capture against this revision returns exit code 1 because exactly 144 decisions intentionally change from `no_anchor` to `proxy`. All attachment decisions and all anchor classifications should remain unchanged. For a matching 0.49.3 capture expect exit code 0. Exit code 2 signals a read or replay error. Use a fresh path for the optional JSON output.
