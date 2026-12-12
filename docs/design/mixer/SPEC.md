# Mélangeur de volume — spécification

Canevas de 800 de haut (1280 × 800 sur les planches). Jetons `Theme.qml` recopiés dans
`streampainter`. Police : Sora uniquement. Textes en français via `Text::tr` / `StreamMenu`.

## 0. Décisions (elles l'emportent sur tout le reste)

1. Variante **Faders**, transition **Plongée dans la tuile**.
2. **Géométrie** : celle de `TransitionPlongee` (plein écran, sans panneau de verre).
   **États** (coupé, focus, puce de sortie) : ceux de `MixeurFaders`, dont le panneau de
   verre n'est PAS repris.
3. **Aucune jauge ni lueur de niveau.** Seules les trois petites barres « l'appli joue du
   son » restent, et seulement si le PC fournit `active` (§6).
4. La note de `next_steps.md` « panneau du même gabarit que le Micro » est remplacée par
   cette spec.
5. **En jeu uniquement** : le Centre de contrôle n'existe que dans le menu du flux
   (`streammenu` / `streampainter`, QPainter, sons SDL). Rien à faire en QML à l'accueil.

## 1. Tuile Volume du Centre de contrôle

| Geste sur A (tuile en focus) | Effet |
|---|---|
| Appui court (relâché avant 500 ms) | coupe / remet le son de la console |
| Maintien 500 ms | ouvre le mixeur |

- Haut / bas règlent toujours le volume sans ouvrir le mixeur (inchangé).
- Même mécanique que l'appui maintenu de la tuile Micro (`micHoldStart` / `micHoldRelease`).
- Appui : tuile à 0,95 en 110 ms. Maintien : tuile à 1,03, Centre de contrôle à 1,035
  (`cubic-bezier(.45,0,.55,1)`), anneau orange qui se remplit, linéaire. Son `hold_fill`.
- Légende : « Couper le son · maintenir : mixeur », puis « Maintenir… mixeur ».
- Console coupée : tuile grisée, « Coupé », haut-parleur barré. Toute hausse de volume
  (tuile, fader, boutons de la console) remet le son. `SystemStatus` ne sait pas encore
  couper : à ajouter (`wpctl set-mute`, lecture de `[MUTED]`).

## 2. Disposition

`left = (largeur - 752) / 2` (264 en 16:10), comme la grille du Centre de contrôle.

| Élément | Position | Style |
|---|---|---|
| Titre « Mixeur de volume » | x `left+28`, y 72 | 22 px SemiBold, interlettrage -0,02 em |
| Sous-titre « Console et applications de {PC} » | sous le titre | 13 px Medium, 60 % |
| Puce de sortie « Haut-parleurs » / « Casque » | à droite (bord `left+724`) | h 30, rayon 15, blanc 10 %, 13 px SemiBold |
| Zone des faders | x `left+28`, y 176, l 696 | |
| Faders d'applis | largeur 99, pas 111 | h 400, rayon 24, fond et bord blanc 10 % |
| Séparateur | x relatif 559, y relatif 20 | 1 × 360, blanc 12 % |
| Fader Console | x relatif 576, largeur 120 | centre x = celui de la tuile Volume |

- Remplissage : depuis le bas, hauteur = volume, `rgba(245,245,247,0.94)`.
- Valeur « 85 % » : haut du fader + 16, 13 px SemiBold, chiffres tabulaires ; encre foncée
  (`#1C1C1E`) si volume ≥ 95.
- Icône 24 px : bas du fader - 20 ; encre foncée si volume ≥ 14, claire sinon.
- Sous le fader (écart 14) : nom 13 px SemiBold, puis ligne 11 px Medium 55 %.
- Focus : échelle 1,05, anneau 3 px blanc 55 %, ombre `0 24px 48px` noir 45 %.
- Coupé : valeur « Coupé », remplissage à 18 %, icône barrée, nom à 50 %.
- Fond : image du jeu floutée déjà utilisée par le menu, plus un voile noir à 15 %.
- Légende en bas (y de la légende du panneau Micro) : **B** Fermer · **◀ ▶** Choisir ·
  **▲ ▼** Régler · **A** Couper le son / Réactiver.

## 3. Contenu et navigation

- Ordre : le jeu en cours en premier (si le PC le signale, §6), puis l'ordre reçu du PC,
  sons système en dernier. La Console est toujours à droite, hors de la liste.
- Applis alignées à droite contre le séparateur quand il y en a moins de 5.
- Plus de 5 : fenêtre de 5 qui suit le focus, fondu sur le bord où il en reste.
- Focus à l'ouverture : **Console**. ◀ ▶ sans boucle (`nav_edge` au bord).
- ▲ ▼ : pas de 5 %, répétition comme les curseurs existants. `volume_tick` / `volume_limit`.
- A : couper / réactiver l'élément en focus (`toggle_off` / `toggle_on`).
- ▲ sur une appli coupée : la réactive et applique le pas.
- B : ferme, retour au Centre de contrôle, focus sur la tuile Volume. Bouton Home : ferme tout.
- Boutons de volume de la console, mixeur ouvert : le fader Console suit.
- Souris : clic = focus, tirer = régler, clic à côté ou clic droit = B.
- Nom : celui du PC, coupé avec « … » à la largeur du fader + 12.
- Ligne sous le nom : « Jeu en cours » si `game`, « Silencieux » si `active == false`,
  « Windows » pour `system`, sinon rien.
- Icône selon `id` : jeu (`game`) → manette ; `discord` → bulle ; `spotify` → note ;
  `chrome`, `firefox`, `msedge`, `brave`, `opera` → globe ; `system` → cloche ; sinon
  haut-parleur. Les tracés SVG (viewBox 20 × 20) sont dans l'objet `D` des sources.

## 4. Transition « Plongée dans la tuile »

Origine : centre de la tuile Volume (`tileRect("volume").center()`, soit 928,336 en 16:10).

| | Centre de contrôle | Mixeur |
|---|---|---|
| Ouverture | échelle → 2,4 (ressort morph) ; flou → 14 px (300 ms) ; opacité → 0 (260 ms, +40) | échelle 0,82 → 1 (morph, +70) ; flou 12 → 0 (320 ms, +70) ; opacité (260 ms, +70) |
| Fermeture | retour à 1 (ressort dismiss) ; flou (320 ms, +60) ; opacité (300 ms, +60) | échelle → 0,82 (240 ms, `cubic-bezier(.4,0,1,1)`) ; flou et opacité 200 ms |

- L'en-tête et la légende du Centre de contrôle partent avec lui ; celle du mixeur fond.
- « Réduire les animations » : simple fondu croisé, sans échelle ni flou.
- Flou : ne pas flouter à chaque image. Cuire une fois le Centre de contrôle flouté
  (comme `behindImage` du Micro) et fondre le net vers le flou pendant le zoom.

Ressorts (réponse s, amortissement → durée ms), masse 1, ω = 2π / réponse :

| Nom | Réponse | ζ | Durée | Usage |
|---|---|---|---|---|
| morph | 0,52 | 0,84 | 679 | tuile → mixeur |
| dismiss | 0,42 | 1 | 575 | retour à la tuile |
| pop | 0,50 | 0,72 | 606 | apparition des applis |
| focus | 0,34 | 0,76 | 431 | focus et appuis |
| value | 0,30 | 1 | 414 | valeur d'un curseur |
| bump | 0,42 | 0,55 | 772 | butée |
| mute | 0,36 | 0,5 | 711 | icône coupée |

ζ < 1 : `x(t) = 1 - e^(-ζωt) (cos ωd t + ζω/ωd · sin ωd t)`, `ωd = ω √(1-ζ²)`.
ζ = 1 : `x(t) = 1 - e^(-ωt) (1 + ωt)`. `t` en secondes.
La liste des applis peut arriver après le début de la transition : la Console est là
tout de suite, les applis entrent avec « pop » quand elles arrivent.

## 5. Sons

Tous existent dans `app/gui/console/sounds/` : `hold_fill`, `sheet_open`, `sheet_close`,
`focus_tick`, `volume_tick`, `volume_limit`, `nav_edge`, `toggle_on`, `toggle_off`.
Vérifier que chacun est chargé dans la liste SDL de `streammenu.cpp`.

## 6. Données du PC (HostCompanion)

Contrat canonique : `docs/protocol.md` du dépôt HostCompanion (commit `22e3933`).

```
GET  /v1/audio         → 200 { "apps": [ { "id", "name", "volume": 0..1, "muted" } ] } · 404
POST /v1/audio/{id}    { "volume"?: 0..1, "muted"?: bool } → 204 · 400 · 404
```

Champs **facultatifs** demandés en complément (voir `PROMPT_HOSTCOMPANION.md`) :
`game` (bool), `active` (bool), capacité `"audio"` dans `/v1/info`. La console doit marcher
sans eux : pas de tête de liste pour le jeu, pas de barres animées.

Règles côté console :
- **Qt est suspendu pendant le flux** : ces requêtes ne peuvent pas passer par le
  `QNetworkAccessManager` de `CompanionClient` (fil principal). Il faut un client sur son
  propre fil, comme `MicStreamer` : même hôte, port, jeton et empreinte TLS épinglée,
  transmis avant le flux. Aucun assouplissement TLS.
- GET à l'ouverture puis toutes les secondes, seulement mixeur ouvert.
- L'écran change tout de suite ; un seul POST en vol par appli, on envoie la dernière
  valeur ensuite. Un GET n'écrase pas une valeur en attente d'envoi.
- Délai maximal 2 s. Jamais d'attente réseau sur le fil des événements SDL ni sous `s_lock`.

| Cas | Affichage |
|---|---|
| Chargement | Console seule, applis à leur arrivée |
| Aucune appli | « Aucune application ne joue de son sur {PC} » |
| PC injoignable, GET 404, non appairé, pas de Companion | Console réglable, « Volume des applications indisponible » |
| POST 404 (appli fermée) | son fader disparaît ; si en focus, focus au voisin |
| 401 | « Appairez de nouveau {PC} » |

Attention : un Companion ancien répond aussi 404 (route absente).

## 7. À ne pas copier des planches

- Le bouton haut-parleur en haut à droite et le décor de jeu : ce sont des aides de maquette.
- Les autres tuiles du Centre de contrôle (Micro, Capture « Sur le PC »…) : le code actuel
  fait foi, seule la tuile Volume change.
- Les lignes « Chat vocal » et « Musique », et « Silencieux » attaché à Firefox : exemples ;
  la règle est en §3.
- La durée d'appui de la planche (390 ms) : c'est 500 ms, comme le Micro.
