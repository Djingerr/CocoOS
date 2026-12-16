# Optimisation du flux — profils, anti-gigue, télémétrie

> Chantier décidé le 2026-10-01. À traiter quand les fronts prioritaires de `CLAUDE.md` §9 le
> permettent. Ce document est la source de vérité du chantier : en cas de doute, il gagne sur
> le résumé de `CLAUDE.md` §12.
>
> **État (2026-10-23)** : phase 1 livrée à la demande de Coco, sans l'audit de phase 0 (elle
> n'a besoin d'aucune couture) : `app/gui/console/StreamProfiles.js` + sélecteur dans
> `OptionsSheet` (cf. `CLAUDE.md` §2 « Profils de flux »). Paliers choisis au lancement d'après
> l'écran et la qualité du réseau déjà mesurée par l'accueil (une première forme de la phase 4,
> sans sonde ni mémoire par réseau). Libellés et paliers à valider par Coco à la manette.

---

## 1. Objectif

Offrir un flux **fluide et agréable pour un joueur lambda** sur un réseau qui varie (Wi-Fi
domestique, 4G/5G), tout en laissant aux experts un contrôle total. Deux familles de profils :

- **Manuel** : les paramètres choisis (résolution, fps, débit, codec) ne bougent jamais
  pendant le flux. C'est le comportement actuel de Moonlight.
- **Auto** : la console adapte ce qu'elle peut pour garder un flux fluide, **sans que
  l'utilisateur ne voie rien** (principe zéro friction, `CLAUDE.md` §1).

---

## 2. Décisions et contraintes (non négociables)

1. **Apollo reste non modifié (no-fork).** Conséquence : résolution, fps et débit sont
   négociés **une seule fois, au lancement de la session** (`STREAM_CONFIGURATION` passée à
   `LiStartConnection`). Ce chantier n'agit donc **que côté console**. Aucun message de
   protocole nouveau, aucune hypothèse sur un hôte patché.
2. **Pas de renégociation de session en cours de partie** (relancer le flux avec d'autres
   paramètres coupe l'image 1 à 3 s : contraire au zéro friction). En mode Auto, la v1
   **choisit bien au départ** et **absorbe la variance** ; elle ne change pas les paramètres
   d'encodage pendant le jeu.
3. **Préparer l'avenir sans le coder** : le contrôleur passe par une **interface de leviers
   abstraite** (§5). Le jour où l'hôte saura changer de débit à chaud, on ajoutera des leviers
   hôte sans réécrire le capteur ni le contrôleur.
4. **Règle de suivi d'upstream (`CLAUDE.md` §4) intacte** : tout le code neuf dans
   `app/gui/console/` (ou un sous-dossier, ex. `app/gui/console/stream/`). La télémétrie et
   l'upscale auront probablement besoin de **coutures dans des fichiers upstream**
   (`Session`, décodeur, renderer). **Toute nouvelle couture doit être proposée à Coco AVANT
   d'être faite**, avec son diff exact, sa taille et la raison pour laquelle aucune
   alternative additive n'existe. Viser une couture unique et minuscule (ex. émettre un signal
   de statistiques par frame).
5. **Build vanilla inchangé** : tout derrière `embedded` / `CONSOLE_UI`.
6. **Human-in-the-loop** : la mécanique se vérifie objectivement (tests, `netem`, timers GPU) ;
   le **réglage des seuils et le ressenti** se valident uniquement par Coco, manette en main.
   Ne jamais déclarer un réglage « bon » sur la seule foi des chiffres.
7. **Rejeté** : la génération de frames (type Lossless Scaling / LSFG). Elle ajoute au moins
   une frame de latence et des artefacts sur le HUD. Ne pas la proposer.

---

## 3. Chiffres de référence (HYPOTHÈSES À VALIDER)

Estimations raisonnées, **pas des mesures**. La phase 2 et la phase 5 produisent les vrais
chiffres sur l'Orange Pi 5B ; ils remplaceront ce tableau.

### Débit vidéo par palier (HEVC temps réel, sans B-frames, jeu en mouvement rapide)

| Palier | Minimum jouable | Confortable | Bits/pixel (confortable) |
|---|---|---|---|
| 360p60 | ~1,5 Mb/s | ~2–3 Mb/s | ~0,15 |
| 540p60 | ~3 Mb/s | ~4–6 Mb/s | ~0,14 |
| 720p60 | ~5 Mb/s | ~7–10 Mb/s | ~0,13 |
| 1080p60 | ~10 Mb/s | ~15–20 Mb/s | ~0,12 |

- 120 fps : ×1,5 à ×1,7 (pas ×2). AV1 : environ −20 à −30 %. Jeux lents : −30 à −50 %.
- **Règle bpp** : sous ~0,10 bit/pixel, descendre d'un palier de résolution plutôt que garder
  la résolution avec un débit trop bas (l'image est meilleure, upscalée).
- **Débit réseau stable nécessaire ≈ 1,6 à 2 × le débit vidéo** (FEC ~20 %, overhead ~5 %,
  marge pour keyframes et variations radio). Confortable (720p60 → upscale) : ~15 Mb/s stables.
- Consommation data : ~6,7 Go/h à 15 Mb/s (à afficher dans le profil Économie).
- En mobile, **la gigue est le vrai ennemi, pas le débit**.

### Upscale FSR 1.0 sur Mali-G610 (sortie à la résolution du panneau)

| Sortie | EASU + RCAS (estimé) |
|---|---|
| 720p | ~1–2 ms |
| 1080p | ~2–4 ms |

- Facteur utile : 1,3× à 2× par axe. **Au-delà de 2×, l'image est pâteuse** : 360p n'est
  qu'un plancher de secours, pas un mode de jeu.
- Le vrai risque n'est pas le coût GPU mais **rater la fenêtre de vsync** (une frame perdue).
- Bilan latence souvent positif : moins de résolution = moins de bits par frame à transmettre,
  encodage et décodage plus rapides.

---

## 4. Profils

Un profil est une **politique** : il fixe les paramètres de lancement et la façon dont les
leviers client réagissent à la variance.

| | Compétitif | Équilibré (Auto, défaut) | Chill / Qualité | Économie | Manuel |
|---|---|---|---|---|---|
| Priorité | latence | compromis | fluidité, image | data, batterie | utilisateur |
| Buffer anti-gigue | 0–1 frame | adaptatif 1–2 | adaptatif jusqu'à 3–4 | adaptatif | fixe (actuel) |
| Frame en retard | jetée | jetée au-delà d'un seuil | affichée | affichée | comportement actuel |
| Choix au démarrage | plafond utilisateur, fps jamais réduits | palier selon réseau | palier selon réseau | plafond bas | paramètres figés |
| Upscale | bilinéaire ou EASU sans RCAS | FSR | FSR + RCAS piloté | FSR | au choix |

- Le profil **Manuel** = les réglages actuels de `OptionsSheet` / `StreamingPreferences`,
  inchangés. Ne pas casser la logique « profil console appliqué au premier démarrage
  seulement » (`ConsoleUi/streamProfileInitialized`, `CLAUDE.md` §2).
- Les profils Auto respectent un **plafond utilisateur** (ex. « jamais au-dessus de
  1080p/120/40 Mb/s »).
- Les fps sont plafonnés à la fréquence du panneau (165 fps sur un écran 120 Hz = débit perdu).
- Noms et libellés dans l'UI : langage console, aucun jargon (pas de « jitter buffer » à
  l'écran). Valider les libellés avec Coco.

---

## 5. Architecture cible (côté console)

```
           ┌──────────────────────┐   métriques    ┌───────────────────┐
 Session ─▶│ StreamHealthMonitor  │──────────────▶│ StreamController  │
 (couture) │  (capteur)           │               │ (politique =      │
           └──────────────────────┘               │  profil actif)    │
                                                   └────────┬──────────┘
                                                            │ ILever
                           ┌────────────────────────────────┼─────────────────────┐
                           ▼                                ▼                     ▼
                StartupLever (lancement)          ClientLevers (direct)    HostLevers
                résolution/fps/débit initiaux     buffer anti-gigue,       (FUTUR, non codé :
                via StreamingPreferences          frame en retard,         exige un hôte qui
                                                  upscale + RCAS           sait changer à chaud)
```

- **`StreamHealthMonitor`** : agrège sur fenêtres glissantes (1 s et 10 s), en **percentiles**
  (P50/P95) et EWMA, jamais en moyennes seules :
  - frames reçues / perdues réseau / en retard / jetées, temps de décodage, temps de rendu ;
  - RTT et variance (`LiGetEstimatedRttInfo`), événements `CONN_STATUS_POOR/OKAY` ;
  - **gigue d'arrivée des frames** (P95 de l'écart à l'intervalle nominal) ;
  - **gradient de délai** : écart entre intervalles d'envoi (timestamps RTP) et intervalles
    d'arrivée, filtré (principe du trendline filter de Google Congestion Control / WebRTC).
    Il détecte une file d'attente qui se remplit (bufferbloat 4G/5G) **avant** les pertes.
- **`StreamController`** : applique la politique du profil ; asymétrie **descendre vite,
  remonter lentement**, hystérésis, temps minimal entre deux changements.
- **`ILever`** : interface commune (appliquer une consigne, état courant, bornes). Le jour où
  l'hôte saura changer de débit à chaud, on branche `HostLevers` ici.
- Exposition QML : un **overlay de diagnostic** caché (combinaison de boutons à définir avec
  Coco), jamais visible en usage normal. Log CSV optionnel pour l'analyse.

---

## 6. Upscale FSR 1.0 — place dans la chaîne

```
décodage V4L2 (NV12, DMA-BUF) → texture EGL (zéro copie) → YUV→RGB
  → EASU (résolution du flux → résolution du panneau) → RCAS
  → composition de l'UI QML (native, nette) → DRM/KMS
```

- Sortie **toujours** à la résolution du panneau ; seule l'entrée change. Flux déjà natif :
  sauter EASU, RCAS léger seulement.
- **RCAS piloté par le débit** : sur vidéo compressée, l'affûtage renforce les macroblocs.
  Affûtage normal à débit confortable, réduit ou coupé à bas débit.
- Le HUD du jeu est upscalé avec l'image ; l'UI console ne l'est pas.
- **Où l'implémenter : décision à prendre en phase 0.** Options : dans le renderer de Moonlight
  (couture upstream) ou au niveau du compositeur (gamescope sait faire FSR, `CLAUDE.md` §3).
  Comparer coût, contrôle (RCAS piloté ?) et nombre de coutures.
- Rester en zéro copie : une copie CPU coûterait bien plus que FSR.

### Choix de l'upscaler : à comparer avant de figer FSR1 (ajout du 2026-12-16, non décidé)

FSR 2 et suivants demandent les vecteurs de mouvement et la profondeur du moteur de jeu : la
console ne reçoit qu'une vidéo. Seuls les upscalers spatiaux (image par image) conviennent.

| Candidat | Intérêt | Réserve |
|---|---|---|
| FSR1 (EASU + RCAS) | Référence prévue ici | Deux passes |
| [SGSR1](https://github.com/SnapdragonStudios/snapdragon-gsr) | Une seule passe | Optimisé pour Adreno ; gain sur Mali non vérifié |
| [MWSR](https://moonlightweb.top/mwsr/) (MIT) | Une passe, pensé pour le streaming, source GLSL ES 3.00 | Chiffres de l'auteur : navigateur, images non encodées. Qualité partagée avec FSR1 selon la mesure |

À mesurer sur l'Orange Pi avec un vrai flux compressé : temps GPU, vsync ratées, qualité visuelle.
Le gate de la phase 5 (§7) s'applique au candidat retenu.

---

## 7. Phases (chacune se termine par un gate validé par Coco)

### Phase 0 — Audit (aucun code applicatif)
Livrable : `docs/stream/AUDIT.md`.
- Cartographier où les paramètres sont fixés (`StreamingPreferences`, `Session`,
  `STREAM_CONFIGURATION`) et comment `OptionsSheet` les écrit.
- Inventorier les statistiques déjà calculées (stats vidéo du décodeur, overlay de
  performances upstream, RTT, statut de connexion) et **l'accès aux timestamps RTP** par frame.
- Identifier le chemin de rendu réel sur RK3588S (GLES/EGL, DRM direct ?) et le point
  d'insertion possible de FSR ; comparer avec l'option gamescope.
- Lister ce qui existe déjà en réglages client (frame pacing, file de frames…) et réutilisable.
- **Lister les coutures nécessaires** (fichier, lignes, diff estimé) et proposer la plus petite.
- **Gate** : Coco valide la liste des coutures et le choix d'emplacement de FSR.

### Phase 1 — Modèle de profils
- Modèle + persistance (`ConsoleUi/streamProfile`, plafonds utilisateur), entrée dans
  `OptionsSheet` dans le langage « Ambiant ». Manuel = comportement actuel.
- **Gate** : tests unitaires/QML dans le harnais (`docs/ui/ambiant/harness/`), build vanilla
  intact, revue visuelle de Coco.

### Phase 2 — Télémétrie (`StreamHealthMonitor`)
- Capteur complet (§5), overlay de diagnostic caché, log CSV.
- Scripts `netem` reproductibles dans `docs/stream/netem/` (scénarios : Wi-Fi propre, Wi-Fi
  chargé, 4G moyenne, 4G dégradée, bufferbloat, coupure brève). Rappel : `netem` façonne la
  sortie d'une interface ; pour dégrader le **trafic entrant** de la console, passer par une
  interface `ifb`, ou appliquer `netem` sur le PC hôte / un routeur intermédiaire.
- **Gate** : les logs sous chaque scénario sont cohérents (le gradient de délai monte avant
  les pertes en scénario bufferbloat).

### Phase 3 — Anti-gigue adaptatif + politique de frame en retard
- Buffer de frames dont la taille suit la gigue P95 mesurée, borné par le profil ; politique
  « jeter / afficher au prochain vsync » selon le profil ; en cas de trou, **figer la
  dernière bonne image** plutôt qu'afficher une image corrompue.
- **Gate** : sous `netem`, moins de saccades (frames en retard / répétées) que la baseline de
  phase 2, **sans latence ajoutée sur réseau propre** en profil Compétitif. Puis ressenti
  validé par Coco à la manette.

### Phase 4 — Choix intelligent au démarrage
- Mémoire du dernier palier stable par réseau (SSID Wi-Fi ; cellulaire plus tard), court
  probe (RTT, gigue) avant le lancement, choix du palier dans les plafonds du profil.
  S'intègre au flux de lancement existant (`LaunchScreen`) sans écran supplémentaire.
- **Gate** : scénarios `netem` → palier attendu ; pas de délai de lancement perceptible
  ajouté (à mesurer).

### Phase 5 — FSR 1.0 + RCAS piloté
- Selon la décision de phase 0. Timers GPU (`GL_TIME_ELAPSED`) dans le log.
- **Gate** : temps GPU dans le budget, **aucune vsync ratée** à 60 et 120 Hz, validation
  visuelle de Coco (360p/540p/720p → panneau).

---

## 8. Hors périmètre (en attente d'une décision explicite de Coco)

- **Leviers hôte** (débit/résolution/fps en direct, intra-refresh, packet pacing, plafond
  VBV, FEC adaptative) : exigent un Apollo modifié. **Ne rien coder** tant que la règle
  no-fork tient.
- **Signaux radio du modem** (RSRP/RSRQ/SINR via ModemManager) pour anticiper les
  dégradations : côté console, mais seulement une fois le module 5G choisi et monté.
- **Super-résolution sur NPU** (RKNN) : piste R&D, à évaluer contre FSR (latence, conso,
  qualité à débit égal) seulement si FSR déçoit.
- **Multipath Wi-Fi + 4G** (duplication des paquets d'inputs) : plus tard.

### Critère de réouverture du no-fork
Si les tests réels en 4G/5G montrent que le choix au démarrage + l'anti-gigue ne suffisent
pas (saccades ou dérive de latence plusieurs fois par session), la question d'un patch Apollo
minimal (version pinnée + patch queue, upstream-first, compatibilité dans les deux sens) sera
rouverte, **chiffres de la télémétrie à l'appui**. Ce n'est pas à Claude Code de la trancher.

---

## 9. Pistes d'expérimentation (ajout du 2026-12-16)

> Idées à tester, **rien n'est décidé**. Cette section ne change pas la règle no-fork (§2).
> Priorité : le **jitter et les lag spikes**, puis la latence, puis le débit.
> Les gains sont des **estimations**, à remplacer par des mesures.

Point de départ mesuré (`docs/perf/diagnostic.md`, 2026-12-11, PC Fedora et non la console) :
vidéo ≈ 32 ms hors jeu et écran (RTT 25 ms), encodage hôte 4,0 ms en 1080p et environ 10 ms en
3414×2134. Le Wi-Fi était alors inutilisable : **les spikes ne sont pas encore caractérisés**.

### 9.1 Sans modifier Apollo

| Piste | Ce qu'on teste | Gain attendu (estimation) | Effort |
|---|---|---|---|
| Référence | Journal CSV (déjà en place) sur 10 min en Wi-Fi puis 4G/5G ; H2 (10 contre 40 Mb/s) et H6 (coupures) | Aucun : dit d'où viennent les spikes | Faible |
| Wi-Fi console | Économie d'énergie coupée, pas de scan de fond pendant le flux, `rmem_max` à 4 Mo (action 9) | Supprime les spikes périodiques, s'ils viennent de là | Faible |
| Affichage | EGLFS/KMS direct, 120 Hz (action 13) | 0 à 16 ms | Moyen |
| Anti-gigue client | Phase 3 (§7) : tampon adaptatif, frame en retard | Moins de saccades, au prix d'un peu de latence | Élevé (coutures) |
| Jeter les frames redondantes | Vider la file d'affichage (idée PASync) | Moins d'attente en file, surtout à haute cadence | Moyen à élevé (coutures) |
| Pertes | `DECODER_CAPS=4` pour l'invalidation d'images de référence en HEVC (action 14) | Moins d'images clés après une perte ; risque d'artefacts | Une ligne |
| Réglages Apollo | Un par un (action 10), limite de fps du jeu, `fec_percentage` | 1 à 3 ms | Faible |
| AV1 | Si le GPU de l'hôte sait l'encoder | Débit −20 à −30 % à qualité égale | Faible |

### 9.2 Avec notre propre Apollo (déployé par HostCompanion)

Ces pistes demandent un hôte modifié, donc la réouverture du no-fork (§8). **À évaluer d'abord :
[Vibepollo](https://github.com/Nonary/Vibepollo)**, qui expose déjà un changement de débit à chaud.
Plan de portage et points à adapter : HostCompanion `docs/portage-vibepollo.md`
(branche `docs/portage-vibepollo`).

| Ordre | Piste | Ce qu'on teste | Gain attendu (estimation) | Effort |
|---|---|---|---|---|
| 1 | Bitrate adaptatif en direct | Gradient de délai côté console, débit changé côté hôte (`HostLevers`, §5) | Le plus utile en 4G/5G : évite les files d'attente qui gonflent | Élevé |
| 2 | FEC adaptatif par frame | Redondance selon la taille de la frame et les pertes récentes (idée Tooth) | Moins de gels, moins de débit gaspillé | Élevé |
| 3 | Frames bornées et envoi lissé | Intra refresh, plafond VBV, packet pacing | Moins de pics de taille, donc moins de pertes en rafale | Moyen à élevé |
| 4 | Wi-Fi et 4G/5G en parallèle | Duplication ou répartition des paquets (idée AUGUR) | Masque les trous d'un des liens ; consomme de la data | Très élevé |
| 5 | PyroWave (mode salon, LAN) | Codec à ondelettes intra, Vulkan à vérifier sur Mali | Quelques ms, contre des centaines de Mb/s | Élevé |
| 6 | Format maison | Recherche seulement | Incertain : sans décodeur matériel, risque de faire pire que HEVC | Très élevé |

### 9.4 Fluidité côté console (ajout du 2026-12-16)

FSR (§6) n'améliore pas la fluidité par lui-même : il permet un flux de plus basse résolution,
donc moins de débit, au prix d'un peu de GPU. Les pistes ci-dessous sont à mesurer sur la vraie
console par la part des images en retard ou répétées, avant et après.

| Ordre | Piste | Ce qu'on teste | Limite | Effort |
|---|---|---|---|---|
| 1 | Rythme d'affichage en KMSDRM | Source de vsync / pacer KMS : le frame pacing y est aujourd'hui sans effet (`docs/perf/diagnostic.md`) | Code upstream, risque élevé : seulement si la mesure le justifie | Élevé |
| 2 | Réglages système | Au-delà du Wi-Fi (§9.1) : fréquence CPU fixée pendant le flux, priorité des fils de décodage et d'affichage, suivi de la chauffe | Consommation, chaleur | Faible |
| 3 | Cadence du jeu | Limiter le jeu à la fréquence du flux sur le PC (§9.1) | Réglage par jeu ou côté hôte | Faible |
| 4 | Écran 120 Hz, flux 60 images/s | Attente d'une image en retard (§9.1) | Choix de la dalle | Matériel |
| 5 | VRR | Afficher chaque image dès qu'elle est prête ; étudier le [fork moonlight-qt de Nonary](https://gamestreampro.com/clients) | Prise en charge par la dalle et le pilote RK3588 **non vérifiée** ; pas d'async flip en mainline (VOP2) | Élevé |
| 6 | Frame warp | Déformer la dernière image selon le stick quand la suivante tarde (idée vue côté hôte chez [Rubylight](https://github.com/RamazanKara/Rubylight)) | HUD déformé, réglage propre à chaque jeu ; recherche seulement | Très élevé |

**Génération d'images (frame generation)**

| Variante | Effet | Verdict |
|---|---|---|
| Interpolation sur la console | Attend l'image suivante : ajoute de la latence | Écartée |
| Extrapolation sur la console | Pas d'attente, mais les méthodes repérées ([GFFE](https://dl.acm.org/doi/10.1145/3687923), [Mob-FGSR](https://sites.cs.ucsb.edu/~lingqi/publications/paper_sig24mobfgsr.pdf)) visent un moteur de rendu, pas une vidéo reçue ; artefacts et coût GPU | Recherche seulement |
| Génération sur le PC hôte | Mouvement plus fluide sur écran 120 Hz, réactivité inchangée ; deux fois plus d'images à encoder, transmettre et décoder | Option à essayer pour les jeux calmes |

### 9.3 Cibles par rapport à aujourd'hui (hypothèses)

| Situation (hors jeu et écran) | Aujourd'hui | Cible sans modifier Apollo | Cible avec notre Apollo |
|---|---|---|---|
| Wi-Fi, PC distant, latence typique | ≈ 32 ms (mesure sur PC Fedora) | 25 à 30 ms | 25 à 30 ms |
| 4G/5G, latence typique | non mesuré (supposé 60 à 100 ms) | 55 à 90 ms | 45 à 75 ms |
| Mode salon local | non mesuré (supposé 25 à 35 ms) | 18 à 28 ms | 12 à 20 ms |
| Pires spikes (1 % des frames), à distance | non mesuré (supposé 100 à 300 ms) | à fixer après la référence | moins de 100 ms |

Banc de comparaison : scénarios `netem` (phase 2, §7), jugés sur les percentiles 99 et 99,9 du
délai par frame plutôt que sur la moyenne.

### Références

- [Tooth, FEC par frame (NSDI 2025)](https://www.usenix.org/system/files/nsdi25-an.pdf)
- [LADR, pertes en cloud gaming (NSDI 2026)](https://www.usenix.org/system/files/nsdi26-wang-jing.pdf)
- [AUGUR, multipath (NSDI 2024)](https://www.usenix.org/conference/nsdi24/presentation/zhou-yuhan)
- [PASync, ordonnancement d'affichage (NOSSDAV 2026)](https://dl.acm.org/doi/10.1145/3798065.3798067)
- [ACE, rafales d'envoi (SIGCOMM 2025)](https://datatracker.ietf.org/doc/slides-123-iccrg-ace-sending-burstiness-control-for-high-quality-real-time-communication/)
- [GRACE, codec neuronal résistant aux pertes (NSDI 2024)](https://arxiv.org/abs/2305.12333)
- [PyroWave](https://themaister.net/blog/2025/06/16/i-designed-my-own-ridiculously-fast-game-streaming-video-codec-pyrowave/)

---

## 10. Profils automatiques et changements en direct (ajout du 2026-12-16)

### 10.1 Règle retenue par Coco

**Aucune coupure volontaire en pleine partie.** Tant qu'un réglage ne peut pas changer en direct,
il reste tel quel jusqu'à la prochaine session. Si le flux s'effondre, la coupure est subie : figer
la dernière image, reprendre seul, et profiter de la reprise pour repartir sur de meilleurs réglages.

### 10.2 Trois étapes

| Étape | Ce qui change en direct | Prérequis |
|---|---|---|
| Aujourd'hui | Rien côté hôte : bien choisir au lancement, la console absorbe les variations | Aucun |
| Vibepollo | Débit (`GET /bitrate`) | Portage (HostCompanion `docs/portage-vibepollo.md`, branche `docs/portage-vibepollo`) |
| Notre fork hôte | Images par seconde, puis résolution | Réouverture du no-fork (§8), message « changer de réglages » avec repli si un côté l'ignore |

Résolution en direct : le jeu et l'écran virtuel gardent leur taille ; l'hôte réduit l'image avant
l'encodage et la console l'agrandit (§6). L'encodeur repart sur une image clé. **À prouver d'abord
par un prototype : le décodeur du RK3588 suit-il sans réinitialisation visible ?** Le codec, lui,
reste choisi au lancement.

### 10.3 Arbre de décision des profils auto (proposition, non validée)

Le réseau fixe ce qui est possible, le type de jeu ce qu'on privilégie.

```
AVANT le lancement
├─ Jeu nerveux (tir, combat, course) → réactivité
├─ Jeu posé (RPG, stratégie, récit)  → image
├─ Inconnu                           → équilibré
└─ Réseau (mesure + mémoire des parties précédentes)
     ├─ Très bon → résolution native, haut débit
     ├─ Moyen    → nerveux : moins de résolution, mêmes images/s ; posé : l'inverse au besoin
     └─ Mauvais  → 720p ou moins + upscaling
PENDANT la partie (baisser vite, remonter lentement)
├─ Arrivée irrégulière → tampon plus grand (surtout jeu posé)
├─ Saturation          → baisser le débit (Vibepollo)
├─ Pertes              → plus de correction d'erreurs (hôte modifié)
└─ Coupure             → figer la dernière image, reprendre seul
APRÈS la partie
└─ Retenir ce qui a tenu, par jeu et par réseau
```

Type de jeu : genres détaillés (IGDB), petite liste corrigée à la main, mémoire des parties.

Ordre de construction : mesurer en jeu ; type de jeu au lancement ; tampon adaptatif ; débit en
direct. « Zéro lag spike » ne peut pas être garanti : on vise des saccades rares et courtes.
