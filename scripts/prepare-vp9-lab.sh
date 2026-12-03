#!/usr/bin/env bash
set -euo pipefail
out=assets/generated/vp9-lab
mkdir -p "$out"
# Original synthetic clips; deterministic input, no network or external media.
for spec in motion360:640x360:testsrc2 detail360:640x360:testsrc fallback240:426x240:testsrc2; do
 IFS=: read -r name size filter <<< "$spec"
 ffmpeg -hide_banner -loglevel error -y -f lavfi -i "$filter=size=$size:rate=15" -frames:v 120 -an \
   -pix_fmt yuv420p -c:v libvpx-vp9 -profile:v 0 -b:v 450k -g 30 -lag-in-frames 0 \
   -auto-alt-ref 0 -threads 2 -row-mt 1 -deadline good -cpu-used 4 -f ivf "$out/$name.ivf"
done
(cd "$out" && sha256sum *.ivf > SHA256SUMS)
