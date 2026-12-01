# Passation — console-ui : fusions, micro branché sur HostCompanion, Companion via Tailscale

Updated: 2026-12-01
Project: CocoOS
Branch: console-ui
Base: 8b39d31c961975b3a9849837faa211931dc12deb

## Objectif

Rendre fonctionnel le micro de la console vers le PC (DJINGER, Windows, via Tailscale) avec
l'interface Micro de `feat/micro-ui`, et faire marcher CocoOS avec le HostCompanion à distance.

## Termine

- Fusions dans `console-ui` : `feat/cocoos-ui` (refonte, `f8d22c2f`) puis `feat/micro-ui`
  (interface Micro + outillage, `8b39d31c`). Le micro PCM écrit le 2026-11-30 (micstreamer à
  libpulse, `startMic`/`stopMic`, réglage « Entrée ») a été remplacé par le client Opus de
  `feat/micro-ui` ; restent de cette session : repli par IP, `429`, libellé du bouton A.
- Companion sans mDNS (`73ed3283`) : si la découverte échoue, `ConsoleHome` appelle
  `CompanionClient.connectToHost(<adresse du PC Moonlight>)` toutes les 5 s ; appairé,
  `startDiscovery()` retente l'adresse enregistrée. `429 PAIR_RATE_LIMITED` : « Trop de
  tentatives. Réessayez dans N min. » d'après `Retry-After`, sans réessai.
- Micro pendant tout flux (`7a55a49f`) : `CompanionClient.setStreamActive(bool)` appelé par
  `micDuringStream()` à la connexion du flux et à `sessionFinished` ; le micro part si
  READY/STREAMING **ou** un flux tourne (Discord sur le bureau via « Virtual Display »).
- Bouton A « Téléchargement » remplacé par Jouer quand le PC dit `DONE` (`5d35fc11`).
- Raccourci du bureau de Coco repointé de `CONSOLE DIY-worktrees/coco-micro-ui` vers ce
  checkout (ancien fichier copié dans le scratchpad de la session, pas versionné).

## Fichiers

`app/gui/console/backend/companionclient.{h,cpp}` (`setStreamActive`, `m_streamActive`),
`ConsoleHome.qml` (`micDuringStream`, minuteur de repli IP, message 429), harnais
`stubs/CompanionClient` (`connectToHost`, `streamActive`), `tst_ConsoleHome` (9c, 5, 9q),
`app.pro` (plus de `libpulse-simple`), traductions.

## Decisions

- Contrat `/v1/mic` = Opus + en-tête 8 octets (HostCompanion `docs/protocol.md` §3 bis, [impl]).
  Écarts assumés côté host : pas de `4403` (il ne voit pas les flux hors Companion), pas de
  `4409` (la connexion la plus récente gagne), pas de `MIC_STATE`.
- Le micro n'est plus limité aux jeux du Companion : Coco l'utilise dans Discord sur le bureau.

## Tests

2026-12-01, Fedora 43 : `scripts/dev/test.sh` 19/19 PASS à `8b39d31c` (ConsoleHome 66,
Micro 16) ; `tst_ConsoleHome` 66 PASS à `7a55a49f` ; `scripts/dev/test-mic.sh` 45 PASS + 1 SKIP ;
build embedded PASS. E2E réel avec Coco contre DJINGER : appairage, carrousel, lancement,
sortie, micro (CS2, Discord) PASS. NON EXÉCUTÉ : mDNS même Wi-Fi, PIN Moonlight absorbé,
manette physique en jeu pour le micro, Orange Pi, vanilla.

## Problemes

Le micro avait été perdu pour Coco dès le début de la session : son raccourci lançait le worktree
`coco-micro-ui`, et la session lui a fait lancer le checkout principal (sans l'interface Micro).
Vérifier `~/Desktop/CocoOS.desktop` avant de donner une consigne de lancement.

## Non resolu

Hérité de `feat/micro-ui` (2026-11-09) :

- Touche micro en jeu : KDE ne la voit pas et SDL2 la livre sans code (scancode 0) ; piste
  evdev `KEY_MICMUTE` lu par CocoOS.
- Revue : texte espacé par unité UTF-16 (`streampainter.cpp`), listes d'animations dupliquées
  (`streammenu.cpp`), X et Start déclenchent yKey (`ConsoleDialog`), ligne figée de
  `MicUiPreview`, valeurs en dur (VuMeter, 120 ms), `pactl` bloquant sur le fil micro et
  `pactl subscribe` sans relance, FINAL des Q_PROPERTY.
- Île de l'accueil qui recouvre une partie des onglets ; blocage de `smoke.sh 3` (SIGTERM capté).
- Passation détaillée de la branche : `git show a5f1f180:docs/ai/HANDOFF.md`.

## Prochaine action

Téléchargement à distance d'un petit jeu Steam gratuit depuis CocoOS vers DJINGER (pause,
reprise, annulation, puis désinstallation), puis le reste de la branche micro. Recaler
`fix/beta-*` et `feat/discord-web` sur `console-ui`.

## Commits

`f8d22c2f` (fusion feat/cocoos-ui), `8b39d31c` (fusion feat/micro-ui), `7a55a49f` (micro pendant
tout flux) ; avant fusion, sur feat/cocoos-ui : `73ed3283` (repli IP, 429), `5d35fc11` (bouton A).

## Dependances croisees

HostCompanion `main` ≥ `466036f` : `/v1/mic` Opus (`9105512`, `22d77aa`), capacité `mic` dans
`/v1/info`, procédure DJINGER et accès SSH dans `docs/micro-djinger.md`.
