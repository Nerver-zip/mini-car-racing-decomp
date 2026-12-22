#!/bin/sh
# MCRE-02 proof of concept: generate, play and compare. Linux x86-64.
#
#   tools/hd_poc/run.sh setup             build, fetch the upscaler, make a Python venv
#   tools/hd_poc/run.sh generate [PACK..] build the texture packs (default: original mix clean natural)
#   tools/hd_poc/run.sh play [A|B|C|D|E]  drive; F1..F5 switch modes live
#   tools/hd_poc/run.sh demo [A|B|C|D|E]  the same with the autopilot driving
#   tools/hd_poc/run.sh compare           same tick in every mode, as pictures (no window)
#   tools/hd_poc/run.sh bench             frame times per mode (no window)
#
# Everything is written below build/mcre-02 (git-ignored); the DAT is only read.
set -eu
cd "$(dirname "$0")/../.."
root=${ROOT:-build/mcre-02} course=${COURSE:-0} model=${MODEL:-2} variant=${VARIANT:-8}
art=$root/course$course tools=$root/tools py=$root/venv/bin/python
release=https://github.com/xinntao/Real-ESRGAN/releases/download/v0.2.5.0
weights=https://raw.githubusercontent.com/upscayl/custom-models/main/models

fetch() { # url file sha256
    [ -f "$2" ] || curl -fL --create-dirs -o "$2.part" "$1"
    [ -f "$2" ] || mv "$2.part" "$2"
    echo "$3  $2" | sha256sum -c - >/dev/null || { echo "bad checksum: $2" >&2; exit 1; }
}
game() {
    build/release/mcr_race_viewer --drive --time-trial --time-trial-laps "${LAPS:-3}" \
        --course "$course" --model "$model" --variant "$variant" \
        --size "${WIDTH:-1920}" "${HEIGHT:-1080}" "$@"
}
headless() { # real GPU through EGL, no window and no sound
    env -u DISPLAY -u WAYLAND_DISPLAY SDL_VIDEO_DRIVER=offscreen SDL_AUDIO_DRIVER=dummy \
        MCR_HD_PACKS="$art/packs" MCR_HD_AUTOPILOT=1 "$@"
}
command=${1:-help}
[ $# -eq 0 ] || shift
case $command in
setup)
    cmake --preset release
    cmake --build --preset release --target mcr_race_viewer mcr_hd_export
    zip=realesrgan-ncnn-vulkan-20220424-ubuntu.zip
    fetch "$release/$zip" "$tools/$zip" e5aa6eb131234b87c0c51f82b89390f5e3e642b7b70f2b9bbe95b6a285a40c96
    [ -x "$tools/realesrgan/realesrgan-ncnn-vulkan" ] || {
        mkdir -p "$tools/realesrgan"
        python3 -I -m zipfile -e "$tools/$zip" "$tools/realesrgan"
        chmod +x "$tools/realesrgan/realesrgan-ncnn-vulkan"
    }
    name=RealESRGAN_General_WDN_x4_v3
    fetch "$weights/$name.bin" "$tools/upscayl-models/$name.bin" 74eae91a6230cbe5b931be6c49141faaff0034976933d4da9accb77c329c8a78
    fetch "$weights/$name.param" "$tools/upscayl-models/$name.param" 22174924330297357434ad21ed0af7f4b820008d2a502b492754d130d4142714
    [ -x "$py" ] || python3 -m venv "$root/venv"
    "$py" -m pip install -q numpy pillow scipy
    ;;
generate)
    build/release/mcr_hd_export "$art/original" "$course" "$model" "$variant"
    [ $# -gt 0 ] || set -- original mix clean natural
    "$py" tools/hd_poc/enhance.py "$art/original" "$tools" "$art/packs" "$@"
    "$py" tools/hd_poc/labels.py "$art/packs/labels.pack"
    ;;
play | demo)
    [ "$command" = play ] || export MCR_HD_AUTOPILOT=1
    MCR_HD_PACKS=$art/packs MCR_HD_MODE=${1:-D} MCR_HD_FULLSCREEN=${FULLSCREEN-1} game
    ;;
compare)
    out=$root/shots/$(date +%Y%m%d-%H%M%S)
    headless MCR_HD_STEPS=4 MCR_HD_SHOTS="${1:-240,900,1500,2100}" MCR_HD_OUT="$out" \
        MCR_HD_STOP="${2:-2110}" "$0" _game >/dev/null
    for f in "$out"/*.ppm; do "$py" -c 'import sys;from PIL import Image;Image.open(sys.argv[1]).save(sys.argv[1][:-3]+"png")' "$f" && rm "$f"; done
    echo "$out"
    ;;
bench)
    for mode in ${1:-A B C D E}; do
        headless MCR_HD_STEPS=2 MCR_HD_BENCH=1 MCR_HD_MODE=$mode MCR_HD_STOP=3000 "$0" _game | grep hd_bench=
    done
    ;;
_game) game --no-audio ;;
*) sed -n '2,11p' "$0" ;;
esac
