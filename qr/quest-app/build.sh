#!/bin/bash
# Builds EquipmentQRTracker.apk into qr/quest-app/out. Needs a JDK and the Android SDK (ANDROID_HOME) with platform 34 and build-tools.
# Signing: set QR_KEYSTORE and QR_KEYPASS to keep one key. Otherwise a new key is made in key.p12 (kept out of git); an app
# signed with another key must be uninstalled from the headset before this one installs.
set -euo pipefail
A=$(cd "$(dirname "$0")" && pwd); O=$A/out; mkdir -p "$O"; W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
BT=$(ls -d "${ANDROID_HOME:?Set ANDROID_HOME}"/build-tools/* | sort -V | tail -1); L=$ANDROID_HOME/platforms/android-34/android.jar
Z=$A/zxing-core-3.5.3.jar
[ -f "$Z" ] || curl -fsSL -o "$Z" https://repo1.maven.org/maven2/com/google/zxing/core/3.5.3/core-3.5.3.jar
mkdir "$W/cls" "$W/dex"
"$BT/aapt2" compile --dir "$A/res" -o "$W/res.zip"
"$BT/aapt2" link -I "$L" --manifest "$A/AndroidManifest.xml" --min-sdk-version 32 --target-sdk-version 34 -o "$W/u.apk" "$W/res.zip"
javac -nowarn -source 8 -target 8 -cp "$L:$Z" -d "$W/cls" "$A"/java/local/avxr/qr/*.java
(cd "$W/cls" && jar cf "$W/app.jar" .)
"$BT/d8" --release --min-api 32 --lib "$L" --output "$W/dex" "$W/app.jar" "$Z"
(cd "$W/dex" && zip -q "$W/u.apk" classes.dex)
"$BT/zipalign" -f 4 "$W/u.apk" "$W/a.apk"
K=${QR_KEYSTORE:-$A/key.p12}; export QR_KEYPASS=${QR_KEYPASS:-equipment}
[ -f "$K" ] || keytool -genkeypair -keystore "$K" -storetype PKCS12 -storepass:env QR_KEYPASS -alias qr -keyalg RSA -keysize 2048 -validity 9000 -dname "CN=Equipment QR Tracker"
"$BT/apksigner" sign --ks "$K" --ks-pass env:QR_KEYPASS --out "$O/EquipmentQRTracker.apk" "$W/a.apk"
"$BT/apksigner" verify "$O/EquipmentQRTracker.apk"; echo "$O/EquipmentQRTracker.apk"
