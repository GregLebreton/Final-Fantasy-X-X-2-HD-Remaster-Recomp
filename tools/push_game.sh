#!/bin/sh
# Copy the game files the app needs from the Steam or GOG copy on this PC to the Thor, into the app's
# folder (/sdcard/Android/data/com.ffxandroid.ggd/files): the exes, the five lifted DLLs, each
# game's data archive and the settings folder. About 21 GB for FFX, 17 GB more for FFX-2.
#   tools/push_game.sh [ffx|ffx2|both] [copy]
# copy: a folder, steam or gog (default: the copy found on this PC). tools/release.py checks it
# first, so a broken, changed or unknown copy is never sent.
# The app must be installed and started once (so its folder exists). Files already there are
# skipped (small ones compared by hash, the archives by size), so an interrupted copy can be run again.
# The game writes its settings and saves in User/: that folder is copied as the app (run-as,
# which the debug build allows), so the files are the app's own.
set -eu
export MSYS_NO_PATHCONV=1
DEV_TOOLS=${DEV_TOOLS:-$(cd ~ && (pwd -W 2>/dev/null || pwd))/dev-tools}
ANDROID_HOME=${ANDROID_HOME:-$DEV_TOOLS/android-sdk}
ADB=${ADB:-$ANDROID_HOME/platform-tools/adb.exe}
PKG=com.ffxandroid.ggd
D=/sdcard/Android/data/$PKG/files
TMP=/sdcard/Download/ffx-push.tmp
WHICH=${1:-ffx}
PY=${PY:-python}
HERE=$(cd "$(dirname "$0")/.." && (pwd -W 2>/dev/null || pwd))
FILES="msvcr110.dll msvcp110.dll fmodex.dll fmod_event.dll iggy_w32.dll"
case "$WHICH" in
  ffx) FILES="$FILES FFX.exe data/FFX_Data.vbf";;
  ffx2) FILES="$FILES FFX-2.exe data/FFX2_Data.vbf";;
  both) FILES="$FILES FFX.exe FFX-2.exe data/FFX_Data.vbf data/FFX2_Data.vbf";;
  *) echo "usage: $0 [ffx|ffx2|both] [copy]" >&2; exit 1;;
esac
GAME=$("$PY" "$HERE/tools/release.py" path ${2:+"$2"} --game "$WHICH" | tr -d '\r')
[ -n "$GAME" ] || exit 1
$ADB shell "run-as $PKG mkdir -p $D/data" 2>/dev/null || $ADB shell mkdir -p "$D/data"
for f in $FILES; do
  local_size=$(stat -c %s "$GAME/$f")
  dev_size=$($ADB shell "stat -c %s '$D/$f' 2>/dev/null" | tr -d '\r' || true)
  if [ "$dev_size" = "$local_size" ]; then
    same=1
    case "$f" in
      *.vbf) ;;
      *) [ "$(sha256sum < "$GAME/$f" | cut -c1-64)" = "$($ADB shell "sha256sum '$D/$f'" | cut -c1-64)" ] || same=0;;
    esac
    if [ $same = 1 ]; then echo "$f: there already"; continue; fi
  fi
  echo "$f: copying ($((local_size >> 20)) MB)"
  $ADB push "$GAME/$f" "$D/$f"
done
# the spells' and effects' code, one small DLL each (loaded in battle)
for g in $(case "$WHICH" in ffx) echo FFX;; ffx2) echo FFX-2;; both) echo FFX FFX-2;; esac); do
  n=$($ADB shell "ls '$D/magicFiles/$g' 2>/dev/null | wc -l" | tr -d '\r')
  if [ "$n" = "$(ls "$GAME/magicFiles/$g" | wc -l)" ]; then echo "magicFiles/$g: there already"; continue; fi
  # adb may not make folders inside the app's folder: pushed to Download, copied as the app
  $ADB shell "rm -rf $TMP && mkdir -p $TMP"
  $ADB push "$GAME/magicFiles/$g" "$TMP/" > /dev/null
  $ADB shell "run-as $PKG sh -c 'mkdir -p $D/magicFiles && cp -r $TMP/$g $D/magicFiles/' && rm -rf $TMP"
done
# settings (GameSetting.ini) and saves from this project's own runs on the PC, if the folder has
# any (neither store's install does: the game then makes its own): copied as the app, so it can write them (kept
# when the device has them already: they may be newer than the PC's)
if [ -d "$GAME/User" ] && [ -z "$($ADB shell "run-as $PKG ls $D/User 2>/dev/null")" ]; then
  $ADB shell "rm -rf $TMP && mkdir -p $TMP"
  $ADB push "$GAME/User" "$TMP/" > /dev/null
  $ADB shell "run-as $PKG sh -c 'cp -r $TMP/User $D/' && rm -rf $TMP"
fi
# No settings yet: the game would make its own, in Japanese. Given only this line, it keeps it and
# writes the rest. FFX_LANGUAGE: en (default), jp, fr, de, it, es, kr or ch.
INI="$D/User/Documents/Square Enix/FINAL FANTASY X&X-2 HD Remaster"
if [ -z "$($ADB shell "run-as $PKG ls '$INI/GameSetting.ini' 2>/dev/null")" ]; then
  echo "settings: new, language ${FFX_LANGUAGE:-en}"
  # written on the device: adb drops the \r from what is piped to it
  $ADB shell "printf 'Language=%s\\r\\n' '${FFX_LANGUAGE:-en}' | run-as $PKG sh -c 'mkdir -p \"$INI\" && cat > \"$INI/GameSetting.ini\"'"
fi
$ADB shell "ls -la $D $D/data; du -sh $D"
