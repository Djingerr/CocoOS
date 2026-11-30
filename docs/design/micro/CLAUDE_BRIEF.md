# Brief Claude Code — Micro (passthrough, coupure, réglages)

> Point d'entrée. Lis ce fichier en entier, puis `SPEC.md` et `tokens.json`, avant d'écrire du code.
> Commence par un **plan** (fichiers touchés, ordre, questions) et attends la validation de Marco.
> Travaille phase par phase ; une phase n'est terminée que lorsque sa **porte** est passée.
> Note l'avancement dans `next_steps.md` et, à la fin, résume dans `CLAUDE.md` §2 comme les autres chantiers.

## Mission

Marco a ajouté le **passthrough du micro** (le micro de la console est envoyé au PC). Il faut
maintenant l'interface qui va avec, validée sur maquettes :

1. couper / activer le micro (bouton micro, tuile du Centre de contrôle) avec un retour visuel
   en jeu (île **Micro B**) ;
2. un **panneau du micro** ouvert par appui long sur la tuile : volume du micro, vu-mètre en dB
   qui change de couleur, **M'écouter** (retour du micro, jamais en jeu), pastille en jeu ;
3. les **témoins** (pastille en coin en jeu, rappel au retour au jeu, icône dans la barre d'état) ;
4. les **alertes** du passthrough (premier usage, voix détectée micro coupé, changement de micro,
   PC qui ne reçoit pas, micro rétabli) ;
5. la rubrique **Réglages › Micro**.

## Contenu du dossier

| Chemin | Rôle |
|---|---|
| `SPEC.md` | Comportements, textes exacts, durées, règles (M'écouter §6.4), correspondances CSS → Qt. |
| `tokens.json` | Valeurs mesurées sur les maquettes, avec le jeton `Theme.qml` équivalent quand il existe. |
| `reference/png/` | 29 captures 1280 × 800 : les états clés de chaque maquette (préfixes B, D, E, F, G, H, R = sections de la spec). |
| `reference/html/` | Maquettes autonomes, ouvrables dans Chromium : `?t=<ms>` fige la ligne de temps, les props passent en paramètres (`MicroPanneau.html?niveau=fort&casque=absent`). Elles chargent Sora depuis `app/gui/console/fonts/`. |
| `reference/dc-source/` | Sources des maquettes. Lis-les pour toute valeur absente de la spec (HTML/CSS inline, logique dans le `<script type="text/x-dc">`). |
| `tools/` | `dc_to_standalone.py`, `capture_reference.py` : régénèrent `html/` et `png/` si les maquettes changent. |

**Ordre de priorité en cas de contradiction :** décisions de `SPEC.md` §0 > captures PNG >
`dc-source` > reste de `SPEC.md` > `tokens.json`. Un jeton existant de `Theme.qml` l'emporte
sur une valeur brute de `tokens.json` quand les deux désignent la même chose (ex. couleurs du
vu-mètre = `Theme.ok` / `fair` / `poor`).

## Contraintes non négociables

1. **Stratégie additive** (CLAUDE.md) : tout le code nouveau sous `app/gui/console/`. Aucune
   modification upstream hors des coutures existantes (`app.pro`, `qml.qrc`, `main.cpp`). Si
   une couture supplémentaire semble nécessaire, **la proposer à Marco avant de la faire**.
2. **Deux mondes** : à l'accueil, QML ; pendant le flux, Qt est suspendu et tout se dessine en
   QPainter dans `backend/streampainter` piloté par `backend/streammenu`, sons par SDL. Chaque
   élément de la spec indique son monde. Ne pas tenter d'afficher du QML pendant le flux.
3. **Le passthrough existe déjà** : le localiser, le lire, s'y brancher (niveau, coupure, gain).
   Ne pas ouvrir une deuxième capture du micro. S'il manque une API (niveau, état côté PC), la
   proposer.
4. **M'écouter** : règles de `SPEC.md` §6.4 appliquées dans le backend. Jamais actif en jeu.
5. **Sora uniquement**, jetons de `Theme.qml`, aucune valeur en dur dans les composants.
6. **Pas d'invention** : rien qui ne soit dans les maquettes ou la spec. Textes exacts.
7. **Hors périmètre** : LED du bouton micro, pilule (Micro A), badge central (Micro C), point
   orange « micro ouvert ».
8. **Matériel** : RK3588S, 60 i/s visés. Le vu-mètre en jeu ajoute un redessin à 30 Hz : le
   mesurer. Ne rien déclarer « fluide » sans mesure sur l'Orange Pi.
9. Branche : partir de `console-ui`, créer `feat/micro-ui`.

## Phases et portes

| Phase | Contenu | Porte de validation |
|---|---|---|
| 0. Audit | Lire CLAUDE.md, le code du passthrough, `streammenu` / `streampainter`, `StatusBar`, les Réglages, `Theme.qml`, `Sounds`. Plan + réponses aux questions ci-dessous. | Marco valide le plan. |
| 1. Backend | `MicController` (SPEC §1), niveau crête + RMS à 30 Hz à la demande, détection de voix (§7), M'écouter (§6.4), réglages persistés, bouton micro. | Tests unitaires : seuils d'état du vu-mètre, hystérésis 400 ms, M'écouter refusé hors contexte et coupé à chaque sortie, persistance. |
| 2. Centre de contrôle | Tuile Micro, Capture / Statistiques avec icônes, appui simple, appui long, panneau (SPEC §5–6), dans `StreamPainter`. | Rendus du harnais (`streammenu-shot`) comparés à `D1`, `D2`, `H04`–`H09`, `G1`–`G7` (écart moyen ≤ 4/255 hors fond du jeu, textes à ±2 px). |
| 3. En jeu | Île B, pastille, rappel au retour, alertes E2–E5, en QPainter. | Rendus comparés à `B2`, `B4`, `E_alertes`, `F_temoins` ; ligne de temps conforme à la maquette (captures à `t` identiques). |
| 4. Accueil | Icône de la barre d'état, coupure par le bouton micro via l'île existante, E1 en `ConsoleDialog`, E3 à l'accueil. | Harnais QML + `tst_ConsoleHome`. |
| 5. Réglages | Rubrique Micro (SPEC §8). | Rendus comparés à `R1`–`R3`. |
| 6. Sons | `mic_off`, `mic_on` dans le script des sons. | Marco les écoute. |
| 7. Réel | À la manette, dans un vrai flux, sur l'Orange Pi : bouton micro, M'écouter (écho, latence), seuils du vu-mètre, coût du redessin à 30 Hz. | **Humain uniquement** : Marco valide. |

## Questions pour Marco (à poser en phase 0, ne pas deviner)

1. **Bouton micro** : quel bouton physique (GPIO, bouton de la manette GP2040-CE, combinaison) ? Et
   une touche clavier de secours ?
2. **État au démarrage** : le micro reprend-il son dernier état (coupé / activé), ou est-il
   toujours activé au lancement d'un jeu ?
3. **E1** (« Votre micro est partagé ») : d'accord pour l'afficher à l'accueil juste avant le
   premier flux, une seule fois ?
4. **Pied du panneau en jeu** : confirmé qu'il est masqué pendant le flux (Réglages
   inaccessibles) ?
5. Si les Réglages sont encore l'`OptionsSheet` à onglets : section Micro dans l'onglet Console,
   ou nouvel onglet ?
