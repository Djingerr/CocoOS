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

## Suite : trois allègements qui ne se voient pas

Mêmes conditions, 214 jeux, avant et après en alternance, 3 passages ; médiane [étendue]. « Avant » contient déjà le correctif du carrousel.

| | Avant | Après |
|---|---|---|
| Menu en jeu, micro ouvert, 720p : dessin d'une image | 2,7 ms, 10,2 M | **0,7 ms, 0,5 M** |
| Le même en 1080p | 5,6 ms, 15,8 M | **2,1 ms, 1,4 M** |
| Réglages, sans rien toucher : images par seconde | 60 | **0** |
| Réglages, parcours : instructions par image | 7,5 M [7,5-7,7] | **5,6 M** [5,6-5,6] |
| Carrousel, flèche tenue : instructions par image | 21,0 M [19,9-21,2] | **18,9 M** [18,5-19,0] |
| Carrousel, flèche tenue : fil principal | 9,7 ms [9,6-10,1] | **8,4 ms** [8,2-8,4] |

- **Menu en jeu** (`streammenu.cpp`) : seules les barres du micro bougent, le reste de l'image est recopié. Il est refait dès qu'un réglage ou une
  animation le demande, et chaque seconde (l'heure, la latence ; compté dans la mesure). Aucun pixel différent, vérifié par les tests en 4 tailles.
  Une image de l'écran reste en mémoire tant que le menu est ouvert (3,7 Mo en 720p, 8,3 Mo en 1080p).
- **Réglages** (`ConsoleHome.qml`, `HomeScreen.qml`) : l'accueil, entièrement caché dessous, n'est plus dessiné ni animé.
- **Carrousel** (`CoverFlow.qml`) : l'ordre des jaquettes n'est refait qu'à chaque cran. 10 séquences comparées image par image : 6 images
  sur 5 214 à 1/255, les autres identiques.

## Comparatif : avant (`693ec48e`) et version finale

Même série, en alternance, 3 passages, médiane ; portable **sur batterie** (les tableaux plus haut : sur secteur). M : millions d'instructions par image.

| État | Avant : images/s, M, fil principal | Final : images/s, M, fil principal |
|---|---|---|
| 214 jeux, flèche tenue | 49, 34,4, 22,9 ms | **57, 18,8, 8,3 ms** |
| 214 jeux, un cran toutes les 1,2 s | 54, 17,2, 14,0 ms | **59, 8,0, 5,0 ms** |
| 214 jeux, fiche ouverte et refermée | 55, 11,8, 10,7 ms | **56, 4,7, 3,6 ms** |
| 10 jeux, flèche tenue | 57, 17,0, 8,7 ms | 58, 15,8, 7,7 ms |
| Réglages, sans rien toucher | 60, 3,4, 2,4 ms | **0** |
| Réglages, parcours | 53, 7,6, 6,5 ms | 53, **5,6**, 5,1 ms |
| Panneau d'options, ouvert et refermé | 60, 4,7, 3,4 ms | 60, 4,7, 3,3 ms |

- **Machine bridée** (2 Go, 40 % d'un cœur), flèche tenue : 12 à 13 images/s avant, 14 à 16 après, très variable (11 à 19). Sur batterie, le
  gain se voit peu : ce qui reste est surtout le fond rechargé à chaque cran. C'est l'objet du changement suivant.
- **Graphismes allégés** : pas de gain pour le processeur (57,8 images/s, 19,9 M flèche tenue). Ils visent la puce graphique, pas mesurable ici.

## Fond d'écran : il attend la fin du défilement

`Theme.backdropDebounce` passe de 90 à 230 ms, plus que le pas de la flèche tenue (190 ms) : le fond n'est plus relu ni flouté à chaque cran.
Ce qu'on voit : flèche tenue, il ne change plus ; après un cran, il arrive 140 ms plus tard. Choix de Coco, le 29/12.

214 jeux, flèche tenue, médiane de 3 passages [étendue] :

| | Avant | Après |
|---|---|---|
| Machine bridée : images par seconde | 16,4 [11,1-19,2] | **20,3** [18,4-23,1] |
| Machine bridée : instructions par image | 34,9 M [28,3-43,9] | **15,9 M** [15,8-16,9] |

## Jaquettes gardées à la bonne taille

`backend/coverprovider.h` (`image://jaquette/`) : la jaquette réduite est gardée dans le cache (`jaquettes/`, 64 Mo au plus, environ 90 Ko
chacune) ; elle était relue et réduite depuis l'original à chaque passage. JPEG à 95 %, PNG si l'image est transparente. Même taille affichée.

214 places, 128 vraies jaquettes (JPEG et PNG, 600 à 810 px de large), flèche tenue, sur batterie :

| | Avant | Après |
|---|---|---|
| Lire une jaquette | 33 à 113 M, 7 à 120 ms | **4,4 M, 1,1 ms** (image d'essai) |
| Instructions par image | 15,4 M | **9,9 M** (cache vide : 16,3 M, une seule fois) |
| Machine bridée : instructions par image | 39,7 M [36,7-41,8] | **14,8 M** [13,9-17,4] |
| Machine bridée : images par seconde | 12,1 [10,8-12,8] | **17,4** [15,7-19,2] |

Les tableaux plus haut utilisaient des images en paysage, moins chères à lire : ils sous-estimaient ce coût.

## Mouvement du carrousel posé en une fois

Dans `CoverFlow.qml`, une fonction (`lay`) pose chaque jaquette à chaque image, à la place d'une quarantaine de liaisons qui se
réveillaient l'une l'autre. Une nouvelle valeur liée au mouvement se met dans `lay`, pas dans une liaison.

Mêmes 214 places, flèche tenue, sur secteur (les deux changements s'ajoutent) :

| | Avant | Jaquettes gardées | Et mouvement en une fois |
|---|---|---|---|
| Fil principal, instructions par image | 8,0 M | 7,9 M | **6,0 M** |
| Machine bridée : instructions par image | 20,4 M | 10,6 M | **8,4 M** |
| Machine bridée : images par seconde | 31,7 [29,5-39,7] | 41,0 [37,1-45,2] | **49,9** [44,9-52,0] |

La machine bridée va plus vite sur secteur que sur batterie : ne comparer que les colonnes d'un même tableau.
Rendu comparé image par image à la version d'avant, sur 236 séquences (113 784 images) : écart d'une nuance sur 255 au plus, dans les
titres, sauf une image (5 nuances sur 11 points), non retrouvée en rejouant.

## Démarrage : seules les jaquettes utiles se chargent

Un `Repeater` compte ses éléments un à un : pendant le remplissage, chaque jeu ajouté se croyait près du centre et chargeait son image.
Une jaquette toute neuve attend maintenant que la liste soit posée (`born`, `turn` dans `CoverFlow.qml`).

214 places : 46 à 91 jaquettes lues → **11**. Du lancement à deux secondes après la première image : environ 8,8 → 6,8 milliards
d'instructions (médiane de 4, copies déjà en cache ; mesuré sur une première écriture du même principe).
Effet visible : au premier affichage, la jaquette du bord apparaît en fondu comme les autres, au lieu d'être là d'un coup.

## Démarrage : rien ne se fabrique pour un écran fermé

L'accueil construisait à l'avance des écrans qu'on n'ouvre presque jamais. Vraie application, 77 jeux, cache rempli, PC joignable,
instructions du lancement à l'accueil affiché (chaque ligne s'ajoute à la précédente) :

| Changement | Instructions |
|---|---|
| Avant | 7 259 M |
| Sons sans moteur vidéo : `QT_MEDIA_BACKEND=none`, ni FFmpeg ni carte graphique ouverts pour des sons courts (`main.cpp`, Linux) | 6 665 M |
| Première configuration cachée : ni lignes (`built` dans `SettingsList.qml`), ni 18 jaquettes relues en grand | 5 299 M |
| Jeux ajoutés à l'étagère en une fois (`Library.sync`), au lieu de tout replacer à chaque ajout | 5 017 M |
| Pastille « favori », ombres et glyphes rares créés à la demande | 4 903 M |
| Légendes de boutons fabriquées à leur premier affichage (`built` dans `ControllerLegend.qml`) | **4 770 M** |

| Avant et après, d'affilée | Avant | Après |
|---|---|---|
| Instructions jusqu'à l'accueil (3 passages) | 7 231 M | **4 748 M** |
| Mémoire à 5 s | 276 Mo | **218 Mo** |
| Machine bridée (40 % d'un cœur, 2 Go), du lancement à l'accueil | 7,9 et 9,1 s | **6,7 et 6,7 s** |

L'animation de démarrage, de durée fixe, occupe environ 2,4 s de ce temps. Défilement : inchangé.
Sons enregistrés avant et après sur une sortie fictive : identiques. 28 écrans capturés avant et après : une nuance sur 255 au plus, hors
horloge et animations en cours.

Pour garder ce gain : une liste, une image ou une légende d'un écran caché attend `visible`. Exception : une légende sur laquelle une
liste se mesure garde `built: true`. Mesurer avec un cache par binaire : deux versions qui partagent le même se recompilent l'une l'autre.

Essayé, puis annulé faute de gain : retirer le sélecteur de fichiers de Qt (0,7 %, dans le bruit) ; dans `lay`, ne pas réécrire les
valeurs inchangées (2,3 % du fil principal en défilant, pour onze lignes de plus).

## Dessin : le fond d'écran gardé dans une image

Pour peser le travail de la puce graphique sans Raspberry Pi, l'interface est dessinée par le processeur (`LIBGL_ALWAYS_SOFTWARE=1`,
`GALLIUM_DRIVER=llvmpipe`) et ses instructions sont comptées. C'est un ordre de grandeur, pas une mesure de console : une image
**vide** y coûte déjà 106 M. Fenêtre de 1280 × 720, 77 jeux, millions d'instructions par image :

| Écran | Avant | Après |
|---|---|---|
| Accueil au repos | 370 | **231** |
| Flèche tenue | 517 | **≈ 360** (PC chargé pendant la mesure, un seul passage régulier) |
| Panneau d'options ouvert | 541 | **391** |
| Fiche d'un jeu | 367 | **228** |

- Le fond (deux effets plein écran et deux dégradés) était refait à chaque image pour une dérive d'environ un pixel par seconde. Il est
  gardé dans une image à la taille de l'écran (`BackdropLayer.qml` ; une par calque depuis « Défilement » ci-dessous),
  refaite quand il change : la dérive avance par pas (`driftSteps`), et s'arrête flèche tenue. Coût : 8 Mo de mémoire graphique en 1080p.
- Cette image est opaque : les fonds unis cachés dessous ne sont plus peints (3 à 5 %).
- Les bords vides des ombres de jaquettes ne sont plus chargés ni peints (3 à 4 %).

Processeur, avec la vraie puce graphique : inchangé. Sept écrans capturés avant et après : une nuance sur 255 au plus, hors horloge et
animations ; panneau d'options ouvert, jusqu'à 16 nuances sur une centaine de pixels de la photo assombrie.

## Défilement à 60 images/s en économie d'énergie

Les mesures précédentes cachaient deux choses : une petite fenêtre (1280 × 720), et des instructions comptées au lieu du temps. Ici : vraie
application, vraie bibliothèque (77 jeux), écran virtuel de 2560 × 1600, profil « économie d'énergie » (processeur à 1 GHz environ, puce
graphique vers 200 MHz), flèche droite pendant 4 s.

| | Avant | Après |
|---|---|---|
| Un cran toutes les 400 ms : images/s | 54,1 à 56,6 | **58,3 à 59,1** |
| … images sautées en 4 s (trois passages) | 6, 10, 10 | **3, 1, 1** |
| Un cran toutes les 190 ms : images sautées en 4 s (un passage) | 7 | **1** |
| Puce graphique par image (interface seule) | 7,8 ms | **5,8 ms** |

- **Fiche du jeu fermée** (`ConsoleHome.qml`) : elle refabriquait ses listes à chaque cran, sans être visible.
- **Parcours de la fenêtre** : dès qu'un élément change de visibilité ou d'ordre (`z`), Qt reparcourt tous les éléments de la fenêtre
  (6 400 ; 2 ms à 1 GHz). Le carrousel le provoquait deux ou trois fois par cran : maintenant une, tout à la même image. Le fond, deux fois
  par cran : maintenant une. Règle : dans ce qui bouge, cacher par `opacity: 0` (rien n'est dessiné), pas par `visible`.
- **Jaquettes** : une jaquette fabriquée ressert, vidée de son image quand elle s'éloigne. Les cachées ne sont plus placées à chaque image.
- **Titres des jaquettes** : leur largeur suivait la jaquette, donc le texte était remis en page à chaque image. Ils prennent la largeur
  de leur place d'arrivée.
- **Fond d'écran** : chaque calque a son image (8 Mo de plus en 1080p) ; un fondu mélange deux images prêtes au lieu de tout refaire.

Dix écrans capturés avant et après (dont défilement et retour) : une nuance sur 255 au plus, hors flèche animée. Pas mesuré : le profil
« équilibré » et une vraie séance sur un écran de bureau. Le reste des images sautées vient du calcul au moment du cran (`lay`, ci-dessous).

## Sur batterie : un pas d'animation par image de l'écran

Images sautées déjà rares, et pourtant un léger à-coup se voyait. Compter les images ne suffisait pas : il fallait compter **de combien
avance le carrousel à chaque image**. La boucle de rendu « basic », exigée par Moonlight, fait avancer les animations par un minuteur de
16 ms ; l'écran affiche toutes les 16,67 ms. Deux ou trois fois par seconde, deux pas tombaient dans la même image, sur toute machine.

| 12 s de défilement, 2560 × 1600, économie d'énergie, sur batterie | Avant | Après |
|---|---|---|
| Images à double pas ou sans pas, sous KWin (accueil de démonstration, sur 720) | 43 | **0** |
| Images à double pas, vraie application (4 s) | 11 | **0** |
| Éléments parcourus par Qt à chaque cran (accueil de démonstration) | 6 017 | **2 113** |
| Calcul d'une image (moyenne, vraie application) | 4,2 ms | **3,8 ms** |
| Arrêt du fil qui dessine pour le Wi-Fi, toutes les 10 s | 16 à 32 ms | **aucun** |
| … et toutes les 5 s | 7 à 12 ms | **aucun** |

- **`FrameDriver`** (`backend/framedriver.h`) : un pas par image, d'une durée d'écran entière. Sans image (fenêtre cachée, flux), un
  minuteur de secours continue : les `Timer` QML en dépendent.
- **`Seat`** (`Seat.qml`) : options, recherche, clavier, première configuration et aperçu du micro sortent de la fenêtre une fois fermés.
  Ils restent fabriqués. Tout nouvel écran lourd doit avoir sa place (`present`, puis `Seat { guest: … }`). Dans les tests, suivre `guest`.
- **Une matrice par jaquette** (`tilt` dans `CoverFlow.qml`) : la jaquette garde la taille de la place centrale ; ombres, reflet et image
  ne sont plus recalculés en défilant. `lay` : 1,58 → 1,25 million de cycles par image.
- **Relevés du système** hors du fil qui dessine (`SystemStatus::refresh`, `WifiSetup::pollState`) ; `wpctl` lancé par `vfork`.

### Une image en réserve tant qu'on appuie

Les images sautées variaient du simple au trentuple d'un passage à l'autre, avec le même programme. Sous Wayland, il arrive que Qt prépare
une image d'avance (le fil attend alors environ 10 ms à l'envoi) : une image lente ne se voit plus. Il y entrait et en sortait au hasard.
`FrameDriver` le décide : réserve prise dès la première image d'un appui, rendue 0,6 s après le dernier.

Vraie application sous KWin virtuel (celui de Plasma), économie d'énergie, sur secteur, un cran toutes les 400 ms, versions alternées,
nombre d'images répétées à l'écran en 12 s (heure d'affichage donnée par KWin, `affiche.py`) :

| | Passage 1 | 2 | 3 |
|---|---|---|---|
| Publiée (`6159be62`) | 8 | 7 | 8 |
| Pas par image, sans réserve voulue | 52 | 49 | 17 |
| Pas par image, réserve voulue (même série) | 5 | 3 | 6 |
| Pas par image, réserve voulue (série avec la version publiée) | **0** | **1** | **0** |

- Flèche tenue et appuis rapides (190 ms) : 0 à 9 images répétées en 6 à 8 s, avec ou sans réserve voulue. Mode performance : aucune.
- Appui isolé → première image qui bouge : 17 ms, avec ou sans. Le mouvement est lancé sans attendre ; les appuis suivants, à moins de
  0,6 s, s'affichent une image plus tard (environ 27 ms).
- Seulement sous Wayland. Pas sous X11, Windows ni sans bureau (eglfs) : rien n'y a été mesuré.
- Essayé puis annulé : fabriquer d'avance les effets du flou de la flèche tenue. Sur les vraies jaquettes, 36 → 26 ms, mais elles
  s'adoucissaient un dixième de seconde ; sur un carré vide, rien ne se voit et rien n'est gagné (32 → 30 ms). Reste une image répétée au
  début d'une flèche tenue : l'allocation de la couche floutée.

Quinze écrans comparés à la version précédente, dont recherche, clavier et options rouvertes : invisible à l'œil (contour des titres).

## Pistes restantes, classées par gain mesuré (aucune n'est codée)

1. **Accueil animé derrière le panneau d'options** (`HomeScreen.qml`). Processeur : 4,4 → 2,3 par image ; dessin : 398 → 246. Effet visuel :
   le reflet de la jaquette, le point du PC et la flèche « Plus d'infos » s'arrêtent derrière le panneau. Sans les arrêter, garder
   l'accueil dans une image est perdant (450) : la flèche oblige à la refaire à chaque fois. Risque faible.
2. **Clavier et panneau d'options fabriqués après l'accueil.** Environ 3 % du démarrage chacun, estimé d'après le profil. Les fabriquer
   à l'ouverture donnerait un à-coup la première fois.

Retirer les reflets, les ombres ou les titres des jaquettes ne ferait gagner que 0,4 à 0,6 : inutile.

## À mesurer sur CM4
- Flou des jaquettes en défilement rapide : 4 passes hors écran, presque rien pour le processeur, coût inconnu pour la puce graphique.
- Menu en jeu pendant un flux : dessin, flou à l'ouverture et envoi de l'image plein écran.
- Surface remplie (environ 5 écrans par image, calculé), décodage des fonds en 1080p, mémoire de la puce graphique, premier lancement.
