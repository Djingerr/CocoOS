#!/usr/bin/env bash
# Test autonome de la lecture des téléchargements (DOWNLOAD_STATE, refus REST).
#   scripts/dev/test-download.sh
# Log complet : .dev/test-download.log
set -u
case "${1:-}" in -h|--help) echo "usage: $0"; exit 0 ;; esac
root=$(git rev-parse --show-toplevel) || exit 1
qmake=$(command -v qmake6 || command -v qmake-qt6 || true)
[ -n "$qmake" ] || { echo 'TEST DOWNLOAD BLOCKED : qmake6 introuvable'; exit 2; }
build="$root/.dev/build-download"
log="$root/.dev/test-download.log"
mkdir -p "$build"
config=$(mktemp -d)
trap 'rm -rf -- "$config"' EXIT
{
  cd "$build" || exit 1
  "$qmake" "$root/app/gui/console/backend/tests/downloadprotocol/downloadprotocol.pro" \
    && make -j"$(nproc)" \
    && QT_QPA_PLATFORM=offscreen XDG_CONFIG_HOME="$config" timeout 180 ./tst_downloadprotocol
} >"$log" 2>&1
code=$?
grep -E '^(FAIL!|Totals:)|error:' "$log" | cut -c1-180
[ "$code" -eq 0 ] && echo "TEST DOWNLOAD PASS — $log" || echo "TEST DOWNLOAD FAIL (code $code) — $log"
exit "$code"
