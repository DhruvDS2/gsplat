#!/usr/bin/env bash
# encode numbered png frames into an mp4
# owner orvin
set -euo pipefail
FRAMES=${1:-out/frames}
OUT=${2:-out/turntable.mp4}
FPS=${3:-30}
COUNT=${4:-}
VIDEO_ARGS=(-vf 'pad=ceil(iw/2)*2:ceil(ih/2)*2' -c:v libx264 -pix_fmt yuv420p)

if [[ -n "$COUNT" ]]; then
    if [[ ! "$COUNT" =~ ^[1-9][0-9]*$ ]]; then
        printf 'Frame count must be a positive integer\n' >&2
        exit 1
    fi
    for ((frame = 0; frame < COUNT; ++frame)); do
        printf -v INPUT_FRAME '%s/frame_%04d.png' "$FRAMES" "$frame"
        if [[ ! -f "$INPUT_FRAME" ]]; then
            printf 'Missing frame %s\n' "$INPUT_FRAME" >&2
            exit 1
        fi
    done
    VIDEO_ARGS+=(-frames:v "$COUNT")
fi

if [[ -d "$OUT" ]]; then
    printf 'Output path is a directory: %s\n' "$OUT" >&2
    exit 1
fi

WORK_DIR=$(mktemp -d "$(dirname -- "$OUT")/.make-video.XXXXXX")
VIDEO="$WORK_DIR/$(basename -- "$OUT")"
trap 'rm -f -- "$VIDEO"; rmdir -- "$WORK_DIR"' EXIT

ffmpeg -y -xerror -framerate "$FPS" -i "$FRAMES/frame_%04d.png" "${VIDEO_ARGS[@]}" "$VIDEO"
mv -f -- "$VIDEO" "$OUT"
echo "Wrote $OUT"
