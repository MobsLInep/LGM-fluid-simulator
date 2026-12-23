#!/bin/sh
# Makes docs/cylinder.gif (speed above, vorticity below) from the headless mode.
# Needs ffmpeg. Usage: scripts/make_gif.sh [path to lbm-fluid-simulator]
set -eu
app=${1:-build/bin/lbm-fluid-simulator}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

# One shedding cycle takes 1296 steps, so 36 frames 36 steps apart loop cleanly.
# Skip the first 20016 steps (556 frames), while the wake develops.
for field in speed vorticity; do
    "$app" --headless --field $field --steps 21276 --every 36 --out "$tmp/$field" &
done
wait
ffmpeg -v error -y -start_number 556 -framerate 18 -i "$tmp/speed/frame_%04d.png" \
    -start_number 556 -framerate 18 -i "$tmp/vorticity/frame_%04d.png" -frames:v 36 \
    -filter_complex "[0][1]vstack,split[a][b];[a]palettegen=max_colors=128[p];[b][p]paletteuse=dither=bayer:bayer_scale=4" \
    docs/cylinder.gif
