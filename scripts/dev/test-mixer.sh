#!/usr/bin/env bash
# Test autonome du client du mixeur (faux PC en TLS local) : sans host.
#   scripts/dev/test-mixer.sh
# Log complet : .dev/test-mixer.log
set -u
case "${1:-}" in -h|--help) echo "usage: $0"; exit 0 ;; esac
root=$(git rev-parse --show-toplevel) || exit 1
qmake=$(command -v qmake6 || command -v qmake-qt6 || true)
[ -n "$qmake" ] || { echo 'TEST MIXER BLOCKED : qmake6 introuvable'; exit 2; }
command -v openssl >/dev/null || { echo 'TEST MIXER BLOCKED : openssl absent'; exit 2; }
build="$root/.dev/build-audiomixer"
log="$root/.dev/test-mixer.log"
mkdir -p "$build"
config=$(mktemp -d)
trap 'rm -rf -- "$config"' EXIT
{
  cd "$build" || exit 1
  "$qmake" "$root/app/gui/console/backend/tests/audiomixerclient/audiomixerclient.pro" \
    && make -j"$(nproc)" \
    && QT_QPA_PLATFORM=offscreen XDG_CONFIG_HOME="$config" timeout 180 ./tst_audiomixerclient
} >"$log" 2>&1
code=$?
grep -E '^(FAIL!|Totals:)|error:' "$log" | cut -c1-180
[ "$code" -eq 0 ] && echo "TEST MIXER PASS — $log" || echo "TEST MIXER FAIL (code $code) — $log"
exit "$code"
