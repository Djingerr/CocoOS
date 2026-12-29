# CocoOS sur Linux ARM 64 bits

Pour un Raspberry Pi 3B+ sous Raspberry Pi OS Lite 64 bits (Debian 13). La même démarche vaut pour une autre carte
ARM 64 bits sous Debian 13. Choix et preuves : [arm64-journal.md](arm64-journal.md).

> **État au 29 décembre 2026 : jamais essayé sur un vrai Raspberry Pi.** Fabriqué et testé sur une machine ARM de GitHub, et sans
> bureau dans une machine virtuelle x86_64. La liste d'essais, en bas, dit ce qui reste à prouver.

Remplacez partout `UTILISATEUR` par le nom choisi à l'étape 1.

## 1. Préparer la carte

1. Avec Raspberry Pi Imager, écrivez **Raspberry Pi OS Lite (64-bit)**. Dans la personnalisation : nom d'utilisateur, mot de passe,
   Wi-Fi si besoin, SSH activé.
2. Démarrez le Pi, écran et réseau branchés. Un câble réseau vaut mieux que le Wi-Fi pour le premier essai.
3. Mettez à jour, puis vérifiez :

```sh
sudo apt update && sudo apt full-upgrade -y && sudo reboot
uname -m                        # aarch64
apt policy libavcodec61         # la version « Candidat » finit par +rpt1 : c'est le FFmpeg de Raspberry Pi
ls -l /dev/dri /dev/video10     # affichage et décodeur vidéo présents
```

Sans `+rpt`, la vidéo passe par une copie à chaque image : trop lent sur un Pi 3.

## 2. Installer CocoOS

Le paquet est fabriqué par GitHub (tâche « CocoOS ARM64 »). Depuis un PC où `gh` est connecté :

```sh
gh run download -R Djingerr/CocoOS -n cocoos-deb-aarch64 \
  "$(gh run list -R Djingerr/CocoOS -w arm64.yml -s success -L 1 --json databaseId -q '.[0].databaseId')"
scp cocoos-*-linux-aarch64.deb UTILISATEUR@ADRESSE_DU_PI:
```

Sur le Pi :

```sh
sudo apt install ./cocoos-*-linux-aarch64.deb && sudo reboot
```

Le redémarrage compte : sans lui, pas de son, et une manette déjà branchée n'est pas reconnue en entier. Pour une mise à jour :
même commande, avec le nouveau fichier.

Pour le fabriquer soi-même, dans un `debian:trixie` ARM : `scripts/dev/debian-deps.sh`, `scripts/dev/build.sh embedded`, puis
`scripts/dev/package-deb.sh`.

## 3. Passer en 720p (Raspberry Pi 3)

La puce du Pi 3 n'a pas la force de dessiner l'interface en 1080p. **Sur une autre carte, sautez cette partie** et ne posez pas la
variable `QT_QPA_EGLFS_KMS_CONFIG` plus bas : elle désactive le choix automatique de la sortie d'écran, et un Pi 4 ou 5 en a plusieurs
(il faudrait ajouter `"device": "/dev/dri/cardN"`). Créez `/etc/cocoos-ecran.json` :

```json
{ "outputs": [ { "name": "HDMI1", "mode": "1280x720" } ] }
```

Dans CocoOS, réglez aussi le stream en 720p : Options (Y) › Stream.

## 4. Lancer sans bureau

D'abord à la main, sur le clavier du Pi (pas par SSH) :

```sh
QT_QPA_EGLFS_KMS_CONFIG=/etc/cocoos-ecran.json cocoos
```

Pour l'arrêter depuis un autre appareil : `pkill cocoos` par SSH. Si tout va bien, au démarrage de la carte :

```sh
sudo systemctl edit cocoos@UTILISATEUR      # ajouter les deux lignes ci-dessous, enregistrer
#   [Service]
#   Environment=QT_QPA_EGLFS_KMS_CONFIG=/etc/cocoos-ecran.json
sudo systemctl enable --now cocoos@UTILISATEUR
```

Après cinq plantages en cinq minutes, l'invite de connexion revient à l'écran. Après une fermeture voulue, l'écran reste noir :
`sudo systemctl start getty@tty1` rend l'invite.

## 5. Graphismes allégés

Sur un Pi 3, ils s'allument seuls : ni flou, ni reflets, ni mouvement de fond. Réglages › Général › Graphismes allégés pour choisir, ou,
pour comparer, `COCOOS_LITE=0` ou `COCOOS_LITE=1` devant la commande.

## 6. Journaux et décodeur utilisé

```sh
cd ~/.local/share/Moonlight\ Game\ Streaming\ Project/Moonlight/journaux
tail -f "$(ls -t | head -1)"                                             # le journal en cours
grep -hE "\[flux\] images|Renderer '|ANY working" "$(ls -t | head -1)"   # le décodeur du dernier flux
journalctl -t cocoos -b                                                  # ce que dit le service
```

| Ligne du journal | Sens |
|---|---|
| `[flux] images drm_prime … : décodeur matériel` | Ce qu'on veut sur un Raspberry Pi |
| `[flux] images yuv420p … : en mémoire (…)` | Décodage par le processeur, ou images recopiées : trop lent sur un Pi 3 |
| `Renderer 'DRM' … chosen` | Images envoyées droit à l'écran, sans copie |
| `Failed to find ANY working H.264 or HEVC decoder!` | Aucun décodeur ; CocoOS le dit aussi à l'écran |

Pendant un flux : `vcgencmd measure_temp`, `vcgencmd get_throttled` (`0x0` : ni surchauffe, ni alimentation trop faible) et `free -m`.

## 7. Revenir en arrière

```sh
sudo systemctl disable --now cocoos@UTILISATEUR ; sudo systemctl start getty@tty1
sudo apt purge cocoos && sudo apt autoremove
sudo rm -rf /etc/cocoos-ecran.json "/etc/systemd/system/cocoos@UTILISATEUR.service.d"
```

Vos réglages et le PC associé restent dans votre dossier personnel. Pour les effacer aussi (**ces dossiers servent également à
Moonlight** s'il est installé) :

```sh
rm -rf ~/{.config,.cache,.local/share}/"Moonlight Game Streaming Project"
```

La version x86_64 n'est pas concernée : même code, même AppImage, aucun réglage changé.

## 8. Essais à faire sur le Raspberry Pi 3B+

Notez pour chacun : OK, défaut (et le journal), ou pas essayé.

- [ ] Installation sans erreur, premier démarrage : l'interface s'affiche, en 720p
- [ ] Manette branchée en USB, puis en Bluetooth ; navigation fluide dans le carrousel
- [ ] Graphismes allégés allumés seuls (Réglages › Général : « Automatique »)
- [ ] Appairage avec le PC
- [ ] Lancement d'un jeu en 720p, 60 images/s : image, son, manette
- [ ] Journal : `drm_prime` et `Renderer 'DRM'`
- [ ] Pas d'écran noir prolongé entre l'appui sur A et le jeu
- [ ] Menu en jeu : il s'affiche par-dessus le jeu et reste fluide
- [ ] Fin de partie : retour à l'interface, sans écran noir
- [ ] 30 minutes de jeu : température, `get_throttled`, mémoire libre
- [ ] Wi-Fi au lieu du câble
- [ ] Éteindre et redémarrer depuis la console
- [ ] Démarrage automatique après une coupure de courant
- [ ] Retour en arrière (partie 7)
