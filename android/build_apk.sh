#!/usr/bin/env bash
# Puts the built libraries, the Java classes, the launcher's page and the certificates into a signed APK, with the SDK's own tools (no Gradle).
#   android/build_apk.sh <cmake build dir> <launcher ui html> <out.apk> <version name> <version code>
# ANDROID_ABI: what the libraries were built for (arm64-v8a when not said).
# The signing key: ANDROID_KEYSTORE (a PKCS12 file, password in ANDROID_KEYSTORE_PASSWORD, alias "falcon"). A disposable key is generated only when
# ANDROID_ALLOW_THROWAWAY_KEY=1 is explicitly set for a disposable test build; a phone cannot update over an APK signed with a different key.
set -euo pipefail

build=$1
page=$2
out=$3
version=$4
code=$5
here=$(cd "$(dirname "$0")" && pwd)
tools="$ANDROID_HOME/build-tools/$(ls "$ANDROID_HOME/build-tools" | sort -V | tail -1)"
# GitHub's Android image can contain a newer platform than the one this script was written against.
# Prefer API 34, then use the newest stable integer platform; never select a beta preview directory.
# The manifest still requests target API 34.
if [ -f "$ANDROID_HOME/platforms/android-34/android.jar" ]; then
    platform=android-34
else
    platform=$(find "$ANDROID_HOME/platforms" -mindepth 1 -maxdepth 1 -type d -name 'android-*' -printf '%f\n' | grep -E '^android-[0-9]+$' | sort -V | tail -1)
fi
if [ -z "$platform" ] || [ ! -f "$ANDROID_HOME/platforms/$platform/android.jar" ]; then
    echo "No installed Android platform with android.jar was found under $ANDROID_HOME/platforms" >&2
    exit 1
fi
jar="$ANDROID_HOME/platforms/$platform/android.jar"
work=$(mktemp -d)
abi=${ANDROID_ABI:-arm64-v8a}

mkdir -p "$work/res/drawable-nodpi" "$work/assets" "$work/classes" "$work/dex" "$work/lib/$abi"
# Use the launcher's Btelcon branding in the APK as well as in its UI.
icon="$here/../launcher/assets/btelcon_icon.png"
[ -f "$icon" ] || { echo "Btelcon launcher icon was not found: $icon" >&2; exit 1; }
cp "$icon" "$work/res/drawable-nodpi/icon.png"
cp "$page" "$work/assets/launcher.html"
cp "$here/../certs/cacert.pem" "$work/assets/cacert.pem"
for library in libfalcon_game.so libfalcon_launcher.so; do
    found=$(find "$build" -name "$library" | head -1)
    [ -n "$found" ] || { echo "$library was not built"; exit 1; }
    "$ANDROID_NDK_ROOT/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip" --strip-unneeded -o "$work/lib/$abi/$library" "$found"
done

# Keep the branded PNG byte-for-byte so CI can verify the packaged icon.
"$tools/aapt2" compile --no-crunch --dir "$work/res" -o "$work/res.zip"
"$tools/aapt2" link -o "$work/app.apk" -I "$jar" --manifest "$here/AndroidManifest.xml" --min-sdk-version 26 --target-sdk-version 34 \
    --version-name "$version" --version-code "$code" -A "$work/assets" "$work/res.zip"
javac -encoding utf-8 -source 11 -target 11 -classpath "$jar" -d "$work/classes" $(find "$here/java" -name '*.java')
"$tools/d8" --release --min-api 26 --lib "$jar" --output "$work/dex" $(find "$work/classes" -name '*.class')
(cd "$work/dex" && zip -q "$work/app.apk" classes.dex)
(cd "$work" && zip -q -r app.apk lib)
"$tools/zipalign" -f -p 4 "$work/app.apk" "$work/aligned.apk"

if [ -z "${ANDROID_KEYSTORE:-}" ]; then
    # A new key on every build makes Android treat an update like a different app. Keep a
    # disposable key only for an explicitly requested local test build, never as the default.
    if [ "${ANDROID_ALLOW_THROWAWAY_KEY:-0}" != "1" ]; then
        echo "No persistent Android signing key was supplied. Set ANDROID_KEYSTORE and ANDROID_KEYSTORE_PASSWORD, or set ANDROID_ALLOW_THROWAWAY_KEY=1 only for a disposable test APK." >&2
        exit 1
    fi
    ANDROID_KEYSTORE="$work/key.p12"
    export ANDROID_KEYSTORE_PASSWORD=falcon-throwaway
    keytool -genkeypair -keystore "$ANDROID_KEYSTORE" -storetype PKCS12 -storepass "$ANDROID_KEYSTORE_PASSWORD" -keypass "$ANDROID_KEYSTORE_PASSWORD" \
        -alias falcon -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=Falcon test build"
fi
"$tools/apksigner" sign --ks "$ANDROID_KEYSTORE" --ks-key-alias falcon --ks-pass env:ANDROID_KEYSTORE_PASSWORD --out "$out" "$work/aligned.apk"
# The public certificate fingerprint is safe to log and lets CI users compare update builds.
"$tools/apksigner" verify --print-certs "$out"
rm -rf "$work"
ls -l "$out"
