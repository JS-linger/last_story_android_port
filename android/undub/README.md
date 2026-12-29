# Japanese voices on Android

This is a development feature based on the PC port’s [UNDUB v1.2 installer](https://github.com/thebradshaw/laststory-native/blob/6d0d6e52b1106e3023b72117ee125711361c5a50/setup/work.cpp#L301-L359). The public 0.44 APK predates it. The game, the patch and the Japanese voice files are all supplied by the player.

## Install the patch

1. Import the unmodified US game in the app. Wait for **Play** to become available.
2. Allow about **2.5 GB of additional internal storage** for the installed patch, plus room for your source folder. For a replacement, keep enough space for both copies until it finishes.
3. Open **Settings → Japanese voices → Choose folder**. Pick one of the folders below using the Android file picker.
4. Keep the launcher open until it says the voices are enabled. Choose **Play**.

| If you have | Folder to select |
| --- | --- |
| An unpacked UNDUB v1.2 patch | The folder that contains `data`, or `data` itself. It must contain `UNDUB/files/sound`, `movie_xdelta`, `pack_xdelta/NA` and `preload_xdelta/NA` under `data`. Extract any nested archives first. |
| A patch installed by PC SETUP | Copy the complete `undub` folder to your device and select it. Its `files` folder must contain `sound`, `movie`, `pack` and `preload`. |

You can delete the external patch copy after the import succeeds. The launcher uses a private copy. It never runs an executable from the patch. The US game, original RVZ and saves stay separate. The patch also changes some English text, including character names.

## Switch languages

Return to the launcher, open **Settings → Japanese voices** and choose **Switch to English** or **Switch to Japanese**. The selection applies the next time you choose **Play**. Switching does not require importing or compiling the game again.

**Remove patch** deletes the private copy and restores English. **Replace patch** stages a new copy first. If validation fails or you cancel, the installed copy and previous language choice are preserved. Benchmarks, diagnostic runs, traces and Test Native 60 continue to use the original game files.

## Test build

For a separate installation, follow the [build instructions](../../SIGNING.md) and add `--undub-preview` to the build command.

```sh
python3 android/device/build_device.py --undub-preview
```

The output is `build/android/device/Last-Story-Undub-Preview-unsigned.apk`. Sign it with Android Build Tools using your own test key. The Windows signer for the published 0.44 download only accepts that specific release.

**The Last Story Undub** uses `org.laststory.nativeport.undub.portable`. It needs its own game import and compilation. Keep the original app installed. If you want to test an existing save, use [save transfer](../SAVES.md). A normal build keeps the original package ID.

For a playback check, listen to the same spoken line in the opening scene with Japanese on and off, then compare a movie, a character name and subtitle timing. Restart the app to check that it remembers the selection. Host tests use synthetic data and cannot confirm in-game playback.

## Implementation

The importer accepts replacements for existing US disc paths. It checks the sound archive, 18 movie replacements and the file pairs for `pack/filesystem` and `preload/boot`. It copies prepared files or decodes VCDIFF deltas against the installed game. A completed folder becomes active through a private directory rename. WiiKit reads `WIIKIT_OVERLAY` in the game process and updates the virtual disc file table to account for replacement sizes.

Run `bash android/tests/source.sh` on Linux with a JDK and CMake for the synthetic tests. These include a compressed multi-window delta, interrupted replacements, invalid inputs and language switching.

### Offline decoder sources

`decoders.tar.xz` contains verbatim source files from the following revisions. The archive hash is checked in [rvz_codecs.py](../rvz_codecs.py). Its licences are copied to the APK’s `assets/rvz-licenses.txt`.

- [xdelta3](https://github.com/jmacd/xdelta/tree/3422850e9f60639e9bc4c70d081430967550ad1d/xdelta3), Apache 2.0. The `xd3/` directory contains the main C file, the public and internal headers, decoder dependencies and LICENSE. The build excludes the CLI and encoder.
- [XZ Embedded](https://github.com/tukaani-project/xz-embedded/tree/52f2742ffcc8e19ad8fed94c03b8b16337b28bd0), 0BSD. The `xz/` directory contains COPYING, `linux/include/linux/xz.h`, `userspace/xz_config.h` and the decoder sources and headers from `linux/lib/xz/`.

The Android-specific `xdelta3-lzma.h` adapter uses XZ Embedded to preserve the three independent compressed streams across delta windows. The decoder supports plain, DJW and LZMA sections.
