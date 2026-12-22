# Suggestions de design — 21/12/2026

Relevées pendant la chasse aux bugs graphiques du 21/12 : captures et vidéos du harnais, en
1920x1080. Ce ne sont pas des bugs, ce sont des choix de goût. **Coco choisit les numéros à
appliquer.** ★ = recommandée.

État au 22/12 : Coco a retenu toutes les suggestions. Elles sont faites, essayées par Coco et fusionnées dans `console-ui`
(détail en fin de fichier), sauf la 20, déjà faite le 21/12, et la 22, qui n'était pas un défaut.

## Accueil

1. ★ La bulle d'échec de téléchargement dit « Réessayez avec A », même quand un autre jeu est
   sélectionné ; A lancerait alors ce jeu. Ne l'écrire que si le bon jeu est sélectionné.
2. Une jaquette absente donne un aplat vert olive qui affiche le nom deux fois. Le remplacer par
   un squelette animé, comme le prévoit le design system.
3. ★ La description de la fiche est coupée à 3 lignes sans le dire. Ajouter un fondu en bas
   pour signaler la suite.
4. ★ « Aucun jeu sur ce PC » ne propose que « Options ». Ajouter un bouton « Rechercher à
   nouveau ».
5. ★ La barre de téléchargement se décale quand le pourcentage change de longueur. Mettre le
   texte sous la barre.
6. L'entrée « Desktop » affiche « Plus d'infos » et « Parcourir », alors qu'elle n'a pas de
   fiche et qu'elle est seule.
7. ★ En clair, le voile de « Qui joue ? » est trop transparent : on devine les titres des jeux
   sous les prénoms.

## Options et Réglages

8. Le focus de la page Micro est un anneau ; les autres pages utilisent un fond plein.
9. ★ Les légendes du bas suivent deux ordres différents. Un seul ordre partout, B en dernier,
   à droite.
10. ★ Les boîtes de dialogue sont collées au bord et sans arrondi, alors que la feuille
    d'options flotte avec une marge.
11. ★ Un chevron « › » apparaît sur les valeurs qui défilent sur place (thème, veille,
    résolution), alors qu'il promet un sous-écran. L'enlever, ou mettre un sélecteur à
    segments pour 2 ou 3 valeurs.
12. ★ « A : options » est écrit sous chaque profil, et les profils n'affichent pas leur photo.
13. Le changement de thème coupe l'image d'un coup. Ajouter un fondu de 200 ms.
14. Les réglages avancés se déplient d'abord en carte vide, puis les lignes arrivent.
15. ★ Au changement de rubrique, l'ancienne page disparaît d'un coup. Ajouter un court fondu de
    sortie.
16. Des rubriques différentes ont la même couleur de tuile : Accessibilité et Écran sont en
    bleu, Profils et Veille en violet.
17. Sur le clavier, « @ » est plus gros que les autres touches, et « . » est placé trop bas.
18. ★ Les lignes d'information (Nom, Version, Batterie) prennent le focus pour rien.

## Démarrage et configuration

19. L'écran de veille reste sombre en thème clair. C'est défendable pour un écran de veille.
20. ★ ~~Le titre de l'étape du code est plus bas que celui des autres étapes de la première
    configuration.~~ Fait.
21. Au démarrage, le O monte au-dessus du mot avant de redescendre en jaquette. Viser
    directement la jaquette éviterait ce détour.
22. En anglais, la ligne sous le choix de langue perd la région (« QWERTY keyboard · 24-hour
    clock »). À vérifier.

## Lancement

23. ★ Au lancement, quand la jaquette et le fond sont la même image, supprimer le fondu ou le
    raccourcir.

## Suite donnée (22/12, branche `design/suggestions`)

Un commit par suggestion, avec captures avant / après du harnais en 1920x1080. Build embedded PASS,
`scripts/dev/test.sh` 49/49 PASS, `i18n.sh --check` PASS sur la branche réunie.

| N° | Ce qui a changé | Commit |
|---|---|---|
| 1 | « Réessayez avec A » seulement sur le jeu en échec ; sinon la bulle nomme le jeu, et suit la sélection | `1807d1ae` |
| 2 | Jaquette absente ou en échec : carte de verre immobile, sans nom en double ; balayage pendant le chargement seulement | `65179215` |
| 3 | Description tronquée : sa 3ᵉ ligne s'efface vers le bas | `0f24987a` |
| 4 | « Aucun jeu sur ce PC » : A « Rechercher à nouveau » (`CompanionClient.refreshLibrary`) | `bef52116` |
| 5 | État sous la barre, chiffres de même largeur, barre de largeur fixe ; texte aligné à gauche (à juger) | `aaa63f4c` |
| 6 | « Parcourir » masqué pour une liste d'un élément, « Plus d'infos » pour une entrée sans fiche | `7e8d0031` |
| 7 | Voile de « Qui joue ? » en clair : 92 → 97 % (`whoVeil`) ; le sombre ne change pas | `5647d360` |
| 8 | Page Micro : focus en fond plein ; anneau retiré | `07c7ef5c` |
| 9 | Légendes triées par `ControllerLegend` : directions et gâchettes, A, X, Y, LT, ≡, B en dernier | `8c87b4ba` |
| 10 | Déjà fait le 21/12 (`80b9192e`) ; la carte centrée prend `radiusSheet` | `344bef8d` |
| 11 | Chevron seulement vers un sous-écran ; segments Sombre / Clair et Français / English | `81852350` |
| 12 | Photo du profil (`ProfileAvatar`) ; « A : options » retiré | `887894eb` |
| 13 | Changement de thème en fondu de 200 ms (copie de l'écran prise avant, libérée après) | `ef41563b` |
| 14 | Réglages avancés : les lignes partent avec la carte (délai 0, 30 ms par ligne) | `df925f41` |
| 15 | Rubriques : l'ancienne page s'efface en 140 ms (une image d'attente, ~16 ms) | `a640a681` |
| 16 | Une couleur par rubrique ; le PC ne suit plus l'accent | `86408531` |
| 17 | « @ » à 20 px, « @ » et « . » sur la ligne de base des autres touches | `9ee50cad` |
| 18 | Lignes d'information sautées par la manette, le clavier et la souris ; la page défile quand même | `81c4922c`, `d2180921` |
| 19 | Veille en clair : gris doux #CDCDD3, encre sombre, voiles tirés vers ce gris | `3ccb743b` |
| 21 | Le O va droit à la jaquette en 800 ms ; l'accueil arrive 800 ms plus tôt | `81f3a4e4` |
| 22 | Pas un défaut : sans réglage de région, la langue décide de tout ; « France » serait faux en anglais | — |
| 23 | Même image pour la jaquette et le fond : plus de fondu entre deux cadrages | `9cdb9d8b` |

À vérifier sur la vraie console : fondus (thème, rubriques, description) et dépliage sur la Mali de
l'Orange Pi ; gris de la veille dans une pièce sombre ; segments à la manette ; avatars avec de vraies
photos ; nouveau mouvement du O ; légende du clavier qui commence par « LB RB ».
