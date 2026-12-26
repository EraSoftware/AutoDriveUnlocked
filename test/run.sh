#!/bin/sh
# Runs the finished .asi against the simulated game, in a new temporary folder: all cases at 60 frames a second, and at 22, as in busy streets.
# usage: test/run.sh path/to/vicehook/inc [path/to/vise/source path/to/vise/release]
# On Windows in w64devkit's shell; on Linux with g++-mingw-w64-x86-64 under Wine. WINEPREFIX may name a Wine prefix that is there already;
# otherwise each run makes a new one, some 700 MB. ONLY="name|name" runs only the cases with these words in their names, RATES="30" only at that rate.
# With VISE's source and release, the .asi also runs on the ViceHook.dll that VISE ships.
# cases.cpp checks the controls, the prompts, trips, recordings and single situations at all speeds; rules_check.cpp checks the plain
# arithmetic: how Speeds 1 to 3 are learned, what others on the road mean, when a car is stuck, and the list of speeds; drift_check.cpp slides a model
# of a car around bends.
set -e
cd "$(dirname "$0")"
sdk=${1:?usage: test/run.sh path/to/vicehook/inc [vise source, vise release]}
asi=${ASI:-../AutoDriveUnlocked.asi}
out=${OUT:-$(mktemp -d)}
mkdir -p "$out"
case "$(uname -s)" in
Windows*|MINGW*) cxx=g++ wine= ;;
*)
    cxx=x86_64-w64-mingw32-g++ wine=${WINE:-/usr/lib/wine/wine64}
    export WINEDEBUG=-all WINEPREFIX="${WINEPREFIX:-$out/prefix}"
    ;;
esac
build() { $cxx -std=c++20 -static -isystem "$sdk" -I. "$@"; }
mkdir "$out/bin" "$out/rules" "$out/drift" "$out/driver"
build -O1 -o "$out/bin/cases.exe" cases.cpp &
build -O1 -shared -o "$out/bin/ViceHook.dll" fake_vicehook.cpp &
build -O1 -shared -DOLD_VICEHOOK -o "$out/bin/old.dll" fake_vicehook.cpp &
build -O2 -o "$out/rules/rules_check.exe" rules_check.cpp &
build -O2 -o "$out/drift/drift_check.exe" drift_check.cpp &
build -O2 -o "$out/driver/pilot_check.exe" pilot_check.cpp &
if [ -n "$3" ]; then
    mkdir "$out/vise"
    cp "$asi" "$out/vise/AutoDriveUnlocked.asi"
    cp "$3/ViceHook.dll" "$out/vise/"
    printf "[AutoDriveUnlocked]\nlist_label2=0x7B20F4D2\n" > "$out/vise/AutoDriveUnlocked.ini"  # fake_vicehook.cpp's label for Speed 2
    build -O1 -isystem "$2/sdk/include" -isystem "$2/core/include" -isystem "$2/compat/vicehook/include" -o "$out/vise/vise_bridge.exe" vise_bridge.cpp &
fi
wait
[ -z "$wine" ] || "$wine" wineboot -i >/dev/null 2>&1 || true
start() { (cd "$out/$1" && program=./$2 && shift 2 && { timeout 280 $wine "$program" "$@" > out.txt 2>&1 && echo 0 || echo 1; } > code.txt) & }
start rules rules_check.exe
start drift drift_check.exe
start driver pilot_check.exe
if [ -n "$3" ]; then cp "$out/bin/ViceHook.dll" "$out/vise/Sim.dll"; start vise vise_bridge.exe; fi
for FPS in ${RATES:-60 22}; do
    export FPS
    for part in controls calm fastest trips pilot old none late hid; do
        dir=$out/$part$FPS
        mkdir "$dir"
        cp "$asi" "$dir/AutoDriveUnlocked.asi"
        cp "$out/bin/cases.exe" "$dir/"
        # Only one part is for the plugin's own driver. In the others Speed 4 is the game's.
        printf "[AutoDriveUnlocked]\nkey_drive=0xBA\nown_driver=%d\n" $([ $part = pilot ] && echo 1 || echo 0) > "$dir/AutoDriveUnlocked.ini"
        case $part in
        old) cp "$out/bin/old.dll" "$dir/ViceHook.dll" ;;
        none) ;;
        *) cp "$out/bin/ViceHook.dll" "$dir/" ;;
        esac
        start "$part$FPS" cases.exe "$part"
    done
done
wait
bad=0
for d in "$out"/*/out.txt; do cat "$d"; [ "$(cat "${d%out.txt}code.txt")" = 0 ] || bad=1; done
exit $bad
