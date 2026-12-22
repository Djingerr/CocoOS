#!/usr/bin/env bash
# Test autonome du micro console (récepteur TLS local) : sans matériel ni host.
#   scripts/dev/test-mic.sh
# Log complet : .dev/test-mic.log
set -u
case "${1:-}" in -h|--help) echo "usage: $0"; exit 0 ;; esac
root=$(git rev-parse --show-toplevel) || exit 1
qmake=$(command -v qmake6 || command -v qmake-qt6 || true)
[ -n "$qmake" ] || { echo 'TEST MIC BLOCKED : qmake6 introuvable'; exit 2; }
command -v openssl >/dev/null || { echo 'TEST MIC BLOCKED : openssl absent'; exit 2; }
mkdir -p "$root/.dev"
log="$root/.dev/test-mic.log"
config=$(mktemp -d)
trap 'rm -rf -- "$config"' EXIT
tests="$root/app/gui/console/backend/tests"
run() { # $1 = dossier et projet : micstreamer (l'envoi, la coupure), streammenu (le bouton en jeu)
  local build="$root/.dev/build-mic/$1"
  mkdir -p "$build" && cd "$build" || return 1
  "$qmake" "$tests/$1/$1.pro" \
    && make -j"$(nproc)" \
    && QT_QPA_PLATFORM=offscreen SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy XDG_CONFIG_HOME="$config" \
       timeout 180 "./tst_$1"
}
code=0
{ run micstreamer || code=$?; run streammenu || code=$?; } >"$log" 2>&1
grep -E '^(FAIL!|Totals:)|error:' "$log" | cut -c1-180
[ "$code" -eq 0 ] && echo "TEST MIC PASS — $log" || echo "TEST MIC FAIL (code $code) — $log"
exit "$code"
