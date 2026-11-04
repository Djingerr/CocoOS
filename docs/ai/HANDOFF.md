# Passation — UI Micro : parité, audit, touche micro du système

Updated: 2026-11-03
Project: CocoOS
Branch: feat/micro-ui
Base: 0c3e99c4e87f3ba724448fa36635aa86a422d8dc

## Objectif

Interface Micro (brief `docs/design/micro/CLAUDE_BRIEF.md`) sur le passthrough existant, coupure Fedora
synchronisée. Coco juge l'UI depuis `~/Desktop/CocoOS.desktop`, même sans PC compatible.
Consigne de Coco : finir sans redemander de confirmation. Un seul écrivain ; pas de push ni intégration.

## Termine

Phases 1–6 codées (`13f249a5` → `97dc9f91`) ; aperçu sans hôte (`1db1d359`, `bf3e52be`), 15 vues.
Raccourci bureau repointé vers ce worktree (`57e9e301`, accord de Coco, original `.dev/CocoOS.desktop.before-micro-preview`).
Parité (`3d50d51e`, `90aad98d`) : verre/ombre du panneau cuits dans `paintMicBehind`, ombres/filets
de l'île, pastille et pilule, carte centrée E1 (`DialogCard`, `ConsoleDialog.centered`), volume en
ligne et `Theme.listMicro` pour Réglages › Micro. Limite de `tst_ConsoleHome` : 420 s dans `test.sh`.
Audit (`583d6920`, `98fc432b`) : X/Y de l'aperçu, anneau et légende de R, ombre recadrée, rebond
d'île remplacée, Source en vrai choix, E4/E5 à l'accueil, aperçu net et sonore.
Touche micro du clavier (`ac54b501`, `0c3e99c4`) : île et icône à l'accueil sans PC compatible, et
sur l'écran sans jeux (`HomeScreen.notificationsAllowed`). Outils : `COCOOS_SHOT`, `tools/watch_mute.sh`,
`tools/measure_panel.sh`, `tools/measure_islands.py`.
Demande de Coco hors Micro (2026-11-04) : « ≡ Rechercher » dans l'aide de l'accueil (cliquable) et
engrenage visible dans la barre haute (ouvre les Réglages plein écran) ; ajouts absents des maquettes.
Titres de jeu coupés en défilant/changeant de catégorie : axe figé dans `SwapBox`, corrigé, `tst_SwapBox`.
Flou des textes en transition retiré (`homeTitleBlur`, `swapBlur` à 0), demande de Coco.
Jambages/accents des titres coupés : découpe élargie (`SwapBox.bleed`, `Theme.homeTitleBleed`).
Île de la barre haute dessinée sous les catégories : `StatusBar` en `z: 1`.
Horloge déplacée à gauche, après le logo (demande de Coco), effacée sur la fiche d'un jeu.
À faire plus tard (après HostCompanion) : fermeture après inactivité, reprise, rappel de sauvegarde, mises à jour
optionnelles, batterie faible, test de connexion, économie 4G, clavier en jeu, mélangeur de volume (appui long
sur la tuile Volume), suggestion du jour, jeux non installés ; bouton d'alimentation à vérifier en jeu.
Détail : `next_steps.md` « Plus tard ».

## Fichiers

Backend `streampainter.*`, `streammenu.cpp`, `inputstatus.*` ; QML `ConsoleHome`, `HomeScreen`,
`ConsoleDialog`, `DialogCard` (neuf), `MicUiPreview`, `SettingsList`, `settings/SettingsScreen`, `Theme`,
`console.qrc`, TS/QM ; harnais `tst_Micro`, `tst_ConsoleHome`, `ConsoleHomeDemo` (action `mute`),
`MicIntroDemo`, `MicSettingsDemo`, `streammenu-*.cpp` ; `scripts/dev/test.sh`. Aucune couture upstream.

## Decisions

KEY_MICMUTE géré par KDE (`mic_mute`, source par défaut) : CocoOS suit PipeWire, sans interception.
`Ctrl+Alt+M` de Coco lance son script de retour audio, pas la coupure. Dernier état de coupure restauré.
Priorité du brief : maquettes PNG > reste de la SPEC ; vert du vu-mètre `Theme.ok` ; « Sur la console »
gardé pour Capture (SPEC dit « Sur le PC », à confirmer par Coco). Sous-titre de l'île sans nom de PC
si aucun PC ne reçoit le micro.

## Tests

Fedora 43 / Qt 6.10.3, dernière passe à `0c3e99c4` : check PASS, build embedded PASS, QML 18/18 PASS
(ConsoleHome 64 en 196 s), smoke PASS, i18n 754/0 PASS. `test-mic.sh` 43 PASS + 1 SKIP ; le test live
`MIC_LIVE=1` exécuté seul : PASS (micro rétabli). Mesures (seuil 4) : G 3,06–4,00, D 3,46–3,48,
B/E 3,37–4,48, R 3,95–4,16 ; pastille 7,99 et rappel 13,13 au-dessus. Détails : `docs/design/micro/VALIDATION.md`.
Vrai binaire sous mutter (`COCOOS_SHOT`) : île et icône à la coupure `wpctl`, écran sans jeux.
Essai de Coco (`watch_mute.sh`) : sa touche coupe la source par défaut, CocoOS ouvert.

## Problemes

Commit `583d6920` parti avec un test et trois traductions en échec (corrigé par `98fc432b`) :
toujours conditionner le commit aux codes de retour. Sous-agent reviewer en échec (limite d'usage) :
aucune revue indépendante de ces commits. `rm` bloqué par la politique : `/tmp/opencode/real.0Pli`
contient une copie de la config Moonlight de Coco (clés d'appairage), à supprimer par Coco.

## Non resolu

Île avec bibliothèque chargée et vrai PC : NON EXÉCUTÉ (retour de Coco attendu). À l'accueil, l'île
de la barre recouvre une partie des onglets (désormais par-dessus, largeur inchangée). Bouton micro de la console à désigner (rien hors KDE). Lignes de temps,
H03–H09, pastille/rappel/E voix au-dessus du seuil. Écoute des sons, manette, flux, Orange Pi, vanilla :
NON EXÉCUTÉS. `/v1/mic` introuvable côté HostCompanion ; E2 impossible si le système coupe le PCM.

## Prochaine action

Recueillir l'essai de Coco (touche micro, accueil avec jeux). Puis : largeur de l'île de l'accueil,
bouton micro physique, revue indépendante du diff `3e2995aa..HEAD`, écoute des sons, E2E HostCompanion
après confirmation du worktree. Aperçu : Réglages → Micro → Aperçu de l'interface micro.

## Commits

`57e9e301` → `0c3e99c4` (11 commits depuis `3e2995aa`), voir `git log 3e2995aa..`. Aucun push.

## Dependances croisees

HostCompanion : chemin du worktree actif à confirmer ; contrat `docs/protocol.md` du dépôt frère.
Aucun contrat modifié ici, aucun E2E PC exécuté.
