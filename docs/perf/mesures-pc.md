# Mesures de l'interface sur PC — 29/12/2026

Base : `console-ui` `693ec48e`, avec le correctif du carrousel (`CoverFlow.qml`) pour les colonnes « après ». Qt 6.10.3, Mesa 25.3.6,
Core i5-1235U (cœurs P), Iris Xe, Fedora 43. **Rien n'a été mesuré sur Raspberry Pi** : ces chiffres comparent deux versions, ils ne prévoient pas un CM4.

Conditions : harnais (`ConsoleHomeDemo`), 1280x720, flèche droite tenue, fenêtre dans un écran virtuel, avant et après en alternance.
3 passages de 20 s au moins ; médiane [étendue]. La mesure la plus sûre est le nombre d'instructions : le temps dépend de la fréquence du processeur.

## Carrousel : avant et après

| Par image | 214 jeux, avant | 214 jeux, après | 10 jeux, avant | 10 jeux, après |
|---|---|---|---|---|
| Instructions (millions) | 35,3 [34,3-35,8] | **19,3** [19,1-19,4] | 16,8 [16,8-16,9] | 16,9 [16,8-17,0] |
| Calcul, fil principal (ms) | 13,0 [11,1-14,5] | **9,8** [9,4-10,7] | 9,8 [9,7-10,7] | 9,3 [9,2-10,1] |
| Calcul, tous les fils (ms) | 14,8 [13,2-16,5] | **11,9** [11,2-12,7] | 11,5 [11,4-12,4] | 11,1 [11,0-11,9] |
| Rendu seul, journal de Qt (ms) | 2,6 [2,2-3,0] | 3,4 [3,1-3,8] | 3,2 [3,2-3,6] | 3,0 [2,9-3,3] |
| Images par seconde | 50,0 [47,9-52,2] | **57,9** [57,4-58,0] | 58,4 | 58,6 |
| Images en 5 s (`COCOOS_FRAMES=1`) | 253 | 290 | | |

- Le gain est de 45 % des instructions avec 214 jeux ; avec 10 jeux, rien ne change.
- Le journal `qt.scenegraph.time.renderloop` ne voit pas ce gain : les calculs du carrousel se font avant, pendant l'avance des animations.
- Calcul QML du carrousel seul, hors écran : 2,3 → 0,34 ms par image (0,33 avec 10 jeux).
- Un passage « avant » n'a pas démarré ; il a été refait.

## Machine limitée (2 Go, 40 % d'un cœur), 214 jeux, 3 passages de 15 s

| Par image | Avant | Après |
|---|---|---|
| Instructions (millions) | 40,2 [39,7-43,8] | **24,3** [24,1-28,0] |
| Calcul, fil principal (ms) | 14,0 [12,7-15,2] | **11,0** [9,8-11,0] |
| Images par seconde | 22,9 [20,9-24,9] | **28,7** [25,0-30,1] |

## Apparence
Avant et après comparés image par image, mêmes horloges : 114 séquences sensibles (lancement, annulation, retour, sauts, bouclage, fiche), aucun écart
sauf une image à 1/255 sur 3 pixels. Écran entier (accueil, tour complet, fiche, lancement, retour, thème clair) : aucun écart.

## Le reste de l'interface (millions d'instructions par image, 214 jeux, après)

| État | Images/s | Instructions |
|---|---|---|
| Accueil, fiche ou options au repos depuis 10 s | 0 | 0 |
| Un cran toutes les 1,2 s | 58 | 8,9 |
| Fiche : ouverture et fermeture | 57 | 4,6 |
| Options ouvertes, dans les 10 s | 60 | 4,4 |
| Réglages, sans rien toucher / parcours | 60 / 55 | 3,4 / 7,4 |
| Écran de lancement, animation / attente | 59 / 60 | 4,0 / 0,7 |
| Menu en jeu, micro ouvert (banc isolé) | 30 | 10,2 (3,0 ms) |

- Mémoire de la vraie application, 214 jeux : 293 Mo (PSS), pic 475 Mo (RSS). Limitée à 2 Go : pic 429 Mo, aucun échange.
- QML précompilé : désactivé sous Linux (`app.pro`). L'activer n'accélère pas le défilement (19,7 → 18,7) ; au premier lancement seulement,
  8 160 → 4 397 millions d'instructions, pour 11 Mo de programme en plus.

## Pistes, classées par gain mesuré (aucune n'est codée)

1. **Fond rechargé à chaque cran, flèche tenue** (`Theme.backdropDebounce`, 90 ms pour un pas de 190 ms). À 230 ms : 19,3 → 12,3 par image.
   Effet visuel : le fond ne change plus pendant le défilement, et arrive 140 ms plus tard après un cran. Risque faible.
2. **Menu en jeu redessiné en entier 30 fois par seconde quand le micro est ouvert** (`streammenu.cpp`, `streampainter.cpp`). En gardant le fond du
   menu : 10,2 → 0,08 par image, 3,0 → 0,6 ms. Aucun pixel différent. Risque moyen : oublier de le refaire quand un réglage change.
3. **Accueil dessiné sous les Réglages, qui le cachent** (`ConsoleHome.qml`). Réglages immobiles : 60 → 0 image par seconde ; parcours : 7,4 → 5,5.
   Écart 1/255. Risque moyen : focus et notifications.
4. **Carrousel : tri et matrice** (`z: 10 - k`, `tilt` dans `CoverFlow.qml`). Fil principal : 8,7 → 6,2. Écart 7/255 sur 144 pixels.
   Risque faible pour le tri seul (8,7 → 7,1, écart 1/255), moyen pour la matrice.
5. **Accueil animé derrière le panneau d'options** (`HomeScreen.qml`). 4,4 → 2,3 par image, 8 passes de rendu → 1.
   Effet visuel : le reflet de la jaquette s'arrête derrière le panneau. Risque faible.

Retirer les reflets, les ombres ou les titres des jaquettes ne ferait gagner que 0,4 à 0,6 : inutile.

## À mesurer sur CM4
- Flou des jaquettes en défilement rapide : 4 passes hors écran, presque rien pour le processeur, coût inconnu pour la puce graphique.
- Menu en jeu pendant un flux : dessin, flou à l'ouverture et envoi de l'image plein écran.
- Surface remplie (environ 5 écrans par image, calculé), décodage des fonds en 1080p, mémoire de la puce graphique, premier lancement.
