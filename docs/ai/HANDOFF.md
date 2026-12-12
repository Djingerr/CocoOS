# Passation — console-ui : latence, reconnexion, accueil, mixeur de volume

Updated: 2026-12-12
Project: CocoOS
Branch: console-ui
Base: d3b6edb68bf757d09b43e9ef954177740661019f

## Objectif

Flux stable et mesurable (diagnostic `docs/perf/diagnostic.md`), et un accueil lisible alimenté par
le HostCompanion.

## Termine

- Coupures et gel : menu visible, écran « Connexion interrompue », reconnexion automatique, aucun
  dialogue de bureau (`88b38576`…`a43506ef`, `ffd93554`).
- Latence, phase 1 : résolution native (`28d1ee5f`), journal CSV par seconde dans
  `~/.local/share/Moonlight Game Streaming Project/Moonlight/stats/` (`caf95e18`), « Vidéo ≈ »
  (`64774467`), overlays recadrés, session libérée, avertissement en double coupé.
- Audit de nuit fusionné (`d409b60f`).
- Accueil (2026-12-11/12, avec Coco) : carrousel au milieu, photo Steam nette fondue vers le bas,
  boutons Jouer / Options, transition 300 ms, grain réparé (nom réservé GLSL), jaquettes composées
  depuis le fond, logiciels dans « Apps », barre d'espace.
- Réglages : « PC : X libres » (`GET /v1/storage`).

## Fichiers

`app/gui/console/` (`ConsoleHome`, `BackdropLayer`, `CoverFlow`, `KeyboardPanel`, `Theme`,
`Library.js`, `shaders/`), `backend/{streammenu,streampainter,companionclient}.*`,
`backend/streamlog.h` (+ `backend/tests/streamlog/`). Coutures : `.agents/seams.txt`, liste figée.

## Decisions

- Coutures : liste figée ; toute nouvelle est d'abord proposée dans le diagnostic.
- Apollo non modifié ; débit adaptatif reporté jusqu'au test 10 / 40 Mb/s. Pas de fork.
- Cible : noyau standard (V4L2) ; noyau Rockchip accepté en repli derrière une abstraction.
- Un commit par correctif, avec la mesure avant/après.
- L'accueil s'écarte de la maquette (photo, carrousel centré) à la demande de Coco.

## Tests

2026-12-12 (mixeur), Fedora 43 : `check.sh`, `test.sh` 40/40, builds embedded et vanilla,
`smoke.sh 3`, i18n à jour (0 non traduite), `tst_audiomixerclient` 10/10, `tst_system` 20/20.
Avant : `smoke.sh 8`, i18n `--check`,
tests C++ `companionclient` 12/12. NON EXÉCUTÉ : build vanilla, coupure réelle, essais à la
manette, Orange Pi. Les shaders se recompilent avec `app/gui/console/shaders/build-shaders.sh`.
Capture de l'accueil avec le vrai GPU, sans écran : `docs/ui/ambiant/harness/shot.sh`.

## Problemes

- DJINGER : après un redémarrage (Windows Update), la session ne s'ouvre PAS toute seule ; le
  Companion reste arrêté jusqu'à une connexion (Moonlight → « Virtual Display »).
- Quand le Companion est injoignable, la console ne le dit pas (jaquettes seules).
- Fichiers non suivis laissés tels quels : `STREAM-OPTIMISATION.md`, deux `.patch`,
  `cocoos-micro-handoff/`, `cocoos-mixer-handoff/` (sa doc est copiée dans `docs/design/mixer/`).
- Audit fusionné : garde-fou `.claude/hooks/upstream-guard.sh` durci et `captures/` à la racine, à
  trancher par Coco.

## Non resolu

- Jeux hors Steam sans bonne image (SteamGridDB demanderait une clé).
- Latence : H2 (débit 10 / 40 Mb/s) et H6 (coupures) à faire sur un bon réseau.
- Hérité : touche micro en jeu, défauts de revue de `feat/micro-ui`, `fix/beta-*`, `feat/discord-web`.

## Prochaine action

Faits le 2026-12-12, à vérifier en vrai avec Coco : île « Informations du PC indisponibles »
(`5a17e220`), reprise rapide au réveil (`15eb8a8c`), fermeture du jeu après 30 min d'écran de veille
(`3ad8bfc1`). La page Réglages « Son du PC » a été retirée (`ef2d3cbb`) : le mixeur est en jeu
seulement (`docs/design/mixer/`, la SPEC fait foi).

Mixeur en jeu : client `/v1/audio` sur son propre fil (`9a0c93d3`, `AudioMixerClient`), puis
`0722aaa7` : `SystemStatus.muted` / `setMuted`, tuile Volume (appui court : muet ; maintien 500 ms :
mixeur), dessin et plongée cuite dans `streampainter`, état et navigation dans `streammenu`.
Harnais : `streammenu-shot page=mixer` (P4, F1, F2), `focus=2 vpress= vhold= vmuted=1` (P2).
Coût d'une image de la plongée (ce PC) : 6–7 ms en 720p, 12–15 ms en 1080p, 26–30 ms en 1600p ;
cuisson ≈ 31 ms en 1080p (une image sautée à l'ouverture). Orange Pi : NON EXÉCUTÉ.
HostCompanion `9b4b17a` (`active`, `game`, capacité `audio`) poussé et déployé sur DJINGER le
2026-12-12 à 16 h 18 (`/v1/info` répond depuis le Fedora, capacité `audio`). Ensuite : essai réel à la
manette (GET `/v1/audio` avec un jeu et Discord : NON EXÉCUTÉ, jeton de la console non lu). Ouverture de session automatique de DJINGER : Autologon à faire par Coco.
Mémoire : jamais `graphify update` sans `MemoryMax=4G`, `tst_ConsoleHome` seul (OOM du 2026-12-12).

## Commits

`88b38576`…`a43506ef` (coupures), `28d1ee5f`, `caf95e18`, `64774467`, `d409b60f` (audit),
`642f14db`…`40a8c0eb` (accueil), `d3b6edb6` (place du PC), `ef2d3cbb`, `ac878a4d`, `9a0c93d3`,
`0722aaa7` (mixeur).

## Dependances croisees

HostCompanion `main` ≥ `9b4b17a` (`/v1/audio` avec `active` et `game`), déployé sur DJINGER le
2026-12-12 à 16 h 18.
