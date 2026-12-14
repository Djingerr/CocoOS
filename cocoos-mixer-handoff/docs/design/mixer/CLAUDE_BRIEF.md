# Brief Claude Code — Mélangeur de volume

> Lis ce fichier, `SPEC.md` et `tokens.json`, regarde `reference/png/`, puis présente un
> **plan** (fichiers touchés, ordre, questions) avant d'écrire du code. Respecte `AGENTS.md`.

## Mission

Maintenir A sur la tuile **Volume** du Centre de contrôle (menu en jeu) ouvre un mixeur :
le volume de la console et celui de chaque application du PC.

## État au 2026-12-12 (à revérifier)

- HostCompanion `main` (`22e3933`) a `GET /v1/audio` et `POST /v1/audio/{id}`.
  `next_steps.md` indique `d4fb9f0` déployé sur DJINGER : vérifier que la route répond,
  sinon déployer (`tools/deploy-djinger.ps1`, avec l'accord de Coco).
- CocoOS `console-ui` (`b6c131f`) : rien pour le mixeur.

## Où ça se branche

| Fichier (`app/gui/console/`) | Travail |
|---|---|
| `backend/audiomixerclient.{h,cpp}` (nouveau) | HTTP sur son fil, TLS épinglé, instantané protégé par mutex |
| `backend/companionclient.cpp` | lui passer hôte, port, jeton, empreinte (cf. `updateMic`) |
| `backend/streammenu.cpp` | maintien sur Volume, état du mixeur, navigation, souris, sons |
| `backend/streampainter.{h,cpp}` | `struct Mixer` dans `Frame`, dessin, transition |
| `backend/systemstatus.{h,cpp}` | couper / remettre le son de la console |
| `app/app.pro` | ajouter les deux sources : **couture, demander l'accord** |
| `docs/ui/ambiant/harness/streammenu-shot.cpp` | scènes du mixeur |
| `languages/` | traductions (skill `cocoos-i18n`) |

## Phases et portes

1. **Client audio** — porte : tests C++ (faux serveur) : lecture, envoi regroupé, 401, 404,
   délai, empreinte TLS refusée ; essai sans Qt actif sur le fil principal.
2. **Console : couper le son** — porte : test de `SystemStatus`, appui court sur la tuile.
3. **Dessin statique** — porte : captures du harnais comparées à `reference/png/` (P3, P4,
   F1, F2), regardées.
4. **Navigation et réseau** — porte : tous les cas de SPEC §3 et §6.
5. **Plongée** — porte : images intermédiaires du harnais ; temps de dessin par image
   mesuré (objectif < 16 ms, à annoncer NON EXÉCUTÉ sur l'Orange Pi).
6. **Validation** — `scripts/dev/check.sh`, `test.sh`, `build.sh embedded` et `vanilla`,
   `smoke.sh 3`, `i18n.sh`. Puis essai réel par Coco : jeu + Discord, à la manette.

## Questions à poser avant la phase 1

1. Chemin du worktree HostCompanion ?
2. `MicController::headset()` convient-il pour la puce « Casque » (c'est la détection côté
   micro) ? Sinon, masquer la puce.

## Contraintes

Additif uniquement ; aucune nouvelle couture sans accord ; aucun push sans accord ;
build vanilla inchangé ; aucune nouvelle dépendance.
