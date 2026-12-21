# Passation — console-ui : accueil, mixeur, sons, fiches dans la langue

Updated: 2026-12-21
Project: CocoOS
Branch: console-ui
Base: a9e276f3160c0b4c10509e12b13a5300563681b3


## 21/12 — revue de fiabilité (branche `revue/integration-console`, pas encore dans `console-ui`)

- **Branches réunies :** `revue/harnais`, `revue/client`, `revue/accueil` et `revue/telechargements-console`, sans conflit. S'y ajoutent le test `system` réparé (`qml` dans le `.pro`) et la traduction des 23 chaînes nouvelles.
- **Vérifié le 21/12 :**
  - build embedded OK ;
  - `scripts/dev/test.sh` : 48/48 (dont `tst_ConsoleHome` en 7 lots, environ 2 min 30) ;
  - tests C++ : companionclient 23, audiomixerclient 17, downloadprotocol 12, system 19, micstreamer 54, phoneupload 3 (+3 SKIP sans réseau) ;
  - `i18n.sh --check` OK.
  - Rien n'est vérifié à la manette, sur l'Orange Pi, ni dans un vrai flux.
- **Harnais (`9ecd3edd`) :** les écrans sont cherchés une fois dans `initTestCase`, plus par des liaisons `find()`. C'est ce qui faisait monter la mémoire à plus de 5 Go. `test_9ld` et `test_9o` sont réactivés.
  - Le fichier entier en un seul processus prend 0,43 Go, mais 9 échecs viennent d'un état qui fuit d'un test à l'autre (profils, focus après les Réglages). Garder les lots.
- **Client (`revue/client`) :**
  - `launchReady` part aussi de `LAUNCH_STATE` READY/STREAMING de notre session, une fois par lancement. Un READY d'une autre session est ignoré.
  - Les états de fin avant le flux comptent comme un échec.
  - `resync()` est appelé au retour d'un flux perdu.
  - `known = false` après 2 s sans `/v1/session`. Le flux n'est fermé que sur IDLE, TEARDOWN, ABORTED ou ERROR (`AudioMixerClient::sessionEnded`).
  - Sur un 409 avec `sessionId` et `runningId() == 0` : annulation, puis une seule relance.
  - Un 401 fait oublier le jeton (`pairingRevoked`, écran d'appairage une fois).
  - Le cache d'images purge les images que la bibliothèque ne montre plus.
- **Accueil (`revue/accueil`) :**
  - `refocus()` rend la manette à la couche la plus haute. Home et la touche power partagent `homeBlocked`.
  - La bascule Steam perdue est rejouée une fois ; délai porté à 200 s.
  - Code exigé pour prendre le compte d'un autre profil ; attente après 5 mauvais codes.
  - Plus de rendu au repos dans les Réglages, les options et les téléchargements.
  - `layer.enabled: Theme.light && visible`.
- **Téléchargements (`revue/telechargements-console`) :** `error` de DOWNLOAD_STATE transmis à l'accueil, messages par code (`Format.downloadError` / `uninstallError`), toast sur 2 lignes, délai de 20 min pour une désinstallation.
- **Côté PC :** HostCompanion `revue/integration` (`4380574`) est déployé sur DJINGER le 21/12 à 20:02 (bundle git, branche à part sur DJINGER, `main` intact). Désinstallation Epic et GOG, relance du Companion chaque minute, reprise de session, porte Steam. Notes dans HostCompanion `CLAUDE.md` §13.
- **À faire en vrai :**
  - désinstaller Delores, puis la retélécharger ;
  - couper le Companion et vérifier qu'il revient ;
  - faire une bascule Steam ;
  - « Désappairer », puis réappairer ;
  - couper le Wi-Fi pendant un lancement.

## 15-16/12 — profils, comptes Steam, première configuration

- Profils : code à 4 chiffres (`PinPad.qml`, haché `Profiles.pinHash`), menu par profil (Réglages › Profils), suppression d'un simple appui (aussi le profil actif : passage à un autre d'abord), bouton avatar de la barre haute, « Qui joue ? » à la demande seulement.
- Compte Steam par profil : HostCompanion `/v1/accounts` (+ `switch`, `add`, `steam-key`), déployé sur DJINGER (`d8b7349`). Comptes mémorisés : « Djinger », « <compte Steam 2> ». Aucune bascule réelle faite.
- Première configuration revue (voir `next_steps.md`). `scripts/dev/test.sh` lance `tst_ConsoleHome` par lots plafonnés ; `test_9ld`, `test_9o` ignorés (2e ConsoleHome / bascule du thème : mémoire qui s'emballe dans le harnais, cause inconnue).
- Lancement : HostCompanion ramène le jeu au premier plan (`a4cefad`) ; CCleaner désactivé au démarrage de DJINGER ; une seule console à la fois (`5132ccdc`, couture `main.cpp` accordée).
- 16/12, retours de Coco sur la première configuration (corrigés) : O du premier allumage → A de Bonjour (`BootUnfold.round`, `SetupHello.discRect`) ; « … est associé » : en-tête « ÉTAPE 2 SUR 4 · PC », halo par `Glow` (l'ombre MultiEffect comptait son flou en pixels du calque) ; `SettingsList` : molette (`WheelHandler`) et calque des fondus à la densité de l'écran (`Screen.devicePixelRatio`, aussi `GamePage`, `ArtPicker`, `CoverFlow`) ; grille de la bibliothèque : jeux seulement, non téléchargés grisés ; `PillButton` « Continuer » : plus d'`states` sur un `Pressable` (remplaçaient survol/appui : bouton disparu, boucle de liaison). Codes QR : « même Wi-Fi », Y = saisie à la manette des clés. Liens du texte d'aide cliquables sur la page du téléphone.
- Essayer la première configuration sans toucher à sa console : copier `~/.config/Moonlight Game Streaming Project/Moonlight.conf` dans un dossier temporaire, y mettre `setupDone=false`, lancer `XDG_CONFIG_HOME=<dossier> app/moonlight` (l'appairage est gardé). Ne pas utiliser « Réinitialiser la console » : il oublie DJINGER (code de liaison à relire sur l'écran du PC).
- Reste : vraie bascule de compte Steam (« <compte Steam 2> »), Epic par profil, code oublié (`setProfilePin(id, "")` existe, pas d'interface), relais en ligne pour les codes QR hors du Wi-Fi local (piste).
## Journée du 15/12 — avec Coco

- Apollo de DJINGER : `encoder = amdvce` (accord de Coco, copie `%USERPROFILE%\sunshine.conf.avant-encoder`) ; GMod A → jeu 5,5–6,3 s.
- DJINGER : ouverture de session automatique (Sysinternals Autologon, mot de passe saisi par Coco) ; redémarrage de test : Companion joignable ~1 min après l'ordre.
- Première configuration enrichie (`a301bafb`, `9ebc02e5`) : Bonjour → Langue → Wi-Fi → PC → Code → **Connexion** (débit `/v1/speedtest` ~3 s + latence, profil conseillé et appliqué, `StreamProfiles.recommend`) → **Comptes de jeux** (`/v1/libraries`, connexion d'un magasin sur l'écran du PC) → Bibliothèque (+ Apparence, Boutons à l'écran, Micro avec son niveau, clé SteamGridDB par code QR, `PhonePrompt.qml` ; la liste défile) → Fin. 4 étapes au lieu de 3. Mesuré en vrai : 23,5 Mb/s vers DJINGER ; comptes lus (Epic, GOG connectés ; Steam « non connecté » : compte d'un ami dans le client Steam). Jamais parcourue en vrai de bout en bout.
- Profils CocoOS, niveau 1 (`Profiles.js`) : les valeurs du profil actif vivent dans `consoleConfig`, celles des autres dans `consoleConfig.profileData` ; « Qui joue ? » au démarrage dès 2 profils et dans le menu Home (`whoPlays`) ; Réglages › Profils. Suite le même jour : photo de profil (`ProfileAvatar.qml`, `PhoneUpload.keepImage` : `AppLocalDataLocation/profiles/<id>-<ms>.jpg`), étape « Qui êtes-vous ? » de la première configuration (`profile`, entre `pair` et `speed`), bouton de profil de `StatusBar` (clé `profile`), `WhoPlays.qml` à la place du `ConsoleDialog`, Renommer / Changer la photo dans Réglages › Profils ; une console déjà configurée n'est pas reposée (elle garde « Joueur 1 », à renommer dans les Réglages). Harnais : `ConsoleHomeDemo profiles=1 do=who`. Niveau 2 (un compte Steam par profil) : à faire ; sessions Windows séparées : écartées.
- `ConsoleDialog.icon` (rond de la carte centrée). Harnais : basculer le thème dans `tst_ConsoleHome` dépasse 5 Go (tests d'apparence remplacés par l'accent).

## Nuit du 14 au 15/12 — travail autonome (Coco absent)

- Mesures réelles sans manette : `scripts/dev/auto-launch.sh "Garry's Mod" gmod.exe 5 3` (COCOOS_AUTOLAUNCH, taskkill par SSH, rapport de friction). Le portable se met en veille sur batterie : `systemd-inhibit` posé 75 min.
- Lancement : HostCompanion `b931383` (lanceur `HostCompanion.Start.exe`, 72 ms au lieu de 700 ms pour que Playnite reçoive l'ordre) et `81045e3` (`steamWaiting`, journal de Steam) déployés sur DJINGER ; GMod A → jeu 5,9–6,6 s (avant 6,8–7,8 s), PC jamais visible. Ouvrir le flux pendant l'animation : écarté (saccades mesurées). Détail : `docs/perf/plan-friction-zero.md` §0.
- Accueil au repos 32 % → 2 % d'un cœur : le point « PC connecté » caché respirait sans fin (aussi dans la recherche cachée) ; reflet, oscillation de la fiche et flèche d'aide s'arrêtent après 10 s sans manette. Outil : `COCOOS_FRAMES=1` (images par 5 s et animations qui tournent).
- « Quitter » depuis l'accueil (`40679c68`), extinction avec jeu ouvert (`cfb271b0`), retrait d'`AmbientColor` / `Accent.js` (`4a47fde9`).
- Thème clair (fusionné) : `Theme.light` et fonctions `inkA`, `wash`, `surf`, `scrim`, `shade` ; shader du fond (uniforme `veil`) ; réglage `consoleConfig.appearance`. Reste sombre : menu en jeu (C++), veille. Captures : `/tmp/claude-1000/s/126081783660/scratchpad/theme/` (clair-*.png). Accents vert et rose peu contrastés en clair ; icônes teintées répétées (~15 endroits, `InkImage.qml` à faire, couture qml.qrc).
- Tests `ConsoleHome` lancés par fonctions seulement (`qmltestrunner-qt6 … ConsoleHome::test_x`, plafond 5 Go) ; `test_9k2_idleClosesTheGame` et `test_9k_sleepSwallowsTheWakingKey` échouent seuls, déjà avant ces changements (ordre des tests probable).

## Reprise (2026-12-13 soir) — lancement sans friction, phase 1

- GMod, essai réel du 13 décembre à 18 h 43 avec `7d858c19`, PID 474982. Le journal console donne 308 ms de la connexion à la première image, puis « rideau levé après 250 ms (fenêtre de Steam) ». Les ~500 ms de Steam sont une estimation visuelle. Journal DJINGER inaccessible dans cette session.
- Correctif local sur `console-ui`. Le rideau attend cinq réponses Steam positives consécutives de `/v1/session` (environ 1 s). `gameVisible` a priorité et déclenche le son une fois, même après un dialogue Steam. Le jeu qui se termine sur le PC ferme toujours le flux.
- Fenêtre SDL cachée sur les nouveaux lancements Companion avec FFmpeg. Le premier rideau est posé avant la remise de l’image au moteur vidéo. La fenêtre s’affiche aussi si le décodeur exige une surface visible ou si le délai de secours de 2 s expire.
- Essai suivant sur DJINGER avec le raccourci habituel. Vérifier la continuité de l’image au démarrage de GMod, le son à l’arrivée du jeu, puis une demande Steam nécessitant une réponse. Le journal `[launch]` indique le motif de levée.
- HostCompanion `c7999d1` (fermeture 1 s après le dernier processus) reste local. Push et installation sur DJINGER en attente.
- Fermeture (essai du 13 décembre, 19 h 08) : flux terminé, puis Companion IDLE 79 ms plus tard ; le second `SDL_QUIT` atteignait la navigation de l’accueil, qui fermait CocoOS. Les demandes de fermeture passent maintenant par un événement privé au flux (`StreamMenu::postStreamEnd`) et la surveillance s’arrête dès le début de la sortie. Le 14 décembre : builds vanilla et embedded PASS, `test-mixer.sh` 13/13, `smoke.sh 8` PASS. Essais réels du 14 décembre (journaux) : accueil resté ouvert avec le Companion en premier (09:46, puis un deuxième jeu à 09:49) et avec Apollo en premier (09:51).
- Flash Steam au lancement : toujours là, cause établie (la console lève le rideau sur la fenêtre ordinaire de Steam, 1,3 à 2,4 s avant GMod). Plan : `docs/perf/plan-friction-zero.md`.
- **Phase 1 codée le 14/12** (CocoOS et HostCompanion, commitée et déployée le 14/12). Console : le rideau ne se lève que sur `gameOnScreen` (à défaut `gameVisible`), retombe quand le jeu quitte l'écran, coupe franche en fin de session, « A » montre le PC après 8 s. Companion : `gameOnScreen`, relevé à 100 ms, Apollo par `127.0.0.1`. PASS : builds vanilla et embedded, `test-mixer.sh` 15/15, `smoke.sh 8`, i18n 0 manquante, écrans rendus au harnais, HostCompanion 212/212. NON EXÉCUTÉ : tout essai réel. Avec le Companion déployé (`841ef6a`), seuls le flash au lancement et la coupe en fin de session changent ; la retombée et les 2 s attendent le déploiement. Mesurer avec `scripts/dev/launch-report.py`.
- Bande visible en bas au lancement (14/12, photo) : rideau de 2560×1440 sur un écran de 1600 lignes, taille prise sur la fenêtre SDL encore cachée. Corrigé : `windowWatch` / `fitCurtain` (`streammenu.cpp`) repeignent à la taille annoncée pendant `SDL_ShowWindow` ; coupe franche quand Apollo ferme le flux en premier. Build embedded, `smoke.sh 6`, `test-mixer.sh` PASS ; confirmé en photos à 10:25 (`rideau : 1920x1080 → 1920x1200`, écran entièrement couvert). Sortie au menu du jeu à 10:26 avec le Companion `841ef6a` : PC visible 1,1 s (`launch-report.py`), non photographiée ; attend le déploiement de `gameOnScreen`.
- 14/12 10:29 : CocoOS commité (`3a02a380`, `d68d93a5`, non poussé) ; HostCompanion `47f2278` poussé et déployé sur DJINGER (`/v1/info` 200) ; notification Windows d'Apollo coupée. Essai réel à 10:36, Garry's Mod : armement 5 ms (avant 2,05 s), PC visible 0 s au lancement et 0,3 s à la sortie (avant 1,1 à 1,5 s), `rideau retombé` émis, notification absente (photos). A → jeu 7,4 s.
  - Reste : la console n'ouvre le flux qu'à +1,2 s alors que le PC est prêt à +0,16 s (`maybeStartStream` attend `launchOpened`, `Theme.launchOpened` = 1100 ms) ; au retour, l'ancien écran « Connexion au flux vidéo… » paraît très sombre un instant avant l'accueil.
  - Photos à 10:45 (A → jeu 6,6 s, PC visible 0 s au lancement, 0,2 s à la sortie) : rien de CocoOS à reprendre. Restent, venant du PC : curseur d'attente Windows au centre pendant le chargement de GMod, bulle de l'overlay Steam « Maj+Tab », compteur d'images en haut à gauche, bandeau bêta x86-64 de GMod.
- Retour de Coco à 10:45 : écran noir gênant à la sortie (1,15 s : 0,73 s d'attente Playnite / Apollo, 0,30 s de pause de fondu inutile, 0,13 s de démontage). Changé : illustration du jeu seule au lieu du noir (`coverWithArt`), pause raccourcie quand le rideau est déjà posé. Build embedded, `smoke.sh 6`, `test-mixer.sh`, rendu au harnais PASS. Essai réel à 10:52 : illustration puis repli sur l'accueil, plus de noir (photos) ; validé par Coco, commité. Vu sur les mêmes photos : l'accueil affiche « Reprendre / Quitter le jeu » ~1 s après le retour (`runningGame` lit l'état Apollo pas encore rafraîchi ; probable cause du 409 de 09:50:31).
- Fantôme « Reprendre » corrigé (14/12) : le flux rend `gone` quand le PC a fermé le jeu, l'accueil l'ignore « en cours » (`closedGame`, 8 s au plus), lancement compris. Build embedded, `smoke.sh 6`, `test-mixer.sh`, 7 tests `ConsoleHome` ciblés dont le nouveau : PASS. Essai réel à faire.
- Saccades, vidéo de Coco au ralenti 4× (`~/Downloads/COCOOS.mp4`, lancement de 11:12, flux 60 i/s). Mesuré : anneau figé 180 ms (test du décodeur sur le fil principal, ~1,5 s après A) puis 350 ms (création de la fenêtre et du décodeur du flux) ; boucle de rendu `basic` imposée par Moonlight (`app/main.cpp`, couture) ; zoom d'ouverture de fenêtre KWin 150 ms (texte en triple) ; Steam visible ~380 ms à la sortie (deux minuteurs de 250 ms en série : `AudioMixerClient` puis `sessionTick`). Animations du flux à 60 i/s et de l'accueil : pas de blocage notable.
- Corrigé ensuite (**commité le 2026-12-14**) : `/v1/session` interrogé toutes les 100 ms et relu toutes les 20 ms ; anneau et titre du flux identiques à `LaunchScreen` (rendus superposés). Build embedded, `test-mixer.sh`, `smoke.sh 6` PASS. `protocol.md` mis à jour côté HostCompanion (rien à déployer).
- Vu sur les mêmes photos, côté PC : la notification Windows « Apollo : App launched » par-dessus le jeu (réglage Windows de DJINGER, accord requis).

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

Correctif de lancement, Fedora 43 le 13 décembre. Builds `scripts/dev/build.sh vanilla` et `embedded` PASS. Six scénarios de `tst_ConsoleHome` PASS hors écran avec PulseAudio simulé indisponible. Essai C++ local avec image YUV et pilotes SDL dummy PASS : rideau posé, entrées retenues, Steam transitoire puis persistant, son mis en file une seule fois après Steam, fermeture sur IDLE.
Le faux PC HTTPS est bloqué par les sockets interdites. `smoke.sh 8` atteint l’accueil avec audio simulé mais échoue à la fermeture (SIGKILL après SIGTERM). Mesure visuelle et écoute sur DJINGER NON EXÉCUTÉES.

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

Faire l’essai GMod décrit dans « Reprise ». Les essais de mixeur, de fiches en anglais et des sons sont suivis dans `next_steps.md`. La connexion automatique de Windows attend le réglage de `netplwiz` par Coco.

## Commits

`88b38576`…`a43506ef` (coupures), `28d1ee5f`, `caf95e18`, `64774467`, `d409b60f` (audit),
`642f14db`…`40a8c0eb` (accueil), `d3b6edb6` (place du PC), `ef2d3cbb`, `ac878a4d`, `9a0c93d3`,
`0722aaa7` (mixeur), `87d602da`…`b811e5c0` (retours de Coco, Gérer le jeu), `ed7837f1`,
`70678286`, `b854dc08` (sons), `3b19ecfe` (langue des fiches).

## Dependances croisees

HostCompanion `main` ≥ `76ce849` (`/v1/audio`, `POST /v1/games/{id}/art`, `/v1/library?lang=`),
déployé sur DJINGER le 2026-12-13. Un Companion plus ancien ignore `?lang` (fiches en français).
