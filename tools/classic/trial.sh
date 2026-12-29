#!/usr/bin/env bash
# Run a custom course in the native viewer without opening a profile.
set -euo pipefail
if (( $# > 1 )) || [[ $# == 1 && ! $1 =~ ^(0?[1-9]|10)$ ]]; then
    echo "Usage: $0 [01..10]" >&2
    exit 2
fi

root=$(cd -- "$(dirname -- "$0")/../.." && pwd)
viewer="$root/build/release/mcr_race_viewer"
dat="$root/extracted/asphalt-duell/datfile.dat"
exe="$root/original/asphalt-duell/AsphaltDuell.exe"
if [[ -n ${MCR_DISC:-} ]]; then
    dat="$MCR_DISC/datfile.dat"
    exe="$MCR_DISC/AsphaltDuell.exe"
fi
if [[ ! -x $viewer ]]; then
    echo "In $root run cmake --preset release" >&2
    echo "Then run cmake --build --preset release --target mcr_race_viewer classic-trials classic-night-trials" >&2
    exit 1
fi
if [[ ! -r $dat || ! -r $exe ]]; then
    echo "Missing local game files. Set MCR_DISC to the Asphalt Duell disc directory." >&2
    exit 1
fi

choice=${1:-}
previous=
while true; do
    if [[ -z $choice ]]; then
        printf '\nClassic circuits  /  Solo Time Trial  /  2 laps\n\n'
        printf '  01  Orchard Park      NE    Orchard and grass banks\n'
        printf '  02  Red Mesa          NE    Canyon climbs and two bridges\n'
        printf '  03  Three Viaducts     W    Mountain bridges\n'
        printf '  04  Fir Hollow         E    Forest switchbacks\n'
        printf '  05  Sunset Basin      NE    High desert at sunset\n'
        printf '\nAfter Dark\n'
        printf '  06  Beacon Ridge      NE    Figure eight and beacon viaduct\n'
        printf '  07  Breakwater Run    S     Two jumps through the harbor quays\n'
        printf '  08  Lantern Quarry    SW    Quarry switchback or narrow haul lane\n'
        printf '  09  Timber Crest      W     Three underpasses and a forest jump\n'
        printf '  10  Signal Works      NW    Rail viaduct and service-road fork\n\n'
        if [[ -n $previous ]]; then printf 'Enter to retry %s. ' "$previous"; fi
        read -r -p 'Choose 01-10 or Q to quit > ' choice || exit 0
        choice=${choice:-$previous}
    fi
    case $choice in
        q|Q) exit 0 ;;
        [1-9]|0[1-9]) previous=0${choice#0} ;;
        10) previous=10 ;;
        *) choice=; continue ;;
    esac
    course="$root/out/trials/classic$previous.course"
    if [[ ! -s $course ]]; then
        target=classic-trials
        if (( 10#$previous >= 6 )); then target=classic-night-trials; fi
        echo "Missing $course. In $root run cmake --build --preset release --target $target" >&2
        exit 1
    fi
    printf '\nCircuit %s  /  Stallion  /  2 laps\n' "$previous"
    printf 'Arrow keys or WASD to drive. R to restart. Esc to return to the picker.\n'
    "$viewer" --dat "$dat" --exe "$exe" --size 960 720 --drive --time-trial --time-trial-laps 2 \
        --model 7 --variant 2 --track-id "classic$previous" --course-file "$course" >/dev/null
    choice=
done
