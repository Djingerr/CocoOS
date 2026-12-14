#!/usr/bin/env bash
# Mesure de vrais lancements, sans manette : la console lance le jeu toute seule
# (COCOOS_AUTOLAUNCH), le jeu reste N secondes à l'écran, puis il est fermé sur le PC
# (taskkill par SSH) ; la console revient à l'accueil et s'arrête. Ensuite :
# scripts/dev/launch-report.py donne A → jeu et les secondes de PC visible.
#
#   scripts/dev/auto-launch.sh "Garry's Mod" gmod.exe [secondes=12] [fois=1]
#
# Lance de vrais jeux sur le PC (DJINGER par défaut, COCOOS_HOST pour un autre).
set -u
case "${1:-}" in -h|--help|'') echo "usage: $0 \"Nom du jeu\" jeu.exe [secondes=12] [fois=1]"; exit 64 ;; esac
game=$1; exe=${2:?exécutable du jeu sur le PC requis}; hold=${3:-12}; runs=${4:-1}
host=${COCOOS_HOST:-djing@pc-djinger}
root=$(git rev-parse --show-toplevel) || exit 1
[ -x "$root/app/moonlight" ] || { echo "AUTO BLOCKED : app/moonlight absent"; exit 2; }
pgrep -x moonlight >/dev/null && { echo "AUTO BLOCKED : une console tourne déjà"; exit 2; }

# Attend une ligne du journal de la console écrite depuis $since ; 0 si vue avant $2 s.
wait_mark() {
  local mark=$1 limit=$2 t=0
  while [ "$t" -lt "$limit" ]; do
    journalctl --user -o cat --no-pager --since "@$since" 2>/dev/null | grep -qF -- "$mark" && return 0
    sleep 1; t=$((t + 1))
  done
  return 1
}

for run in $(seq "$runs"); do
  since=$(date +%s)
  COCOOS_AUTOLAUNCH="$game" systemd-cat -t cocoos-auto "$root/app/moonlight" &
  pid=$!
  if wait_mark "[launch]" 90 && wait_mark "A sur $game" 90; then
    if wait_mark "rideau levé" 60; then
      echo "essai $run : jeu à l'écran, $hold s"
      sleep "$hold"
    else
      echo "essai $run : rideau jamais levé en 60 s"
    fi
  else
    echo "essai $run : la console n'a pas lancé « $game » (nom exact ? PC joignable ?)"
  fi
  ssh -o ConnectTimeout=10 "$host" "taskkill /IM $exe" >/dev/null 2>&1
  wait_mark "session finie" 15 || { ssh "$host" "taskkill /F /T /IM $exe" >/dev/null 2>&1; wait_mark "session finie" 20; }
  sleep 4                                    # le retour à l'accueil, puis on arrête la console
  kill "$pid" 2>/dev/null; wait "$pid" 2>/dev/null
  pkill -x moonlight 2>/dev/null
  sleep 3
done
python3 "$root/scripts/dev/launch-report.py" --host "$host" | tail -n "$((runs + 1))"
