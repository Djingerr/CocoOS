# Passation — UI Micro et aperçu sans hôte

Updated: 2026-11-02
Project: CocoOS
Branch: feat/micro-ui
Base: bf3e52be7f18838285d7fee0cfb5aa0fda43a694

## Objectif

Interface Micro : passthrough existant, coupure Fedora synchronisée, panneau, témoins et Réglages.
Dernière demande : voir les modifications depuis le raccourci du bureau, même sans PC fonctionnel.
Plan validé par Coco. Base `feat/cocoos-ui` + fusion autorisée de `ai/coco-opencode`.
Un seul écrivain dans `coco-micro-ui` ; pas de push ni intégration dans une autre branche.

## Termine

Phases 1–6 codées avant cette reprise (`13f249a5`, `0767c9f9`, `15a438b8`, `bf8d444e`),
mais portes visuelles non passées. Aucun recommencement de ces écrans.
Reprise `687e1e00` : transitions M'écouter/coupure sérialisées, notifications périmées réconciliées,
snapshots pactl versionnés, fond du panneau protégé, watchdog réarmé, file Qt du retour bornée à 100 ms de PCM (hors buffers système).
Reprise `97dc9f91` : vrais pas de gain 5 %, Y/E1 modal, veille/lancement retirent le contexte Micro,
chargement paresseux du vu-mètre, nouveaux tests Micro et mise à jour TS/QM.
`1db1d359`, `bf3e52be` : Micro visible sans hôte en simulation isolée ; 13 vues interactives du
vrai peintre (menu, panneau, alertes, témoins, E1) sans capture ni commande au contrôleur audio.
Découverte tardive d'hôte neutralisée pendant cette ouverture. Guide `docs/design/micro/README.md`.

## Fichiers

`app/gui/console/backend/{miccontroller,micstreamer,micsystem,streammenu}.*`, tests micstreamer ;
`ConsoleHome.qml`, `ConsoleDialog.qml`, `SettingsList.qml`, TS/QM ; harnais Micro/ConsoleHome et
`streammenu-rows.cpp`. Aucune nouvelle couture upstream dans cette reprise.
Dernier ajout : `MicUiPreview.qml`, InputStatus.renderMicPreview, StreamPainter.paintMicPreview,
ressources/Theme, harnais, TS/QM et raccourci préparé `docs/design/micro/CocoOS-preview.desktop`.

## Decisions

Touche Lenovo KEY_MICMUTE gérée par KDE : synchro via état PipeWire, pas double interception.
Dernier état conservé ; envoi maître vrai par défaut ; E1 avant premier flux, une fois ; pied du
panneau masqué en jeu. Sortie par défaut (jack/USB/BT, sinon haut-parleurs), sans forçage caché.
Un mute système produit du PCM nul : E2 ne détecte pas la voix dans ce cas, limite explicitée.

## Tests

Cette reprise : Fedora 43 / Qt 6.10.3.

Stabilisation précédente PASS : check (59), backend micro (43, 1 live SKIP), QML Micro (11), Settings (5),
hit-tests C++ sur 3 formats, build embedded, smoke 8 s, i18n (719 traduites), lint VuMeter.
`scripts/dev/test.sh` FAIL : 17/18 suites, ConsoleHome dépasse 180 s (code 124).
ConsoleHome complet en commande dédiée PASS 63/63 en 236 s ; timeout du script non modifié.
Lint global incomplet/BLOCKED (imports C++ runtime absents, diagnostics existants), pas PASS.
Captures menu/panneau/Réglages regardées ; parité non acquise. Dessin panneau 2560×1600 :
13,02 ms/image sur Fedora, pas une mesure du flux ni de l'Orange Pi.
Commandes, logs, premier crash d'une nouvelle fixture puis correction : `docs/design/micro/VALIDATION.md`.
Aperçu : check 59, Micro 13, ConsoleHome ciblé 5, 13 rendus C++, build embedded et smoke 8 s PASS.
Le vrai binaire a chargé le PNG (`Aperçu micro : rendu prêt (sans capture)`). i18n 748 et lint PASS.
Suite globale finale toujours FAIL 17/18 : timeout ConsoleHome 180 s ; attentes de navigation corrigées.
Captures panneau et Réglages regardées ; pas une nouvelle validation de parité ou de matériel.

## Problemes

Le format de passation a été corrigé après un premier contrôle mémoire en échec.
La suite QML standard dépasse sa limite ; ne pas assimiler la commande dédiée plus longue à son succès.
Raccourci bureau : édition refusée par l'outil, puis copie shell autorisée par Coco ; il vise ce worktree.
Original dans `.dev/CocoOS.desktop.before-micro-preview`. Double-clic NON EXÉCUTÉ, ancienne instance ouverte.

## Non resolu

Portes 2/3/5 : en-tête D, H, B/E/F, R1–R3 et lignes de temps à achever ; G mesuré conforme.
E1 pas encore en parité graphique complète. Sons présents mais écoute humaine en attente.
E2 système muet limité, avertissements QProcess/stderr dans tests monitor à investiguer.
Matériel/manette/touche physique sous capture clavier/casque/retour audible/PC/Orange Pi NON EXÉCUTÉS.
Réception locale WSS ≠ micro reçu par Windows ou le jeu. Aucun travail HostCompanion effectué.

## Prochaine action

Porte 2 : G1–G7 et grille D ≤ 4 (`tools/measure_panel.sh`, VALIDATION) ; en-tête D, H et lignes de temps
restent ouverts. Puis portes 3/5 (B/E/F, R1–R3). Ne pas déclarer les phases 2–6 terminées.
Pour voir l'UI maintenant : fermer l'ancienne instance, relancer le raccourci du bureau, puis
Réglages → Micro → Aperçu de l'interface micro. LB/RB : vues ; A : action/appui long ; Y : niveau.
Faire écouter les sons, puis organiser l'E2E après confirmation du bon worktree HostCompanion.
Roadmap `next_steps.md` ; brief et contrat visuel `docs/design/micro/`.

## Commits

`687e1e00` : sécurité backend ; `97dc9f91` : UI/tests ; `f926039e` : suivi et validation.
`1db1d359`, `bf3e52be` : aperçu local demandé par Coco. Aucun push ni intégration automatique.

## Dependances croisees

HostCompanion : chemin du worktree actif à confirmer avant toute intervention. Contrat canonique
`docs/protocol.md` dans ce dépôt frère. Aucun contrat modifié ici, aucun E2E PC exécuté.
