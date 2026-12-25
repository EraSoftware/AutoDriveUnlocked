#!/bin/sh
# Builds AutoDriveUnlocked.asi, on Windows in w64devkit's shell, on Linux with g++-mingw-w64-x86-64.
# usage: build.sh path/to/vicehook/inc   (the folder with the ViceHook SDK's main.h and types.h)
set -e
case "$(uname -s)" in
Windows*|MINGW*) cxx=g++ ;;
*) cxx=x86_64-w64-mingw32-g++ ;;
esac
$cxx -std=c++17 -O2 -Wall -Wextra -shared -static -s -isystem "${1:?usage: build.sh path/to/vicehook/inc}" \
    -o AutoDriveUnlocked.asi auto_drive_unlocked.cpp -lhid -lsetupapi
