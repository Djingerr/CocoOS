# Suggestions de design — 21/12/2026

Relevées pendant la chasse aux bugs graphiques du 21/12 : captures et vidéos du harnais, en
1920x1080. Ce ne sont pas des bugs, ce sont des choix de goût. **Coco choisit les numéros à
appliquer.** ★ = recommandée.

État : rien d'appliqué, sauf la n° 20, corrigée avec les défauts du démarrage
(`Première configuration : l'étape du code garde les points d'étape et l'en-tête…`).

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
