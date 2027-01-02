#!/usr/bin/env bash
# Run a glacial or volcanic circuit in the native viewer without opening a profile.
# Name, character and laps come from the file that was rendered with the circuit.
set -euo pipefail
usage() { echo "Usage: $0 [01..10] or $0 --glacial [01..05] or $0 --volcanic [06..10]" >&2; exit 2; }
first=1 last=10
case ${1:-} in
    --glacial) last=5; shift ;;
    --volcanic) first=6; shift ;;
esac
valid() { [[ $1 =~ ^(0?[1-9]|10)$ ]] && (( 10#$1 >= first && 10#$1 <= last )); }
if (( $# > 1 )) || { (( $# == 1 )) && ! valid "$1"; }; then usage; fi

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
    echo "Then run cmake --build --preset release --target mcr_race_viewer glacial-trials volcanic-trials" >&2
    exit 1
fi
if [[ ! -r $dat || ! -r $exe ]]; then
    echo "Missing local game files. Set MCR_DISC to the Asphalt Duell disc directory." >&2
    exit 1
fi

collection() { (( 10#$1 <= 5 )) && echo glacial || echo volcanic; }
field() { # FILE KEY   a string or a number near the start of the sidecar
    sed -n -E "1s/^.*\"$2\": (\"([^\"]*)\"|([0-9]+)),.*\$/\2\3/p" <<< "$(head -c 600 -- "$1")"
}
menu() {
    local number id info laps
    printf '\nSolo Time Trial\n'
    for (( number = first; number <= last; ++number )); do
        if (( number == 1 )); then printf '\nGlacial\n'; fi
        if (( number == 6 )); then printf '\nVolcanic\n'; fi
        printf -v id '%02d' "$number"
        info="$root/out/trials/$(collection "$id")$id.json"
        if [[ -s $info ]]; then
            laps=$(field "$info" laps)
            printf '  %s  %-16s %s %-5s %s\n' "$id" "$(field "$info" name)" "$laps" \
                "$( (( laps == 1 )) && echo lap || echo laps )" "$(field "$info" note)"
        else
            printf '  %s  (not rendered yet)\n' "$id"
        fi
    done
    printf '\n'
}

choice=${1:-}
previous=
while true; do
    if [[ -z $choice ]]; then
        menu
        if [[ -n $previous ]]; then printf 'Enter to retry %s. ' "$previous"; fi
        read -r -p "$(printf 'Choose %02d-%02d or Q to quit > ' "$first" "$last")" choice || exit 0
        choice=${choice:-$previous}
    fi
    if [[ $choice == [qQ] ]]; then exit 0; fi
    if ! valid "$choice"; then
        choice=
        continue
    fi
    printf -v previous '%02d' "$((10#$choice))"
    id="$(collection "$previous")$previous"
    course="$root/out/trials/$id.course"
    if [[ ! -s $course || ! -s ${course%.course}.json ]]; then
        echo "Missing $course. In $root run cmake --build --preset release --target $(collection "$previous")-trials" >&2
        exit 1
    fi
    laps=$(field "${course%.course}.json" laps)
    printf '\n%s  /  Stallion  /  %d %s\n' "$(field "${course%.course}.json" name)" "$laps" \
        "$( (( laps == 1 )) && echo lap || echo laps )"
    printf 'Arrow keys or WASD to drive. R to restart. Esc to return to the picker.\n'
    "$viewer" --dat "$dat" --exe "$exe" --size 960 720 --graphics native,wide,filter --drive \
        --time-trial --time-trial-laps "$laps" --model 7 --variant 2 --track-id "$id" \
        --course-file "$course" >/dev/null
    choice=
done
