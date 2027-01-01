# Btelcon New for Android

Btelcon New's Android app supports **Android 8.0 (API 26) and later** and requires OpenGL ES 3.2. The APK is built without Gradle by `build_apk.sh`; the Android workflow in `.github/workflows/android.yml` builds and signs it. The launcher follows the phone's orientation and uses a responsive device-width page; the game itself remains landscape.

## Choose the APK for the phone

The workflow produces a separate APK for each native ABI:

| Device ABI | APK artifact |
| --- | --- |
| 64-bit ARM (`arm64-v8a`) | `btelcon-android-arm64-v8a` |
| 32-bit ARM (`armeabi-v7a`) | `btelcon-android-armeabi-v7a` |
| x86_64 emulator | `btelcon-android-x86_64` |

Each APK contains native libraries for only the ABI in its name. In particular, an `arm64-v8a` APK cannot be installed on a device that reports `armeabi-v7a`; Android reports `INSTALL_FAILED_NO_MATCHING_ABIS`. Download the `armeabi-v7a` artifact for that phone instead of renaming the arm64 APK.

The artifacts are available from **Actions → Btelcon Android → `Btelcon APK (<abi>)` → Artifacts** after a successful workflow run. Install the matching file with Android's installer or:

```sh
adb install -r Btelcon-<version>-armeabi-v7a.apk
```

Use the corresponding `arm64-v8a` filename on a 64-bit ARM phone. Android 8.0.0 is API 26, which is the app's minimum SDK; no older Android version is supported.

## Local packaging

Set `ANDROID_HOME` to an Android SDK with platform 34 and build-tools, and `ANDROID_NDK_ROOT` to the NDK. Build the native libraries with the NDK Android toolchain using `ANDROID_ABI=arm64-v8a` or `ANDROID_ABI=armeabi-v7a` and `ANDROID_PLATFORM=android-26`, then run:

```sh
ANDROID_ABI=armeabi-v7a bash android/build_apk.sh \
  <cmake-build-dir> <launcher-ui-index.html> Btelcon-armeabi-v7a.apk <version> <version-code>
```

The packaging script uses API 26 for both the manifest and D8, and packages `launcher/assets/btelcon_icon.png` as the app icon. Set `ANDROID_KEYSTORE` and `ANDROID_KEYSTORE_PASSWORD` to use a persistent signing key. The Android workflow requires the `ANDROID_KEYSTORE_BASE64` and `ANDROID_KEYSTORE_PASSWORD` secrets for push and manually dispatched builds. A pull-request run without them uses an explicitly disposable test key and adds `-pr-test` to the APK filename; that test APK is not an update artifact. A phone cannot install an update over an APK signed with a different key.

For a disposable local test build only, set `ANDROID_ALLOW_THROWAWAY_KEY=1`; do not use that build to update an existing installation. Updating with the same package and signing key preserves app-private data. Uninstalling and then reinstalling the app is different: Android deletes its private internal data, so keep a separate backup if you need to recover after a true reinstall.
