# Sign and publish The Last Story Native 0.44

**For the supplied APK on Windows 10 or 11 x64, use the portable signer below.** Windows PowerShell is included with Windows. You do not need Python, Android Studio, a JDK installation or the game.

If you are building your own installer, start with [Build from source](#build-from-source), then use [Manual signing](#manual-signing). The portable signer only accepts the exact unsigned 0.44 APK supplied with this release.

## Portable signing on Windows

1. **Extract the release kit** into a writable folder on your PC. Keep the source ZIP inside it intact. If you downloaded the files separately, extract [Sign-LastStory-0.44.cmd](Sign-LastStory-0.44.cmd) from the top level of the source ZIP and put it beside `The-Last-Story-Native-0.44-arm64-v8a-unsigned.apk`. Keep both filenames unchanged.
2. **Double-click the script.** Check whether it will create a key or reuse one. If you already have a release key elsewhere, stop and restore it first. Review the [Android SDK terms](https://developer.android.com/studio#terms) and enter **Y** if you accept them.
3. **Enter the key password.** For a new key, choose a long, unique password, type it twice, then enter it again to sign. For an existing key, enter its password once. Typing stays hidden. Save the password in a password manager.
4. **Wait for “Signed and verified.”** The script leaves the original APK untouched and writes two files in the same folder.

| Output | Purpose |
| --- | --- |
| `The-Last-Story-Native-0.44-arm64-v8a.apk` | Signed installer to test and publish |
| `The-Last-Story-Native-0.44-arm64-v8a.apk.sha256` | Checksum for that signed installer |

**Before publishing, make an encrypted offline backup of your key.** The script keeps the PKCS12 keystore at `%USERPROFILE%\AndroidSigning\laststory-release.p12` with alias `laststory`. Keep it private and store the password separately. Future updates use the same key. Never commit it to Git or upload it with a release.

The script records the public certificate fingerprint in `%USERPROFILE%\AndroidSigning\laststory-release.cert.sha256`. Keep a copy so you can check future releases. If the fingerprint changes or the key is missing while that record exists, the script stops. Restore the original key before continuing.

### What the script checks

The script checks the input APK before downloading anything. It downloads about 103 MiB of portable tools per run from Eclipse Adoptium and Google, verifies both archives by SHA-256 and extracts them into a temporary folder. It uses Temurin Java 21 and Android Build Tools 36.0.0 to check 16 KiB alignment, sign locally and verify a single release signer with APK Signature Scheme v3. It cleans up the temporary tools on exit.

The expected SHA-256 for the **unsigned** 0.44 APK is

```text
f7314cb226cecc524573405345399c30b07fe09c03e0ef9cc7baf1c24a31a948
```

- **Hash mismatch** — Get a fresh copy of the original file. If you built your own APK, use the manual route below.
- **Output already exists** — Move the existing signed APK and its checksum to a safe folder before trying again.
- **Signing failed** — Check the password and key location. A key created before a failed signing attempt remains available for the next run.

Continue to [Test and publish](#test-and-publish) after signing. The remaining setup instructions are for developers. Open this guide inside the extracted source tree to follow its links to project files.

## Manual signing

Use this route for a local build or an existing Android toolchain. The Python helper checks the package, payload and signature.

### 1. Prepare the Windows PC

1. Install Python 3.12 or newer, a JDK 21 distribution with `keytool.exe` and Android SDK Build Tools **36.0.0**. In Android Studio go to **SDK Manager → SDK Tools → Show Package Details** to select that version. The Build Tools include AAPT2, zipalign and apksigner.
2. Extract `LastStory-Android-0.44-Source.zip`. Open PowerShell **inside the extracted folder that contains README.md and android/**.
3. Copy your unsigned APK to Downloads. For the supplied file, compare its SHA-256 with the value above before signing. For a local build, use the checksum you recorded when you built it.
4. In the commands below, set the JDK and SDK paths to the locations on your machine. If JAVA_HOME already points to JDK 21, keep it. Both paths must point to the installation directories, without a trailing bin.

```powershell
$env:JAVA_HOME = "C:\Program Files\Java\jdk-21"
$env:ANDROID_HOME = "$env:LOCALAPPDATA\Android\Sdk"
$apk = "$HOME\Downloads\The-Last-Story-Native-0.44-arm64-v8a-unsigned.apk"
$keys = "$HOME\AndroidSigning"
$key = "$keys\laststory-release.p12"
py -3 --version
& "$env:JAVA_HOME\bin\java.exe" -version
& "$env:ANDROID_HOME\build-tools\36.0.0\aapt2.exe" version
Get-FileHash -Algorithm SHA256 -LiteralPath $apk | Format-List
```

### 2. Create the permanent key once

If you already have the key, including one created by the portable signer, skip this step and use that key in step 3. Keep your signing identity consistent across updates.

```powershell
New-Item -ItemType Directory -Force -Path $keys | Out-Null
if (Test-Path -LiteralPath $key) { throw "Key already exists. Keep it and skip key creation." }
& "$env:JAVA_HOME\bin\keytool.exe" -genkeypair -storetype PKCS12 -keystore $key -alias laststory -keyalg RSA -keysize 3072 -sigalg SHA256withRSA -validity 10000 -dname "CN=Last Story Android Community Release"
```

Enter a long, unique password at the prompt. The certificate name is public. Use a neutral name you are comfortable sharing. Save the password in a password manager and make an encrypted offline backup of the keystore. Never upload the keystore or commit it to Git. Keep it outside the project and any public or shared sync folder.

### 3. Sign and verify

```powershell
py -3 .\android\device\sign_release.py --apk "$apk" --keystore "$key"
if ($LASTEXITCODE -ne 0) { throw "Signing or verification failed" }
```

If you have the trusted unsigned SHA-256, append `--expect-sha256 YOUR_64_HEX_DIGITS` to the command for an automatic check. Enter the keystore password when prompted. The script checks the edition, expected payload, vibration permission, ARM64 libraries, 16 KiB alignment and signature. It also checks for a development certificate. It leaves the input unchanged and writes these two files beside it.

- `The-Last-Story-Native-0.44-arm64-v8a.apk` is the installable APK.
- `The-Last-Story-Native-0.44-arm64-v8a.apk.sha256` identifies those signed bytes.

Record the printed **Signer #1 certificate SHA-256 digest**. This is the public signing fingerprint. It stays the same across builds using that key. The APK checksum changes with the contents. Move any previous signed output to a safe location before running the helper again.

For future releases, supply the saved fingerprint as well as the correct APK path and version of the helper. Replace the example value below.

```powershell
$cert = "PASTE_THE_64_HEX_DIGIT_CERTIFICATE_SHA256_HERE"
py -3 .\android\device\sign_release.py --apk "$apk" --keystore "$key" --expect-cert "$cert"
```

The helper rejects an unexpected certificate before moving the candidate into place. Do not edit or realign a signed APK. Windows may show APK files as ZIP archives. Keep the original extension.

## Build from source

Use Ubuntu 24.04 on Linux x86-64 or under WSL2.

This route builds all project-specific Java and native components, the installer and the replacement GNU libiconv library. It uses standard SDKs and pinned upstream binaries for Clang, LLD and CPython. It takes no prior APK, retail disc, extracted game, generated game code or signing credentials.

On Windows, install Ubuntu 24.04 under WSL2 with `wsl --install -d Ubuntu-24.04` if needed. Inside Ubuntu, use the **Linux** Android command-line tools from [Android Developers](https://developer.android.com/studio#command-tools). Extract them so that `$HOME/Android/Sdk/cmdline-tools/latest/bin/sdkmanager` exists. Keep the build on the Linux filesystem, for example under `~/src`. Running a Windows SDK from WSL will not provide the Linux toolchain.

```bash
sudo apt update
sudo apt install -y git ca-certificates unzip build-essential cmake ninja-build dpkg xz-utils python3 openjdk-21-jdk-headless
export JAVA_HOME=/usr/lib/jvm/java-21-openjdk-amd64
export ANDROID_HOME="$HOME/Android/Sdk"
export ANDROID_NDK_HOME="$ANDROID_HOME/ndk/28.2.13676358"
export PATH="$JAVA_HOME/bin:$ANDROID_HOME/cmdline-tools/latest/bin:$ANDROID_HOME/build-tools/36.0.0:$PATH"
sdkmanager --sdk_root="$ANDROID_HOME" "platforms;android-36" "build-tools;36.0.0" "ndk;28.2.13676358"
```

Review the SDK licence prompts. Extract the source ZIP to a new directory or clone the repository. From the folder containing README.md, run

```bash
bash android/tests/source.sh
python3 android/device/build_device.py
sha256sum build/android/device/*-unsigned.apk
```

The first build downloads roughly 85 MiB of pinned dependencies in addition to the installed SDK and NDK. See [toolchain details](android/device/toolchain/README.md) for the dependency list and checksums. A download failure or a hash mismatch stops the build. Retain the verified `build/android/device-downloads/` directory privately so future builds can use `python3 android/device/build_device.py --offline`. The four SDL and RVZ source archives are in `build/`. A clean build with a separate populated cache can use `--cache /path/to/cache --offline`.

For signing on Windows, copy the unsigned output from WSL2 to a separate folder in Windows and follow [Manual signing](#manual-signing). The example uses Downloads. Replace YOUR_WINDOWS_USER with your account folder name and move any earlier APK with the same name out of Downloads first.

```bash
cp -i build/android/device/The-Last-Story-Native-0.44-arm64-v8a-unsigned.apk "/mnt/c/Users/YOUR_WINDOWS_USER/Downloads/"
```

Alternatively, on Linux use the same helper with `python3 android/device/sign_release.py --keystore "$HOME/AndroidSigning/laststory-release.p12"` after generating your external key with the same keytool arguments. Its default input is the aligned installer under `build/android/device/`.

## Test and publish

**Publish three files together** after testing. Attach the signed APK, its generated `.apk.sha256` file and the matching `LastStory-Android-0.44-Source.zip`. Keep the unsigned APK, the combined release kit and the kit’s input checksums out of the public release. Signing changes the APK checksum.

The application ID is `org.laststory.nativeport.wiikit.portable` and the version code is **46**.

1. Keep 0.43 installed. Back up saves in **Manage saves** before switching. Install the signed 0.44 APK alongside it, import your own supported US RVZ and allow a full compile. A new Android package has separate private storage and its own cache key.
2. Restore a backup in 0.44 and load it through regular **Play**. Test touch, handheld controls, pause, sound, shader preparation and longer gameplay. Check cancellation and retry during import. Close and relaunch to confirm the installed library is reused. Retain the old app until progress is verified.
3. Test an update with the same signing key before distributing later builds. Increase the version code each time. For direct APK distribution retain this signing identity. Review signing arrangements separately before using an app store.
4. Check that the source ZIP includes all notices, the unmodified libiconv tarball, lock file and build scripts. If you make changes, prepare a new source archive from the exact release commit and document the modifications. Keep the source available while offering the binary.
5. Exclude all private keys, game inputs, compiled game outputs, personal logs, captures, saves, tool caches and unsigned or debug installers from the repository. Review existing history before making a private repository public.

[Android app signing](https://developer.android.com/studio/publish/app-signing) · [apksigner](https://developer.android.com/tools/apksigner) · [zipalign](https://developer.android.com/tools/zipalign) · [Distribution notes](DISTRIBUTION.md)
