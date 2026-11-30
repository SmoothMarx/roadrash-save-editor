#!/bin/sh
# Builds the Windows executable on Linux (or on Windows with MSYS2/MinGW).
set -e
cd "$(dirname "$0")"

CC=${CC:-x86_64-w64-mingw32-gcc}
RC=${RC:-x86_64-w64-mingw32-windres}

# embed whatever tracks are in music/ (the app is silent if there are none)
: > music.rc
i=1
for f in music/track*.mp3; do
  [ -f "$f" ] || continue
  printf 'MUSIC%d RCDATA "%s"\n' "$i" "$f" >> music.rc
  i=$((i+1))
done
cat music.rc

$RC app.rc -O coff -o app_res.o
$CC -O2 -std=c11 -municode -mwindows -Wall -Wextra \
    -o RoadRashSaveEditor.exe main.c app_res.o \
    -lcomctl32 -lshell32 -lcomdlg32 -lgdi32 -luser32 -lole32 -lgdiplus \
    -lmsimg32 -lshlwapi -lwinmm

# console self-test binary: same checksum code, run against real saves
$CC -O2 -std=c11 -Wall -Wextra -o selftest.exe selftest.c

ls -l RoadRashSaveEditor.exe selftest.exe
echo "build ok"
