# Passation — console-ui : fiabilité, bugs graphiques, manettes, dépôt public

Updated: 2027-01-01
Project: CocoOS
Branch: console-ui
Base: 693ec48e8283e76b33857e64c71ccfa4eeaa90bd

Portage (Linux, Raspberry Pi, Windows) : tout est dans `console-ui` ; où on en est et ce qui bloque : `docs/ai/PORTAGE.md`. Rien n'attend d'être fusionné au 01/01/2027.

## 29/12 — ARM 64 bits, paquets Debian, interface allégée, GNOME (dans `console-ui` le 29/12)

- **ARM 64 bits** : même code source, `.deb` aarch64 et x86_64, installation : `docs/arm64.md`, détail : `docs/arm64-journal.md`. Graphismes allégés (`Theme.lite`), automatiques sur Raspberry Pi 3. Windows : jaquettes et fonds de nouveau visibles (shaders Direct3D). **NON EXÉCUTÉ :** un vrai Raspberry Pi, Windows avec une vraie carte graphique.
- **Interface allégée** (`docs/perf/mesures-pc.md`, comparatif) : jaquettes lointaines immobiles, menu en jeu qui ne redessine que les barres du micro, accueil caché non dessiné sous les Réglages, fond d'écran qui attend la fin du défilement. 214 jeux, flèche tenue : 23 → 8 ms de calcul par image, sur PC. Démarrage : un tiers de calcul et 58 Mo en moins, rien ne se fabrique pour un écran fermé. Dessin : fond d'écran gardé dans une image, environ un tiers de travail en moins (rendu logiciel). Défilement en économie d'énergie (2560 × 1600) : 6 à 10 images sautées en 4 s → 1 à 3. Un pas d'animation par image de l'écran (`backend/framedriver.h`), une image en réserve tant qu'on appuie (Wayland), écrans fermés hors de la fenêtre (`Seat.qml`) : 7 à 8 images répétées en 12 s → 0 à 1 (01/01, `8bf2f364`). **NON EXÉCUTÉ :** un vrai jeu avec cette version, une mesure sur batterie. **À mesurer sur Pi.**
- **Carrousel, suite** : jaquettes réduites gardées en cache (`image://jaquette/`, `backend/coverprovider.h`), mouvement posé par `lay` dans `CoverFlow.qml`, onze jaquettes lues au démarrage. Machine bridée, 214 jeux : 31,7 → 49,9 images/s. **NON EXÉCUTÉ :** un vrai lancement de jeu avec cette version, un vrai Raspberry Pi.
- **GNOME** : le flux pouvait ne jamais s'ouvrir (`libdecor-gtk`), `main.cpp` ne le charge plus. Brawlhalla lancé sous mutter : A → jeu 11,9 s, fin propre. Un vrai bureau GNOME : pas essayé. **Réglages** : copie de secours à chaque démarrage (`backend/settingsbackup.h`, `Moonlight.conf.secours`), reprise si `setupDone` a disparu, effacée par la remise à zéro ; cause de la perte du 29/12 inconnue. Pour essayer la première configuration, ne pas copier ce fichier.
## 25/12 — remise à zéro sans traces, nom de la console (fusionnée le 25/12)

- **Remise à zéro** (`resetConsole`) : tous les réglages `ConsoleUi` reprennent leur valeur d'origine sans être énumérés (`ConsoleConfig`), `SystemStatus.eraseUserFiles()` efface données et cache (sauf `qmlcache`), et `WifiSetup` oublie les seuls réseaux ajoutés depuis CocoOS (notés par `uuid`), une fois le PC prévenu (`hostForgotten`, 10 s au plus) ou au démarrage suivant. Les captures (`Images/CocoOS`) ne sont effacées que si l'utilisateur le demande (`resetDialog`). Restent : les réseaux ajoutés avant cette version (pas notés) et, sous Windows, `Moonlight-*.log` du dossier temporaire.
- **Nom** (Réglages › Général) : `X-Console-Name` et `deviceName`, 40 caractères ; vide : le nom de la machine. **NON EXÉCUTÉ :** une vraie remise à zéro, un vrai oubli de réseau, Windows.
## 24/12 — versions et rapport de dépannage (dans `console-ui` le 24/12)

- **Versions** (`backend/version.h` : version de CocoOS, protocoles compris) : `/v1/info` donne `v` et `vMin`. Sans version en commun, `CompanionClient.tooOld` (`host` ou `console`) : ni bibliothèque ni événements, les jeux partent en direct ; l'île de la barre du haut, Réglages › PC et streaming et l'écran d'appairage disent lequel mettre à jour. Nouvel essai toutes les 5 s.
- **Journal** (`backend/consolelog.h`) : `~/.local/share/<organisation>/<application>/journaux/`, un fichier par démarrage, 10 gardés, 2 Mo chacun ; la sortie d'erreur reste. « Fermeture normale » en dernière ligne, sinon arrêt brutal.
- **Rapport** (Réglages › Général) : `SupportReport` + celui du PC (`GET /v1/report`), nettoyé (mêmes règles que HostCompanion `ReportText.cs`, à changer ensemble), donné au téléphone par code QR (`PhoneUpload.offer`). Harnais : `do=tooold:host`, `do=settings:general,report`. **NON EXÉCUTÉ :** un vrai téléphone, un vrai PC trop ancien, Windows.
## 23/12 — mise à jour du PC depuis la console (dans `console-ui` le 24/12)

- HostCompanion se met à jour seul quand personne ne joue ; `GET / POST /v1/update` et `UPDATE_STATE` (`CompanionClient.hostUpdate`) le montrent ici : une bulle à l'accueil, une fois par version (`consoleConfig.hostUpdateShown`), et « Mettre à jour <PC> » dans Réglages › PC et streaming, avec les nouveautés. `unmanaged` ou ancien Companion (404) : rien. Harnais : `do=hostupdate`. **NON EXÉCUTÉ :** une vraie mise à jour vue depuis la console.
## 23/12 — synchro moonlight-qt, 153 commits jusqu'à `552bc3b5` (dans `console-ui` le 23/12)

- Un PC est désigné par son `uuid`, plus par son rang (`AppModel.initialize`, `deleteComputer`) ; `createSessionForApp` peut rendre `null` ; la session est libérée par le C++ (`readyForDeletion` a disparu). La suppression d'un PC est immédiate en amont : notre attente (`beginRemoval`, `removalPending`) est retirée.
- Identité stable (`serverId`) : un PC déjà appairé est migré sans réseau et garde son `uuid`. Apollo réinstallé devient un autre PC, à réappairer (`pickActiveComputer`).
- Connexion coupée : l'événement SDL 106 d'amont passe par le rideau de CocoOS ; nos codes sont désormais 1000 et 1001 (106 était pris).
## 23/12 — désappairage et magasins à reconnecter (dans `console-ui` le 23/12)

- « Oublier ce PC » et la remise à zéro préviennent le PC (`DELETE /v1/pair`) : le désappairage retire aussi l'accès au flux. PC éteint : l'oubli local se fait quand même.
- Chaque requête authentifiée porte `X-Console-Cert`, l'empreinte du certificat Moonlight (`backend/consoleidentity.h`). La remise à zéro donne une identité Moonlight neuve à la console, sans toucher `identitymanager.*` (upstream). `reconnect` de `/v1/library` : les magasins déconnectés sur le PC. Une bulle à l'accueil, une fois par déconnexion (`consoleConfig.reconnectShown`), et une ligne « Reconnecter Steam » dans Réglages › PC et streaming.
## 22/12 — relais d'alimentation, code oublié, micro en jeu (dans `console-ui` le 22/12)

- **Relais** (`PowerRelay.qml`) : LAN Panel (dépôt frère de Coco, sur un Raspberry Pi 1) allume le PC par Wake-on-LAN local et l'éteint par SSH (`shutdown /s`). La console lui parle en HTTP (`POST /wake/<nom>`, `POST /shutdown/<nom>`, `GET /api/status`) : rien de neuf côté HostCompanion. LAN Panel n'a pas d'authentification : réseau local ou Tailscale seulement.
  - Réglages › PC et streaming › Relais d'alimentation : l'adresse (vide : retiré) ; une seule machine connue est prise d'office. `consoleConfig.powerRelay` : `{ address, machine, host, proven }`. `proven` : le relais a vu le PC éteint, puis le PC est venu en ligne après sa seule demande. Sans lui, « Éteindre le PC » n'est proposé nulle part (loin de la maison, le PC resterait éteint). Un relais qui accepte ne dit pas que Windows s'est éteint (la commande SSH finit après) : un document non enregistré peut bloquer l'arrêt, LAN Panel propose alors de forcer. Pas fait : « Éteindre » du menu en jeu n'éteint que la console.
- **Code de profil oublié** : Y sur le pavé (même pendant l'attente) ; la liaison Companion refaite fait foi, l'ancien jeton reste jusqu'au succès. Sans HostCompanion : pas de solution. Chaque remise à zéro ajoute une ligne « Console » au menu du PC.
- **Micro en jeu** : `KEY_MICMUTE` lue dans l'événement SDL3 sous sdl2-compat (Wayland seulement ; rien avec un vrai SDL2) ; bouton micro d'une DualSense / Luna, décidé sur la manette qui l'envoie (ailleurs MISC1 reste la capture). La DualSense demande l'accès à `/dev/hidraw*` : règle udev à prévoir dans l'image. Une manette sans ce bouton (celle de Coco) : il faudrait un combiné, donc la couture `gamepad.cpp`.
- **Volume, muet, luminosité réglés en jeu** : commandes dans un fil à elles (`SystemCommands`), Qt étant suspendu pendant le flux.
- **Premier essai réel (22/12, 14 h)** : extinction et réveil par le relais OK. Lancer un jeu sur le PC éteint montrait le bureau, puis le flux était coupé 46 s après. Deux causes : la console n'attendait le Companion que 8 s (il arrive 10 à 20 s après Apollo) et partait en direct, sans rideau (`companionDue`, 90 s ; une connexion sans réponse est refaite après 15 s) ; côté PC, la synchro des apps faisait fermer la session par Apollo (HostCompanion `d984bde`). Rejoué à 16 h 28 : le jeu démarre et le flux tient, mais 10 s de bureau avant lui : le rideau se levait seul dès que le Companion se taisait 2 s (PC tout juste démarré), ou au bout de 45 s. Il ne se lève plus que sur la preuve : le PC voit le jeu couvrir l'écran **et** une image du flux n'est ni noire ni unie (5 s au plus) ; sinon « A : voir l'écran du PC » après 8 s, seule porte vers Windows avec une demande de Steam. Le menu ouvert pendant l'attente se pose sur l'image du jeu (`tst_streammenu`, `rideau_*`). Reste : sans Companion du tout, un lancement direct montre le bureau.
- **Epic par profil : rien d'écrit.** Relevé sur DJINGER en lecture seule : ancien lanceur (20.3), session dans `GameUserSettings.ini` réécrite à chaque connexion (une copie périme) ; lanceur, Legendary et extension Playnite ont chacun leur session. Piste : un dossier Legendary par compte (`LEGENDARY_CONFIG_PATH`) et `legendary launch` au lieu de l'URI Epic ; à essayer d'abord à la main. Ne pas accepter le nouveau lanceur Epic d'ici là : l'extension Playnite installée ne le lit pas.

## 21-22/12 — bugs graphiques, manettes, dépôt public (dans `console-ui` le 22/12)

- **Manettes :** stick bloqué dès la connexion (`InputStatus::StuckSticks`) : sa navigation synthétique est avalée ; plus de « Haut » en boucle ni de bip ; lecture de la navigation toutes les 10 ms au lieu de 50 : InputStatus accélère la minuterie de `SdlGamepadKeyNavigation` (fichier upstream intact ; journal « navigation des manettes lue toutes les 10 ms », avertissement si la minuterie n'est plus trouvée). Coût CPU NON MESURÉ (fenêtre sans focus pendant l'essai) : à faire avec l'audit Orange Pi ; titre de l'accueil qui suit l'appui (`Theme.homeTitleExit` 180 → 50 ms) et départ plus franc des jaquettes (`curveCoverMove` [0.2, 1.12, 0.4, 1]). Coco : « ça marche mieux ».
- **Manette Bluetooth de Coco** (clone de DualShock 4) : parfois créée en `hid-generic 0005:0005:FFFF`, axes morts. BlueZ 5.88 donne au noyau l'identité qu'il garde : stockage, fiche SDP PnP relue à la première connexion après son démarrage, ou EIR entendu pendant une recherche d'appareils. KDE Connect 26.04 cherchait des appareils Bluetooth en boucle (40 s sur 60) : `disabled_providers=AsyncLinkProvider` dans `~/.config/kdeconnect/config` (22/12, accord de Coco). Lien avec la mauvaise identité probable, pas prouvé. `UserspaceHID=false` posé dans `/etc/bluetooth/input.conf` (ce n'était pas la cause). Orange Pi : aucune recherche Bluetooth en tâche de fond ; un futur écran d'appairage l'arrête une fois la manette appairée.
- **Dépôt public (22/12, accord de Coco) :** historique réécrit (`git filter-branch`) sur toutes les branches locales et publiées : auteur « Marco Cirou » avec l'adresse GitHub masquée (réglée dans la config du dépôt), lignes de co-signature automatiques retirées des messages, IP Tailscale et 2e compte Steam remplacés dans les fichiers. Les commits upstream gardent leurs identifiants. Branches publiées remplacées par leur version nettoyée ; une ancienne branche d'outillage (déjà dans `console-ui`) supprimée de GitHub. Sauvegarde d'avant : `CONSOLE DIY/sauvegardes/CocoOS-avant-nettoyage-2026-12-22.bundle` ; `refs/original/*` gardées en local. **Les identifiants de commit cités dans les sections plus anciennes et dans l'historique de `next_steps.md` sont ceux d'avant la réécriture.**

Harnais : garder les lots (un état fuit d'un test à l'autre). Sections plus anciennes (suggestions de design, sons et carrousel du 22/12, revue de fiabilité du 21/12, 15-16/12, nuit du 14/12, 13/12) : `git log -p -- docs/ai/HANDOFF.md`.

## Objectif

Console « j'allume, je joue » fiable et lisible à la manette ; flux stable et mesurable (`docs/perf/diagnostic.md`) ; prête pour l'Orange Pi 5B (4 Go, une seule version).

## Termine

- 21-22/12 : revue de fiabilité, 44 défauts graphiques, manettes (lecture 10 ms, stick bloqué, roulette), carrousel après RB / LB, sons, harnais (vidéos, bus privé) ; fusion dans `console-ui` ; dépôt public nettoyé.
- Avant (historique Git de ce fichier) : coupures et gel du flux, latence phase 1, accueil, thème clair, profils niveaux 1 et 2, première configuration, lancement plus rapide (GMod 5,5-6,2 s), accueil au repos à 2 % d'un cœur.

## Fichiers

`app/gui/console/` (`ConsoleHome`, `HomeScreen`, `CoverFlow`, `HeroBlock`, `SwapBox`, `SoundBank`, `Theme`, `BootUnfold`, Réglages), `backend/inputstatus.*` (+ `backend/tests/system`), harnais `docs/ui/ambiant/harness/` (`shot.sh`, `film.sh`) et `docs/ui/cocoos/harness/`. Coutures : `.agents/seams.txt`, liste figée.

## Decisions

- `sdlgamepadkeynavigation.cpp` (upstream) n'est pas modifié : sa minuterie est réglée depuis InputStatus.
- Une seule version du logiciel pour l'Orange Pi 4 Go ; roulette au stick droit sur le carrousel seulement (demandes de Coco, 21/12).
- Un commit par correctif, avec la preuve avant / après ; commits sous « Marco Cirou » à l'adresse GitHub masquée.

## Tests

22/12, `integration/2026-12-22` : builds embedded et vanilla PASS, `test.sh` 51/51, `test-mic.sh` (54 + 6), `tst_system` 23/23, `tst_companionclient` 24/24, `i18n.sh --check` PASS. NON EXÉCUTÉ : application réelle, vrai flux, réveil et extinction réels.
23/12, `correctif/desappairage` : build embedded PASS, `tst_companionclient` 28/28 PASS, `test.sh` 51/51 PASS, `smoke.sh` et `i18n.sh --check` PASS. 23/12, synchro moonlight-qt : builds embedded et vanilla PASS, `test.sh` 51/51, `test-backend.sh` PASS, `smoke.sh` PASS. `maj/pc-client` : build embedded PASS, `test.sh` 51/51, `test-backend.sh` 7/7, `smoke.sh` et `i18n.sh --check` PASS. 24/12, `depannage/versions-journaux` : build embedded PASS, `test.sh` 51/51, `test-backend.sh` 8/8, `smoke.sh` et `i18n.sh --check` PASS ; build vanilla entier NON EXÉCUTÉ (`main.cpp` seul compilé sans `CONSOLE_UI`). 25/12, `vie-privee/reset-et-noms` : build embedded PASS, `test.sh` 51/51, `test-backend.sh` 8/8, `smoke.sh` et `i18n.sh --check` PASS. 01/01/2027, `perf/batterie` : build embedded PASS, `test.sh` 51/51, `test-backend.sh` 11/11, GitHub Linux, ARM et Windows PASS.
Essayer la première configuration sans toucher à la console : copier `Moonlight.conf` dans un dossier, y mettre `setupDone=false`, lancer `XDG_CONFIG_HOME=<dossier> app/moonlight` ; pas « Réinitialiser la console » (elle oublie DJINGER).

## Problemes

- Manette Bluetooth (clone) : identité `0005:FFFF` intermittente ; cause probable (recherche Bluetooth de KDE Connect) non prouvée.
- Worktrees avec du travail non commité, laissé tel quel : `coco-beta-idle`, `coco-beta-wifi`, `coco-opencode`.

## Non resolu

- Purge par GitHub des anciens commits (visibles par leur identifiant) ; adresse privée dans les réglages du compte GitHub.
- Latence H2 (10 / 40 Mb/s) et H6 (coupures) ; Epic par profil (décision de Coco) ; bouton micro sur une manette qui n'en a pas ; détection d'une TV.

## Prochaine action

Essais réels par Coco : un jeu avec la version du 01/01, puis le Raspberry Pi 3B+ (`docs/arm64.md`) et un PC Windows ; audit Orange Pi quand la carte arrive ; purge des anciens commits par GitHub (Coco).

## Commits

Depuis la réécriture du 22/12 : `f808a992`…`9ee380c0` (revue), `faf45369`…`4d50f43b` (graphisme, manettes, carrousel, harnais), `71ad0792` (notes du flux).

## Dependances croisees

HostCompanion `revue/integration` (`4380574`) déployé sur DJINGER le 21/12, fusionné dans `main` et publié le 22/12 (310 tests PASS) ; contrat : HostCompanion `docs/protocol.md`.
