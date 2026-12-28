#!/bin/sh
# Mini Map Quest build. Needs MinGW-w64 (GCC 12+, C++17): on Windows via MSYS2 (see .github/workflows/build.yml), on Linux via x86_64-w64-mingw32-*.
# The part*.cpp files are concatenated, in this order, into one translation unit (MiniMapQuest.cpp, not committed).
# Optional: DATA_PATH=/owner/repo/releases/download/mapdata/MiniMapQuest-mapdata.zip ./build.sh   (sets the first-run download address)
set -e
cd "$(dirname "$0")"
PREFIX="${MMQ_TOOL_PREFIX-x86_64-w64-mingw32-}"
EXTRA=""
[ -n "$DATA_PATH" ] && EXTRA="-DMMQ_OSS_DATA_PATH=L\"/$DATA_PATH\""
cat part1.cpp part_state.cpp part_log.cpp part_oss.cpp part_quest.cpp part_stubs.cpp part_rest.cpp part_net.cpp part_edit.cpp part_zones.cpp part_routes.cpp part_find.cpp part_team.cpp part_recap.cpp part_win.cpp part_help.cpp part_qview.cpp part_floors.cpp part_qrefresh.cpp part_lootapi.cpp part_untardata.cpp part_untar.cpp part_extracts.cpp part_qlinks.cpp part_qsync.cpp part_mapsync.cpp > MiniMapQuest.cpp
${PREFIX}windres MiniMapQuest.rc -O coff -o MiniMapQuest_res.o
PRIV=""
[ -n "$MMQ_PRIVATE" ] && PRIV="-DMMQ_PRIVATE"
${PREFIX}g++ -std=c++17 -O2 -Wall -Wno-unused -municode -mwindows -static -s $PRIV -Wl,--no-insert-timestamp $EXTRA MiniMapQuest.cpp MiniMapQuest_res.o -o MiniMapQuest.exe -lgdiplus -lcomctl32 -lshlwapi -lole32 -luxtheme -luuid -lwinhttp -lbcrypt
ls -la MiniMapQuest.exe && sha256sum MiniMapQuest.exe
