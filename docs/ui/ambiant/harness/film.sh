#!/usr/bin/env bash
# Filme une animation du harnais (rendu GPU, sans fenêtre) : vidéo MP4 et planche des images.
#
#   ./film.sh /tmp/nav 60 view=ConsoleHomeDemo boot=0 do=right,right at=800 delay=700 every=33
#   → /tmp/nav.mp4 (à ~30 i/s), /tmp/nav-planche.png (une image sur `pas`), /tmp/nav-images/
# 2e argument : nombre d'images. `every` : écart en ms (33 par défaut). PAS=n : une image sur n
# dans la planche (défaut : de quoi faire 24 vignettes).
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
out="$1"; n="$2"; shift 2
every=33
for a in "$@"; do case "$a" in every=*) every="${a#every=}";; esac; done
dir="$out-images"
rm -rf "$dir"; mkdir -p "$dir"
SHOT_TIMEOUT=$(( 30 + n * every / 1000 * 2 )) "$here/shot.sh" "$dir/f" frames="$n" "$@"
fps=$(( 1000 / every ))
ffmpeg -loglevel error -y -framerate "$fps" -i "$dir/f-%03d.png" -c:v libx264 -pix_fmt yuv420p -crf 18 "$out.mp4"
pas="${PAS:-$(( (n + 23) / 24 ))}"
files=()
for i in $(seq 0 "$pas" $(( n - 1 ))); do
    f=$(printf '%s/f-%03d.png' "$dir" "$i")
    magick "$f" -resize 320x200 -fill white -undercolor '#000000a0' -pointsize 16 \
        -annotate +8+18 "$(( i * every )) ms" "$dir/v-$i.png"
    files+=("$dir/v-$i.png")
done
magick montage "${files[@]}" -tile 6x -geometry 320x200+2+2 -background black "$out-planche.png"
echo "$out.mp4  $out-planche.png  ($n images, toutes les $every ms)"
