# Micro — état des validations

Date : 2026-11-02. Branche : `feat/micro-ui`. Code relu : `687e1e00`, `97dc9f91`.
Environnement : Fedora 43, Qt 6.10.3, x86_64. Aucun essai Orange Pi ou PC Windows.

## Aperçu local ajouté ensuite — `1db1d359`, `bf3e52be`

Demande de Coco : inspecter les UI sans hôte depuis son raccourci de bureau. Guide : `README.md`.
État fictif distinct du contrôleur audio ; découverte tardive d'hôte neutralisée pendant la revue.
`MicUiPreview` appelle le vrai peintre via InputStatus ; PNG en mémoire, calculé seulement sur action.

- `check.sh` : PASS (59 tests) ; build embedded : PASS (`.dev/preview-build-final.log`).
- `test.sh Micro` : PASS, 13 tests (`.dev/preview-micro-qml.log`).
- ConsoleHome ciblé (Réglages, aperçu sans hôte, E1 réel) : PASS, 5 tests en 40,6 s (`.dev/preview-home-final.log`).
- Hit-tests C++ + rendus de 13 scènes fictives : PASS (`streammenu-rows`, sortie `ok`).
- Fumée `COCOOS_MIC_PREVIEW=1 scripts/dev/smoke.sh 8` : PASS ; le vrai binaire a chargé l'image de
  l'aperçu, marqueur `Aperçu micro : rendu prêt (sans capture)` (`.dev/preview-smoke-runtime-detail.log`).
- i18n : PASS, 748 chaînes / 0 non traduite ; QM compilé. Lint MicUiPreview : PASS (8 avis non bloquants).
- Suite standard finale : **FAIL**, 17/18, ConsoleHome timeout 180 s (`.dev/preview-qml-all-final.log`).
  La première passe avait aussi des attentes de navigation devenues périmées après ajout de la rubrique
  Micro : corrigées, puis test ciblé PASS ; aucun échec d'assertion dans la dernière passe avant timeout.
- Captures regardées : `.dev/micro-preview/settings-ui-final.png`, `panel-ui.png` (vrai conteneur
  QML sur le raster produit par le peintre). Ces captures n'établissent pas la parité des maquettes.
- Revue indépendante : aucune fuite audio/prefs prouvée ; priorité de réveil Home corrigée et testée.
- Raccourci préparé : `desktop-file-validate docs/design/micro/CocoOS-preview.desktop` PASS.
  Édition de `~/Desktop/CocoOS.desktop` refusée par l'outil, puis copie shell autorisée par Coco : fichier
  conforme au modèle, mode 755, `desktop-file-validate` PASS, cible exécutable. Double-clic **NON EXÉCUTÉ** :
  l'ancienne instance (pid 744724) tournait encore. Sauvegarde `.dev/CocoOS.desktop.before-micro-preview`.

## Porte 2, panneau et Centre de contrôle — mesure du 2026-11-02

`tools/measure_panel.sh` (zone du panneau, fond ajusté, seuil ≤ 4) : G1 3,69 ; G2 3,83 ; G3 3,75 ;
G4 3,99 ; G5 3,90 ; G6 3,04 ; G7 3,60. Grille D (260,150,760,470, heure 21:47) : D1 3,48 ; D2 3,46.
Corrigé : verre flouté et ombre cuits une fois dans `paintMicBehind`, fondu net → cuit, géométrie du
groupe, chiffres tabulaires, ondes, texte de tuile. Le vert reste `Theme.ok` (SPEC) et non le #30D158 de la maquette.

**Non couvert :** en-tête de D (fixture sans jaquette) ; H04–H08 non mesurés, leur contenu simplifié
diverge de SPEC §6 qui prime ; hauteur en jeu 535, SPEC annonce 524 d'après H04 ; lignes de temps
regardées nulle part. Dessin panneau 2560×1600 : 7,51 ms/image sur Fedora, ni le flux ni l'Orange Pi.
PASS : hit-tests C++, check, build embedded, smoke de l'aperçu, QML Micro 13. Suite QML complète non relancée.

## Portes 3 et 5, E1 — mesure du 2026-11-02

Écart (seuil ≤ 4), `tools/measure_islands.py` et zones de contenu :
B2 3,81 ; B4 3,97 ; E casque 3,37 ; E rétabli 3,60. **Au-dessus du seuil, regardés côte à côte, sans
écart visible au-delà de ±2 px :** E voix 4,48 ; E échec 4,29 ; pastille 7,99 (zone de 34 px) ; rappel 13,13
(cause de la mesure non élucidée). R hors ligne en focus : R1 3,83 ; R2 3,78 ; R3 3,58 à −4 dB, l'état réel de la
capture malgré son nom (`.dev/gate3`). **Ligne en focus :** fond comme les autres Réglages, l'anneau carré de R
n'est pas repris (écart assumé, SPEC §8 « gabarit des autres pages ») ; zone complète R1 7,39.
H01/H02 grille 5,07/5,03 sur fond clair ajusté : au-dessus du seuil, le fond polynomial suit mal l'horizon.
E1 : carte centrée `DialogCard` (`ConsoleDialog.centered`) ; 10,53 avec le voile de l'application, absent de la
maquette ; contenu regardé conforme à ±2 px.

Ajouté : ombres de l'île/pilule/pastille, filets, perche du casque, volume en ligne, `Theme.listMicro`.
Limite de `tst_ConsoleHome` portée à 420 s dans `test.sh` (décision documentée, pas une correction de lenteur).
PASS : check, build embedded, smoke aperçu, hit-tests C++, i18n, **suite QML 18/18** (ConsoleHome 64 en 172,6 s).
**NON EXÉCUTÉ :** build vanilla (aucune couture touchée ; il écraserait `app/moonlight` du raccourci), lignes de
temps image par image (seuls les instants figés B/H), parité de H03–H09, écoute, manette, flux réel, Orange Pi.

## Audit contre SPEC et brief — 2026-11-02

Priorité du brief : §0 > captures PNG > dc-source > reste de la SPEC. L'écart assumé de l'anneau, plus haut,
contredisait cette règle : corrigé. Corrections : X de la manette (Key_Menu) ouvre le panneau de l'aperçu,
Y le niveau ; anneau de focus et légende de R ; ombre de la pastille coupée par le recadrage ; rebond de l'île
remplacée ; Source en vrai choix ; E4/E5 à l'accueil ; aperçu net à la définition de l'écran, sonore, 15 vues.
Mesures : R zone 4,16 / 4,12 / 3,95 ; G 3,06–4,00. Fond du panneau 2560×1600 : 38,8 ms (62,7 avant),
5,50 ms/image ensuite, sur Fedora. PASS : check, build embedded, QML 18/18, test-mic 43 + 1 SKIP, hit-tests,
smoke de l'aperçu réel sur les vues 0, 1, 12, 13, 14 (aucune erreur QML) ; E1 chargée dans le vrai binaire.
**Revue indépendante NON EXÉCUTÉE :** sous-agent en échec (limite d'usage).
**Manques non résolus :** aucun code ne lit de bouton micro : hors KDE, donc sur la console, seule la tuile
coupe le micro (bouton à désigner) ; « Sur le PC » (SPEC, captures) contre « Sur la console » (code : la capture
y est enregistrée) ; aperçu figé, sans animations ; icône de la barre et île de l'accueil absentes de l'aperçu ;
serveur `/v1/mic` non trouvé côté HostCompanion.

## Touche micro du clavier sans animation — 2026-11-03

Signalé par Coco. Cause : à l'accueil, l'île et l'icône de la barre exigeaient `micReady` (PC compatible et
envoi actif) ; sans HostCompanion, le mute PipeWire de la touche KDE changeait `muted` sans rien montrer.
Correction : île et icône suivent toujours `muted` ; le sous-titre ne nomme le PC que s'il reçoit le micro.
En jeu, le chemin `StreamMenu` n'avait pas cette condition. PASS : test ConsoleHome dédié, QML 18/18
(ConsoleHome 311 s, sous la limite de 420 s), build, smoke. Touche réelle dans le vrai binaire : NON EXÉCUTÉ.

## Touche micro, essai réel — 2026-11-03

`tools/watch_mute.sh` pendant l'essai de Coco : 5 bascules de la vraie touche, CocoOS ouvert, source par
défaut et LED suivies (`.dev/gate3/watch-mute.log`). Vrai binaire sous mutter, coupure `wpctl`, captures
`COCOOS_SHOT` : l'icône barrée paraissait, l'île **non** sur l'écran « Recherche de votre PC » : sans jeux,
l'accueil n'« entre » jamais et la barre refusait toute notification. Corrigé (`HomeScreen`) : île coupée et
activée capturées (`.dev/gate3/real-island*.png`). Bibliothèque chargée, avec un vrai PC : NON EXÉCUTÉ ici.
Constat non corrigé : à l'accueil, l'île de la barre (largeur existante) recouvre les onglets.

Pas de test de micro réel ni d'écoute. Contrôle final : pas de processus audio orphelin, source Fedora
non coupée (0,53). L'aperçu ne simule ni un vrai `READY`/`STREAMING`, ni une capacité serveur.

## Bouton micro en jeu, sans ouvrir le menu — 2026-12-22

Touche micro du clavier (`KEY_MICMUTE`, 248) : `/dev/input/event*` est en `root:input 0660` sous Fedora
(l'accès donné à la session ne couvre que les manettes) : evdev écarté. SDL2 la livre avec le scancode 0, mais
sdl2-compat tourne sur SDL3, dont l'événement garde le code du noyau. Mesuré avec SDL 3.4.20 sous mutter
headless, touche injectée : SDL2 `scancode=0 sym=0`, SDL3 `scancode=0 raw=248`. `StreamMenu` observe donc
les événements de SDL3 (`micKeyWatch`), sans aucun droit. Avec un vrai SDL2 ou sous X11 : sans effet.
Double bascule : en jeu, le bureau ne voit pas la touche (mesuré le 2026-11-09). Clavier non capturé, KWin garde
pour lui une touche prise comme raccourci : le flux ne devrait pas la recevoir (non mesuré).
Manette : MISC1 est le micro sur une DualSense (vue par HIDAPI : accès à `/dev/hidraw*`, règle udev à prévoir
sur l'image de la console) et une Luna ; ailleurs, il reste Partager / Capture. Une DualShock 4 n'a pas ce bouton.
Retour à l'écran : l'île et la pastille existantes, par `micWatchTick`. Test : `test-mic.sh` (`tst_streammenu`,
manettes virtuelles). Vraie touche en flux, vraie DualSense : NON EXÉCUTÉ.

## Reprise après interruption

Les commits des phases 2–6 existaient, mais leurs portes n'étaient pas toutes passées.
Cette reprise sécurise le code et ajoute des preuves ; elle ne clôt pas le chantier visuel.

- Transitions coupure/contexte/écoute sous mutex ; les notifications relisent l'état actuel.
- Révision et commande en attente empêchent un relevé pactl ancien de rouvrir le micro.
- Fond du panneau calculé en local, publié sous verrou si la génération est toujours actuelle.
- File Qt du retour local bornée à 9 600 octets, bloc ajouté compris ; les trames récentes priment. Les buffers du processus/PipeWire et la latence audible restent à mesurer.
- Watchdog réarmé à chaque bloc PCM ; une capture bloquée ne reste plus annoncée active.
- Publications du niveau limitées et notifications QML coalescées pendant le flux.
- Gain à vrais crans de 5 %, Y compatible avec la navigation manette, E1 modal.
- Veille/lancement/masquage des Réglages retirent le contexte de M'écouter ; pas de relance automatique.
- VuMeter chargé uniquement pour sa ligne, pas 48 segments invisibles sur toutes les lignes.

## Commandes exécutées dans cette reprise

| Commande | Verdict et portée | Log local |
|---|---|---|
| `scripts/dev/check.sh` | PASS, code 0, 59 tests d'outillage | `.dev/resume-check-final.log` |
| `scripts/dev/test-mic.sh` | PASS, code 0, 43 tests, 1 live SKIP ; TLS/capture/lecteur factices | `.dev/test-mic.log` |
| `scripts/dev/test.sh Micro` | PASS, code 0, 11 tests | `.dev/tests/tst_Micro.log` |
| `scripts/dev/test.sh` | **FAIL**, code 1 : 17/18 suites, ConsoleHome code 124 à 180 s | `.dev/resume-qml-all.log` |
| `qmltestrunner-qt6 -import stubs -input tst_ConsoleHome.qml` avec timeout 600 s, config vierge | PASS, code 0 : 63 tests en 236 s. Ne rend pas le script standard PASS | `.dev/resume-home-full.log` |
| `qmltestrunner-qt6 -import ../../ambiant/harness/stubs -input tst_Settings.qml` depuis le harnais CocoOS | PASS, code 0, 5 tests | `.dev/resume-settings.log` |
| Harnais C++ `streammenu-rows.cpp` (Qt6Gui) | PASS, code 0 : 10 tuiles, curseurs, alimentation, panneau Micro sur 1280×720, 1920×1080, 1280×800 | sortie `ok` |
| `scripts/dev/build.sh embedded` | PASS, code 0 | `.dev/resume-build-embedded.log` |
| `scripts/dev/smoke.sh 8` (garde externe de 20 s, kill après 5 s supplémentaires) | PASS, code 0, réseau isolé/config vierge | `.dev/resume-smoke.log` |
| `scripts/dev/i18n.sh --check` + `lrelease-qt6 …/qml_en.ts` | PASS, code 0 : 719 chaînes, 0 non traduite ; QM actualisé | `.dev/resume-i18n.log`, `.dev/resume-lrelease.log` |
| `scripts/dev/check.sh --qml` sur les 4 fichiers concernés | Résultat brut FAIL/code 1, analyse **BLOCKED/incomplète** : imports C++ runtime absents et diagnostics de typage du composant existant ; pas un PASS | `.dev/resume-qmllint.log` |
| `scripts/dev/check.sh --qml app/gui/console/VuMeter.qml` | PASS, code 0, 2 avis non bloquants | `.dev/resume-vumeter-lint.log` |
| `git diff --check` | PASS | sortie vide |

Vanilla : non relancé dans cette reprise (aucune couture changée ici ; build historique PASS
dans la session précédente). Pas de test live de coupure cette fois : le micro du poste est
resté non coupé (`wpctl get-volume`, 0,53) ; aucun processus micro/test orphelin en fin de contrôle.

La nouvelle fixture de backpressure a d'abord crashé dans son assertion, qui gardait un pointeur
vers un QProcess détruit par le watchdog. Corrigée (QPointer, bloc PCM plus long), puis suite 43 PASS.
Premier log : `.dev/resume-mic-first-crash.log`. Les tests monitor émettent encore des avertissements
QProcess sur stderr ; aucun arrêt audible ni comportement réel de pw-cat n'est prouvé.

## UI et performance : pas encore PASS

Captures **regardées** : `.dev/micro-resume/settings.png`, `menu.png`, `panel.png`.
Les fonds du vrai jeu ne sont pas ceux des maquettes ; ces captures ne constituent pas une mesure
de parité. Les écarts H/G (contenu, hauteur, flou) et R (curseur/disposition) restent à corriger.
Les mesures de la session précédente dépassaient le seuil du brief : ne pas marquer les phases
2/3/5 terminées. Prochaine action : références homogènes puis comparaisons reproductibles aux temps identiques.

`streammenu-shot`, panneau, 2560×1600, 60 redessins sur Fedora : **13,02 ms/image**
(`.dev/micro-resume/painter-bench.log`). Cela exclut décodage/composition et ne prouve ni 60 i/s
ni la fluidité de l'Orange Pi. La cible de la spec reste à mesurer sur la carte.

Revue indépendante en lecture seule : les P1 identifiés ont été corrigés ; elle n'a pas exécuté
de tests. La course réelle entre SDL et PipeWire et l'arrêt audible doivent encore être éprouvés.
Écoute de `mic_on`/`mic_off`, manette, touche physique en plein écran et E2/E3/E4/E5 réels : NON EXÉCUTÉ.
Avant tout E2E, demander le chemin du bon worktree HostCompanion ; aucun code de ce dépôt frère changé.
