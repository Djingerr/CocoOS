#!/usr/bin/env bash
# Copie docs/design/mixer/ dans le dépôt CocoOS. Ne touche ni au code ni à git.
set -euo pipefail
src="$(cd "$(dirname "$0")" && pwd)/docs/design/mixer"
repo="${1:?usage : install.sh /chemin/vers/CocoOS [--force]}"
dest="$repo/docs/design/mixer"
[ -d "$repo/app/gui/console" ] || { echo "Pas un dépôt CocoOS : $repo" >&2; exit 1; }
if [ -e "$dest" ] && [ "${2:-}" != "--force" ]; then
  echo "$dest existe déjà (--force pour remplacer les fichiers)" >&2; exit 1
fi
mkdir -p "$dest" && cp -R "$src/." "$dest/"
echo "Installé : $dest"
