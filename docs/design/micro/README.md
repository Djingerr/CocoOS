# Voir les UI Micro sans PC

Le binaire **embedded de `feat/micro-ui`** contient les aperçus. Les autres worktrees et le
Moonlight Snap ne sont pas mis à jour automatiquement.

1. Ouvrir **Réglages → Micro** (rubrique visible même sans HostCompanion compatible).
2. En mode **Aperçu**, choisir la première ligne : **Aperçu de l'interface micro**.
3. Parcourir les 15 vues avec **LB/RB**, Page précédente/suivante au clavier, ou les boutons à l'écran.

- **A / Entrée** : basculer l'état simulé ; dans le Centre de contrôle, maintenir A ouvre le panneau.
- **X / Retour arrière / touche Menu** : ouvrir directement le panneau.
- **↑ ↓** : ligne du panneau ; **← →** : gain, par pas de 5 %.
- **Y / Start** : changer le niveau simulé (silence, faible, bon, fort, trop fort).
- **B / Échap** : revenir au Centre de contrôle, puis aux Réglages.

Vues : Centre de contrôle, panneau, coupure/réactivation, voix détectée, casque branché/débranché,
PC indisponible/rétabli, pastille, rappel, panneau sans casque et message du premier usage.
Les images sont dessinées par le même `StreamPainter` que pendant un flux ; ce ne sont pas des
captures HTML. L'aperçu montre des états fixes, pas une validation de toutes les animations.

## Aucune capture cachée

Sans hôte compatible, les réglages affichent **Aperçu uniquement — aucun son envoyé** et le
vu-mètre **simulé**. Volume, source et interrupteurs de cet aperçu ne modifient pas les
préférences du vrai micro. « M'écouter » y est visuel uniquement. Une découverte tardive d'hôte
ne change pas ce mode pendant l'ouverture des Réglages.

Le bouton d'aperçu graphique reste aussi accessible avec un hôte compatible ; cet écran est
toujours isolé du backend audio. Les vrais réglages reprennent leur rôle hors simulation.

## Raccourci du bureau de Marco

`~/Desktop/CocoOS.desktop` lance ce worktree depuis le 2026-11-02 : copie de
`CocoOS-preview.desktop` (spécifique aux chemins de ce poste), autorisée par Coco et validée par
`desktop-file-validate`. Une instance déjà ouverte reste l'ancien binaire : la fermer avant de relancer.
Pour revenir à l'ancien clone :

```bash
cp -p "/home/marco/Documents/Projets/CONSOLE DIY-worktrees/coco-micro-ui/.dev/CocoOS.desktop.before-micro-preview" "$HOME/Desktop/CocoOS.desktop"
```

Sauvegarde de l'ancien raccourci : `.dev/CocoOS.desktop.before-micro-preview` dans ce worktree.
Aucune installation système, aucun changement de branche du clone principal, aucun push.

## Validation développeur

`COCOOS_MIC_PREVIEW=1` ouvre directement l'aperçu dans le vrai binaire ; la fumée isolée a
produit le marqueur **Aperçu micro : rendu prêt (sans capture)**. Ne pas confondre ces pixels
et données fictives avec un micro opérationnel sur le PC.
Preuves et portes encore ouvertes : `VALIDATION.md` ; design canonique : `SPEC.md`.
`COCOOS_SHOT="ms:fichier.png,…"` capture l'accueil du vrai binaire à ces instants (diagnostic).
