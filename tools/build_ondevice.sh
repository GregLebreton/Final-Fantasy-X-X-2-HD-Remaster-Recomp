#!/bin/sh
# Build the public APK, the one that can be shared: it holds no game code. On the device it takes
# the user's own Steam or GOG files and makes the games from them (tools/ondevice_build.py).
# Output: build/ffx-recomp-<version>-android-arm64.apk
# Needs what tools/build_android.py needs, and re2-recomp's build/termux (TERMUX: another folder;
# see tools/pack_ondevice.py). PY: a Python with capstone and pefile.
# FFX_SIGNING: the properties file of the release key (android/app/build.gradle.kts); the APK then goes to
# build/release/. Without it the debug key signs, for testing only.
# FOLDER_TEST=1 (2, 3...): a test version with a package of its own, beside the public one.
set -eu
HERE=$(cd "$(dirname "$0")/.." && (pwd -W 2>/dev/null || pwd))
DEV_TOOLS=${DEV_TOOLS:-$(cd ~ && (pwd -W 2>/dev/null || pwd))/dev-tools}
PY=${PY:-$(cd ~ && pwd)/Projects/re2-recomp/.venv/Scripts/python.exe}
"$PY" "$HERE/tools/pack_ondevice.py"
export JAVA_HOME=${JAVA_HOME:-$(ls -d "$DEV_TOOLS"/jdk-17* | head -1)} ANDROID_HOME=${ANDROID_HOME:-$DEV_TOOLS/android-sdk}
if [ -n "${FFX_SIGNING:-}" ]; then
  [ -f "$FFX_SIGNING" ] || { echo "no signing file: $FFX_SIGNING" >&2; exit 1; }
  KIND=release; TASK=assembleRelease; DIR="$HERE/build/release"
else
  KIND=debug; TASK=assembleDebug; DIR="$HERE/build"
fi
mkdir -p "$DIR"
OUT="$HERE/android/app/build/outputs/apk/$KIND/app-$KIND.apk"
rm -f "$OUT"
( cd "$HERE/android" && "$(ls -d "$DEV_TOOLS"/gradle-*/bin/gradle | tail -1)" --no-daemon --console=plain -q -Pondevice=true ${FOLDER_TEST:+-PfolderTest=true} clean "$TASK" )
V=$(sed -n 's/.*versionName = "\(.*\)".*/\1/p' "$HERE/android/app/build.gradle.kts")
APK="$DIR/ffx-recomp-$V${FOLDER_TEST:+-foldertest$FOLDER_TEST}-android-arm64.apk"
cp "$OUT" "$APK"
"$PY" "$HERE/tools/apk_check.py" "$APK"
ls -la "$APK"
