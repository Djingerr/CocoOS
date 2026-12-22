# Plan « friction zéro » : lancer et quitter un jeu sans jamais voir le PC

2026-12-14. Phase 1 commitée et déployée le 14/12 ; une partie des phases 2 et 4 faite le 15/12 (§0) ; phases 2 à 4 : proposition. Niveaux de preuve : **[M]** mesuré (journaux console,
Companion et Steam), **[V]** lu dans le code, **[H]** hypothèse ou estimation.

## 0. Fait la nuit du 14 au 15/12 (mesuré avec `scripts/dev/auto-launch.sh`)

`scripts/dev/auto-launch.sh "Garry's Mod" gmod.exe 5 3` lance de vrais jeux sans manette
(`COCOOS_AUTOLAUNCH`), les ferme par SSH, puis donne le rapport de friction. **[M]**

| GMod | A → prêt | A → image | A → jeu | PC vu (lancement / sortie) |
|---|---|---|---|---|
| avant (22:29, 22:33) | 0,2 s | 3,8 s | 6,8 à 7,8 s | 0,0 / 0,0 à 0,1 s |
| après (5 lancements) | 0,1 à 0,4 s | 3,8 à 4,7 s | **5,9 à 6,6 s** | 0,0 / 0,1 à 0,2 s |

- **Lanceur `HostCompanion.Start.exe`** (HostCompanion `b931383`) : Apollo ne lance plus un second
  `Playnite.DesktopApp.exe --start` (0,7 s avant que Playnite reçoive l'ordre) mais un exe .NET
  Framework de 6 Ko qui passe l'ordre au Companion par un pipe, puis au plugin (START_GAME).
  Mesuré : 72 ms. Sans Companion, repli sur `Playnite --start`.
- **Vraies demandes de Steam** (HostCompanion `81045e3`, CocoOS) : `steamWaiting` lu dans
  `logs\console_log.txt` (attente sans suite depuis 1,5 s) ; la console lève le rideau seule. Aucune
  fausse alerte sur GMod ; **jamais vu sur une vraie demande** (contrat de licence à trouver).
- **Ouvrir le flux sans attendre l'animation : écarté.** Mesuré : après « ouverture du flux », le fil
  de l'interface se fige 136, 272, 76 et 51 ms (test du décodeur, `gc()` de `StreamSegue.qml`, code
  amont). Pendant l'animation d'ouverture, ce seraient des saccades visibles ; on garde le flux après
  elle (gain perdu : ~1 s). À revoir si ces blocages quittent le fil de l'interface.
- Reste côté PC, non fait (Apollo intouchable sur DJINGER) : Apollo refait le tour de ses encodeurs
  à chaque partie (`Encoder reenumeration is required`, 0,64 s), parce qu'il crée un écran virtuel
  neuf. Fait le 15/12 avec l'accord de Marco (`encoder = amdvce`, Apollo redémarré) : la recherche
  ne teste plus que l'encodeur AMD, ~0,47 s ; GMod A → jeu 5,5 à 6,3 s sur 3 lancements. **[M]**

## 1. Ce qui se passe aujourd'hui

### 1.1 Le flash Steam au lancement : la console lève le rideau toute seule

| Lancement GMod (14/12) | Rideau levé | GMod au premier plan | PC visible |
|---|---|---|---|
| 09:46 | 09:46:34,1 | 09:46:36,5 | ~2,4 s |
| 09:49 | 09:49:40,6 | 09:49:42,0 | ~1,4 s |
| 09:50 | 09:51:04,0 | 09:51:05,3 | ~1,3 s |

**[M]** (horloges des deux machines concordantes à ~0,2 s près). Les trois fois, motif « fenêtre de
Steam persistante ».

- La fenêtre ordinaire de Steam est au premier plan **dès READY**, avant que GMod soit lancé. **[M]**
- `GameWatch` appelle `SteamPrompt` tout process Steam au premier plan. **[V]** La console prend donc
  l'état normal du PC pour une demande à l'utilisateur.
- Le correctif « cinq relevés de suite » ne pouvait pas marcher : Steam reste devant environ 6 s.

### 1.2 À la fermeture : on attend Playnite au lieu de regarder la fenêtre

| Fermeture | Steam devant → `TEARDOWN` | Puis |
|---|---|---|
| 09:46 | 1,22 s | relevé console (≤ 250 ms) + fondu 250 ms : ~1,6 s visibles |
| 09:51 | 0,06 s | quasi invisible |

**[M]** La fenêtre du jeu disparaît avant ses process. Le correctif `c7999d1` (1 s après le dernier
process, non déployé) ne suffirait donc pas.

### 1.3 Deux secondes perdues à chaque lancement

`ApolloManager` appelle `https://localhost:47990`. Apollo n'écoute qu'en IPv4 ; sur DJINGER, `::1`
met **2,05 à 2,27 s** à refuser la connexion, et .NET essaie les adresses l'une après l'autre. D'où
`ARMING` = 2,05 s à chaque fois, et parfois 2,07 s entre `TEARDOWN` et `IDLE` (27 ms quand la
connexion est réutilisée). **[M]** pour les durées, **[H]** pour le lien .NET, confirmé si `ARMING`
tombe sous 100 ms après le correctif.

### 1.4 Budget d'un lancement (A → jeu à l'écran : 7,4 à 8,8 s) **[M]**

| Étape | Durée |
|---|---|
| A → READY | 2,2 s (dont ~2,05 s de `::1`) |
| READY → première image | 2,1 à 2,4 s |
| première image → GMod au premier plan | 2,6 à 3,7 s |
| premier plan → « jeu à l'écran » | 0,5 s (stabilité 300 ms + relevé 250 ms) |

### 1.5 Acquis

Le correctif de fermeture a tenu dans les deux ordres ce matin : Companion en premier (09:46) et
Apollo en premier (09:51), l'accueil est resté ouvert. **[M]**

## 2. La règle qui vaut pour tous les jeux

> **Le rideau ne se lève que sur la preuve que le jeu est à l'écran. Il retombe au premier doute.**

Aujourd'hui il se lève sur des indices ambigus (Steam devant) et retombe sur une confirmation tardive
(process mort). On inverse les deux. Aucune liste par jeu, aucun réglage par jeu.

## 3. Phases

### Phase 1 — Plus de Steam (environ 1 jour, un déploiement DJINGER)

(22/12 : « Companion muet » et « 45 s » levaient encore le rideau sur le bureau, vu en vrai 10 s sur un PC tout juste
démarré ; supprimés, et l'idée 4.2.6 est faite : pas de levée sur une image noire ou unie, 5 s au plus.)

1. **Console** : supprimer la levée sur `steamPromptStable()` (`streammenu.cpp`, `sessionTick`). Restent
   : jeu à l'écran, menu Home, Companion muet, 45 s. Après 8 s sans jeu et avec Steam devant, afficher
   « Le PC attend peut-être une réponse — A pour voir » : c'est l'utilisateur qui lève.
2. **Companion** : `localhost` → `127.0.0.1` (une ligne).
3. **Companion** : champ `gameOnScreen` dans `/v1/session` (état en direct, `gameVisible` reste tel
   quel). Faux dès qu'aucune fenêtre du jeu n'est visible et que Steam ou le bureau est devant.
   `protocol.md` d'abord.
4. **Console** : `gameOnScreen` faux → **coupe franche** au rideau, sans fondu. Réversible : s'il
   revient, on relève ; si `TEARDOWN`, on quitte le flux.

Risque : une vraie demande (contrat de licence) n'apparaît qu'au bout de 8 s, sur appui. La phase 2
le supprime.

### Phase 2 — La vérité donnée par Windows et par Steam (2 à 3 jours)

- **Événements au lieu de relevés** : `SetWinEventHook` (premier plan, fenêtre montrée, cachée,
  détruite) côté PC ; requête longue `GET /v1/session?wait=` côté console. Gain ~0,4 s à
  l'apparition, ~0,4 s à la disparition. **[H]**
- **Journal de Steam** (`logs/console_log.txt`) : il dit `LaunchApp waiting for user response to …`
  puis `continues with user response`. Une attente de plus de 1,5 s sans suite = vraie demande, le
  rideau se lève seul. Contrat de licence, conflit cloud, choix d'option de lancement, quelle que
  soit la langue. **[M]** pour le format, sur GMod seulement (attentes automatiques < 1 s).
  Le lire par sa taille : la date du fichier n'est pas à jour. Format non garanti par Valve : s'il
  change, on retombe sur la phase 1.
- **Jeux hors dossier d'installation** (émulateurs, lanceurs tiers) : reconnaître aussi les process
  descendants du lancement. Sans cela, un jeu fenêtré de ce type attend les 45 s. **[H]**

### Phase 3 — Le rideau des deux côtés (3 à 5 jours, prototype d'abord)

Le Companion pose sur l'écran virtuel une **fenêtre noire** plein écran, au-dessus de Steam et du
bureau, sans prendre le focus (`TOPMOST`, `NOACTIVATE`). Il la retire dès qu'une fenêtre du jeu
existe et la repose quand elle disparaît. Même si la console se trompe ou si une image arrive en
retard, le flux ne contient que du noir. Indépendant du magasin et du jeu ; couvre aussi les
notifications Windows (une s'est invitée à 09:46:41 **[M]**).

À valider avant d'adopter : plein écran exclusif, anti-triche, lanceur externe (GTA V). La fenêtre
meurt avec le Companion et a un délai maximal : une panne rend le PC visible, jamais un écran noir
définitif.

### Phase 4 — Aller plus vite

- **Démarrer le jeu sans attendre** : l'écran virtuel est actif à 09:46:31,4 et Steam ne commence
  qu'à 09:46:34. **[M]** Mesurer ce que coûte `Playnite --start`, puis lancer par le pont Playnite
  déjà ouvert dès que l'écran est prêt. Gain 1 à 2 s. **[H]**
- Cible après phases 1, 2 et 4 : **~4 s** de A au jeu au lieu de ~8. **[H]**
- Plus tard, en essai seulement : ouvrir le flux quand le curseur se pose sur un jeu. Gagne ~2 s mais
  éteint l'écran réel du PC sans qu'on ait rien demandé.

## 4. Fluidité et rendu de CocoOS

### 4.1 À corriger

| # | Constat | Proposition | Preuve attendue |
|---|---|---|---|
| R1 | Le fond de l'accueil dérive en boucle (`BackdropLayer`, 60 s l'aller) : la scène est redessinée à chaque image. Un échantillon de 6 s donne 35 % d'un cœur (**[M]** une seule fois, à refaire) | dérive figée après 10 s sans manette, ou avancée à 20 Hz | CPU au repos < 5 % |
| R2 | Chaque pas d'un fondu en jeu repeint une surface plein écran (16 Mo en 2560×1600) **[V]** | chronométrer d'abord ; si > 8 ms, moins de pas ou surfaces partielles | aucune image de fondu > 16 ms |
| R3 | Démarrage à froid : image la plus longue 177 à 228 ms **[M]** | `qmlprofiler`, différer les pages non visibles | < 50 ms |
| R4 | 0,5 Go au repos, pic 1,2 Go ; `tst_ConsoleHome` dépasse 6 Go **[M]** | RSS sur 20 lancements, puis chercher la fuite | RSS stable |
| R5 | « Quitter » depuis l'accueil : ~8 s, puis une seconde demande refusée (409, 09:50:31) **[M]** | l'accueil marque le jeu « en fermeture » et reste utilisable | une seule demande |

### 4.2 Idées pour l'effet « console »

1. **Le jeu se replie dans sa jaquette.** À la sortie, la dernière image du jeu rétrécit jusqu'à sa
   tuile de l'accueil (la capture d'image existe déjà). La fermeture du PC se cache derrière une
   animation qui a du sens.
2. **La jaquette s'ouvre sur le jeu.** Le trajet inverse au lancement.
3. **Une barre qui dit vrai.** Étapes réelles (cloud, shaders, ouverture) et durée habituelle de ce
   jeu : la barre finit quand le jeu arrive.
4. **Raccord invisible.** En phase 3, le PC affiche la même illustration que le rideau de la console :
   un rideau levé trop tôt ne se voit pas.
5. **Arrivée sentie.** Une courte vibration avec le son « prêt ».
6. **Ne pas lever sur du noir.** Beaucoup de jeux ouvrent une fenêtre noire pendant quelques
   secondes : attendre la première image non noire (3 s au plus).

## 5. Mesurer, sinon on devine

**Rapport de friction** (`scripts/dev/launch-report.py`, une demi-journée, à faire avec la phase 1) :
fusionne le journal console et celui du Companion et donne par lancement : A → READY → image → rideau,
**secondes de PC visible** au lancement et à la sortie. C'est ce qui a été fait à la main ici.

Critère d'arrêt, sur 20 lancements et sorties :

- PC visible : 0 s (contrôlé par le rapport, confirmé au téléphone en 240 images/s) ;
- A → jeu : ≤ 5 s pour GMod ; sortie → accueil : ≤ 1 s ;
- matrice : GMod (lanceur intermédiaire), un jeu Steam sans bordure, un plein écran exclusif, un jeu
  avec anti-triche, un à lanceur externe, un Epic ou GOG, une demande Steam réelle, un jeu qui plante
  au démarrage.

Limite honnête : on ne peut pas essayer « tous les jeux ». La garantie vient de la règle du §2 ; la
matrice vérifie les familles de comportements.
