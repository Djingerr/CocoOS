# Diagnostic performance et stabilité — CocoOS

Date : 2026-12-11 · branche `console-ui` · lecture seule, aucun code modifié.

Niveaux de preuve : **[V]** lu dans le code · **[D]** déduit · **[H]** à mesurer sur la cible.
Chemins relatifs à `CocoOS/`. `MCC` = `moonlight-common-c/moonlight-common-c/src`,
`FF` = `app/streaming/video/ffmpeg.cpp`, `R/` = `app/streaming/video/ffmpeg-renderers/`,
`SM` = `app/gui/console/backend/streammenu.cpp`.

## 1. Résumé

1. « TOTAL 38 ms » = RTT complet 25 + encodage PC 10,2 + décodage 2,4. Réception, file et rendu n'y sont pas. **[V]**
2. Estimation vidéo plus juste : RTT/2 12,5 + encodage 10,2 + réception 0,7 + décodage 2,4 + file 0,1 + rendu 6,1 ≈ **32 ms**, hors jeu et écran. **[D]**
3. Les deux gros postes sont le réseau et l'encodage du PC, pas la console.
4. Les mesures viennent très probablement du PC de dev (GPU Intel), pas de l'Orange Pi. Elles ne disent rien du RK3588. **[D]**
5. Le flux demandé fait 3414×2134 pour un écran 2560×1600 : bug de calcul, 1,78 fois trop de pixels. **[V]**
6. **Gain n° 1** : corriger la résolution native (quelques ms sur encodage et rendu). **[H]**
7. **Gain n° 2** : l'encodage hôte (réglages Apollo, marge GPU, 1440p sur TV 4K) : 1 à 5 ms. **[H]**
8. **Gain n° 3** : sur la cible, affichage KMS direct et écran à 120 Hz s'il le permet : jusqu'à une image d'attente en moins. **[H]**
9. Pics de 72 ms : cause non établie. L'économie d'énergie ou les scans Wi-Fi sont plus plausibles qu'une saturation. **[H]**
10. Plus urgent que la latence : une coupure de plus de 10 s n'a ni reconnexion ni écran console, et le menu devient invisible pendant le gel. **[V]**

### Décisions de Coco (2026-12-11) et avancement

- Les mesures viennent du PC Fedora, pas de l'Orange Pi. Le « 4 libellés / 5 valeurs » : fausse alerte.
- Source de vérité des coutures : `.agents/seams.txt`, **liste figée** (voir §7).
- Apollo reste non modifié : le débit adaptatif en cours de partie est reporté jusqu'au test 10 / 40 Mb/s.
- Cible : noyau standard (V4L2) ; noyau Rockchip accepté en repli pour le prototype, derrière une
  abstraction pour pouvoir revenir au standard.
- Ordre : **priorité 1 = coupure et gel** (fait), puis phase 0 (H1 à H3), puis phase 1 en commençant
  par la résolution.

| Priorité 1 | Commit | Preuve |
|---|---|---|
| Menu en jeu visible pendant un gel | `88b38576` | build ; coupure réelle à essayer (H6) |
| Écran « Connexion interrompue » après 2 s sans image | `d6ac9d7a` | build, rendu au harnais ; H6 |
| Jamais de dialogue de bureau ; l'écran d'échec reste | `fc72225a` | `test_5c2`, `test_5c3` |
| Reconnexion automatique (4 s, 15 tentatives) | `a43506ef` | `test_5c4` à `5c6`, suite 19/19 ; H6 |

Reste visible d'origine upstream : les bulles d'avertissement au lancement (`StreamSegue.qml`) et le
texte « Slow connection to PC » (action 8, phase 1).

### Mesures H1 (2026-12-11, PC Fedora, menu de Counter-Strike 2, 40 Mb/s, 3 min par flux)

Wi-Fi inutilisable pendant l'essai (ping vers le routeur jusqu'à 7,4 s, 81 à 96 % d'images
perdues) : seuls les temps mesurés par image restent lisibles.

| Image | Encodage PC moy. | Décodage | Rendu |
|---|---|---|---|
| 1920×1080 (1 flux) | 4,0 ms | 0,9 ms | 1,4 ms |
| 3414×2134 (2 flux) | 9,7 et 10,1 ms | 1,5 ms | 1,3 à 1,9 ms |

**L'encodage hôte suit la résolution** : c'est le « avant » de l'action 1. Décodage et rendu sont à
reprendre sur un réseau stable (2 à 10 images/s reçues). H2 n'a pas été lancé.

## 2. Cartographie du pipeline

```
UDP/RTP vidéo
 └ thread VideoRecv (MCC/VideoStream.c) : recv par paquet, déchiffrement
    └ RtpvAddPacket (MCC/RtpVideoQueue.c) : FEC Reed-Solomon, aucun tampon anti-gigue
       └ reassembleFrame (MCC/VideoDepacketizer.c) → decodeUnitQueue (15 ; débordement = purge + IDR)
 └ thread FFDecoder (FF : decoderThreadProc / submitDecodeUnit), modèle « pull »
    send_packet → receive_frame ; SDL_Delay(2) sur EAGAIN
    └ StreamMenu::offerFrame (console) → Pacer::submitFrame
 └ Pacer (R/pacer/pacer.cpp) : file de rendu (max 3) → thread PacerRender → renderFrame
 └ DrmRenderer : DMA-BUF → drmModeAddFB2 → commit atomique → plan KMS
   EGLRenderer : DMA-BUF → EGLImage → quad GLES → swap (→ compositeur)
   SdlRenderer : copie CPU vers texture
```

**Pendant le flux, Qt est suspendu** : `Session::exec` tient le thread principal avec une boucle SDL
et la fenêtre QML est cachée. Aucune composition QML. Menu, statistiques et bannières sont peints par
QPainter (`streampainter.cpp`) sur un minuteur SDL puis envoyés à `OverlayManager`. **[V]**

### Décodeur et renderer sur RK3588

Choix dans `FFmpegVideoDecoder::initialize` (`FF`). Il dépend du FFmpeg installé sur la cible, fixé
nulle part dans le dépôt :

| FFmpeg de la cible | Chemin attendu **[D]** |
|---|---|
| Patché `v4l2request` (noyau mainline) | `hevc` + hwaccel DRM → `DrmRenderer`, DRM_PRIME |
| `ffmpeg-rockchip` (noyau vendor, MPP) | `hevc_rkmpp` → `DrmRenderer`, DRM_PRIME |
| Paquet de distribution standard | `hevc_v4l2m2m` vise les décodeurs *stateful* → repli **logiciel**, silencieux |

Le **zero-copy DMA-BUF vers un plan KMS existe déjà** (upstream) et ne demande aucun code. Il exige :
build avec libdrm, décodeur en DRM_PRIME, EGLFS + KMSDRM sans compositeur (`app/main.cpp`), DRM
master, pilote atomique, un plan NV12 accepté. ARM est considéré « GPU lent » (`app/wm.cpp`), donc le
plan direct est préféré à EGL. Sous cage ou gamescope, on repasse par EGL. **[V]** pour le code, **[H]**
pour le matériel.

Menu en jeu en KMS direct : il faut des plans ARGB8888 au-dessus du plan vidéo, sinon il est
**invisible**. À vérifier sur la carte (`modetest -p`). **[V]/[H]**

## 3. Audit de l'instrumentation

### Calcul de chaque métrique (code : `SM`, `FF`)

| Métrique | Ce que c'est réellement | Limite |
|---|---|---|
| PING / RTT act. | RTT ENet **lissé** (gain 1/8), ping fiable toutes les 100 ms | pas un RTT brut |
| RTT moy/min/max/écart-type | sur ce RTT lissé, **échantillonné 1 fois par seconde**, 60 s | extrêmes et σ sous-estimés |
| GIGUE | `roundTripTimeVariance` d'ENet | variation du RTT, **pas** la gigue vidéo |
| Pics de RTT | secondes ≥ moyenne + max(10 ms, 3σ) | σ inclut les pics, le seuil monte avec eux |
| Gels du flux | fenêtres ≥ 1,5 s | un gel < 0,5 s n'est jamais vu |
| Encodage PC | `frameHostProcessingLatency` : de la présentation de l'image par Windows au thread d'envoi (lu dans Apollo `master`) | capture + conversion + encodage + file, pas NVENC seul ; hors FEC et envoi |
| Réception d'une image | premier paquet → image réassemblée | reflète surtout la cadence d'envoi du PC, pas le trajet |
| Décodage | mise en file → sortie d'`avcodec_receive_frame` | inclut un sondage `SDL_Delay(2)` ; en VAAPI, surtout la soumission |
| File avant affichage | sortie décodeur → début `renderFrame` | — |
| Rendu | début → retour de `renderFrame` | mêle attente du décodage, dessin et attente d'affichage |
| Perdues affichage | `pacerDroppedFrames` | les rejets à l'entrée d'une file pleine **ne sont pas comptés** (`R/pacer/pacer.cpp:415`) |
| Débit | octets vidéo, moyenne ≈ 2,5 s | hors FEC, en-têtes, audio |

### TOTAL

`view.total = qRound(lastRtt + encode + decode)` (`SM:2132`) : 25 + 10,2 + 2,4 = 37,6 → 38. **[V]**
Ce n'est ni une latence vidéo (RTT compté entier) ni un « bouton → écran » (il manque le jeu,
l'affichage et le rendu). Il mélange en plus un RTT instantané et des moyennes sur 2 s.

### Bug d'alignement « 4 libellés pour 5 valeurs »

**Non reproduit.** Libellés et valeurs sont ajoutés par paires et peints au même index
(`SM:2206-2221`) : 5 libellés, 5 valeurs, dont la première porte deux nombres (« moy. / max »).
Rendu hors arbre aligné en 1920×1080 et 1280×800. **L'attribution des valeurs est correcte** : encodage
10,2/10,4 · réception 0,7 · décodage 2,4 · file 0,1 · rendu 6,1. Si le décalage est visible à l'écran,
une photo ou capture est nécessaire (question 2). Aucun correctif proposé en l'état.

### Métriques manquantes

| Ajout | Où | Contrainte |
|---|---|---|
| Journal CSV par seconde (préalable à tous les critères P95) | `SM::updateWindow` | console |
| Intervalle entre images (P95, max), vrais gels, gradient de délai | `SM::offerFrame`, avec `frame->pts` | console |
| RTT lu à chaque image au lieu de 1 Hz | `SM::offerFrame` + `LiGetEstimatedRttInfo` | console |
| Rejets silencieux (par différence), files en attente (`LiGetPendingVideoFrames`, audio) | `SM` | console |
| Signal Wi-Fi par seconde, à corréler aux pics | `systemstatus.cpp` → `SM` | console |
| Attente des entrées manette dans la file SDL | `app/streaming/input/gamepad.cpp` | couture admise, hors des 3 |
| Attente vsync séparée ; présentation réelle par page-flip | `R/eglvid.cpp`, `R/drm.h` | **upstream nouveau** : à éviter, utiliser `strace -T -e ioctl` ou les traces `drm:` |
| FEC vidéo récupérée | `MCC` (compteur jamais incrémenté côté vidéo) | **upstream nouveau** : ne pas l'afficher |
| Bouton → écran | impossible en logiciel seul | caméra 240 fps |

Corrections d'affichage proposées (console) : renommer TOTAL « Vidéo estimée » et le calculer par
RTT/2 + encodage + réception + décodage + file + rendu sur une même fenêtre ; renommer « Gigue » en
« Variation RTT ».

## 4. Analyse de la latence

### Réseau (25 ms de RTT)
Distance et accès : non réductible côté code. Tailscale est direct. La route est vue comme VPN, donc
paquets de 1024 octets et mode « distant » (`app/streaming/session.cpp:1692-1696`) : sain pour un MTU
Tailscale de 1280, **ne rien changer**. **[V]**
Les valeurs max de 72 ms (RTT) et 50 ms (variation) sont lissées : elles correspondent par exemple à
une retenue du lien de 200 à 250 ms. **[D]**
Leviers console (système) : `wifi.powersave=2`, pas de scan de fond, `net.core.rmem_max` à 4 Mo (le
socket demande ~2 Mo, Linux plafonne en silence).

### Encodage PC (10,2 ms)
Apollo est déjà réglé près du minimum par défaut (preset P1, VBV d'une image, sans AQ spatial). **[V]**
Avant de régler : comparer le même contenu en 1080p et 2134p. Temps stable = coût fixe (capture,
horloges GPU) ; temps qui monte = encodeur ou conversion. Journal Apollo avec `min_log_level = debug`.

Réglages hôte à essayer, un à la fois (NVIDIA) :

| Réglage | Conseil |
|---|---|
| Limite d'images/s du jeu (GPU < ~90 %) | souvent le plus efficace **[H]** |
| `nvenc_twopass` (défaut `quarter_res`) | essayer `disabled` ; 1 à 3 ms **[H]**, risque de dépassements de débit |
| `nvenc_preset=1`, `nvenc_vbv_increase=0`, `nvenc_spatial_aq` désactivé, `nvenc_latency_over_power` | défauts, vérifier qu'ils n'ont pas été changés |
| `capture` (`ddx` / `wgc`), `adapter_name` | A/B ; même GPU pour capture, écran virtuel et encodeur |
| `fec_percentage` (20) | garder en Wi-Fi/5G. Apollo applique sa valeur, pas les 5 % demandés par le client en 4K |

AMD : `amd_usage=ultralowlatency`, `amd_quality=speed`, `amd_vbaq=disabled`. Intel :
`qsv_preset=veryfast`. Chaque changement demande un redémarrage d'Apollo, **qui ferme le jeu**.

### Réception (0,7 ms) et file (0,1 ms)
Négligeables. Le FEC et le réassemblage ne sont pas un sujet sans pertes.

### Décodage (2,4 ms)
Chiffre du PC. Sur RK3588, les valeurs publiées vont de ~4 ms (1440p) à ~8 ms (4K), pile vendor,
un seul témoignage ; aucune mesure mainline trouvée. **[H]** `SDL_Delay(2)` peut ajouter jusqu'à
2 ms (`FF`, upstream : ne pas toucher avant mesure).

### Rendu (6,1 ms)
- Sur le PC, sous Wayland, le swap interval est à 0 : ce n'est pas une attente vsync, surtout
  l'attente de la fin du décodage matériel puis l'import et le dessin EGL. **[D]**
- Sur la cible en KMS direct, le commit atomique est **bloquant** (`R/drm.h:641`) : le « rendu »
  inclura 0 à 16,7 ms d'attente de vblank à 60 Hz. Ce sera normal. **[V]/[D]**
- **Frame pacing sans effet en KMSDRM** (pas de source vsync). En mainline, VOP2 n'a pas
  d'async flip : « VSync désactivé » n'a pas d'effet non plus. **[V]** (sources noyau)
- Leviers sans code : écran à 120 Hz ; `MATCH_DISPLAY_MODE_TO_VIDEO=0` pour éviter les changements de
  mode de la TV. Un commit non bloquant ou un pacer KMS : upstream, risque élevé, seulement si la
  mesure le justifie.

### La résolution « 2134p »
`ConsoleHome.qml:1737-1738` et `:2015-2016` calculent `Screen.width × devicePixelRatio` ; avec
l'échelle fractionnaire de KDE, le ratio rapporté est 2 alors que l'échelle est 1,5. Le profil
enregistré du jeu garde ensuite 3414×2134. Correctif : `SystemProperties.getNativeResolution(0)`
(déjà chargé par `main.qml`), puis réinitialiser le profil. Sous EGLFS (ratio 1) le bug ne devrait
pas apparaître : le gain vaut pour les mesures actuelles, pas forcément pour la cible. **[D]**

### Garder la 4K sur TV
Dans l'ordre : flux 1440p ou 1080p et mise à l'échelle **gratuite** par le plan VOP2 ou par la TV
(profils `quality` ≤ 1440p et `balanced` ≤ 1080p, déjà là). FSR obligerait à passer par le GPU, donc
à perdre le plan direct, pour peut-être 8 à 16 ms en 4K (extrapolation). AV1 : décodé par le RK3588,
réduit le débit mais pas le temps d'encodage. Prérequis TV : le HDMI 4K60 en mainline demande le
noyau 7.4 (non publié) ou un 7.3 avec rétroportage ; sortie 4:2:0 en 7.3 à vérifier. **[H]**

## 5. Stabilité

| Gravité | Constat | Détail |
|---|---|---|
| Élevée | Aucune reconnexion | ENet abandonne vers 10 s → `SDL_QUIT`. Après un flux établi, `ConsoleHome.qml:1534-1540` appelle `endLaunch()` sans vider le texte : dialogue de bureau « Connection terminated ». **[V]** |
| Élevée | Gel muet | `checkHealth` et la copie d'image ne tournent qu'à l'arrivée d'images. Sans image : pas de bannière ; et si aucun overlay n'était affiché, le menu Home capte la manette **sans s'afficher**. **[V]** |
| Élevée (coût **[H]**) | Overlays plein écran | une bannière ou le volume créent une image à la taille de l'écran, peinte et envoyée toutes les 16 ms d'animation (`streampainter.cpp:2284-2300`, `R/drm.cpp`) : 33 Mo par image en 4K, au pire moment. **[V]** |
| Moyenne | Fuite d'une `Session` par partie | les fermetures connectées capturent `session` ; `session = null; gc()` ne suffit pas. Mécanisme reproduit sur un objet QML équivalent (50 conservés sur 50), effet dans l'application **[D]**. |
| Moyenne | Aucun amortissement des pics | trou puis rafale en partie jetée sans être comptée ; audio sans pré-remplissage (coupure probable à 70 ms). Correctif = phase 3 de `docs/stream/STREAM-OPTIMISATION.md`, upstream. |
| Moyenne | Chaque perte coûte une image clé | pas d'invalidation d'images de référence sur le chemin DRM. Essai sans code : `DECODER_CAPS=4` (HEVC). Risque d'artefacts. **[V]/[H]** |
| Faible à moyenne | HDMI à chaud | aucun traitement ; un commit atomique en échec est seulement journalisé. À essayer avant de coder. **[H]** |
| Faible | Divers | bannière anglaise upstream « Slow connection to PC » en doublon ; lecture batterie et son d'alerte sur le thread décodeur ; capture du fond de menu sur ce même thread. |

Sain : erreurs de décodeur (20 échecs → décodeur recréé), micro sur son propre thread, keepalive de la
WebSocket Companion, aucun minuteur QML actif pendant le flux.

Couleurs (hors perf, mainline) : CocoOS demande du BT.601 à l'hôte faute de propriété
`COLOR_ENCODING`, alors que VOP2 applique du BT.709. Contournement : `COLOR_SPACE_OVERRIDE=1`. **[V]**
côté CocoOS, lu dans le noyau pour VOP2, à confirmer à l'œil.

## 6. Débit adaptatif

**À chaud : impossible avec l'Apollo d'origine.** Le débit est lu à l'ouverture de session ; aucun
message de débit dans `moonlight-common-c`. Les PR Apollo
[#1247](https://github.com/ClassicOldSong/Apollo/pull/1247) et
[#1267](https://github.com/ClassicOldSong/Apollo/pull/1267) sont fermées sans fusion. Le fork
[Vibepollo](https://github.com/Nonary/Vibepollo) expose `GET /bitrate?bitrate=<kbps>` (certificat
client) ; une hausse force une image clé, une baisse non.

| Possible côté client seul | Exige l'hôte |
|---|---|
| Mesurer : gradient de délai par image (meilleur signal), RTT ENet | Changer le débit pendant la partie |
| « Auto » au lancement : palier choisi selon les sessions précédentes sur ce réseau | Adopter Vibepollo, ou patcher Apollo (fin du « no-fork ») |
| Relance par *resume* avec un autre débit : coupure de 1 à 3 s, **pas invisible** | |

Passer par HostCompanion ne suffit pas : Apollo ne relit sa configuration qu'au redémarrage, qui ferme
le jeu. Et `POST /api/config` remplace tout le fichier.

**Recommandation** : ne pas construire le contrôleur maintenant. Les mesures (0 perte, ~70 Ko reçus en
0,7 ms) ne montrent pas de saturation **[D]**. D'abord le capteur en observation et le test 10 contre
40 Mb/s avec un ping parallèle vers la box. Si les pics ne dépendent pas du débit, le débit adaptatif
n'y changera rien. S'il en dépendent : contrôleur à pente de délai (baisse à ~0,85 × débit reçu,
remontée lente), avec support hôte.

### Fork d'Apollo synchronisé : non pour l'instant

L'amont bouge à peine (16 commits en un an, dernière stable 0.4.6 de juillet 2025, dernière synchro
Sunshine de septembre 2025, réécriture annoncée dans
[#1512](https://github.com/ClassicOldSong/Apollo/issues/1512)). Le suivre serait facile, mais le
resynchroniser avec Sunshine (1051 commits d'écart) ne l'est pas. Un patch « débit à chaud » NVENC
ferait ~200 lignes ; le coût est ailleurs : build Windows, pilote SudoVDA absent des sources,
installeur HostCompanion, GPLv3, PC de test en Intel et DJINGER intouchable. Un fork ne réduirait pas
les 10,2 ms d'encodage. À rouvrir seulement si : les pics montent avec le débit, un PC local au même
GPU que l'hôte existe, un accès de secours à DJINGER existe, et
[Vibepollo](https://github.com/Nonary/Vibepollo) a été évalué d'abord.

Le gradient par image tient dans `SM::offerFrame` (`frame->pts` et heure locale, mesuré après
décodage), donc **sans nouvelle couture**. La mesure à la réception demanderait une ligne dans `FF`.

## 7. Contraintes upstream : écart à trancher

La limite « 3 coutures » du brief est **déjà dépassée** : 13 fichiers upstream modifiés par rapport à
`1ced9dd9` — `app.pro`, `qml.qrc`, `main.cpp`, `session.cpp`, `ffmpeg.cpp`, `overlaymanager.{cpp,h}`,
`input/{gamepad,keyboard,mouse,input}.cpp`, `input.h`, `README.md`. Tous figurent dans
`.agents/seams.txt`. Ce diagnostic note **C** = console ou système (0 couture), **A** = couture admise
mais hors des 3, **N** = nouveau fichier upstream.

**Règle (Coco, 2026-12-11)** : la liste est figée. Toute nouvelle couture est proposée ici, avec sa
justification et son alternative, **avant** d'être écrite. Coutures nouvelles proposées à ce jour :
**aucune**. Les actions 18 et 19 (N) restent non proposées tant qu'une mesure ne les justifie pas.

## 8. Actions

Les gains en ms sont des estimations **[H]**, à remplacer par les mesures.

| # | Action | Gain | Effort | Risque | Contr. | Vérification |
|---|---|---|---|---|---|---|
| 1 | Résolution native correcte + profil réinitialisé | 1,78× moins de pixels ; quelques ms | très faible | faible | C | log `Video stream is` = écran |
| 2 | Journal CSV + intervalles d'images + RTT par image | diagnostic | faible | faible | C | CSV de 10 min relu |
| 3 | TOTAL et libellés honnêtes | diagnostic | très faible | seuils de couleur | C | somme des lignes |
| 4 | `session.destroy()` sur `readyForDeletion` | stabilité mémoire | très faible | faible | C | RSS sur 20 lancements |
| 5 | Coupure → écran console « Connexion perdue », A Réessayer, 1 relance auto | stabilité | moyen | moyen (rideau) | C | Wi-Fi coupé 15 s |
| 6 | « Connexion interrompue » après 2 s sans image ; garder la dernière image | stabilité | faible | 1 tampon décodeur retenu | C | coupure, menu ouvert et fermé |
| 7 | Recadrer les overlays partiels | évite des saccades en 4K | moyen | ombres rognées | C | temps de peinture, rejets pendant réglage du volume |
| 8 | Désactiver l'avertissement upstream en double | confort | très faible | nul | C | un seul message |
| 9 | Wi-Fi sans économie d'énergie ni scan ; `rmem_max` | pics RTT **[H]** | faible | autonomie | C (image) | ping 20 ms, 10 min, avant/après |
| 10 | Réglages Apollo un par un + limite fps du jeu | 1 à 3 ms | faible | dépassements de débit | hôte | encodage moyen, pertes |
| 11 | TV 4K : flux 1440p, mise à l'échelle VOP2/TV | 3 à 5 ms d'encodage | nul | netteté | C | A/B visuel et overlay |
| 12 | Pile cible : décodeur matériel (A : mainline + `v4l2request` ; B : vendor + rkmpp) | viabilité | élevé | élevé (hors upstream) | C (image) | log décodeur, 30 min sans erreur |
| 13 | EGLFS/KMS direct, 120 Hz si possible | 0 à 16 ms | moyen | plans overlay manquants | C | `modetest -p`, caméra 240 fps |
| 14 | Variables kiosque : `DECODER_CAPS=4`, `COLOR_SPACE_OVERRIDE=1` | pertes ; couleurs | une ligne | artefacts | C | `netem`, mire |
| 15 | Gouverneur CPU `performance` en flux ; GPU laissé en `simple_ondemand` | pics de décodage | faible | batterie | C (image) | P95 avant/après |
| 16 | Mémoire par réseau pour « Auto » (les profils au lancement existent déjà : `StreamProfiles.js`) | stabilité | 2-3 j | faible | C | scénarios `netem` |
| 17 | Débit à chaud | stabilité en 4G/5G | élevé | élevé | hôte + C | seulement si la phase 0 montre une congestion auto-induite |
| 18 | Tampon anti-gigue, audio pré-rempli | fluidité | élevé | latence ajoutée | N | `netem` ; alternative : actions 9 et 16 |
| 19 | Pacer ou commit KMS non bloquant, `SDL_Delay(2)` affiné | ≤ 1 image, ≤ 2 ms | élevé | élevé | N | seulement après mesure ; alternative : action 13 |

## 9. Plan en phases

**Phase 0 — Mesurer sans code (PC actuel).** Actions : tests H1 à H4 ci-dessous.
Validation : un tableau où chaque hypothèse (résolution, pics Wi-Fi, effet du débit, encodage) est
confirmée ou réfutée, avec 10 min de mesure par cas.

**Phase 1 — Correctifs console (actions 1 à 8).**
Validation : flux = résolution de l'écran ; TOTAL égal à la somme à 1 ms près ; RSS qui ne croît plus
sur 20 lancements ; coupure de 15 s → écran console et reprise en un bouton ; menu visible pendant un
gel ; build vanilla et tests inchangés.

**Phase 2 — Hôte et Wi-Fi (actions 9 à 11).** Dépend de la phase 0.
Validation : encodage moyen < 7 ms sur la même scène (objectif, pas une promesse) ; moins d'un pic de
RTT par minute ; 0 perte.

**Phase 3 — Orange Pi (actions 12 à 15).** Dès que la carte est disponible.
Validation : décodeur matériel et plan KMS dans les logs ; décodage P95 < 8 ms à 1080p60 et à la
définition TV ; moins de 0,1 % d'images perdues à l'affichage sur 30 min ; menu en jeu visible ;
bouton → écran mesuré à la caméra (référence de départ).

**Phase 4 — Adaptation (actions 16, puis 17 à 19 si justifiées).**
Validation : sous `netem` (gigue, pertes, débit plafonné), moins de gels que la référence, aucun
changement visible par l'utilisateur.

## 10. Tâches humaines

- **H1** Même scène, 1080p puis 2134p : noter encodage, décodage, rendu.
- **H2** 10 puis 40 Mb/s, 10 min chacun, avec en parallèle un ping vers la box.
- **H3** Économie d'énergie Wi-Fi activée puis coupée (`iw dev <if> get power_save`).
- **H4** Sur le PC hôte : GPU, version d'Apollo, journal debug pendant un jeu, charge GPU et P-state.
- **H5** `mtr` vers l'hôte et débit montant réel.
- **H6** Couper le Wi-Fi 5 s, 15 s, 60 s en jeu ; ouvrir le menu pendant la coupure.
- **H7** Orange Pi : logs « decoder/renderer chosen », `modetest -p`, Wi-Fi intégré fonctionnel avec
  le noyau choisi (point potentiellement bloquant en mainline) ; sinon ou en comparaison, le dongle
  Wi-Fi 6 USB3 prévu par `docs/ai/HARDWARE.md`.
- **H8** Orange Pi : filmer manette et écran à 240 fps ; deux écrans côte à côte avec un chronomètre.
- **H9** TV : mode réellement négocié (4K60, format de sortie), débrancher/rebrancher HDMI en jeu.
- **H10** Réglage des seuils et ressenti, manette en main.

Aucun réglage sur DJINGER sans accord explicite.

## 11. Questions ouvertes

1. GPU du PC, débit montant, résultat `mtr` (restés « à compléter »).
2. Compositeur (cage/gamescope) prévu en jeu, ou EGLFS seul ? Il décide du plan KMS direct.
3. Relance par *resume* (1 à 3 s d'image coupée) acceptable en secours quand le flux est déjà cassé ?
   Cela amende la décision §2.2 de `docs/stream/STREAM-OPTIMISATION.md`.
