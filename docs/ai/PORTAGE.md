# Portage : CocoOS sur Windows et Linux

Ouvert le 2026-12-22, tout est dans `console-ui`. Cible : CocoOS sur Linux et Windows, HostCompanion sur
n'importe quel PC Windows. HostCompanion sur Linux viendra ensuite.

## Où on en est (2027-01-01, `8bf2f364`)

| Cible | Fabriqué et testé par GitHub à chaque publication | Essayé en vrai | Bloqué par |
|---|---|---|---|
| Linux x86_64, bureau KDE | oui, paquet `.deb` | oui, tous les jours (Coco, Fedora), compilé sur place ; le paquet, seulement par GitHub | rien |
| Linux x86_64, bureau GNOME | même paquet | vrai jeu lancé sous mutter, sans écran réel | un vrai bureau GNOME |
| Linux ARM 64 bits (Raspberry Pi) | oui, paquet `.deb`, sur une vraie machine ARM | **non** | la carte : un Raspberry Pi 3B+ existe, pas sous la main. Installation et liste d'essais : `docs/arm64.md` |
| Windows | oui, `CocoOS.exe` démarré et photographié | **non** | un PC ou une machine virtuelle Windows |
| HostCompanion, tout PC Windows | oui, 51 contrôles (`HostCompanion/docs/portage.md`) | un seul PC, celui de Coco, sans l'installeur | un second PC Windows |
| HostCompanion, Linux | rien de commencé | non | un remplaçant de Playnite |

Télécharger la dernière fabrication (gardée 90 jours) : `gh run download -R Djingerr/CocoOS -n <nom> <numéro>`, avec le numéro de
`gh run list -w cocoos.yml -b console-ui` (`CocoOS-windows-x64-…`) ou de `-w arm64.yml` (`cocoos-deb-x86_64`, `cocoos-deb-aarch64`).

## Choix

- **Pas de troisième dépôt.** Le même code sert les deux systèmes ; une copie doublerait chaque correction
  et chaque synchronisation avec moonlight-qt.
- **Un fichier par système, le reste en commun.** `systemstatus.cpp` (commun), `systemstatus_linux.cpp`,
  `systemstatus_win.cpp` ; `wifisetup.cpp` (Linux), `wifisetup_win.cpp`. `app/app.pro` choisit.
- **Sur Windows, CocoOS est une application qu'on ouvre et qu'on quitte** (choix de Coco, 2026-12-22) :
  `SystemStatus.desktopApp` est vrai, le menu Home propose « Quitter CocoOS ». Pas de démarrage avec le PC.
- **Une donnée absente se dit `-1` ou vide**, et l'interface la masque : aucun `Qt.platform.os` dans le QML.
- **Rien de modifié en amont.** Le script Windows de moonlight-qt fabrique CocoOS tel quel, avec
  `QMAKEFLAGS=CONFIG+=embedded` dans l'environnement.
- **GitHub fabrique et essaie** (`.github/workflows/cocoos.yml`) : l'exe Windows est lancé et sa fenêtre
  capturée (`scripts/dev/smoke-windows.ps1`) ; Linux passe tous les tests, dans un conteneur Fedora.

## État sur Windows

| Fonction | Windows |
|---|---|
| Volume, muet | Core Audio, sortie par défaut |
| Batterie | pourcentage, charge, minutes restantes ; pas les watts |
| Veille, redémarrer, éteindre | agissent sur le PC où tourne CocoOS ; veille masquée en « veille moderne » |
| Réveil | suivi |
| Luminosité, Wi-Fi, touche power | laissés à Windows, masqués dans CocoOS |
| Micro | **pas encore** : la capture passe par `pw-record` (PipeWire) |
| Touche micro du clavier en jeu | non |

## Preuves

- Windows Server 2025, Qt 6.12.1 : fabriqué sans erreur, démarré, première configuration affichée, relevés système lus, aucune erreur
  QML. Depuis le 29/12, jaquettes et fonds s'affichent : les effets graphiques ont leur version Direct3D.
- Fedora 43 et Debian 13 (x86_64 et ARM) : 51 lots de l'interface sur 51, tous les tests C++ ; paquets installés, démarrés, retirés.
- **Pas prouvé sur Windows** : son, manette, flux, menu en jeu, vraie carte graphique. Le journal y dit « QSoundEffect: playback of this
  format is not supported » : la machine n'a pas de sortie audio, cela ne dit rien d'un vrai PC ; à écouter en premier.
- **Fluidité** : le pas d'animation calé sur l'écran sert partout ; l'image en réserve, sous Wayland seulement. Rien n'a été mesuré sous
  Windows, sous X11 ni sans bureau (`docs/perf/mesures-pc.md`).
- « Build » (fabrications de moonlight-qt) reste rouge à cause de macOS seul, annulé faute de machine : sans importance.

## Reste à faire

1. Raspberry Pi 3B+ : la liste d'essais de `docs/arm64.md`. Il valide le fonctionnement, pas la fluidité.
2. Windows, à la main (une machine virtuelle, plus tard) : sons, manette, flux, menu en jeu, mise à l'échelle de l'écran.
3. Micro sur Windows (`micstreamer.cpp`, `micsystem.cpp`).
4. Installeur Windows à notre nom ; celui de moonlight-qt (`wix/`) installe « Moonlight ».
5. HostCompanion sur un second PC Windows, par son installeur ; puis Linux.
