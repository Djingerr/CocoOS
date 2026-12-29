# Journal : CocoOS sur Linux ARM 64 bits

Branche `feature/arm64`, partie de `console-ui` (`693ec48e`) le 2026-12-29. Un seul code source ; x86_64 ne change pas.
**V** = vérifié (essai, code ou source officielle), **S** = supposé.

## Matériel
- Premier essai : Raspberry Pi 3B+ (1 Go, OpenGL ES 2.0, H.264 seul), Raspberry Pi OS Lite 64 bits, interface et flux en 720p.
  Il valide le fonctionnement, pas la fluidité.
- Cible ensuite : module RK3576 ou Raspberry Pi CM5, choix ouvert (voir « Questions ouvertes »).

## État de départ (V, GitHub, `693ec48e`)
- `CocoOS` au vert : interface 51 lots sur 51, C++ 8 suites sur 8 (Fedora 43, Qt 6.10.3). `Build` rouge : macOS seul, sans machine attribuée.
- Aucun paquet CocoOS pour Linux, même en x86_64 : l'AppImage de `build.yml` est Moonlight d'origine.

## Décisions
| Date | Décision | Raison |
|---|---|---|
| 28/12 | Cible : Debian 13 (trixie), Qt 6.8.2 | Base de Raspberry Pi OS Lite du 24/12/2026 (V). CocoOS exige Qt 6.8 (`PathRectangle`) (V) |
| 28/12 | Compiler avec les paquets Debian, exécuter sur le Pi avec le FFmpeg de Raspberry Pi | Même version de bibliothèque ; ce FFmpeg sort les images H.264 en DRM_PRIME, sans copie (V, sources) |
| 28/12 | Ni libva, ni libvdpau, ni libplacebo dans le paquet ARM | Le Pi ne s'en sert pas ; `app.pro` les active dès qu'il les voit (V) |
| 28/12 | GitHub `ubuntu-24.04-arm` dans `debian:trixie` fait foi pour l'ARM | Vraie machine ARM ; l'émulation fausse les tests à délai court |
| 29/12 | `libsdl2-dev`, pas `sdl2-compat` | C'est ce qu'emploie le paquet Moonlight pour Pi. Coût : la touche micro du clavier ne marche pas en jeu (V, code) |
| 29/12 | Un `.deb` par architecture, même script | Accord du propriétaire ; l'AppImage ne change pas |
| 29/12 | `session.cpp` : ajouts seulement, sous `CONSOLE_UI` | Accord du propriétaire. `main.qml` et `systemproperties.cpp` restent intacts |

| 29/12 | Décodeur : garder le choix automatique de moonlight-qt | Il essaie déjà chaque décodeur au lancement et prend le premier qui marche (V). La boîte « aucun décodeur matériel » existe déjà en français |
| 29/12 | Aucun décodeur du tout : message maison ; journal `[flux] images …` | Le texte d'origine renvoyait aux réglages. Le journal dit si les images restent dans la puce (`drm_prime`) |
| 29/12 | Graphismes allégés (`Theme.lite`) : Automatique, Oui, Non ; réglage visible hors x86 seulement | Automatique : processeur non x86 et OpenGL avant la version 3 (Raspberry Pi 3). `COCOOS_LITE=0` ou `1` l'emporte, partout |

## Essais
| Date | Essai | Résultat |
|---|---|---|
| 28/12 | 10 écrans du harnais en OpenGL ES 2.0 (puce Intel bridée) | Aucune erreur. Ne dit rien de la puce du Pi |
| 29/12 | Fedora 43 x86_64, Qt 6.10.3, sans changement de code | Compilation en 113 s ; interface 51 sur 51, C++ 8 sur 8 |
| 29/12 | Debian 13 x86_64, Qt 6.8.2 (conteneur) | Compilation en 179 s, du premier coup, DRM et EGL présents |
| 29/12 | Tests sous Debian 13 x86_64 | L'outil de test de Qt 6.8 s'arrête sur `Key_Hangup` (bouton Y) ; Qt 6.10 l'a corrigé. Même correction dans `debian-deps.sh`, pour l'outil seul : aucun test modifié |
| 29/12 | `streamer_rafale_FileBornee_SeqConserve` | Échoue sur un PC chargé, passe au calme et sur GitHub : le tube de la capture factice (64 Ko) se vide en plusieurs fois. Test sensible à la charge, sans rapport avec Qt 6.8 ni l'ARM |
| 29/12 | Debian 13 x86_64, tous les tests | Interface 51 sur 51, C++ 8 sur 8 (`micstreamer` rejoué au calme) |
| 29/12 | **ARM 64 bits, machine native de GitHub** (`e359d18e`) | Compilation en 111 s, DRM et EGL présents ; interface 51 sur 51, C++ 8 sur 8. Aucun changement du code de CocoOS |
| 29/12 | Shaders dans le vrai compilateur du Pi 3B+ (Mesa 26.2.8, `vc4`, matériel simulé) | Les 9 de CocoOS et ceux de Qt passent ; 26 écrans sans échec ; un shader trop gros échoue bien. Vitesse non mesurée |
| 29/12 | Fedora x86_64, message décodeur et graphismes allégés compris | Interface 51/51, C++ 8/8. Écrans avec le mode éteint : au plus 3/255 d'écart, comme entre deux passages de la même version (V) |
| 29/12 | Relecture par un tiers des changements hors paquet | Aucune régression x86_64 trouvée. Corrigé : repasser de « Oui » à « Non » laissait le fond presque noir (25 956 pixels faux, 95 après) ; « Oui » enregistré n'agit plus sur x86 |
| 29/12 | Version vanilla (sans l'interface CocoOS) | Compile (V) |
| 29/12 | GitHub, `4905cff0` (run 52414081323) | Debian 13 aarch64 et x86_64 : interface 51/51, C++ 8/8, `.deb` fabriqué, puis installé, démarré et purgé dans un système neuf (V) |
| 29/12 | GitHub, `4905cff0` (run 52414095544) | Fedora x86_64 et Windows : verts (V) |
| 29/12 | Vraie application avec un FFmpeg factice sans décodeur | La sonde conclut « aucun décodeur » ; message testé dans le harnais (`test_5c3b`) |

| 29/12 | GitHub, `0cf0a2d3` | Tout vert : Debian 13 aarch64 et x86_64 (51/51, C++ 8/8, paquets essayés), Fedora x86_64, Windows (V) |
| 29/12 | Vrai jeu, Fedora x86_64 (Brawlhalla, écran virtuel) | A → jeu 12,0 s, aucun bureau visible, images `vaapi` du décodeur matériel, fin de flux propre (V) |

## Sans bureau, en machine virtuelle (29/12)
Debian 13 x86_64, Qt eglfs, SDL KMSDRM, `DrmRenderer`, vrai flux Sunshine. Écran simulé (vkms adapté), décodage logiciel, chemin de la
fenêtre cachée forcé faute de Companion : cela prouve l'enchaînement, pas la puce du Raspberry Pi.
- **V** : l'accueil, le flux, le rideau et le menu en jeu (par-dessus la vidéo, avec transparence) s'affichent ; l'accueil revient après le jeu.
- **Défaut confirmé (V)** : SDL KMSDRM ne sait pas cacher une fenêtre. Au lancement, l'écran passe par 1024x768 avant la définition du flux,
  le rideau se décale 100 à 200 ms et le décodeur est créé deux fois. Corrigé dans `session.cpp` (accord de Marco) : plus aucun détour.
- Vu, pas corrigé : au retour, l'écran de lancement réapparaît environ 0,3 s avant l'accueil ; une flèche de souris s'affiche si une souris est
  branchée ; le pilote refuse parfois une image (-22), sans effet visible.
- Pas prouvé : décodage par la puce sans copie, limites du pilote vc4, fluidité, mémoire sur 1 Go, durée du noir sur une vraie télé.

## Windows (29/12, accord de Marco)
Nos shaders n'avaient pas de version Direct3D : 19 refus dans le journal du run 52414095544, effets et jaquettes absents. `qsb --qt6` produit le jeu
de Qt (OpenGL inchangé, Direct3D et Metal en plus). `smoke-windows.ps1` échoue désormais sur ces refus et capture un accueil avec des jeux.
**V**, GitHub, `0cf0a2d3` (run 52420939065) : 0 refus, jaquettes, reflets et fond visibles. Rendu logiciel de Windows : pas d'essai avec une vraie carte graphique.

## Paquet Debian (29/12)
`scripts/dev/package-deb.sh` fabrique, `scripts/dev/test-deb.sh` essaie dans un `debian:trixie` neuf, `arm64.yml` fait les deux pour aarch64 et x86_64.
Sans bureau : `sudo systemctl enable --now cocoos@UTILISATEUR` (livré, jamais activé par le paquet).
- **V**, x86_64 : installé sans les Recommends, démarré hors écran, purgé sans reste ; un module QML oublié fait échouer l'essai.
- **V**, dépendances arm64 (simulation d'`apt`) : résolues avec Debian seule (FFmpeg 7:7.1.5 et 7:7.1.6) et avec le dépôt de Raspberry Pi (8:7.1.6+rpt1).
- **V**, machine virtuelle Debian 13 x86_64 sans bureau : eglfs affiche l'accueil, session logind active, polkit accepte éteindre et redémarrer,
  PipeWire joue, relance après plantage, pas après une fermeture voulue, démarrage avec la machine. Règle udev : manettes simulées ouvertes au joueur seul.
- Un Wi-Fi ne s'ajoute que si l'utilisateur est dans le groupe `netdev` ou `sudo` (règle de NetworkManager dans Debian) (V).
- **Défaut trouvé et corrigé le 29/12** : en OpenGL ES 3 (Raspberry Pi 4 et 5, Rockchip, et sans doute (S) un PC x86_64 où Moonlight
  force OpenGL ES : NVIDIA sous X11), toutes les jaquettes disparaissaient. Nos shaders avaient une variante « 300 es », celui des
  sommets de Qt s'arrête à « 100 es ». Variante retirée : 2 790 erreurs avant, 0 après ; variantes de bureau inchangées (V, puce
  Intel bridée en ES 3). Le Raspberry Pi 3 (ES 2.0) n'était pas touché.
- Pas prouvé : le service et l'affichage sur un vrai Raspberry Pi.

## Pistes écartées
- AppImage pour ARM : son script compile sans DRM (`disable-libdrm`) et contient un chemin x86_64.
- Correction dans `drm.cpp` : fichier de moonlight-qt fermé par la politique du dépôt.
- `vicodec` pour simuler le décodeur : il ne sait lire que son propre format.

- Compilation croisée en local : possible (outils Debian), mais inutile tant que GitHub compile et teste sur une vraie machine ARM.

## Questions ouvertes
- Processeur final. RK3576 : carte ArmSoM CM5 dans le noyau standard depuis Linux 7.3, décodeur depuis 7.0, mais FFmpeg standard ne sait
  pas l'utiliser (correctif encore en brouillon le 16/12/2026) (V). Raspberry Pi 4 et 5 : pris en charge officiellement par moonlight-qt (V).
- Menu en jeu et rideau : image plein écran redessinée toutes les 16 ms par-dessus le flux ; coût réel sur Pi inconnu.
- Mémoire pendant le flux : l'interface garde ses textures (S). Reste estimé sur 1 Go : environ 200 Mo en 720p.

## Améliorations notées, pas faites
- Veille en 1080p : `idle/IdleTheme.qml:16` multiplie par `Theme.scale` en trop (couche de 1349 × 2564). Refusée par une puce limitée à 2048,
  donc jaquette absente pendant l'entrée. Sans effet en 720p. La corriger change le rendu x86_64 : à décider à part.
- Défilement à 214 jeux : chaque image recalcule tous les éléments, même hors écran (`CoverFlow.qml`, `Repeater`).
- Sous GNOME (Mutter), le flux pouvait ne jamais s'ouvrir : le module `libdecor-gtk` (cadres de fenêtre) traite les événements de Qt en boucle
  tant que l'accueil s'anime. **Corrigé** : `main.cpp` demande à SDL de ne pas le charger. Reproduit à part (scène Qt chargée, puis fenêtre SDL,
  sous mutter) : bloqué 3 fois sur 3 avant, ouvert en 0,33 s 3 fois sur 3 après. Brawlhalla lancé sous mutter, module installé : jeu à l'écran en 11,9 s. Vrai bureau GNOME : pas essayé.
- Commentaires périmés : les sons pèsent 23,6 Mo, pas 57 (`console.qrc`, `app.pro`).
