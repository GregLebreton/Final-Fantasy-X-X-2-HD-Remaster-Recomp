#!/bin/sh
# Run the app's file check (GameFiles.java) on the PC, on the Steam and GOG copies found here and
# on broken ones made from links to them in build/app_files_test (removed after).
set -eu
export MSYS_NO_PATHCONV=1
HERE=$(cd "$(dirname "$0")/.." && (pwd -W 2>/dev/null || pwd))
DEV_TOOLS=${DEV_TOOLS:-$(cd ~ && (pwd -W 2>/dev/null || pwd))/dev-tools}
JDK=${JAVA_HOME:-$(ls -d "$DEV_TOOLS"/jdk-17* | head -1)}
PY=${PY:-python}
T="$HERE/build/app_files_test"; P=com/ffxandroid/ggd
STEAM=$("$PY" "$HERE/tools/release.py" path steam 2>/dev/null | tr -d '\r')
GOG=$("$PY" "$HERE/tools/release.py" path gog 2>/dev/null | tr -d '\r')
"$PY" "$HERE/tools/release.py" tables > /dev/null
rm -rf "$T"; mkdir -p "$T/classes"
trap 'rm -rf "$T"' EXIT
"$JDK/bin/javac" -d "$T/classes" "$HERE/android/app/src/main/java/$P/GameFiles.java" "$HERE/android/app/src/main/java/$P/BigFile.java" "$HERE/android/app/src/test/java/$P/GameFilesTest.java"
"$JDK/bin/java" -cp "$T/classes" com.ffxandroid.ggd.GameFilesTest "$HERE/build/tables/assets/releases.txt" "$T/copies" "$STEAM" "$GOG"
