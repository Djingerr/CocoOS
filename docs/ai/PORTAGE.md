# Portage : CocoOS sur Windows et Linux

Ouvert le 2026-12-22, branche `portage/windows`. Cible : CocoOS sur Linux et Windows, HostCompanion sur
n'importe quel PC Windows. HostCompanion sur Linux viendra ensuite.

## Choix

- **Pas de troisième dépôt.** Le même code sert les deux systèmes ; une copie doublerait chaque correction
  et chaque synchronisation avec moonlight-qt.
- **Un fichier par système, le reste en commun.** `systemstatus.cpp` (commun), `systemstatus_linux.cpp`,
  `systemstatus_win.cpp` ; `wifisetup.cpp` (Linux), `wifisetup_win.cpp`. `app/app.pro` choisit.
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

## Reste à faire

1. Essai sur un vrai PC Windows : manette, flux, menu en jeu, sons, mise à l'échelle de l'écran.
2. Micro sur Windows (`micstreamer.cpp`, `micsystem.cpp`).
3. Installeur Windows à notre nom ; celui de moonlight-qt (`wix/`) installe « Moonlight ».
4. Paquet Linux (AppImage par `scripts/build-appimage.sh`, même option).
