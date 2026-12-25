#!/usr/bin/env bash
# Tests C++ de la console (app/gui/console/backend/tests/*/*.pro), sans matériel ni PC hôte.
#   scripts/dev/test-backend.sh             # tous
#   scripts/dev/test-backend.sh system      # un seul
# Journaux : .dev/test-backend/<test>/{make,run}.log
set -u
case "${1:-}" in -h|--help) echo "usage: $0 [test]"; exit 0 ;; esac
root=$(git rev-parse --show-toplevel) || exit 1
qmake=$(command -v qmake6 || command -v qmake-qt6 || true)
[ -n "$qmake" ] || { echo 'TESTS BLOCKED : qmake6 introuvable'; exit 2; }
command -v openssl >/dev/null || { echo 'TESTS BLOCKED : openssl absent'; exit 2; }
config=$(mktemp -d)
trap 'rm -rf -- "$config"' EXIT
seen=0; failed=()
for pro in "$root"/app/gui/console/backend/tests/*/*.pro; do
  name=$(basename "$pro" .pro)
  [ -z "${1:-}" ] || [ "$1" = "$name" ] || continue
  seen=$((seen+1))
  build="$root/.dev/test-backend/$name"
  mkdir -p "$build" "$config/$name" && cd "$build" || exit 1
  if ! { "$qmake" "$pro" && make -j"$(nproc)"; } >make.log 2>&1; then
    failed+=("$name"); echo "FAIL $name : compilation"; grep -E 'error' make.log | head -8; continue
  fi
  # Dossier personnel factice : un test a effacé de vraies captures le 2026-12-25 (Images échappe au mode test de Qt).
  env -u XDG_DATA_HOME -u XDG_CACHE_HOME -u XDG_PICTURES_DIR HOME="$config/$name" \
    QT_FORCE_STDERR_LOGGING=1 QT_QPA_PLATFORM=offscreen SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy \
    XDG_CONFIG_HOME="$config/$name" timeout 180 "./tst_$name" >run.log 2>&1
  code=$?
  if [ "$code" -eq 0 ]; then echo "PASS $name : $(grep '^Totals:' run.log | tail -1)"
  else failed+=("$name"); echo "FAIL $name (code $code)"; grep -A3 '^FAIL!' run.log | head -20; tail -3 run.log; fi
done
[ "$seen" -gt 0 ] || { echo "TESTS BLOCKED : aucun test « ${1:-} »"; exit 2; }
[ "${#failed[@]}" -eq 0 ] && echo "TESTS OK ($seen)" || { echo "TESTS FAILED : ${failed[*]}"; exit 1; }
