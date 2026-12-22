# Passation — console-ui : fiabilité, bugs graphiques, manettes, dépôt public

Updated: 2026-12-22
Project: CocoOS
Branch: console-ui
Base: 091c2364231e646f0aac7fd4c0d06260dcce94f8


## 22/12 — suggestions de design (dans `console-ui` le 22/12)

- Coco a retenu les 22 suggestions restantes. Trois branches en parallèle, un commit par suggestion avec captures avant / après : `design/accueil` (1-7, 23), `design/reglages` (8, 11, 12, 14-16, 18), `design/commun-demarrage` (9, 10, 13, 17, 19, 21, 22). Réunies dans `design/suggestions` (seul conflit : `qml_en.qm`, régénéré). Détail par numéro : fin de `docs/ui/suggestions-design-2026-12-21.md`. Essayé par Coco avec le raccourci du bureau (« c'est génial »), puis fusionné en avance rapide dans `console-ui` et publié sur GitHub avec le reste du 22/12 (accord de Coco).
- Choix faits sans Coco : texte du téléchargement aligné à gauche sous la barre (centré, il bougeait) ; segments seulement pour Apparence et Langue ; fondu des rubriques au prix d'une image d'attente (~16 ms) ; veille claire en gris #CDCDD3. La 10 était déjà faite le 21/12, la 22 n'était pas un défaut.
- Nouveautés : un seul point de bascule du thème dans `ConsoleHome` (`appliedAppearance`, copie de l'écran) ; tri des légendes dans `ControllerLegend` ; lignes d'information non focalisables (`tst_SettingsListInfo`) ; harnais `do=dl:<n>`, `badart=`, `idle=`.

## 21-22/12 — bugs graphiques, manettes, dépôt public (dans `console-ui` le 22/12)

- **Fusion (22/12, accord de Coco) :** `revue/graphisme` (revue de fiabilité ci-dessous + correctifs graphiques + correctifs des 21-22/12) fusionnée en avance rapide dans `console-ui`, puis les 6 commits `docs(stream)` écrits le 16/12 sur GitHub (`docs/stream/STREAM-OPTIMISATION.md`). Vérifié sur la branche : build embedded OK, `scripts/dev/test.sh` 48/48, `tst_system` 22/22. Coco : « les bugs ont bien été corrigés ».
- **Chasse aux bugs graphiques** (captures et vidéos du harnais, 1920x1080) : 46 défauts relevés, 44 corrigés (un commit par défaut) — accueil, fiche et menus ; Options et Réglages ; démarrage, configuration, lancement, menu en jeu. Un défaut venait du harnais ; la double image au lancement devient la suggestion 23. Bug signalé par Coco : en défilant pendant le dépliage du démarrage, la jaquette restait figée au premier plan (`BootUnfold.release()`, `test_9o_moveDuringUnfoldReleasesTheCopy`).
- **Suggestions de design** (goût, pas bugs) : `docs/ui/suggestions-design-2026-12-21.md`, en attente du choix de Coco.
- **Sons :** un même fichier ne repart pas plus de 11 fois par seconde (`SoundBank.lastStart`, `Theme.navFastInterval`) ; il grésillait et saturait à la molette et au pavé tactile (`tst_Sounds`).
- **Roulette au stick droit :** `InputStatus::StickWheel`, un cran tous les 30° (12 par tour), sur le carrousel seulement (`CoverFlow.spin`, signal `stickTurned`).
- **Manettes :**
  - stick bloqué dès la connexion (`InputStatus::StuckSticks`) : sa navigation synthétique est avalée ; plus de « Haut » en boucle ni de bip ;
  - lecture de la navigation toutes les 10 ms au lieu de 50 : InputStatus accélère la minuterie de `SdlGamepadKeyNavigation` (fichier upstream intact ; journal « navigation des manettes lue toutes les 10 ms », avertissement si la minuterie n'est plus trouvée). Coût CPU NON MESURÉ (fenêtre sans focus pendant l'essai) : à faire avec l'audit Orange Pi ;
  - titre de l'accueil qui suit l'appui (`Theme.homeTitleExit` 180 → 50 ms) et départ plus franc des jaquettes (`curveCoverMove` [0.2, 1.12, 0.4, 1]). Coco : « ça marche mieux ».
- **Carrousel après RB / LB :** en boucle (8 jeux ou plus), `CoverFlow.position` n'est pas bornée ; dans une autre catégorie sans changement de sélection, les jaquettes restaient hors de vue (ou une autre au centre) jusqu'au cran suivant. La position retombe sur la sélection quand le nombre de jeux change (`tst_CoverFlow::test_otherListKeepsTheSelectionInView`). Confirmé par Coco.
- **Harnais :** `film.sh` (MP4 + planche), `size=` donne un moniteur à la bonne taille, actions `do=rb/lb/manage/art:…`. mutter tourne sur un bus de session privé : sur celui du bureau, il écrivait son `WAYLAND_DISPLAY` dans l'environnement de systemd --user, et KDE Connect relancé a planté. Les horodatages de `film.sh` sont optimistes (une capture dure plus que `every`) : comparer avant / après à image égale.
- **Manette Bluetooth de Coco** (clone de DualShock 4) : parfois créée en `hid-generic 0005:0005:FFFF`, axes morts. BlueZ 5.88 donne au noyau l'identité qu'il garde : stockage, fiche SDP PnP relue à la première connexion après son démarrage, ou EIR entendu pendant une recherche d'appareils. KDE Connect 26.04 cherchait des appareils Bluetooth en boucle (40 s sur 60) : `disabled_providers=AsyncLinkProvider` dans `~/.config/kdeconnect/config` (22/12, accord de Coco). Lien avec la mauvaise identité probable, pas prouvé. `UserspaceHID=false` posé dans `/etc/bluetooth/input.conf` (ce n'était pas la cause). Orange Pi : aucune recherche Bluetooth en tâche de fond ; un futur écran d'appairage l'arrête une fois la manette appairée.
- **Dépôt public (22/12, accord de Coco) :** historique réécrit (`git filter-branch`) sur toutes les branches locales et publiées : auteur « Marco Cirou » avec l'adresse GitHub masquée (réglée dans la config du dépôt), lignes de co-signature automatiques retirées des messages, IP Tailscale et 2e compte Steam remplacés dans les fichiers. Les commits upstream gardent leurs identifiants. Branches publiées remplacées par leur version nettoyée ; une ancienne branche d'outillage (déjà dans `console-ui`) supprimée de GitHub. Sauvegarde d'avant : `CONSOLE DIY/sauvegardes/CocoOS-avant-nettoyage-2026-12-22.bundle` ; `refs/original/*` gardées en local. **Les identifiants de commit cités dans les sections plus anciennes et dans l'historique de `next_steps.md` sont ceux d'avant la réécriture.**
- **À vérifier en vrai :** roulette (12 par tour, seuil aux trois quarts), légende « RB Page », glyphes ←→, vitesse du titre, couleur de la coche ; reconnexions de la manette Bluetooth ; Orange Pi.

## 21/12 — revue de fiabilité (fusionnée dans `console-ui` le 22/12)

- Branches réunies : `revue/harnais`, `revue/client`, `revue/accueil`, `revue/telechargements-console` (+ test `system` réparé, 23 chaînes traduites). Vérifié le 21/12 : build embedded, `test.sh` 48/48 (`tst_ConsoleHome` en 7 lots), tests C++ companionclient 23, audiomixerclient 17, downloadprotocol 12, system 19, micstreamer 54, phoneupload 3, `i18n.sh --check`.
- Harnais : écrans cherchés une fois (`initTestCase`) au lieu de liaisons `find()` (plus de 5 Go) ; `test_9ld`, `test_9o` réactivés ; garder les lots (un état fuit d'un test à l'autre).
- Client : `launchReady` aussi sur `LAUNCH_STATE` READY/STREAMING de notre session ; fin avant le flux = échec ; `resync()` au retour d'un flux perdu ; `known = false` après 2 s sans `/v1/session` ; 409 avec `runningId() == 0` : annulation puis une relance ; 401 : jeton oublié (`pairingRevoked`) ; cache d'images purgé de ce que la bibliothèque ne montre plus.
- Accueil : `refocus()` ; `homeBlocked` partagé par Home et la touche power ; bascule Steam rejouée une fois (200 s) ; code pour prendre le compte d'un autre profil, attente après 5 mauvais codes ; plus de rendu au repos (Réglages, options, téléchargements) ; `layer.enabled: Theme.light && visible`.
- Téléchargements : `error` de DOWNLOAD_STATE transmis, messages par code (`Format.downloadError` / `uninstallError`), toast sur 2 lignes, 20 min pour une désinstallation.
- Côté PC : HostCompanion `revue/integration` (`4380574`) déployé sur DJINGER le 21/12 à 20:02 (bundle git, branche à part, `main` intact) : désinstallation Epic et GOG, relance du Companion chaque minute, reprise de session, porte Steam ; notes dans son `CLAUDE.md` §13 (sur cette branche).
- À faire en vrai : désinstaller puis retélécharger Delores ; couper le Companion et le voir revenir ; bascule Steam ; « Désappairer » puis réappairer ; Wi-Fi coupé pendant un lancement.

Sections plus anciennes (15-16/12, nuit du 14/12, 13/12) : `git log -p -- docs/ai/HANDOFF.md`.

## Objectif

Console « j'allume, je joue » fiable et lisible à la manette ; flux stable et mesurable (`docs/perf/diagnostic.md`) ; prête pour l'Orange Pi 5B (4 Go, une seule version).

## Termine

- 22/12 : 22 suggestions de design.
- 21-22/12 : revue de fiabilité, 44 défauts graphiques, manettes (lecture 10 ms, stick bloqué, roulette), carrousel après RB / LB, sons, harnais (vidéos, bus privé) ; fusion dans `console-ui` ; dépôt public nettoyé.
- Avant (historique Git de ce fichier) : coupures et gel du flux, latence phase 1, accueil, thème clair, profils niveaux 1 et 2, première configuration, lancement plus rapide (GMod 5,5-6,2 s), accueil au repos à 2 % d'un cœur.

## Fichiers

`app/gui/console/` (`ConsoleHome`, `HomeScreen`, `CoverFlow`, `HeroBlock`, `SwapBox`, `SoundBank`, `Theme`, `BootUnfold`, Réglages), `backend/inputstatus.*` (+ `backend/tests/system`), harnais `docs/ui/ambiant/harness/` (`shot.sh`, `film.sh`) et `docs/ui/cocoos/harness/`. Coutures : `.agents/seams.txt`, liste figée.

## Decisions

- `sdlgamepadkeynavigation.cpp` (upstream) n'est pas modifié : sa minuterie est réglée depuis InputStatus.
- Une seule version du logiciel pour l'Orange Pi 4 Go ; roulette au stick droit sur le carrousel seulement (demandes de Coco, 21/12).
- Un commit par correctif, avec la preuve avant / après ; commits sous « Marco Cirou » à l'adresse GitHub masquée.

## Tests

22/12, `design/suggestions` réunie : build embedded PASS, `test.sh` 49/49 PASS, `i18n.sh --check` PASS.
22/12, Fedora 43, `revue/graphisme` (= `console-ui` à la fusion) : build embedded PASS, `scripts/dev/test.sh` 48/48 PASS, `tst_system` 22/22 PASS ; harnais 371-379 Mo au pic. NON EXÉCUTÉ : build vanilla depuis le 16/12, Orange Pi, coût CPU de la lecture 10 ms, vrai flux depuis la revue.
Essayer la première configuration sans toucher à la console : copier `Moonlight.conf` dans un dossier, y mettre `setupDone=false`, lancer `XDG_CONFIG_HOME=<dossier> app/moonlight` ; pas « Réinitialiser la console » (elle oublie DJINGER).

## Problemes

- Manette Bluetooth (clone) : identité `0005:FFFF` intermittente ; cause probable (recherche Bluetooth de KDE Connect) non prouvée.
- Worktrees avec du travail non commité, laissé tel quel : `coco-beta-idle`, `coco-beta-wifi`, `coco-opencode`.

## Non resolu

- Purge par GitHub des anciens commits (visibles par leur identifiant) ; adresse privée dans les réglages du compte GitHub.
- Latence H2 (10 / 40 Mb/s) et H6 (coupures) ; touche micro en jeu ; Epic par profil ; code de profil oublié.

## Prochaine action

Essais réels de la revue et du design sur l'Orange Pi ; audit Orange Pi ; purge des anciens commits par GitHub (Coco).

## Commits

Identifiants d'après la réécriture du 22/12 : `f808a992`…`9ee380c0` (revue), `faf45369`…`4d50f43b` (graphisme, manettes, carrousel, harnais), `71ad0792` (notes du flux).

## Dependances croisees

HostCompanion `revue/integration` (`4380574`) déployé sur DJINGER le 21/12, fusionné dans `main` et publié le 22/12 (310 tests PASS) ; contrat : HostCompanion `docs/protocol.md`.
