# Sign The Last Story Native 0.44 on your PC

The Android release ID is `org.laststory.nativeport.wiikit.portable`, version code **46**. It installs alongside the earlier private preview. Signing establishes the identity for future releases. Keep the private key, password and backup under your control.

Choose one route. To sign the supplied aligned installer, follow **A**. To compile the installer yourself on Windows, follow **B** in WSL2, then return to **A**. The signing helper is in the source ZIP. Keep it with the other source files.

## A. Sign an unsigned APK on Windows

### 1. Prepare the PC

1. Install Python 3.12 or newer, a JDK 21 distribution with `keytool.exe` and Android SDK Build Tools **36.0.0**. In Android Studio go to **SDK Manager → SDK Tools → Show Package Details** to select that version. The Build Tools include AAPT2, zipalign and apksigner.
2. Extract `LastStory-Android-0.44-Source.zip`. Open PowerShell **inside the extracted folder that contains README.md and android/**.
3. Save the unsigned APK in Downloads. For the supplied artifact, compare its SHA-256 with the supplied checksum before signing. For a self-build use your own output from B.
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

Skip this step on later releases. If the file already exists, locate the correct key and verify its certificate. Creating a different key will normally stop existing users from updating in place.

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

## B. Build from source in Ubuntu 24.04 or WSL2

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

For PC signing copy only the unsigned output back to Windows, replacing YOUR_WINDOWS_USER with your account folder name.

```bash
cp build/android/device/The-Last-Story-Native-0.44-arm64-v8a-unsigned.apk "/mnt/c/Users/YOUR_WINDOWS_USER/Downloads/"
```

Alternatively, on Linux use the same helper with `python3 android/device/sign_release.py --keystore "$HOME/AndroidSigning/laststory-release.p12"` after generating your external key with the same keytool arguments. Its default input is the aligned installer under `build/android/device/`.

## C. Test and publish

1. Keep 0.43 installed. Back up saves in **Manage saves** before switching. Install the signed 0.44 APK alongside it, import your own supported US RVZ and allow a full compile. A new Android package has separate private storage and its own cache key.
2. Restore a backup in 0.44 and load it through regular **Play**. Test touch, handheld controls, pause, sound, shader preparation and longer gameplay. Check cancellation and retry during import. Close and relaunch to confirm the installed library is reused. Retain the old app until progress is verified.
3. Test an update with the same signing key before distributing later builds. Increase the version code each time. For direct APK distribution retain this signing identity. Review signing arrangements separately before using an app store.
4. Publish the signed installer, its signed checksum and matching complete source archive **together**. Include all notices, the unmodified libiconv tarball, lock file and build scripts. If you make changes, prepare a new source archive from the exact release commit and document the modifications. Keep the source available while offering the binary.
5. Exclude all private keys, game inputs, compiled game outputs, personal logs, captures, saves, tool caches and unsigned or debug installers from the repository. Review existing history before making a private repository public.

[Android app signing](https://developer.android.com/studio/publish/app-signing) · [apksigner](https://developer.android.com/tools/apksigner) · [zipalign](https://developer.android.com/tools/zipalign) · [Distribution notes](DISTRIBUTION.md)
