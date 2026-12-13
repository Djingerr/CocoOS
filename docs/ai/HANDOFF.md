# Passation — console-ui : accueil, mixeur, sons, fiches dans la langue

Updated: 2026-12-13
Project: CocoOS
Branch: console-ui
Base: 3b19ecfebfe8dd249bb50dc477de1b9aef9b0d85

## Reprise (2026-12-13 soir) — lancement sans friction, phase 1

Marco n'a plus de crédit : rien n'est en cours, tout est commité, rien n'est poussé.
- CocoOS `7d858c19` (local, non poussé, buildé embedded) : rideau du lancement relu par un minuteur
  à part (`sessionTick` dans `streammenu.cpp`, `GET /v1/session` toutes les 250 ms), manette /
  clavier / souris retenus pendant l'attente (`StreamMenu::isOpen()` vrai si `s_launchWait`), flux
  fermé dès que le PC finit la session (`watchSession`), son « prêt » joué par le flux à l'arrivée
  du jeu.
- HostCompanion `0364a24` (notes) et `c7999d1` (fin du jeu 1 s après son dernier process) : locaux,
  non poussés, **non déployés** sur DJINGER.
- Essai réel de Marco sur GMod avec `7d858c19` : fermeture plus rapide ✅ ; **~500 ms de Steam
  visibles** entre le lever du rideau et GMod en plein écran ❌. Prochaine action : lire les deux
  journaux de ce lancement (console : `[launch] … rideau levé après N ms (raison)` ; DJINGER :
  `Lancement <id> +N ms : premier plan …`) pour savoir si le rideau s'est levé sur `steamPrompt`
  (Steam brièvement au premier plan) ou sur `gameVisible` trop tôt, puis corriger (piste : ne lever
  sur `steamPrompt` qu'après un délai de stabilité, ou seulement si le jeu ne tourne pas encore).
- En attente d'accord de Marco : pousser / déployer `c7999d1` ; cacher la fenêtre du flux jusqu'à
  sa 1re image (`app/streaming/session.cpp`, classée `seam`) contre ~320 ms de noir.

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
- 2026-12-12/13 : retours de Coco (`ed7837f1` logo, pastille, fiche, fondus, « Jouer depuis » ;
  `70678286` voile de la fiche) ; sons remplacés par le pack « Mat C Grave » (`b854dc08` : table
  nom logique → fichier dans `SoundBank.files` et `SOUND_FILES` de `streammenu.cpp`, 12 sons générés
  par `cocoos_sons_grave/cocoos_grave_complements.py`, dossier non suivi) ; fiches dans la langue de
  la console (`3b19ecfe` + HostCompanion `76ce849`, `GET /v1/library?lang=`).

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

2026-12-13, Fedora 43 : build embedded, 40 fichiers QML PASS (`tst_ConsoleHome` 105/105 en 3 lots :
en un seul passage il dépasse 6 Go + le swap libre, OOM sans rapport avec le code), `tst_haptics`
ok, `tst_companionclient` 14/14, HostCompanion 202/202, `smoke.sh 4`. NON EXÉCUTÉ : écoute des sons
sur la console, console en anglais contre DJINGER, vanilla.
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

HostCompanion `76ce849` (choix d'images `f1538f9` + fiches par langue) déployé sur DJINGER le
2026-12-13, `/v1/info` 200 depuis le Fedora. À faire avec Coco : écouter les 12 sons générés
(`cocoos_sons_grave/COMPLEMENTS.md`), essais réels des « À vérifier » de `next_steps.md` (mixeur à
la manette, Gérer le jeu, fiches en anglais : ~1,5 s par jeu au premier passage). Session
automatique de DJINGER : `netplwiz` par Coco. Ensuite : thèmes et première configuration.
Déjà faits le 2026-12-12 : « Informations du PC indisponibles » (`5a17e220`), reprise rapide
(`15eb8a8c`), fermeture après 30 min (`3ad8bfc1`), mixeur en jeu (`docs/design/mixer/`).

## Commits

`88b38576`…`a43506ef` (coupures), `28d1ee5f`, `caf95e18`, `64774467`, `d409b60f` (audit),
`642f14db`…`40a8c0eb` (accueil), `d3b6edb6` (place du PC), `ef2d3cbb`, `ac878a4d`, `9a0c93d3`,
`0722aaa7` (mixeur), `87d602da`…`b811e5c0` (retours de Coco, Gérer le jeu), `ed7837f1`,
`70678286`, `b854dc08` (sons), `3b19ecfe` (langue des fiches).

## Dependances croisees

HostCompanion `main` ≥ `76ce849` (`/v1/audio`, `POST /v1/games/{id}/art`, `/v1/library?lang=`),
déployé sur DJINGER le 2026-12-13. Un Companion plus ancien ignore `?lang` (fiches en français).
