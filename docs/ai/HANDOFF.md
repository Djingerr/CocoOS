# Passation — interface Micro, reprise et stabilisation

Updated: 2026-11-02
Project: CocoOS
Branch: feat/micro-ui
Base: 97dc9f914762cdace7af6d7171c96ebe39bdccde

## Objectif

Interface Micro : passthrough existant, coupure Fedora synchronisée, panneau, témoins et Réglages.
Plan validé par Coco. Base `feat/cocoos-ui` + fusion autorisée de `ai/coco-opencode`.
Un seul écrivain dans `coco-micro-ui` ; pas de push ni intégration dans une autre branche.

## Termine

Phases 1–6 codées avant cette reprise (`13f249a5`, `0767c9f9`, `15a438b8`, `bf8d444e`),
mais portes visuelles non passées. Aucun recommencement de ces écrans.
Reprise `687e1e00` : transitions M'écouter/coupure sérialisées, notifications périmées réconciliées,
snapshots pactl versionnés, fond du panneau protégé, watchdog réarmé, file Qt du retour bornée à 100 ms de PCM (hors buffers système).
Reprise `97dc9f91` : vrais pas de gain 5 %, Y/E1 modal, veille/lancement retirent le contexte Micro,
chargement paresseux du vu-mètre, nouveaux tests Micro et mise à jour TS/QM.

## Fichiers

`app/gui/console/backend/{miccontroller,micstreamer,micsystem,streammenu}.*`, tests micstreamer ;
`ConsoleHome.qml`, `ConsoleDialog.qml`, `SettingsList.qml`, TS/QM ; harnais Micro/ConsoleHome et
`streammenu-rows.cpp`. Aucune nouvelle couture upstream dans cette reprise.

## Decisions

Touche Lenovo KEY_MICMUTE gérée par KDE : synchro via état PipeWire, pas double interception.
Dernier état conservé ; envoi maître vrai par défaut ; E1 avant premier flux, une fois ; pied du
panneau masqué en jeu. Sortie par défaut (jack/USB/BT, sinon haut-parleurs), sans forçage caché.
Un mute système produit du PCM nul : E2 ne détecte pas la voix dans ce cas, limite explicitée.

## Tests

Cette reprise : Fedora 43 / Qt 6.10.3.

PASS : check (59), backend micro (43, 1 live SKIP), QML Micro (11), Settings (5),
hit-tests C++ sur 3 formats, build embedded, smoke 8 s, i18n (719 traduites), lint VuMeter.
`scripts/dev/test.sh` FAIL : 17/18 suites, ConsoleHome dépasse 180 s (code 124).
ConsoleHome complet en commande dédiée PASS 63/63 en 236 s ; timeout du script non modifié.
Lint global incomplet/BLOCKED (imports C++ runtime absents, diagnostics existants), pas PASS.
Captures menu/panneau/Réglages regardées ; parité non acquise. Dessin panneau 2560×1600 :
13,02 ms/image sur Fedora, pas une mesure du flux ni de l'Orange Pi.
Commandes, logs, premier crash d'une nouvelle fixture puis correction : `docs/design/micro/VALIDATION.md`.

## Problemes

Le format de passation a été corrigé après un premier contrôle mémoire en échec.
La suite QML standard dépasse sa limite ; ne pas assimiler la commande dédiée plus longue à son succès.

## Non resolu

Portes 2/3/5 : alignement aux références D/G/H, B/E/F, R1–R3 et lignes de temps à achever.
E1 pas encore en parité graphique complète. Sons présents mais écoute humaine en attente.
E2 système muet limité, avertissements QProcess/stderr dans tests monitor à investiguer.
Matériel/manette/touche physique sous capture clavier/casque/retour audible/PC/Orange Pi NON EXÉCUTÉS.
Réception locale WSS ≠ micro reçu par Windows ou le jeu. Aucun travail HostCompanion effectué.

## Prochaine action

Reprendre la porte 2, pas créer de nouveaux écrans : rendre références et harnais comparables,
corriger la géométrie/contenu/flou du panneau. Ne pas déclarer les phases 2–6 terminées.
Faire écouter les sons, puis organiser l'E2E après confirmation du bon worktree HostCompanion.
Roadmap `next_steps.md` ; brief et contrat visuel `docs/design/micro/`.

## Commits

`687e1e00` : sécurité backend ; `97dc9f91` : UI/tests ; `f926039e` : suivi et validation.

## Dependances croisees

HostCompanion : chemin du worktree actif à confirmer avant toute intervention. Contrat canonique
`docs/protocol.md` dans ce dépôt frère. Aucun contrat modifié ici, aucun E2E PC exécuté.
