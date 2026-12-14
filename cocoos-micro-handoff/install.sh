#!/usr/bin/env bash
# Installe le paquet « Micro » dans le dépôt CocoOS : copie docs/design/micro/.
# Ne touche ni au code ni à git ; Claude Code s'en charge ensuite.
#
# Usage : ./install.sh /chemin/vers/CocoOS [--force]
set -euo pipefail

HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO="${1:-}"
FORCE="${2:-}"

if [[ -z "$REPO" ]]; then
  echo "Usage : $0 /chemin/vers/CocoOS [--force]" >&2
  exit 1
fi
REPO="$(cd "$REPO" && pwd)"

if [[ ! -f "$REPO/CLAUDE.md" || ! -d "$REPO/app/gui/console" ]]; then
  echo "Erreur : $REPO ne ressemble pas au dépôt CocoOS (CLAUDE.md et app/gui/console attendus)." >&2
  exit 1
fi

DEST="$REPO/docs/design/micro"
if [[ -e "$DEST" && "$FORCE" != "--force" ]]; then
  echo "Erreur : $DEST existe déjà. Relancez avec --force pour le remplacer." >&2
  exit 1
fi

rm -rf "$DEST"
mkdir -p "$REPO/docs/design"
cp -R "$HERE/docs/design/micro" "$DEST"
chmod +x "$DEST/tools/"*.py

if [[ ! -f "$REPO/app/gui/console/fonts/Sora-Regular.ttf" ]]; then
  echo "Attention : app/gui/console/fonts/Sora-*.ttf introuvables ; les pages de reference/html s'afficheront sans Sora." >&2
fi

echo "Installé : docs/design/micro/ ($(find "$DEST" -type f | wc -l | tr -d ' ') fichiers)"
echo
echo "Ensuite :"
echo "  cd \"$REPO\" && claude"
echo "  puis collez le message de $HERE/PROMPT_CLAUDE_CODE.md"
echo
echo "Aperçu d'une maquette : ouvrez $DEST/reference/html/MicroPanneau.html?niveau=fort dans Chromium."
