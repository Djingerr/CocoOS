# Spécification — Micro : passthrough, coupure, réglages

Toutes les valeurs numériques sont dans `tokens.json`. Les noms de capture renvoient à
`reference/png/`, les maquettes à `reference/dc-source/` (lisibles telles quelles : HTML + CSS
inline, la logique d'animation est dans le `<script type="text/x-dc">` en bas de chaque fichier,
paramétrée par `t` en millisecondes).

Les textes sont en français, **exactement** comme ci-dessous (traduction anglaise à ajouter dans
`languages/qml_en.ts` comme le reste de la console).

---

## 0. Ce qui a été retenu (et ce qui ne l'est pas)

| Maquette | Retenu | Rôle |
|---|---|---|
| **Micro B** — île en haut | ✅ | Retour visuel quand on coupe / active le micro **en jeu**. |
| **Micro E** — alertes du passthrough | ✅ (les 5) | Premier usage, voix détectée micro coupé, changement de micro, PC qui ne reçoit pas le micro, micro rétabli. |
| **Micro F** — témoins | ✅ partiellement | Pastille en jeu, rappel au retour au jeu, icône dans la barre d'état. **La LED du bouton est hors périmètre** (plus tard). |
| **Micro D** — tuile du Centre de contrôle | ✅ | Appui simple : couper / activer. |
| **Micro H** — appui long | ✅ | Le mouvement tuile → panneau → fermeture. |
| **Micro G** — panneau du micro | ✅ | Le contenu du panneau (source de vérité pour son contenu). |
| **Réglages 5 — Micro** | ✅ | La rubrique Micro des Réglages. |
| Micro A (pilule), Micro C (badge central) | ❌ | Ne pas implémenter. |

Décision dérivée : dans B, le **témoin compact** (mini-pilule qui reste en haut au centre) n'est
**pas** utilisé — c'est la **pastille en coin** de F qui sert de témoin permanent en jeu. La
propriété `temoinCompact=aucun` de la maquette B montre ce comportement. Le **point orange**
« micro ouvert » de B (en haut à droite) n'est pas retenu non plus (`pointOrange=non`) — voir
« Questions pour Marco » dans le brief.

---

## 1. Modèle d'état (backend)

Un seul objet expose l'état du micro aux deux mondes (QML à l'accueil, `StreamMenu` /
`StreamPainter` pendant le flux). Nom proposé : `MicController` (singleton, build `embedded`).
Il **s'appuie sur l'implémentation existante du passthrough** (à localiser dans le dépôt local :
elle n'est pas sur la branche poussée) au lieu d'ouvrir une deuxième capture.

| Propriété | Type | Rôle |
|---|---|---|
| `available` | bool | Passthrough possible (micro présent, PC compatible). |
| `sending` | bool | Réglage maître « Envoyer le micro au PC ». Persisté. |
| `muted` | bool | Micro coupé par l'utilisateur. |
| `gain` | real 0–1 | « Volume du micro » (ce que le PC reçoit). Pas de 0,05. Persisté. |
| `levelDb` | real | Niveau crête en dBFS, après le gain, publié à 30 Hz **seulement quand un écran l'observe** (panneau, page Réglages). |
| `peakDb` | real | Crête maintenue (1,5 s, puis chute de 20 dB/s). |
| `monitoring` | bool | « M'écouter ». **Jamais persisté.** Voir §6. |
| `headset` | bool | Casque branché (sortie et micro du casque). |
| `source` | enum | `auto` (défaut : casque si branché, sinon intégré), `builtin`, `headset`. Persisté. |
| `hostReceiving` | enum | `ok`, `failed`, `unknown` — le PC reçoit-il le flux micro. |
| signal `voiceWhileMuted()` | | Voix détectée alors que le micro est coupé (§7). |

Clés de réglage proposées (préfixe des autres réglages console) : `ConsoleUi/micSend`,
`ConsoleUi/micMuted`, `ConsoleUi/micGain`, `ConsoleUi/micSource`, `ConsoleUi/micBadge` (pastille,
vrai par défaut), `ConsoleUi/micVoiceAlert` (vrai par défaut), `ConsoleUi/micIntroShown`.

**Couper** = le PC ne reçoit plus rien (silence ou flux arrêté côté passthrough) ; la capture
locale peut rester ouverte pour la détection de voix (§7), qui reste **locale**.

Toggle : bouton micro physique, tuile Micro du Centre de contrôle, interrupteur du panneau,
(et la ligne « Envoyer le micro au PC » des Réglages, qui est le réglage maître, pas la coupure).

---

## 2. Micro B — île de coupure / réactivation (en jeu)

Captures : `B1` → `B5`. Maquette : `MicroIle.dc.html`.

Dessinée par `StreamPainter` (Qt est suspendu pendant le flux), centrée en haut (`top` 22).

Ligne de temps de la maquette (appui à `t = 900` puis à `t = 5200`) :

1. **Appui (couper)** : l'île passe de 120 × 36 (opacité 0, échelle 0,8) à 400 × 64 ; largeur
   560 ms, hauteur 460 ms, courbes de `tokens.island.motion`. Son `mic_off`.
2. +160 ms : contenu en fondu (240 ms) et défloutage (6 px → 0). Rond 44 px `rgba(255,255,255,0.10)`,
   icône micro blanche ; la barre oblique se trace à +260 ms en 300 ms.
   Titre « Micro coupé », sous-titre « PC-Salon ne vous entend plus » (nom du PC courant).
3. Après `holdMs` (2,1 s) : le contenu s'efface, l'île se referme (vers 120 × 36, opacité 0).
   La **pastille** (§4) apparaît 150 ms après.
4. **Appui (activer)** : même ouverture ; rond **accent** avec micro blanc, petit rebond de
   l'icône (×1,18, 140 ms) ; titre « Micro activé », sous-titre « PC-Salon vous entend » ; à
   droite, 5 barres accent qui suivent le **vrai niveau** (`levelDb`). Son `mic_on`. La pastille
   disparaît en même temps que l'île s'ouvre.
5. Fermeture comme en 3.

Un nouvel appui pendant que l'île est ouverte remplace le contenu sans refermer (même règle que
l'île de l'accueil : rebond `Theme.islandBounce`).

À l'accueil (hors flux), la coupure par le bouton micro passe par **l'île existante de la
`StatusBar`** (`homeScreen.notify()`), avec le même contenu (icône, titre, sous-titre) ; ne pas
créer une deuxième île.

QPainter n'a pas de `backdrop-filter` : reproduire le verre par le remplissage de
`tokens.color.glassBanner` sur l'image du jeu (pas de flou temps réel plein écran, cf. contraintes).
Le rendu doit rester lisible sur un ciel clair (capture `B2`).

---

## 3. Micro E — alertes du passthrough

Capture : `E_alertes`. Maquette : `MicroAlertes.dc.html`. Même gabarit que l'île B ouverte
(64 de haut, rond d'icône 44), centrées en haut, tenue 2,8 s (`Theme.islandHold`), sauf mention.

| # | Déclencheur | Contenu |
|---|---|---|
| E1 | **Premier lancement** d'un jeu avec `sending` vrai et `micIntroShown` faux. Affiché **à l'accueil, avant le flux**, en `ConsoleDialog` (pas en jeu). | Rond accent 72 px avec micro. Titre « Votre micro est partagé ». Texte « PC-Salon entend le micro de la console : chat vocal, jeux, appels. Coupez-le à tout moment avec le bouton micro. » Boutons « Compris » (A, focus) et « Réglages du micro » (Y). Puis `micIntroShown = true`. |
| E2 | `voiceWhileMuted()` en jeu (§7), si `micVoiceAlert`. | Rond verre + micro barré. « Vous parlez ? Votre micro est coupé. » / « PC-Salon ne vous entend pas. » + à droite une puce « [glyphe bouton micro] Activer ». Son `notify`. Appuyer sur le bouton micro pendant l'alerte active le micro (l'île B prend le relais). |
| E3 | Changement de source (casque branché / débranché) pendant le flux ou à l'accueil. | Icône casque. « Micro du casque » / « Casque branché · le son et le micro passent par le casque ». Au débranchement : « Micro de la console » / « Casque débranché · le micro intégré reprend ». |
| E4 | `hostReceiving` passe à `failed`. | Micro grisé (opacité 0,45) + badge « ! » blanc 18 px. « PC-Salon ne reçoit pas le micro » / « Le jeu continue sans micro. Réessayez depuis le menu en jeu. » |
| E5 | `hostReceiving` revient à `ok` après E4 ou après une coupure réseau. | Rond accent + micro. « Micro rétabli » / « PC-Salon vous entend à nouveau » + 5 barres. |

À l'accueil ces alertes passent par l'île existante ; en jeu par `StreamPainter`, au même endroit
que l'île B (une seule île à la fois : la plus récente remplace l'autre).

---

## 4. Micro F — témoins

Capture : `F_temoins`. Maquette : `MicroTemoin.dc.html` (prop `codeCouleur` : garder
« orange = micro ouvert », la valeur par défaut — le micro coupé est **blanc**, jamais orange).

**4.1 Pastille en jeu** (vignette haut gauche de la capture). Cercle 34 px en (20, 18),
`tokens.color.glassBadge`, micro barré blanc 17 px avec une barre « évidée » (trait de 4 px
couleur `#2A2A2C` sous le trait blanc). Visible **tant que le micro est coupé** pendant le flux,
si `micBadge` est vrai. Apparition : fondu 240 ms + échelle 0,5 → 1 (420 ms, courbe à rebond).
Disparition : fondu 240 ms. Dessinée par `StreamPainter` hors du menu (comme les statistiques).
Elle ne doit pas chevaucher les statistiques du flux (haut gauche) : si les statistiques sont
affichées, la placer **sous** elles (même x, sous leur dernier trait + 12 px).

**4.2 Rappel au retour au jeu** (vignette bas gauche). Quand le flux reprend (fermeture du menu en
jeu, sortie de veille, reprise depuis l'accueil) **et** que le micro est coupé : pilule 40 px
centrée en haut, rond 28 px + micro barré, « Micro toujours coupé », tenue 2 s. Une seule fois par
reprise.

**4.3 Icône dans la barre d'état** (vignette haut droite). À l'accueil, icône micro barré 16 px
(trait évidé noir de 4,2 px), couleur `ink`, dans le groupe système de la `StatusBar`, **à gauche**
des autres éléments, écart `Theme.sysGap`. Seulement quand le micro est coupé. Apparition en fondu
+ échelle (comme les autres icônes de la barre).

**4.4 LED** : hors périmètre.

---

## 5. Centre de contrôle (menu en jeu) — Micro D + H

Captures : `D1`, `D2`, `H01` → `H10`. Maquettes : `MicroControle.dc.html`, `MicroAppuiLong.dc.html`.

Le menu en jeu est dessiné en QPainter (`backend/streammenu` + `streampainter`). Partir de **son
état actuel dans le dépôt local** (la grille « Centre de contrôle » de la refonte si elle est
intégrée). Si le menu en jeu n'est pas la grille de la maquette, s'arrêter et demander.

**5.1 Disposition** (grille 8 × 5, origine 264, 152, cases 80, écart 16) :
- tuile **Micro** : colonnes 1–2, rangées 3–4 (176 × 176) ;
- **Capture** : colonnes 3–4, rangée 3 (176 × 80) ; **Statistiques** : colonnes 3–4, rangée 4 ;
- Capture et Statistiques ont leur icône (appareil photo, barres) dans un **rond de 44 px**
  `rgba(255,255,255,0.14)`, libellé 14/600, sous-libellé 11/500 (« Sur le PC », « Masquées » /
  « Affichées ») ;
- le reste ne bouge pas (Reprendre, Luminosité, Volume, rangée du bas).

**5.2 Tuile Micro.** Contenu : en haut à gauche un rond de 52 px, en haut à droite 4 barres de
niveau (micro activé seulement, accent, réel `levelDb`), en bas « Micro » (15/600) et un
sous-titre (13/500) :
- activé : rond **accent**, micro blanc, sous-titre « Activé · PC-Salon » ;
- coupé : rond **noir** (tuile en focus) ou `rgba(255,255,255,0.14)` (hors focus), micro barré
  blanc, sous-titre « Coupé » ;
- juste après une fermeture du panneau avec M'écouter actif : « Activé · retour arrêté » jusqu'au
  prochain changement.
En focus : tuile blanche `#F5F5F7`, texte noir, anneau 4 px `rgba(245,245,247,0.25)` (style de
« Reprendre » en focus).

**5.3 Appui simple** (A relâché avant 500 ms) : bascule `muted`. Tuile s'écrase à 0,96 (160 ms),
la barre oblique se trace / s'efface (280 ms), le rond change de couleur (260 ms). Sons
`mic_off` / `mic_on`. Puce « Micro coupé » dans l'en-tête, à gauche de « PC-Salon » (26 px,
`rgba(255,255,255,0.12)`), qui glisse de +12 px en 420 ms. **Pas d'île B** quand on coupe depuis
le menu (le menu montre déjà l'état) ; la pastille et le rappel 4.2 s'appliquent au retour au jeu.

**5.4 Appui long** (A tenu 500 ms) : un anneau accent se remplit autour du glyphe A dans la barre
d'aide et un voile `rgba(0,0,0,0.12)` balaie la tuile de gauche à droite (500 ms, linéaire) ; à
500 ms : son `open`, la tuile **se transforme** en panneau (§6) — position, taille et rayon
animés ensemble (540 ms, `tokens.panel.motion.morph`), le fond de la tuile passe du blanc au verre
du panneau (300 ms). Derrière, le Centre de contrôle recule (échelle 0,96, flou 8, opacité 0,35,
520 ms). Lâcher avant 500 ms = appui simple (§5.3), l'anneau se vide.

**5.5 Barre d'aide** :
- tuile Micro en focus : « B Reprendre · A Couper le micro · maintenir : réglages » (ou « Activer le
  micro · maintenir : réglages ») ;
- pendant l'appui maintenu : « A Maintenir… réglages du micro » ;
- panneau ouvert : « B Fermer · A Activer / désactiver · ◀ ▶ Régler ».

**5.6 Fermeture du panneau** (B) : mouvement inverse vers la tuile (540 ms), son `close`. Si
M'écouter était actif, il s'arrête (§6.4) et la pilule « M'écouter s'est arrêté » (icône casque,
40 px, centrée en haut) paraît 300 ms après, pendant 1,7 s (`H09`).

---

## 6. Panneau du micro — Micro G

Captures : `G1` → `G7`, `H04` → `H08`. Maquette : `MicroPanneau.dc.html` (props : `niveau`,
`micro`, `retour`, `casque`, `pastille`).

Panneau 560 de large, rayon 36, marge 28, sections espacées de 22, `tokens.color.glassPanel`.
Contenu, de haut en bas :

1. **En-tête** : rond 52 px (accent + micro si activé, `rgba(255,255,255,0.14)` + micro barré si
   coupé), « Micro » 22/600, sous-titre « Activé · PC-Salon vous entend » / « Coupé · PC-Salon ne
   vous entend pas », interrupteur à droite (A le bascule quand le focus est sur l'en-tête).
2. **Niveau d'entrée** : libellé de section « NIVEAU D'ENTRÉE » ; à droite la valeur (« −14 dB »,
   chiffres tabulaires, signe moins typographique `−`) et l'état, colorés ensemble. Vu-mètre de
   36 segments (11 × 28, écart 3, rayon 3) de −60 à 0 dB ; segments allumés jusqu'au niveau,
   **tous dans la couleur de l'état** ; trait de crête blanc 2 px. Sous le vu-mètre : accolade
   « zone idéale » de −24 à −9 dB, graduations « −60 », « −40 », « 0 dB ».
   États (seuils `tokens.level.thresholds`) :
   | Niveau crête | Couleur | Libellé |
   |---|---|---|
   | < −24 dB | `Theme.ink2` | « Trop faible » |
   | −24 à −9 | `Theme.ok` | « Bon niveau » |
   | −9 à −3 | `Theme.fair` | « Fort » |
   | > −3 | `Theme.poor` | « Trop fort · baissez le volume » |
   | aucune voix | `rgba(245,245,247,0.45)` | « Silence » (valeur « — ») |
   | micro coupé | idem, vu-mètre à 45 % d'opacité | « Micro coupé » |
   L'état ne redescend qu'après 400 ms au-dessous de son seuil (pas de clignotement).
   Le vu-mètre est redessiné à 30 Hz tant que le panneau est ouvert : étendre le minuteur de
   `StreamMenu` (qui ne tourne aujourd'hui que pendant les transitions) à cette situation, et
   mesurer le coût (cf. « 2560 × 1600 : ≈ 6 ms »).
3. **Volume du micro** : libellé de section + valeur « 70 % » ; ligne de 56 px (rayon 18) avec
   petit micro, rail 6 px blanc, poignée 24 px, micro à ondes. ◀ ▶ par pas de 5 %, la poignée
   glisse en 180 ms, son `detent`. C'est la ligne en focus à l'ouverture si l'en-tête ne l'est pas
   (dans la maquette, anneau 3 px `rgba(245,245,247,0.5)`).
4. **Groupe d'interrupteurs** (rayon 20) :
   - **M'écouter** (icône casque) — « Ici et dans les Réglages uniquement. S'arrête dès que vous
     revenez au jeu. » Une fois allumé, ligne d'état dessous : « ✓ Casque branché » (ink 0,7) ou,
     sans casque, « ! Sans casque, la console risque de faire de l'écho » (`Theme.fair`).
   - **Pastille en jeu** (icône écran) — « Dans le coin de l'écran quand le micro est coupé ».
     Écrit `micBadge`.
5. **Pied** « Tous les réglages du micro · Y Réglages » : **seulement à l'accueil** (les Réglages
   sont en QML, inaccessibles pendant le flux). En jeu, le panneau s'arrête après les
   interrupteurs (hauteur 524, cf. `H04`).

Focus manette : en-tête → volume → M'écouter → Pastille (→ pied à l'accueil), ↑ ↓, sans boucle,
son `edge` en butée ; A bascule les interrupteurs (`toggle-on` / `toggle-off`) ; ◀ ▶ règle le
volume ; B ferme.

### 6.4 Règles de M'écouter (non négociables)

- Possible **uniquement** quand le panneau du micro est ouvert ou que la page Réglages › Micro est
  à l'écran.
- S'arrête **automatiquement** à la fermeture du panneau, en quittant la page Réglages, à la
  reprise du jeu, à la mise en veille, à la fin du flux, si le micro est coupé, si l'application
  perd le focus. Jamais d'exception.
- La règle est appliquée **dans le backend** (le backend refuse `monitoring = true` hors de ces
  contextes et le remet à faux en sortant), pas seulement par l'interface.
- Jamais persisté : chaque ouverture repart éteint.
- Mise en œuvre conseillée : boucle PipeWire source → sortie à faible latence (`pw-loopback` ou
  module équivalent), créée à l'allumage, détruite à l'arrêt ; le niveau entendu suit `gain`.

---

## 7. Détection « vous parlez, micro coupé »

Seulement en jeu, micro coupé, `micVoiceAlert` vrai. RMS > −40 dBFS pendant au moins 400 ms sur
une fenêtre de 1 s → `voiceWhileMuted()`, puis silence de 45 s avant une nouvelle alerte.
Traitement **local**, rien n'est envoyé au PC. Seuils dans `tokens.level.voiceWhileMuted`, à
régler sur la console.

---

## 8. Réglages › Micro

Captures : `R1` → `R3`. Maquette : `ReglagesMicro.dc.html` (props `retour`, `pastille`).

Nouvelle rubrique **Micro** (icône micro blanc sur carré `#FF9F0A`, valeur à droite « Activé » /
« Coupé » / « Désactivé ») placée **juste après « Écran et son »**, dans le gabarit des autres
pages de Réglages de la refonte (si les Réglages sont encore l'`OptionsSheet` à onglets, en faire
une section de l'onglet Console et demander). Contenu :

- **MICRO DE LA CONSOLE**
  - « Envoyer le micro au PC » — interrupteur (`sending`) ; sous-titre d'état « PC-Salon · micro
    virtuel prêt » (ou l'erreur E4 en clair).
  - « Source » — valeur « Automatique · casque si branché » + chevron ; ouvre un choix Automatique /
    Micro de la console / Micro du casque.
- **NIVEAU**
  - « Niveau d'entrée » : même vu-mètre que le panneau, 48 segments (largeur 710), mêmes états.
    La capture locale ne tourne que tant que la page est affichée.
  - « Volume du micro » : curseur + valeur.
  - « M'écouter » : « Disponible ici et dans le panneau du micro. Jamais en jeu : s'arrête dès que
    vous quittez cette page. » (règles §6.4).
- **TÉMOINS ET ALERTES**
  - « Pastille en jeu » — « Dans le coin de l'écran quand le micro est coupé » (`micBadge`).
  - « Prévenir si je parle micro coupé » — « « Vous parlez ? Votre micro est coupé. » »
    (`micVoiceAlert`).

---

## 9. Sons

Deux nouveaux sons, synthétisés comme les autres par le script des sons du dépôt (même gamme,
même enveloppe) : `mic_off` (court, descendant, sec) et `mic_on` (court, montant). En jeu ils sont
joués par SDL comme ceux du menu en jeu ; à l'accueil par `Sounds.qml`. Réutilisation pour le
reste : voir `tokens.sounds.reuse`. Tous coupés par le réglage « Sons ».

---

## 10. Correspondances maquette → Qt

| Maquette (CSS) | QML | QPainter (`StreamPainter`) |
|---|---|---|
| `cubic-bezier(a,b,c,d)` | `Easing.BezierSpline` `[a,b,c,d,1,1]` | même courbe évaluée dans `StreamMenu` (les `Frame` portent des valeurs 0–1 déjà courbées) |
| `backdrop-filter: blur()` | `MultiEffect` / couche existante si déjà utilisée par l'île | pas de flou : remplissage du verre seul |
| `stroke-dashoffset` (barre oblique) | `Shape` + `ShapePath` avec `PathLine`, longueur animée | `QPainterPath` tronqué à `t` |
| couleur `{{st.c}}` des segments | une seule couleur par état pour tous les segments allumés | idem |
| `font-variant-numeric: tabular-nums` | `font.features: { "tnum": 1 }` | `QFont::setFeature` / chiffres tabulaires |
