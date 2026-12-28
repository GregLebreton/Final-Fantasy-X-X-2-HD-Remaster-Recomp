#!/bin/sh
# Build, package, install and start a game on the Thor, then pull its log and a screenshot.
#   tools/run_thor.sh [--no-build] [--ffx2] [seconds] [KEY=VALUE...]
#   e.g. tools/run_thor.sh 60 FFX_STATS=1
# The game files must be in the app's folder first (tools/push_game.sh). The KEY=VALUE lines
# go to ffx.env in the game folder, which the game reads at start (an empty list clears it).
# Installing over a running copy of this app ends its game; other apps are not touched.
set -eu
export MSYS_NO_PATHCONV=1
HERE=$(cd "$(dirname "$0")/.." && (pwd -W 2>/dev/null || pwd))
DEV_TOOLS=${DEV_TOOLS:-$(cd ~ && (pwd -W 2>/dev/null || pwd))/dev-tools}
export DEV_TOOLS
ANDROID_HOME=${ANDROID_HOME:-$DEV_TOOLS/android-sdk}
ADB=${ADB:-$ANDROID_HOME/platform-tools/adb.exe}
JDK=${JAVA_HOME:-$(ls -d "$DEV_TOOLS"/jdk-17* | head -1)}
GRADLE=${GRADLE:-$(ls -d "$DEV_TOOLS"/gradle-*/bin/gradle | tail -1)}
PY=${PY:-python}
PKG=com.ffxandroid.ggd
D=/sdcard/Android/data/$PKG/files
TOP_DISPLAY=${TOP_DISPLAY:-4630946441858561667}   # the Thor's top screen, for screencap -d
BUILD=1; ONLY=0; EXE=FFX.exe
while [ $# -gt 0 ]; do
  case "$1" in
    --no-build) BUILD=0; shift;;
    --build-only) ONLY=1; shift;;
    --ffx2) EXE=FFX-2.exe; shift;;
    *) break;;
  esac
done
WAIT=${1:-30}; [ $# -gt 0 ] && shift
if [ $BUILD = 1 ]; then
  "$PY" "$HERE/tools/build_android.py" > "$HERE/build/native.log" 2>&1 || { tail -20 "$HERE/build/native.log"; exit 1; }
  ( cd "$HERE/android" && JAVA_HOME="$JDK" ANDROID_HOME="$ANDROID_HOME" \
    "$GRADLE" --no-daemon --console=plain -q assembleDebug > "$HERE/build/gradle.log" 2>&1 ) \
    || { grep -A8 "went wrong" "$HERE/build/gradle.log"; exit 1; }
  [ $ONLY = 1 ] && { echo "built: $HERE/android/app/build/outputs/apk/debug/app-debug.apk"; exit 0; }
  $ADB shell am force-stop $PKG
  $ADB install -r --no-streaming "$HERE/android/app/build/outputs/apk/debug/app-debug.apk" > /dev/null
fi
$ADB shell am force-stop $PKG
# a sleeping device pauses the game before SDL has a surface: nothing would run
if $ADB shell dumpsys power | grep -q "mWakefulness=Asleep"; then
  echo "the device is asleep (screen off): wake and unlock it, then run again" >&2; exit 2
fi
: > "$HERE/build/ffx.env"
for kv in "$@"; do echo "$kv" >> "$HERE/build/ffx.env"; done
$ADB shell "run-as $PKG sh -c 'cat > $D/ffx.env'" < "$HERE/build/ffx.env"
$ADB logcat -c
$ADB shell am start -n $PKG/.GameActivity --es exe "$EXE" > /dev/null
sleep "$WAIT"
$ADB shell cat $D/ffx.log > "$HERE/build/thor-ffx.log" || true
$ADB logcat -d > "$HERE/build/logcat.txt" || true
$ADB exec-out screencap -p -d "$TOP_DISPLAY" > "$HERE/build/screen.png" || true
echo "alive: $($ADB shell pidof $PKG || echo no)"
grep -a "\[crash\]\|FATAL\|\[stats\]" "$HERE/build/thor-ffx.log" | tail -8 || true
wc -l < "$HERE/build/thor-ffx.log"
