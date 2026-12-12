# Passation — console-ui : stats de débogage, téléchargement à distance, actualisation

Updated: 2026-12-11
Project: CocoOS
Branch: console-ui
Base: 0817bb38ad6825000b4b0240bda6741476fbb7b3

## Objectif

Rendre le flux diagnosticable et le téléchargement à distance (CocoOS ↔ HostCompanion sur
DJINGER) lisible et fiable.

## Termine

- 2026-12-12 : accueil revu avec Coco (carrousel centré, photo Steam, boutons, jaquettes composées,
  logiciels dans « Apps », barre d'espace) ; réglages : place libre du PC. Companion `d4fb9f0`
  déployé sur DJINGER. Suite 40/40. Ouverture de session automatique de DJINGER non fonctionnelle.
- Fin de la phase 1 du diagnostic (2026-12-11) : overlays recadrés sur la bande du haut, session de
  flux libérée, avertissement Moonlight en double désactivé. Suite 40/40 ; pas d'essai en flux réel.
- Audit de nuit fusionné dans `console-ui` (`d409b60f`, 2026-12-11) : 40/40 suites, build, fumée,
  i18n PASS ; essai rapide de Coco sans manette (« semble bien marcher »). À vérifier à la manette.
  Reste à trancher : le garde-fou durci et `captures/` à la racine.
- Phase 1, actions 1 à 3 : résolution native (`28d1ee5f`), journal CSV dans
  `~/.local/share/Moonlight Game Streaming Project/Moonlight/stats/` (`caf95e18`), « Vidéo ≈ »
  (`64774467`) ; carte de gel à la bonne taille (`ffd93554`). Suite 19/19 ; journal et résolution
  pas encore relus sur un vrai flux. Test du journal : `backend/tests/streamlog/main.cpp`.
- Priorité 1 du diagnostic (`docs/perf/diagnostic.md`) : menu visible pendant un gel (`88b38576`),
  écran « Connexion interrompue » (`d6ac9d7a`), plus de dialogue de bureau (`fc72225a`),
  reconnexion automatique (`a43506ef`). 2026-12-11 : suite 19/19, build embedded et test de fumée
  PASS ; coupure réelle NON EXÉCUTÉE.
- Statistiques « Détaillées » : panneau façon F3, graphique 60 s à cinq courbes (`46a1093e`).
- Île « Réseau instable » : ping et gigue relus toutes les 200 ms (`cb79484e`).
- Téléchargement (`0817bb38`) : `DownloadBar` (accueil et fiche) avec pourcentage, octets,
  pause, attente ; QUEUED ; STEAM_ACCOUNT_MISMATCH en dialogue ; WebSocket mort détecté par
  ping ; relevés de bibliothèque (réveil, retour de jeu, fiche, 20 s) ; jeu retiré proposé
  aussitôt au téléchargement ; ancien « DONE » oublié.
- Validé par Coco sur DJINGER : installer, désinstaller, progression qui avance.

## Fichiers

`app/gui/console/{DownloadBar,HeroBlock,GamePage,ConsoleHome}.qml`, `Library.js`, `Format.js`,
`backend/{companionclient,streammenu,streampainter}.*`, `backend/{downloadprotocol,wskeepalive}.h`,
`backend/tests/downloadprotocol/`, `scripts/dev/test-download.sh`.

## Decisions

- Contrat : HostCompanion `docs/protocol.md`. `bytesDone/bytesTotal` = octets **installés**
  (barre « Installation des fichiers » de Steam), estimés par le host.
- Le pourcentage est à côté de la barre, pas dans la note du héros (qui s'anime à chaque
  changement).

## Tests

2026-12-10, Fedora 43 : `scripts/dev/test.sh` 19/19 PASS ; `scripts/dev/test-download.sh`
PASS (12 cas, dont WebSocket mort) ; build embedded, `smoke.sh 8` et `i18n.sh --check` PASS.
NON EXÉCUTÉ : build vanilla, reconnexion après une vraie veille, QUEUED et
STEAM_ACCOUNT_MISMATCH sur le vrai host, panneau de stats en flux observé par l'agent,
Orange Pi.

Pour voir la sortie des tests Qt sur ce poste : `QT_FORCE_STDERR_LOGGING=1` (sinon elle part
au journal). Un test seul : `qmltestrunner-qt6 -import stubs -input tst_ConsoleHome.qml
ConsoleHome::<fonction>` depuis `docs/ui/ambiant/harness/`.

## Problemes

- `app/main.cpp` : modification non commitée (identité de fenêtre « CocoOS » pour le dock,
  2026-12-10 12:54), pas de cette session ; elle est dans le binaire courant.
- Vue `HomeDemo` du harnais cassée (`optionsHost` n'existe plus).
- Fichiers non suivis laissés tels quels : `STREAM-OPTIMISATION.md`, deux `.patch`,
  `cocoos-micro-handoff/`.

## Non resolu

- Taille d'un jeu **avant** téléchargement : le host ne l'a pas (Playnite ne la connaît
  qu'installé) ; CocoOS l'affiche dès que `installSizeBytes` est fourni.
- La fiche et l'accueil n'ont pas de passage en tête de file (Steam ne l'offre pas).
- Hérité : touche micro en jeu, défauts de revue de `feat/micro-ui`, branches `audit/*`
  (86 + 23 correctifs) non fusionnées, `fix/beta-*` et `feat/discord-web` à recaler.

## Prochaine action

Essai H6 (couper le Wi-Fi 5, 15, 60 s en jeu), puis phase 0 (H1 à H3, sans code), puis phase 1 en
commençant par la résolution native. Coutures figées : `.agents/seams.txt`.

Ensuite : relire avec Coco la roadmap HostCompanion ; côté CocoOS, essayer à la manette puis fusionner
`audit/suite-blocs-1-2`.

## Commits

`46a1093e` (stats), `cb79484e` (île), `0817bb38` (téléchargement et actualisation).

## Dependances croisees

HostCompanion `main` ≥ `45fcaf9`, déployé sur DJINGER par `tools/deploy-djinger.ps1`.
