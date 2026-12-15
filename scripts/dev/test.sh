#!/usr/bin/env bash
# Tests QML de la console à sortie RÉSUMÉE.
#   scripts/dev/test.sh              # tous : harnais Ambiant (tst_*.qml) + veille (idle/tests)
#   scripts/dev/test.sh GameShelf    # ceux dont le nom contient « GameShelf » (insensible à la casse)
# Chaque test tourne avec un XDG_CONFIG_HOME vierge (sinon favoris / récents d'un passage précédent
# faussent les résultats) et QT_QPA_PLATFORM=offscreen. Détail d'un échec : .dev/tests/<test>.log
set -u
case "${1:-}" in -h|--help) echo "usage: $0 [filtre-littéral]"; exit 0 ;; esac
[ "$#" -le 1 ] || { echo "usage: $0 [filtre-littéral]" >&2; exit 64; }
filter="${1:-}"
root=$(git rev-parse --show-toplevel) || exit 1
runner=$(command -v qmltestrunner-qt6 || true)
[ -n "$runner" ] || { echo "TESTS BLOCKED : qmltestrunner-qt6 introuvable (Qt5 non accepté)"; exit 2; }
command -v timeout >/dev/null || { echo 'TESTS BLOCKED : timeout absent'; exit 2; }
mkdir -p "$root/.dev/tests"

harness="$root/docs/ui/ambiant/harness"
idle="$root/app/gui/console/idle/tests"
cocoos="$root/docs/ui/cocoos/harness"
pass=0; fail=0; failed=()
tmpbase=/tmp
if [ -n "${TMPDIR:-}" ] && [ -d "$TMPDIR" ] && [ -w "$TMPDIR" ] && [ -x "$TMPDIR" ]; then
  tmpbase=$TMPDIR
elif [ -d /tmp/opencode ] && [ -w /tmp/opencode ] && [ -x /tmp/opencode ]; then
  tmpbase=/tmp/opencode
fi

current_cfg=
trap '[ -z "$current_cfg" ] || rm -rf -- "$current_cfg"' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

# Mémoire plafonnée quand systemd est là : un test qui s'emballe s'arrête seul au lieu de geler le
# portable (tst_ConsoleHome d'un seul tenant montait à 5-7 Go, 2026-12-12).
cap=()
systemd-run --user --scope -q -p MemoryMax=4G true 2>/dev/null && cap=(systemd-run --user --scope -q -p MemoryMax=4G)

run_one() { # $1 = dossier, $2 = fichier, $3.. = options en plus ; FUNCS / LABEL : un lot de fonctions
  local dir=$1 file=$2; shift 2
  local name; name=$(basename "$file" .qml)
  if [ -n "$filter" ] && ! echo "$name" | grep -qiF -- "$filter"; then return; fi
  name=${LABEL:-$name}
  local cfg; cfg=$(mktemp -d "$tmpbase/cocoos-test.XXXXXX") || exit 2
  current_cfg=$cfg
  local log="$root/.dev/tests/$name.log"
  local limit=180
  [ -n "${FUNCS:-}" ] && limit=420
  # shellcheck disable=SC2086 # FUNCS : une liste de noms de fonctions, sans espaces
  (cd "$dir" && XDG_CONFIG_HOME="$cfg" QT_QPA_PLATFORM=offscreen timeout "$limit" \
     "${cap[@]}" "$runner" "$@" -input "$file" ${FUNCS:-}) >"$log" 2>&1
  local rc=$?
  rm -rf -- "$cfg"
  current_cfg=
  local totals; totals=$(grep -E '^Totals:' "$log" | tail -1)
  if [ $rc -eq 0 ] && [ -n "$totals" ] && grep -qE '^Totals: [1-9][0-9]* passed, 0 failed' "$log"; then
    pass=$((pass+1)); printf 'PASS %-28s %s\n' "$name" "${totals#Totals: }"
  else
    fail=$((fail+1)); failed+=("$name")
    printf 'FAIL %-28s %s\n' "$name" "${totals#Totals: }"
    grep -E '^(FAIL!|   Actual|   Expected|   Loc:)|QML.*Error|is not defined|not installed' "$log" | head -8 | sed 's/^/     /'
    echo "     code $rc — $log"
    tail -5 "$log" | sed 's/^/     /'
  fi
}

# tst_ConsoleHome assemble toute l'application : par lots de 20 fonctions, chacun dans son processus
# (d'un seul tenant, la mémoire montait à 5-7 Go). Chaque test doit donc tenir seul.
console_home_batches() {
  local n=0 i=0 batch=() all
  mapfile -t all < <(grep -oE 'function test_[A-Za-z0-9_]+' "$harness/tst_ConsoleHome.qml" | sed 's/^function /ConsoleHome::/')
  n=$(( (${#all[@]} + 19) / 20 ))
  for ((i = 0; i < n; i++)); do
    batch=("${all[@]:$((i * 20)):20}")
    FUNCS="${batch[*]}" LABEL="tst_ConsoleHome-$((i + 1))-de-$n" run_one "$harness" tst_ConsoleHome.qml -import stubs
  done
}
for f in "$harness"/tst_*.qml; do
  [ -e "$f" ] || continue
  if [ "$(basename "$f")" = tst_ConsoleHome.qml ]; then console_home_batches; continue; fi
  run_one "$harness" "$(basename "$f")" -import stubs
done
for f in "$idle"/tst_*.qml;    do [ -e "$f" ] && run_one "$idle"    "$(basename "$f")"; done
# Harnais de la refonte CocoOS : ses tests lisent ../mock/*.json et ../sounds/manifest.json en local.
for f in "$cocoos"/tst_*.qml;  do [ -e "$f" ] && QML_XHR_ALLOW_FILE_READ=1 run_one "$cocoos" "$(basename "$f")" -import ../../ambiant/harness/stubs; done

total=$((pass+fail))
[ $total -eq 0 ] && { echo "TESTS BLOCKED : aucun test ne correspond à « $filter »"; exit 2; }
if [ $fail -eq 0 ]; then echo "TESTS OK ($pass/$total)"; else echo "TESTS FAILED ($fail/$total) : ${failed[*]} — logs dans .dev/tests/"; fi
[ $fail -eq 0 ]
