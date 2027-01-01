#!/usr/bin/env bash
# Run a custom course in the native viewer without opening a profile.
set -euo pipefail
range=01-10
selection='^(0?[1-9]|10)$'
if [[ ${1:-} == --classic ]]; then
    shift
    range=01-05
    selection='^0?[1-5]$'
elif [[ ${1:-} == --night ]]; then
    shift
    range=06-10
    selection='^(0?[6-9]|10)$'
fi
if (( $# > 1 )) || [[ $# == 1 && ! $1 =~ $selection ]]; then
    echo "Usage: $0 [01..10] or $0 --classic [01..05] or $0 --night [06..10]" >&2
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
    echo "Then run cmake --build --preset release --target mcr_race_viewer classic-trials" >&2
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
        printf '\nSolo Time Trial\n'
        if [[ $range != 06-10 ]]; then
            printf '\nClassic circuits\n'
            printf '  01  Orchard Park      NE  2 laps   Orchard and grass banks\n'
            printf '  02  Red Mesa          NE  1 lap    Canyon climbs and two bridges\n'
            printf '  03  Three Viaducts     W  1 lap    Mountain bridges\n'
            printf '  04  Fir Hollow         E  1 lap    Forest switchbacks\n'
            printf '  05  Sunset Basin      NE  2 laps   High desert at sunset\n'
        fi
        if [[ $range != 01-05 ]]; then
            printf '\nAfter Dark\n'
            printf '  06  Cable Pass         N  1 lap    Summit climb and five downhill bends\n'
            printf '  07  Tidal Gates        S  2 laps   Two routes around the basin\n'
            printf '  08  Knotwork           E  1 lap    Three loops and three crossings\n'
            printf '  09  Timber Crest       W  1 lap    Forest viaduct and three underpasses\n'
            printf '  10  Cutter Yard       SW  1 lap    Outer boost or rough shortcut\n'
        fi
        printf '\n'
        if [[ -n $previous ]]; then printf 'Enter to retry %s. ' "$previous"; fi
        read -r -p "Choose $range or Q to quit > " choice || exit 0
        choice=${choice:-$previous}
    fi
    if [[ $choice == [qQ] ]]; then exit 0; fi
    if [[ ! $choice =~ $selection ]]; then
        choice=
        continue
    fi
    printf -v previous '%02d' "$((10#$choice))"
    course="$root/out/trials/classic$previous.course"
    if [[ ! -s $course ]]; then
        target=classic-trials
        if (( 10#$previous >= 6 )); then target=classic-night-trials; fi
        echo "Missing $course. In $root run cmake --build --preset release --target $target" >&2
        exit 1
    fi
    laps=1
    if [[ $previous == 01 || $previous == 05 || $previous == 07 ]]; then
        laps=2
    fi
    printf '\nCircuit %s  /  Stallion  /  %d %s\n' "$previous" "$laps" "$( (( laps == 1 )) && echo lap || echo laps )"
    printf 'Arrow keys or WASD to drive. R to restart. Esc to return to the picker.\n'
    extra_args=()
    if (( 10#$previous >= 6 )); then
        extra_args+=(--graphics native,wide,filter)
    fi
    "$viewer" --dat "$dat" --exe "$exe" --size 960 720 "${extra_args[@]}" --drive --time-trial --time-trial-laps "$laps" \
        --model 7 --variant 2 --track-id "classic$previous" --course-file "$course" >/dev/null
    choice=
done
