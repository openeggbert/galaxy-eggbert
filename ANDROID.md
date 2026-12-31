# Android Build Instructions — galaxy-eggbert

This document explains how to build, install, and run galaxy-eggbert as an
Android APK using SDL3, the Android NDK, and CMake.

> **State (2026-12-30):** the debug APK (arm64-v8a and x86_64, NDK r29) builds, and it was played on a
> virtual phone (x86_64, Android 15): the menu, a mission by touch, the Setup, the background and back,
> a mission continued after the system ended the game. On a real phone only 0.5.0, the last version on the
> CNA engine, was played. 0.6.0 of 2026-12-31 builds for both processors; after the last changes to the menus it
> was not played on a phone, not even on a virtual one.

---

## Prerequisites

| Tool | Recommended version |
|------|---------------------|
| Android Studio | Ladybug (2024.2) or newer |
| Android SDK | API level 35 |
| Android NDK | 29.0.14206865 (r29, installed via SDK Manager) |
| CMake (SDK Manager) | 4.1.2 (`android/app/build.gradle` pins it) |
| Java (JDK) | 17 or 21 |
| Git | any recent version |

### Install NDK and CMake via Android Studio

1. Open **Android Studio → Settings → SDK Manager → SDK Tools**.
2. Check **NDK (Side by side)** version **29.0.14206865**.
3. Check **CMake** version **4.1.2**.
4. Click **Apply** and let Android Studio download and install.

---

## Clone and initialise submodules

```bash
git clone <repository-url> galaxy-eggbert
cd galaxy-eggbert
git submodule update --init --depth 1
```

Nothing else is needed beside the repository. SDL's Java part (`SDLActivity` and the rest) is compiled
from the same `third_party/SDL` as its native part, so the two always match. The minimum Android version
is 7.0 (API 24).

---

## Build the debug APK

```bash
cd galaxy-eggbert/android
./gradlew assembleDebug
# only the emulator's ABI, faster:
./gradlew assembleDebug -Pandroid.injected.build.abi=x86_64
```

The native build is the root `CMakeLists.txt`'s `GalaxyEggbert` target, built as
`libmain.so` on Android with `libSDL3.so` beside it (SDLActivity loads both and calls `SDL_main`, which
`SDL_main.h` makes of `main()`). It uses ccache when it is on `PATH` and at most four compile jobs.

The first build downloads Gradle (≈ 150 MB) and compiles the NDK libraries, so
it may take several minutes.  Subsequent incremental builds are much faster.

The produced APK is at:

```
galaxy-eggbert/android/app/build/outputs/apk/debug/app-debug.apk
```

---

## Install and run on a device or emulator

Enable **USB debugging** on your device (or start an AVD in Android Studio).

```bash
# Install
adb install app/build/outputs/apk/debug/app-debug.apk

# Launch
adb shell am start -n org.openeggbert.galaxyeggbert/org.openeggbert.speedyblupi.SpeedyBlupiActivity

# View logs (filter by the app's tag or by pid)
adb logcat -s SDL SpeedyBlupi
```

A build made with `-Pandroid.injected.build.abi=...` is marked test-only (the property is
Android Studio's): its APK lies in `app/build/intermediates/apk/debug/` and installs with
`adb install -t -r app-debug.apk`.

### Emulator without a device

```bash
emulator -avd <an x86_64 AVD, API 24+> -read-only -no-snapshot -no-window -no-audio \
         -no-boot-anim -gpu swiftshader_indirect
adb wait-for-device; adb shell getprop sys.boot_completed   # 1 when booted
adb install -t -r app/build/intermediates/apk/debug/app-debug.apk
adb shell am start -n org.openeggbert.galaxyeggbert/org.openeggbert.speedyblupi.SpeedyBlupiActivity
adb exec-out screencap -p > screen.png
adb logcat -s SDL SDL/APP GalaxyEggbert   # GalaxyEggbert: the game's stdout/stderr
```

`-read-only` leaves the AVD as it was. The x86_64 images need KVM (`/dev/kvm`); without it the
emulator falls back to software emulation (TCG), where Android itself barely runs (system
watchdog restarts, "System UI isn't responding") and the game takes many minutes to load: enough
to see it start, not to play. A touch must then be held for a few seconds to fall within a frame.

### Known limits

- A GPU may allow only 256 `GL_MAX_VERTEX_UNIFORM_VECTORS` (the emulator's does): the skinned models'
  shader must stay below it (`src/GalaxyEggbert/Render/Material.cpp`).
- The emulator without KVM needs `-accel off` now (`x86_64 emulation currently requires hardware
  acceleration!` otherwise); from the start to the title scene took about 35 minutes.
- The first start copies ~125 MB of assets into internal storage (seconds on a phone).

To uninstall:

```bash
adb uninstall org.openeggbert.galaxyeggbert
```

---

## Creating release signing key

Run this once to generate a keystore.  Keep the keystore and passwords safe — you
will need them for every future update.

```bash
cd android
keytool -genkeypair -v \
  -keystore speedy-blupi-release.keystore \
  -alias speedy-blupi \
  -keyalg RSA \
  -keysize 2048 \
  -validity 10000
```

> ⚠️ **Do not commit the keystore to version control.**
> ⚠️ **Do not lose the keystore.** If it is lost, you cannot publish future updates
> signed with the same key — users will have to uninstall and reinstall the app.

---

## Creating key.properties

Create the file `android/key.properties` (one directory above `app/`) with your
real passwords:

```properties
storeFile=speedy-blupi-release.keystore
storePassword=YOUR_STORE_PASSWORD
keyAlias=speedy-blupi
keyPassword=YOUR_KEY_PASSWORD
```

> ⚠️ **Do not commit `key.properties` to version control.**
> Both `key.properties` and `*.keystore` are listed in `.gitignore`.

---

## Building signed release APK

```bash
cd android
export JAVA_HOME=/path/to/jdk-17
./gradlew clean assembleRelease
```

Release APK output:

```
android/app/build/outputs/apk/release/app-release.apk
```

If `key.properties` is not present, the build will stop immediately with a clear
error message rather than a confusing Gradle failure.

---

## Verifying APK signature

```bash
apksigner verify --verbose app/build/outputs/apk/release/app-release.apk
```

---

## Installing release APK on a phone

```bash
adb install -r app/build/outputs/apk/release/app-release.apk
```

> Users who install the APK from outside the Play Store may need to enable
> **Install unknown apps** in their Android settings (Settings → Apps → Special
> app access → Install unknown apps).

---

## Supported ABIs

The current Gradle configuration builds for **arm64-v8a** and **x86_64** (the
latter for the emulator).  To add further ABIs edit `android/app/build.gradle`
and extend the `abiFilters` list:

```groovy
abiFilters 'arm64-v8a', 'x86_64', 'armeabi-v7a'
```

---

## Asset layout

`android/app/src/main/assets/` links the game's runtime folders, which are packaged
into the APK as they are:

| Source directory | Path in APK |
|------------------|-------------|
| `Content/` (backgrounds, icons, sounds, music) | `Content/` |
| `worlds3d/` | `worlds3d/` |
| `avatars3d/` | `avatars3d/` |
| `textures3d/` | `textures3d/` |

The game reads its files by relative paths with the C++ library (`std::ifstream`,
`std::filesystem`), which cannot see an APK's assets. So on its first start (and after
an update whose assets changed) it copies them into the app's internal storage and
works there (`src/GalaxyEggbert/App/AndroidAssets.cpp`). The build writes the list it
copies, `assets.txt`, whose first line is a stamp over the files' names, sizes and
times (`GalaxyAssetManifest` in `android/app/build.gradle`); a copy with the same
stamp is kept.

## Writable / persistent storage

The working directory is the app's internal storage (`/data/data/org.openeggbert.galaxyeggbert/files`),
so the save file (`savedata.txt`) and the editor's custom worlds (`customworlds/`) are
written there beside the copied assets. This storage:

- persists across app restarts,
- is cleared when the app is uninstalled,
- is **not** accessible to other apps.

## Android launcher icon

The launcher icon is generated from `icon.bmp` into `res/mipmap-*` PNG files.
Android does not use BMP directly for launcher icons.
If `icon.bmp` changes, regenerate the PNG density variants with:

```bash
# Flat icons
convert icon.bmp -resize 48x48   android/app/src/main/res/mipmap-mdpi/ic_launcher.png
convert icon.bmp -resize 72x72   android/app/src/main/res/mipmap-hdpi/ic_launcher.png
convert icon.bmp -resize 96x96   android/app/src/main/res/mipmap-xhdpi/ic_launcher.png
convert icon.bmp -resize 144x144 android/app/src/main/res/mipmap-xxhdpi/ic_launcher.png
convert icon.bmp -resize 192x192 android/app/src/main/res/mipmap-xxxhdpi/ic_launcher.png

# Round icons (circular crop)
for density_size in "mdpi:48" "hdpi:72" "xhdpi:96" "xxhdpi:144" "xxxhdpi:192"; do \
  density="${density_size%%:*}"; size="${density_size##*:}"; half=$((size/2)); \
  convert icon.bmp -resize ${size}x${size} \
    \( +clone -alpha extract -draw "fill white circle ${half},${half} ${half},0" \) \
    -alpha off -compose CopyOpacity -composite \
    android/app/src/main/res/mipmap-${density}/ic_launcher_round.png; \
done
```

---

## Troubleshooting

### Gradle build fails: "NDK not found"

Make sure the NDK version in `android/app/build.gradle` (`ndkVersion`)
matches what you installed in the SDK Manager.

### `adb: device not found`

- Enable **Developer Options** and **USB debugging** on your Android device.
- Try `adb devices` to confirm the device is listed.

### App crashes on launch

Check `adb logcat` for native crash details.  Common causes:

- Missing `libmain.so` — rebuild with `./gradlew assembleDebug`.
- Asset not found — the log names the file; check that it is in the APK's `assets/`.

### Audio is silent

If the log has mixer errors, check that the sound files are in the APK:

```bash
unzip -l app/build/outputs/apk/debug/app-debug.apk | grep sounds
```
