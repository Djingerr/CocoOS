# Prochaines étapes

<!-- memory:current:start -->
## État courant — 2027-01-01

Portée : `console-ui`. La revue de fiabilité, les correctifs graphiques et les suggestions de design y sont fusionnés depuis le 22/12, et l'historique a été réécrit
le même jour (voir `docs/ai/HANDOFF.md`). Raccourci du bureau de Coco : ce checkout. Host : DJINGER (`ssh djing@pc-djinger`) ;
HostCompanion `f7704b1` (`main`) déployé le 26/12. Ancien bloc (16/12) : juste en dessous.
Statuts : À faire / En cours / Terminée (preuve requise) / Bloquée / À vérifier.

| Chantier | Statut | Preuve / prochaine porte |
|---|---|---|
| Revue de fiabilité (21/12) : client, accueil, téléchargements, harnais | À vérifier | `test.sh` 48/48 ; en vrai : désinstaller puis retélécharger Delores, couper le Companion et le voir revenir, bascule Steam, désappairer puis réappairer, Wi-Fi coupé pendant un lancement |
| Chasse aux bugs graphiques (21-22/12) | Terminée | 44 défauts sur 46 corrigés, captures 1920x1080 avant / après ; Coco : « les bugs ont bien été corrigés » (22/12) |
| Version ARM 64 bits et paquets `.deb` (29/12) | À vérifier | GitHub ARM : 51/51 et 8/8, paquets installés, démarrés, retirés ; reste un vrai Raspberry Pi 3B+ : image, décodage par la puce, son, manette, Wi-Fi (`docs/arm64.md`) |
| Interface allégée et fluidité hors mode performance (29/12 au 01/01) | À vérifier | `docs/perf/mesures-pc.md` : 7 à 8 images répétées en 12 s → 0 à 1 ; Coco : « moins de lag déjà » ; reste un vrai jeu avec cette version, une mesure sur batterie, un Pi |
| CocoOS sur Windows | À vérifier | fabriqué et démarré par GitHub ; reste un vrai PC (son, manette, flux), le micro et un installeur (`docs/ai/PORTAGE.md`) |
| Flux bloqué sous GNOME (29/12) | À vérifier | reproduit et corrigé sous mutter, vrai jeu lancé ; reste un vrai bureau GNOME |
| Remise à zéro sans traces, nom de la console (25/12) | À vérifier | dans `console-ui` : `test.sh` 51/51, `test-backend.sh` 8/8, GitHub Linux et Windows PASS ; captures d'écran effacées seulement après question ; jamais jouée en vrai (à faire sur une copie des réglages) |
| Versions, rapport de dépannage, mise à jour du PC (24/12) | À vérifier | dans `console-ui` : tests PASS ; jamais essayés : rapport pris au téléphone, PC trop ancien, vraie mise à jour |
| Comptes de jeux sur le PC (26/12) | En cours | Steam : session de nouveau lue (HostCompanion `f7704b1`) ; Battle.net : session perdue en quelques heures, cause inconnue |
| Suggestions de design (22 retenues par Coco) | À vérifier | dans `console-ui` le 22/12 : build PASS, `test.sh` 49/49 ; essayé par Coco (« c'est génial ») ; détail en fin de `docs/ui/suggestions-design-2026-12-21.md` ; reste l'Orange Pi (fondus, gris de la veille) |
| Manettes : latence (lecture 10 ms), titre plus vif, stick bloqué, roulette au stick droit | À vérifier | tests PASS ; Coco : « ça marche mieux » ; coût CPU de la lecture 10 ms NON MESURÉ ; roulette : 12 crans par tour à juger |
| Carrousel après RB / LB (jaquettes hors de vue) | Terminée | `tst_CoverFlow::test_otherListKeepsTheSelectionInView` ; confirmé par Coco le 22/12 |
| Sons saturés à la molette / au pavé tactile | Terminée | `tst_Sounds` ; Coco : plus de grésillement |
| Manette Bluetooth « connectée mais inerte » (clone DS4) | À vérifier | Bluetooth de KDE Connect coupé, `UserspaceHID=false` ; suivre les reconnexions ; image Orange Pi sans recherche Bluetooth de fond |
| Dépôt public nettoyé (adresse, IP, co-signatures) | En cours | branches publiées remplacées et `console-ui` publié le 22/12 ; reste (Coco) : demander à GitHub la purge des anciens commits, masquer l'adresse dans les réglages GitHub |
| Relais d'alimentation : allumer / éteindre le PC par un Raspberry Pi (LAN Panel), même loin de la maison | À vérifier | dans `console-ui` le 22/12 : `PowerRelay.qml`, Réglages › PC et streaming ; `tst_PowerRelay`, `test_5i4`-`5i6` ; vrai Pi lu en 58 ms ; aucune extinction ni aucun réveil réels |
| Audit mémoire / perf Orange Pi 5B (4 Go, une seule version) | À faire | vraie application, 200 jeux, fuite sur 1 h, effets ; harnais : 371-379 Mo |
| Profils niveau 2 : un compte Steam par profil | À vérifier | aucune bascule réelle (2e compte sur DJINGER) ; « Code oublié » fait (Y sur le pavé, code affiché par le PC), à essayer avec le vrai PC |
| Profils : un compte Epic par profil | Bloquée | décision de Coco : copier la session du lanceur Epic n'est pas fiable ; piste : un dossier Legendary par compte (HANDOFF) |
| Première configuration (profils, comptes, connexion) | À vérifier | parcourue par Coco sur une copie des réglages ; vraie bascule de compte Steam |
| Lancement sans friction | À vérifier | GMod 5,5-6,2 s (`auto-launch.sh`) ; vraie demande Steam ; `docs/perf/plan-friction-zero.md` |
| Images des jeux, « Gérer le jeu », fiches dans la langue | À vérifier | SteamGridDB avec une vraie clé, console en anglais : jamais vus |
| Mixeur de volume en jeu ; micro en jeu | À vérifier | vrai flux à la manette ; touche micro du clavier et bouton micro d'une DualSense faits, défauts de revue soldés (tests PASS) ; jamais essayés avec le vrai matériel |
| Sons « Mat C Grave » | À vérifier | Coco écoute les 12 sons générés ; `jeu_reconnexion` branché (à entendre après une vraie coupure) ; `salon_bascule_tv` attend une détection de TV |
| Flux : coupure, gel, latence H2, débit 10 / 40 Mb/s | À vérifier | coupure réelle (H6), bon réseau ; pistes : `docs/stream/STREAM-OPTIMISATION.md` |
| Kiosk RK3588S, mesures sur la cible | À faire | Orange Pi 5B pas encore là |

Prochaine action : essais réels par Coco (un jeu avec la version du 01/01, puis le Raspberry Pi 3B+ et un PC Windows) ; mesures H2 console fermée ; audit Orange Pi quand la carte arrive.
Décisions : `docs/ai/decisions/README.md`.
L'historique ci-dessous est conservé ; il ne prouve pas l'état des autres branches. Ses identifiants de commit sont ceux d'avant
la réécriture du 22/12.
<!-- memory:current:end -->

## Bloc courant du 16/12 (remplacé le 22/12)

État au 2026-12-15 :

Portée : `console-ui`, avec des commits et un correctif de lancement locaux. Raccourci du bureau de Coco
(`~/Desktop/CocoOS.desktop`) : ce checkout. Host : DJINGER (`ssh djing@pc-djinger`), HostCompanion
`76ce849` déployé par `tools/deploy-djinger.ps1` (2026-12-13, `/v1/info` 200 depuis le Fedora). Passation : `docs/ai/HANDOFF.md`.
Statuts : À faire / En cours / Terminée (preuve requise) / Bloquée / À vérifier.

| Chantier | Statut | Preuve / prochaine porte |
|---|---|---|
| Message « Informations du PC indisponibles » | À vérifier | île après `Theme.companionWait` (`tst_StatusBar`, capture) ; vrai PC sans session |
| Reprise rapide au réveil | À vérifier | au réveil, l'accueil se place sur le jeu en cours (`test_5i2`) ; vraie veille |
| Coupure et gel du flux | À vérifier | suite 40/40 ; coupure réelle (H6) |
| Latence (`docs/perf/diagnostic.md`) : phase 1 faite | À vérifier | H1 fait ; H2 sur un bon réseau |
| Accueil revu (photo, carrousel, jaquettes, Apps) | À vérifier | rendus au harnais ; retours de Coco intégrés |
| Audit de nuit fusionné (`d409b60f`) | À vérifier | essais à la manette |
| Téléchargement / désinstallation à distance | Terminée | Coco, 2026-12-10 |
| Pause d'un téléchargement face à Steam, QUEUED, mauvais compte | À vérifier | tests seulement |
| Ouverture de session automatique de DJINGER | Terminée | 2026-12-15 : mot de passe enregistré par Coco avec Sysinternals Autologon (chiffré) ; redémarrage à 09:29:45, session ouverte seule à 09:30:26, Companion joignable à 09:30:41 |
| Micro en jeu (touche), défauts de revue | À faire | `docs/ai/HANDOFF.md` |
| Kiosk RK3588S, mesures sur la cible | À faire | Orange Pi pas encore disponible |
| Fermeture du jeu après inactivité (défaut 30 min) | À vérifier | `test_9k2`, captures de veille ; vrai jeu sur DJINGER |
| Mixeur de volume en jeu (`docs/design/mixer/`) | À vérifier | console `9a0c93d3`, `0722aaa7` (tests, captures) ; HostCompanion `9b4b17a` déployé sur DJINGER (capacité `audio`) ; vrai flux à la manette, Orange Pi |
| Retours de Coco du 2026-12-12 : lot rapide | À vérifier | accent fixe `87d602da`, vague du micro `a1f3fa96`, « Installés » et serveurs de test masqués `745cf013`, coins au démarrage `7358fcb6`, « Jeu au hasard » `3eb0836e` ; taille 8 Ko : HostCompanion `3504a4c` déployé |
| Retours de Coco : carrousel, recherche, fiches Steam | À vérifier | carrousel en boucle `f092a880`, jaquettes nettes en défilant `7ba8b443`, « À découvrir » et genres `35b72a8c`, Coop/Manette `d1d5d59e` ; HostCompanion `15da0af` (fiches Steam Store, `features`) déployé |
| « Gérer le jeu » : jaquette, fond, masquer | À vérifier | `b811e5c0` (ArtPicker, `hiddenGames`, tests 40/40) ; HostCompanion `f1538f9` (`POST /v1/games/{id}/art`, images Steam Store) déployé le 2026-12-13 ; jamais vu contre le vrai PC |
| Retours de Coco : logo, barre haute, fiche, fondus, « Jouer depuis » | À vérifier | `ed7837f1` (captures du harnais) ; logo en thème blanc, texte de la fiche en vrai, RB avec 6 onglets |
| Fiche du jeu lisible sur une photo claire | À vérifier | voile côté texte `70678286` (capture) |
| Sons : pack « Mat C Grave » | À vérifier | `b854dc08` : 38 sons du pack + 12 générés (`cocoos_sons_grave/COMPLEMENTS.md`, dossier non suivi) ; Coco doit écouter les 12 ; `jeu_reconnexion`, `salon_bascule_tv` non branchés |
| Fiches des jeux dans la langue de la console | À vérifier | console `3b19ecfe` (`?lang=`), HostCompanion `76ce849` déployé ; console en anglais : jamais vu |
| Lancement sans friction : « Quitter » par le Companion, mesures (phase 0) | À vérifier | console `ebbf8f18` (`/v1/quit` puis Moonlight), `b10c0952` (`[launch]` au journal) ; HostCompanion `8796ded` (étapes datées, fenêtre au premier plan) déployé le 2026-12-13 ; essais réels sur DJINGER puis lecture des deux journaux ; ensuite phase 1 (écran de chargement tenu jusqu'au jeu) |
| Lancement sans friction, phase 1 | À vérifier | GMod `7d858c19`, 18 h 43 : 308 ms avant la première image, puis levée après 250 ms sur `steamPrompt`. Correctif CocoOS compilé : fenêtre cachée jusqu’au premier rideau peint, cinq relevés consécutifs pour Steam, son unique sur `gameVisible`. À vérifier sur DJINGER : GMod, vraie demande Steam et retour au menu. La coupure du son du PC pendant l’attente reste à faire. HostCompanion `c7999d1` non déployé. Voir `docs/ai/HANDOFF.md`. |
| Mise à jour d'un jeu : « Mettre à jour » au lieu de « Jouer », erreurs dites en clair | À vérifier | skate restait sur « Mise à jour de 360,3 Mo… » puis « maj bloquée » : `steam://update` est ignoré par Steam. HostCompanion : Steam fermé, ACF marqué « maj commencée », Steam relancé ; `updateRequired` / `updateSizeBytes` dans la bibliothèque. Console : bouton A « Mettre à jour » + taille sous le titre, pas de 2e question, codes `LAUNCH_ERROR` traduits. Tests : `test_6b` ; `test_9d`, `test_9o`, `test_9p` dépassent 5 Go (même chose sans le changement) |
| Retours de Coco : suite | En cours | thème clair fusionné (Réglages › Général › Apparence ; tests du thème PASS, `test_9ld_appearanceSwitchesTheme` dépasse 5 Go dans le harnais, la vraie console reste à ~430 Mo en basculant) ; première configuration enrichie : faite le 15/12 (`a301bafb`, `9ebc02e5`, HostCompanion `6cc0bf0` déployé) — apparence, boutons, micro, clé SteamGridDB, test de connexion (23,5 Mb/s mesurés vers DJINGER), comptes de jeux ; jamais parcourue en vrai de bout en bout ; `AmbientColor` / `Accent.js` retirés (`4a47fde9`) |
| Images des jeux (14/12) : fiches manquantes, envoi depuis le téléphone, SteamGridDB, recadrage, « Mon image », suppression | À vérifier | console `1af97b8a`…`f0ec424e`, HostCompanion `957aa1e`…`88220bd` déployés ; essayé par Coco (envoi, suppression) ; SteamGridDB jamais vu avec une vraie clé |
| Synchro moonlight-qt (71 commits, `5e4c5f38`) | Terminée | builds vanilla et embedded, tests C++, essai réel de Coco le 14/12 |
| Lancement plus rapide (nuit du 14 au 15/12) | À vérifier | lanceur `HostCompanion.Start.exe` (HostCompanion `b931383`, déployé) : GMod A → jeu 6,8–7,8 s → 5,9–6,6 s, mesuré par `scripts/dev/auto-launch.sh` ; `steamWaiting` (HostCompanion `81045e3`, console) : jamais vu sur une vraie demande de Steam ; détail `docs/perf/plan-friction-zero.md` §0 |
| Profils CocoOS, niveau 1 (« Qui joue ? ») | À vérifier | `Profiles.js` : favoris, récents, recherches, jeux masqués, dernier jeu, apparence, accent, qualité de flux par profil ; Réglages › Profils (ajouter, passer, supprimer en maintenant) ; « Qui joue ? » à la demande seulement (bouton de profil, menu Home ; plus au démarrage, demande de Coco le 15/12) ; tests `tst_Profiles`, `test_9ld2` PASS, capture réelle |
| Profils : photo, premier démarrage, bouton Accueil (16/12) | À vérifier | `80d4b79d`…: avatar rond (`ProfileAvatar.qml`, photo reçue par code QR et rangée par `PhoneUpload.keepImage`, sinon initiale sur la couleur), étape « Qui êtes-vous ? » (prénom, photo) après l'appairage du PC dans la première configuration, bouton avatar + prénom dans la barre haute de l'Accueil (A : `WhoPlays.qml`, grands avatars et « Ajouter »), Réglages › Profils › Renommer / Changer la photo ; tests `tst_Profiles`, `tst_phoneupload`, `ConsoleHome` ciblés PASS, build embedded OK, captures au harnais ; **essai réel de l'envoi de photo depuis le téléphone à faire** |
| GMod sous un rideau sans fin (15/12, 14 h 06) | Terminée | causes : jeu derrière CCleaner puis le bureau sur DJINGER (le Companion ne regardait que le premier plan), et une console de 9 h 25 oubliée qui a fermé le jeu de l'autre. HostCompanion `7a24336` déployé (le jeu revient au premier plan), tâche de CCleaner désactivée sur DJINGER, CocoOS `5132ccdc` (une seule console à la fois). Puis HostCompanion `a4cefad` : A → jeu 8,0-8,9 s → 5,5-6,2 s (`auto-launch.sh`), jeu devant 115 ms après sa fenêtre. Validé par Coco (GMod se lance) |
| Tests de l'accueil en entier | Terminée | `scripts/dev/test.sh` : `tst_ConsoleHome` en 6 lots plafonnés à 4 Go (au lieu de 5-7 Go d'un tenant) ; 9 tests réparés (Réglages › Profils, `closedGame`, fermetures sans réponse du PC, état du test d'avant) ; 114 PASS, 2 SKIP (`test_9ld`, `test_9o` : 2e ConsoleHome ou bascule du thème emballent la mémoire du harnais, cause non trouvée) ; suite complète 46/46 le 15/12 |
| Première configuration : profils et comptes (16/12) | À vérifier | `3a15dd11`, `c79610a3` : étapes nommées (Réseau, PC, Vous, Console), ordre PC → test de connexion → Qui êtes-vous ? → **Votre compte Steam** (comptes du PC, un seul : coché d'office ; compte partagé confirmé ; « Mon compte n'est pas dans la liste » → Steam ouvert sur l'écran du PC ; clé d'API proposée dès 2 comptes) → Vos autres magasins (sans Steam, sauté si vide) → réglages (le compte bascule pendant ce temps) → récapitulatif « Marco · Steam : Djinger · N jeux ». « + » de Qui joue ? rejoue « Vous ». Rappel unique « Liez votre compte Steam ». Codes QR : « même Wi-Fi », Y pour saisir une clé à la manette. Tests harnais, captures sombre/clair. Parcourue par Coco le 16/12 sur une copie des réglages (`XDG_CONFIG_HOME`, voir HANDOFF) ; retours corrigés : le O du premier allumage se pose sur le A de Bonjour (`dcfd205a`), en-tête et halo de « … est associé », molette et texte net (calques sans densité d'écran), jeux non téléchargés grisés et sans applications dans la grille (`54b4192c`), « Continuer » qui disparaissait au survol (`e2057a52`). Reste : une vraie bascule de compte Steam pendant la configuration |
| Profils CocoOS, niveau 2 : code à 4 chiffres et un compte Steam par profil | À vérifier | console `f8c17042` + suivant (PinPad, menu de chaque profil, compte Steam choisi parmi ceux mémorisés sur le PC, bascule au passage de profil, écran « Les jeux de … arrivent ») ; HostCompanion `54c8b84` déployé le 15/12 (`/v1/accounts`, bascule Steam, bibliothèque limitée au compte connecté). Tests 46/46, build OK ; **aucune bascule réelle encore** (comptes « Djinger » et « <compte Steam 2> » sur DJINGER). Ensuite : Epic (dossier `auth` + identifiant Windows), puis EA / Ubisoft après essai ; GOG exclu ; code oublié : réinitialisation à prévoir |
| Fluidité : accueil au repos | Terminée | 32 % → 2 % d'un cœur, mesuré (`50653a94`, `COCOOS_FRAMES=1`) |
| « Quitter » depuis l'accueil : une seule demande, jeu suivant après la fermeture | À vérifier | `40679c68`, tests ciblés `ConsoleHome` PASS |
| Extinction : proposer de fermer aussi le jeu du PC | À vérifier | `cfb271b0` puis menu Home (même question), tests ciblés PASS |

Nuit du 14 au 15/12 : rapport de session dans `docs/ai/HANDOFF.md` (choix faits seul, à relire).
Prochaine action : Coco relit le thème clair (captures), puis lance et quitte 2 ou 3 jeux (menu en jeu, menu du jeu, Home) pour les
mesures du lancement ; puis phase 1. Coco écoute aussi les 12 sons générés ; essais réels des chantiers « À vérifier »
(mixeur, Gérer le jeu, fiches en anglais) ; puis thèmes et première configuration.
Décisions : `docs/ai/decisions/README.md`.
L'historique ci-dessous est conservé ; il ne prouve pas l'état des autres branches.

## Plus tard — après HostCompanion (demande de Coco, 2026-11-04)

Ne pas commencer tant que HostCompanion n'est pas fini : ces tâches dépendent de son contrat
(`docs/protocol.md` du dépôt frère, chemin du worktree à confirmer).

**Fermeture du jeu quand l'accueil est inactif.** Un jeu reste ouvert sur le PC quand on revient à
l'accueil. Si l'accueil passe en veille (écran inactif, `consoleConfig.idleSeconds`) avec un jeu ouvert :
- l'écran de veille affiche un compte à rebours en minutes : « Minecraft sera fermé sur PC-Salon dans 14 min » ;
- toute action à la manette l'annule (retour à l'accueil, le jeu reste ouvert) ;
- à zéro : fermeture du jeu sur le PC, île « Minecraft a été fermé » au réveil ;
- réglage « Fermer le jeu après inactivité » : Jamais / 15 / 30 / 60 min (défaut à décider avec Coco) ;
- côté PC : fermeture propre par HostCompanion (sauvegarde, avertissement), repli Moonlight « quitter »
  seulement si Companion absent ; dire clairement que la progression non sauvegardée peut être perdue.
Portes : tests QML du compte à rebours et de l'annulation ; E2E avec un vrai jeu sur le PC.

Retenu aussi par Coco (même condition : après HostCompanion) :
- **Reprise rapide** : au réveil de la console, carte « Reprendre Minecraft » si le jeu tourne encore sur le PC.
- **Fermer aussi le jeu sur le PC** quand on éteint la console : la question est posée à l'extinction.
- **Rappel de sauvegarde** avant toute fermeture d'un jeu (« Pensez à sauvegarder ») ; sauvegarde rapide
  par HostCompanion si le jeu en propose une.
- **Mises à jour du PC pendant la veille de la console** (Steam, Windows) : option à cocher dans les
  Réglages, désactivée par défaut, et proposée pendant la configuration de la console (SetupFlow) ;
  au réveil, « 3 jeux mis à jour ».
- **Batterie faible en partie** : sous 10 %, proposer de mettre le jeu en pause sur le PC plutôt que
  de perdre la connexion.

Idées retenues par Coco ensuite (2026-11-04) :
- **Test de connexion avant de lancer un jeu** : latence, débit et pertes en ~3 s, puis qualité conseillée
  et appliquée (« 720p 60 i/s conseillé ici »). Console seule possible ; mieux avec HostCompanion.
- **Économie de données en 4G** : débit plafonné sur réseau mobile, compteur de Go de la partie.
- **Clavier à l'écran en jeu** : par-dessus le flux (pseudo, chat), touches envoyées au PC ; dessiné en
  QPainter (Qt suspendu pendant le flux), réutiliser la disposition de `KeyboardPanel`.
- **Mélangeur de volume** : son de chaque application du PC (jeu, Discord, navigateur…), réglé en
  **maintenant la tuile Volume** du Centre de contrôle (même geste que l'appui long de la tuile Micro,
  panneau du même gabarit). Demande HostCompanion (liste des sessions audio Windows, volume par appli).
- **Suggestion à l'accueil** : « Jeu du jour » / « Tu n'as pas joué à… », tiré de la bibliothèque.
- **Lancer un jeu Steam non installé** : déclencher son téléchargement sur le PC depuis la console,
  avec la progression ; dépend de HostCompanion.

Écarté par Coco : **veille du PC** quand la console dort (Coco joue à distance, hors du réseau local :
le réveil Wake-on-LAN ne marcherait pas ; depuis le 22/12 le relais lève cet obstacle : à redécider avec lui) ; **contrôle parental / limite de temps**.

**Notre propre banque d'images de jeux** (idée de Marco, 2026-12-14). Héberger nous-mêmes les
jaquettes et les fonds, choisis avec soin, pour avoir les plus beaux visuels sans dépendre d'une base
tierce (Steam, IGDB, SteamGridDB). À trancher avant de commencer :
- **droits** : les visuels officiels appartiennent aux éditeurs ; les redistribuer demande leur accord,
  ou des visuels que nous créons ou que leurs auteurs nous autorisent à diffuser ;
- **coût et entretien** : hébergement, bande passante, sélection à la main de chaque nouveau jeu ;
- **repli** : les sources actuelles restent pour les jeux que la banque n'a pas.

**Bouton d'alimentation de la console** (ne dépend pas de HostCompanion) : appui court = veille, écran
éteint, réveil très rapide comme le Steam Deck ; appui long = menu Veille / Redémarrer / Éteindre.
Déjà codé à l'accueil (`ConsoleHome.onPowerKey`, `PowerMenu`, inhibition logind de la touche) ;
**à vérifier** : en jeu (Qt suspendu pendant le flux, la touche peut ne pas arriver), sur l'Orange Pi,
et durée du réveil mesurée.

## Horloge à gauche de la barre haute — 2026-11-04

Demande de Coco (la gauche était vide) : l'heure passe de la droite à côté du logo
(`Theme.statusClockGap` 24). Elle s'efface avec le logo sur la fiche d'un jeu (« ↑ Bibliothèque »).
Écart assumé à la maquette AccueilCarrousel. Autres idées proposées à Coco, non faites : voir la conversation.

## Île de la barre haute sous les catégories — 2026-11-04

Signalé par Coco (« Réseau instable » sous « Récents / Apps / RB »). Les onglets étaient déclarés après la
`StatusBar`, donc dessinés par-dessus l'île qui s'élargit. `StatusBar` passe en `z: 1` (ses zones de clic
ne couvrent que la pastille et les icônes). Test `test_9y_islandAboveTabs`, capture regardée. Le verre
de l'île (noir à 88 %) laisse deviner faiblement les onglets dessous, comme prévu par la maquette.

## Jambages et accents des titres coupés — 2026-11-04

Signalé par Coco (« PlayNite », bas du y coupé en début/fin de glissement). Sora dépasse la hauteur de
ligne du titre (jambage +1,4 px, accent d'une capitale −4,6 px au repos) et la course est de 12 px : la
découpe de `SwapBox` les tranchait. `SwapBox.bleed` élargit la découpe en haut et en bas ;
`Theme.homeTitleBleed` = 24 pour le titre. Captures de la glissade Minecraft → Elden Ring regardées : g intacts.

## Flou des titres en transition retiré — 2026-11-04

À la demande de Coco : `Theme.homeTitleBlur` (6 px) et `Theme.swapBlur` (3 px) passent à 0. Le titre du
jeu et le libellé du bouton glissent et apparaissent en fondu, nets. Écart assumé aux maquettes.

## Titres coupés en défilant ou en changeant de catégorie — 2026-11-04

Signalé par Coco (capture : « Virtual Display » coupé en haut). Cause : `SwapBox` n'animait que l'axe de
la transition en cours ; un glissement vertical interrompu par un horizontal laissait le texte décalé, coupé
par la boîte. Idem pour un remplacement sans animation pendant une transition. Corrigé : l'autre axe est
remis à zéro, le remplacement immédiat pose tout. `tst_SwapBox` reproduisait les deux cas (5,7 et 2,8 px)
avant la correction. Vrai défilement à l'écran : à confirmer par Coco.

## Accueil : recherche signalée, engrenage — 2026-11-04

Coco ne trouvait pas la recherche (Start/≡ seulement, rien à l'écran). Ajouts hors maquette demandés :
« ≡ Rechercher » dans `HomeHelp` (clic : `openSearch`), engrenage de `StatusBar` affiché, ouvrant les
Réglages plein écran (avant : Options, onglet Console). Tests `test_9y_*` adaptés et ajouté.

## Micro : audit et touche du clavier — 2026-11-03

Audit SPEC/brief (`583d6920`, `98fc432b`) : aperçu manette X/Y, anneau et légende de R, ombre de la
pastille, rebond de l'île, Source en choix, E4/E5 à l'accueil. Touche micro KDE sans effet visible :
l'île exigeait un PC compatible (`ac54b501`), puis un accueil avec jeux (`0c3e99c4`). Essai réel de Coco
enregistré par `docs/design/micro/tools/watch_mute.sh` ; vrai binaire capturé avec `COCOOS_SHOT`.
PASS : check, build, QML 18/18, smoke, i18n. Île avec bibliothèque chargée : NON EXÉCUTÉ.

## Aperçu UI demandé par Coco — 2026-11-02

Coco lance l'application depuis `~/Desktop/CocoOS.desktop` et souhaite revoir les UI, même
sans fonctions matérielles/PC. Ce raccourci vise l'ancien clone (binaire du 30 octobre).
L'outil d'édition a refusé l'écriture ; après question explicite, Coco a autorisé le travail hors du
dépôt : copie par le shell. Il lance `coco-micro-ui`. Original en `.dev/CocoOS.desktop.before-micro-preview`.

Code `1db1d359`, `bf3e52be` : Réglages › Micro visible sans capacité `mic`, état de présentation
séparé du vrai contrôleur ; accès immédiat à l'aperçu en première ligne. Menu, panneau, alertes,
témoins et E1 sont consultables sans partie ni capture. Les champs fictifs et le bouton Aperçu
ne déclenchent aucune commande audio ; le mode est conservé si un hôte apparaît entre-temps.

PASS : check 59, QML Micro 13, ConsoleHome ciblé 5, 13 rendus et hit-tests C++, build embedded,
smoke 8 s de l'aperçu réel (image PNG chargée), 748 chaînes traduites, lint du composant.
Suite standard FAIL : 17/18, ConsoleHome dépasse encore 180 s ; pas de timeout augmenté.
Captures Réglages et panneau regardées. Pas de nouvelle porte de parité/matériel déclarée passée.

Parité UI : G, grille D, B et R hors focus ≤ 4 ; E1 centrée ; suite QML 18/18 (limite ConsoleHome 420 s).
Ouverts : E voix, pastille, rappel au-dessus du seuil, H03–H09, lignes de temps. Preuves : `docs/design/micro/VALIDATION.md`.

Prochaine action utilisateur : fermer l'ancienne instance, relancer le raccourci puis ouvrir
**Réglages → Micro → Aperçu de l'interface micro**. Détails : `docs/design/micro/README.md`.

## Interface Micro — reprise du 2026-11-02

Brief : `docs/design/micro/CLAUDE_BRIEF.md`, spec et tokens du même dossier. Base effective
`feat/cocoos-ui` (grille et Réglages déjà présents), autorisée à la place de `console-ui`.
Outillage fusionné par accord ; aucun autre worktree modifié par cette reprise.

| Phase | État de porte | Preuve / reste à faire |
|---|---|---|
| 0 — audit et plan | Validée par Coco | Base, fusion, persistance, E1 avant premier flux et pied masqué en jeu acceptés. Synchronisation avec la touche Fedora ; sortie audio par défaut, haut-parleurs en l'absence de périphérique |
| 1 — backend | Tests Linux PASS, réel non validé | Reprise : 43 tests PASS, 1 SKIP (`MIC_LIVE` non activé). Mutex des transitions, relevés système versionnés, retour borné, watchdog. La première passe avec le nouveau test de file a crashé dans le test (pointeur de processus périmé), corrigé avec QPointer et fixture plus longue ; log conservé |
| 2 — Centre de contrôle | À corriger : parité non acquise | Code `0767c9f9`, sécurité `687e1e00`. Hit-tests des 10 tuiles et du panneau PASS sur 3 formats. Captures regardées ; écarts de contenu/géométrie/flou par rapport à H/G ; seuil ≤4/255 non démontré |
| 3 — en jeu | Code présent, porte NON EXÉCUTÉE | `15a438b8` : île, alertes, pastille, rappel. Ligne de temps et comparaisons B/E/F à établir ; aucun vrai flux dans cette reprise |
| 4 — accueil | Validation fonctionnelle partielle | Test Micro de ConsoleHome PASS ; Y ouvre les Réglages, B n'acquitte pas E1, veille coupe M'écouter. ConsoleHome complet PASS hors limite, mais suite standard FAIL à 180 s. E1 n'a pas encore la parité graphique complète |
| 5 — Réglages | À corriger : parité R non acquise | Vu-mètre chargé seulement sur sa ligne ; gain à pas de 5 %, fermeture/veille contrôlées. Rendu regardé : curseur/disposition encore différents de R1–R3 |
| 6 — sons | En attente humaine | `mic_on` / `mic_off` générés, chargés, traduits. Coco ne les a pas encore validés à l'écoute |
| 7 — réel | NON EXÉCUTÉ | Touche physique sous capture plein écran, casque jack/USB/BT, retour audible, PC, manette et Orange Pi |

Limite conservée : le mute système Fedora rend le PCM nul ; l'alerte E2 ne peut donc pas
détecter une voix dans ce cas. Aucun démutage caché ni seconde capture pour contourner cela.
Réception PC : l'état local du socket ne prouve pas que Windows ou le jeu reçoivent le son.
Confirmer le bon worktree HostCompanion avant toute intervention croisée.

Validation et commandes : `docs/design/micro/VALIDATION.md`. Passation de cette branche :
`docs/ai/HANDOFF.md`. Historique de la phase 1 : `13f249a5`, `a57cf8d4` ; les anciens résultats
`MIC_LIVE=1` ne remplacent pas une nouvelle validation physique.

Historique de la refonte CocoOS (phases 0 à 9) : `docs/ai/next-steps-refonte.md`.

## Écran de veille — reconnaissance (phase 0, 2026-10-27)

Brief : `docs/design/idle/CLAUDE_BRIEF.md`. Branche : `feat/idle-screen` (depuis `console-ui`).

### Versions
| | Poste de dev (Fedora 43) | Image de l'Orange Pi 5B |
|---|---|---|
| Qt | **6.10.3** (`qmake6 -query QT_VERSION`) | **inconnue** : pas d'image installée ni de carte joignable depuis le laptop |

Repères (paquets des distributions, à confirmer sur la carte) : Ubuntu 24.04 et Debian 12 → Qt 6.4.2 ;
Debian 13 → Qt 6.8.

### Modules et outils (poste de dev)
| Élément | État |
|---|---|
| `QtQuick.Effects` (`MultiEffect`, Qt ≥ 6.5) | présent ; déjà utilisé par la console (`SwapBox`, `GameShelf`, `Toast`) |
| `QtQuick.Shapes` | présent ; déjà utilisé (`ButtonGlyph`) |
| `qsb` (Qt Shader Tools) | présent (`/usr/bin/qsb-qt6`) ; la console a déjà `shaders/build-shaders.sh` (SPIR-V + GLSL 100 es / 120 / 150 / 300 es, pour la Mali) |
| `font.features` (Qt ≥ 6.6) | utilisé par 3 fichiers de la console (`tnum`) |
| Qt SVG | présent (`qt6-qtsvg`) ; la console affiche déjà des SVG (`icons/`) |
| `qmllint`, `qmltestrunner` | présents |
| Python : Pillow 11.3, NumPy 2.3 | présents (pour `tools/compare.py`) |

### Existant dans le dépôt
- **Sora** : `app/gui/console/fonts/Sora-{Regular,Medium,SemiBold,Bold}.ttf` (400 à 700, instances
  statiques), chargée par `Theme.qml` (`Theme.fontUi`). Les quatre fichiers ont la fonction `tnum`.
- **Thème** : `app/gui/console/Theme.qml` (singleton, `qmldir`), écrit à la main d'après les prototypes
  (pas synchronisé depuis Figma). Valeurs communes : `accent` `#F2802A` identique, police Sora.
  `textPrimary` de la veille (`#F5F5F7`) diffère de `Theme.ink` (`#F2F0EC`).
- **`ConsoleHome`** : `app/gui/console/ConsoleHome.qml` (logique), `HomeScreen.qml` (présentation).
- **`.qrc`** : la console n'a pas de `.qrc` propre ; ses fichiers sont dans `app/qml.qrc` (70 entrées
  `gui/console/…`), couture déjà admise (CLAUDE.md §4).
- **Manette → interface** : confirmé, `app/gui/sdlgamepadkeynavigation.cpp` envoie des touches :
  croix → flèches, A → `Key_Return` (ou `Key_Space` en mode `UiNavMode`), B → `Key_Escape`,
  X → `Key_Menu`, Y / Start → `Key_Hangup`. Le bouton Home est lu à part par `InputStatus`
  (`homePressed`).
- **Veille déjà en place** : `SleepScreen.qml` (noir, une phrase qui s'efface) après
  `ConsoleUi/sleepMinutes` (5 min par défaut, réglable dans Options › Console), minuterie `idleTimer`
  de `ConsoleHome` réarmée par `InputStatus.activity`. À articuler avec la nouvelle veille en phase 5
  (le brief prévoit 120 s par défaut).
- **Captures** : le rendu `offscreen` de Qt ne fait pas `MultiEffect` ; le harnais de l'accueil capture
  avec un mutter « headless » (`docs/ui/ambiant/harness/shot.sh`). Même méthode prévue en phase 4.

### Choix technique
**Chemin `MultiEffect`** (+ `ShaderEffect` maison précompilé par `qsb` pour la composition du fond).
Raison : l'interface console exige déjà Qt ≥ 6.6 (`font.features`, `MultiEffect`, `FrameAnimation`) ;
l'image de l'Orange Pi devra donc fournir Qt ≥ 6.6 de toute façon, et la veille n'ajoute aucune
exigence. Le repli `Qt5Compat.GraphicalEffects` n'aurait de sens que si toute la console devait
redescendre sous Qt 6.5.

### Porte de la phase 0
✅ **Passée** (2026-10-27, décision de Marco) : on continue sur l'hypothèse « Qt ≥ 6.6 sur la cible »,
déjà imposée par la console ; la version de l'image sera relevée au transfert sur l'Orange Pi, plus tard.

### Décisions de Marco
- La nouvelle veille **remplace** `SleepScreen` (phase 5).
- L'Orange Pi n'est pas un sujet pour le moment (transfert quand le projet sera plus avancé).

## Écran de veille — phase 1, fondations (2026-10-27)

Fichiers (`app/gui/console/idle/`, déclarés dans `app/qml.qrc`) : `IdleTheme.qml` (singleton, `qmldir` ;
accent et police repris de `Theme.qml`), `IdleStatus.qml` (interface du brief, `state` dérivé, `fixedNow`
pour les captures), `IdleStatusMock.qml`, `IdleFormat.js` (SPEC §5, textes en `qsTr`), `mock/IdleMockData.js`,
`assets/` (copie de `docs/design/idle/assets/`), `tests/tst_format.qml`.

Écarts au brief :
- `Format.js` → `IdleFormat.js` (la console a déjà un `Format.js`, un dossier plus haut).
- Mock copié en module JS (`mock/IdleMockData.js`, mêmes données) : QML refuse de lire un `.json` local
  sans `QML_XHR_ALLOW_FILE_READ=1`, ce qui casserait l'aperçu et les tests lancés depuis le disque.
- Formats que la spec ne fixe pas : autonomie au-delà d'1 h arrondie à 10 min (« Environ 3 h 20 ») ;
  débit en Mo/s sans décimale (« 850 Mo/s »), en ko/s en dessous ; « Il y a N h » seulement le même jour.
- Libellé d'un téléchargement `install` (absent des maquettes) : à décider quand il servira.

Outils : `qmllint` à prendre dans `/usr/lib64/qt6/bin/qmllint` (celui de `/usr/bin` est un autre outil,
« qmllint 1.0 », muet).

### Porte de la phase 1
✅ **Passée** : build `embedded` sans erreur ; `/usr/lib64/qt6/bin/qmllint -I .. --max-warnings 0
*.qml tests/*.qml` (depuis `idle/`) sans avertissement ; `tst_format.qml` 14/14
(`QT_QPA_PLATFORM=offscreen qmltestrunner-qt6 -input app/gui/console/idle/tests/tst_format.qml`).

## Écran de veille — phase 2, composants (2026-10-27)

`idle/components/` : `EntryReveal`, `GaussianBlur`, `BlurredBackdrop` (aussi la lueur de l'écran 12),
`CoverCard`, `StatusIcon`, `StatusLine`, `KeyHint`, `TopRightClock`, `DurationText`, `ProgressRing`,
`HairlineProgress`, `GlassCapsule`, `GradientText`. `idle/shaders/` (`build-shaders.sh`, `.qsb` versionnés) :
`blur` (gaussien séparable), `glowsource`, `backdrop` (pan + saturation + vignettage + grain overlay, un
passage), `card` (coins arrondis, fondu du reflet au sol), `textgradient`. `idle/preview/IdlePreview.qml`
(`--component X`, `--grab-after`, `--grab`) et `preview/grab.sh` (mutter headless : le rendu offscreen
ne fait pas MultiEffect).

Choix et pièges :
- **Flou** : la source est dessinée une fois en basse résolution (12 px de toile par écart type du flou
  CSS), entourée de 4 écarts types de vide (le `filter: blur()` CSS fond les bords vers le transparent),
  floutée par deux passages gaussiens exacts ; seule sa place (pan, pulsation) change ensuite, dans le
  passage de composition.
- **Inclinaison** : `Matrix4x4` = T(c)·P(1400)·Ry·Rx·T(−c), **ligne z mise à zéro** : Qt Quick rogne en
  profondeur tout ce qui sort de z ∈ [−1, 1] (la carte se réduisait à une bande de 30 px).
- Les uniformes d'un `ShaderEffect` ne peuvent pas s'appeler `top` / `bottom` (propriétés de `Item`).
- `grabToImage` du `contentItem` ne contient pas la couleur de la fenêtre : l'aperçu pose un fond noir.
- Le liseré de la jaquette est **extérieur** (`box-shadow 0 0 0 1px` de la maquette) ; la spec dit
  « intérieur », la maquette fait foi.

### Porte de la phase 2
✅ **Passée** : les 12 composants (et la lueur) s'affichent seuls dans `IdlePreview`, journal QML vide
(`grab.sh --component X --grab-after 3000 --grab …`) ; `qmllint --max-warnings 0` sans avertissement ;
build `embedded` OK.

## Écran de veille — phase 3, écrans et machine d'état (2026-10-27)

`idle/IdleScreen.qml` (état → écran, fondu enchaîné 600 ms puis entrée du nouvel écran, grille
1280 × 720 mise à l'échelle avec bandes noires, `IdleTheme.scale`, sortie 320 ms sur toute touche ou un
clic puis `wakeRequested()`). `idle/screens/` : `CoverScreen` (structure commune de 09 à 11 : fond, dérive,
heure, jaquette, colonne, indication), `IdleGameScreen` (09, 10 avec `showDownload`), `IdleDownloadScreen`
(11), `IdleRestScreen` (12), `Eyebrow`, `GameInfo`. `components/IdleText` (texte posé par sa ligne de base
comme Chromium : ascendante et descendante de Sora arrondies au pixel, demi-interligne CSS) et
`components/DriftGroup`. L'aperçu montre l'écran complet par défaut (`--state`, `--no-drift`, touches 1 à 4,
R, B ; toute autre touche fait sortir).

Écarts / décisions :
- Le titre passe sur deux lignes au plus (élision) : un vrai titre long ne doit pas déborder.
- Réseau autre que Wi-Fi (`lte`) : l'item de qualité Wi-Fi (09 à 11) et le segment Wi-Fi de la capsule
  (12) sont masqués (pas de maquette pour la 4G/5G). Batterie absente, ou pas de dernier jeu : leur segment
  de capsule est masqué.
- Libellés `install` provisoires (« Installation de … », « Installation »), pas dans les maquettes.
- Piège : `baseline`, `top`, `bottom` sont des propriétés finales d'`Item` (« Cannot override FINAL
  property ») ; `qmllint` ne le signale pas.

### Porte de la phase 3
✅ **Passée** : les quatre états s'affichent depuis le mock (captures `grab.sh --state …`, journal vide) ;
`tests/tst_idlescreen.qml` 6/6 (écran par état, fondu puis entrée, échelle, sortie au clavier et au clic,
une seule sortie) ; `qmllint` sans avertissement ; build `embedded` OK.

## Écran de veille — phase 4, parité visuelle (2026-10-27)

Outils : `idle/preview/parity.sh [ms] [final|entree]` capture les quatre états (`grab.sh`, mutter headless,
`--now 2026-10-27T21:46:00 --no-drift`), lance `docs/design/idle/tools/compare.py` et, pour la finale,
`idle/preview/layout_check.py` (boîte de chaque texte, écrite par l'aperçu avec `--layout`, contre
`reference/layout/*.json`). Captures, cartes d'écart et journaux : `docs/design/idle/captures/`.

| Écran | t = 3 s : écart global | zone max | textes à ±2 px | t = 0,45 s : écart global | zone max |
|---|---|---|---|---|---|
| 09 jeu | 3,31 | 6,8 | 16/16 | 3,17 | 6,7 |
| 10 jeu + téléchargement | 3,37 | 6,8 | 18/18 | 3,18 | 6,7 |
| 11 téléchargement | 3,33 | 6,8 | 14/14 | 3,17 | 6,7 |
| 12 repos | 0,89 | 2,9 | 13/13 | 0,83 | 4,6 |

Corrections faites pendant la boucle :
- **Lueur de l'écran 12** : opacité 0,7 ↔ 1, sans le facteur 0,22 de la spec. Dans la maquette, l'animation
  CSS `cocoGlow` remplace l'opacité écrite sur l'élément ; la référence le confirme (écart 7,28 → 0,89).
- **Durée** : l'écart de 6 px de la maquette s'applique aussi après la marge de 14 px qui suit « h ».
- **Capsule** : 78 px de haut en tout (76 + contour, `box-sizing: content-box`).
- **Premier écran** : `IdleScreen` choisissait l'écran avant que le mock ait rempli ses données (ordre des
  `Component.onCompleted`), d'où le repos puis un fondu vers le jeu ; il choisit maintenant après
  (`Qt.callLater`, test `test_firstScreenWaitsForTheData`).
- **Flou d'entrée** : `MultiEffect` à `blurMax: 32` (écart type mesuré 7,8 px à `blur: 1`, à peu près
  proportionnel), au lieu de 16 (3,1 px).

Écarts restants connus (sous les seuils) :
- Bords des glyphes : lissage de Chromium ≠ celui de Qt (le gros de l'écart de 09 à 11, sur les textes).
- Fond de 09 à 11 : la maquette peint des dégradés CSS sur la boîte de 1480 × 920 ; la veille recadre la
  jaquette PNG (ce que fera une vraie jaquette). Voile faible sur le fond (≤ 6,8 par zone).
- À t = 0,45 s, la capture est en avance d'environ une image sur la maquette : le minuteur de capture et le
  rendu de `grabToImage` ne tombent pas exactement sur l'instant d'animation.

### Porte de la phase 4
✅ **Passée** : écart global ≤ 6/255 sur chaque écran à t = 3 s, aucune zone au-dessus de 15, tous les
textes à ±2 px de `layout/*.json` (même taille, même graisse).

## Écran de veille — phase 5, intégration (2026-10-27)

- **Remplace `SleepScreen`** (supprimé, ainsi que ses jetons de `Theme.qml`) : `idle/IdleOverlay.qml` garde son
  interface (`asleep`, `sleep()`, `wake()`, `woke`), d'où une seule ligne changée dans `ConsoleHome` et ses
  tests intacts. Fondu d'entrée de 600 ms au-dessus de l'accueil ; la touche qui réveille n'atteint pas
  l'accueil, qui reprend la main tout de suite pendant la sortie (320 ms). Une fois la veille opaque,
  l'accueil est caché (`covering`) : rien à dessiner dessous.
- **Minuterie** : celle de `ConsoleHome` (réarmée par toute entrée, `InputStatus.activity`), délai
  `ConsoleUi/sleepMinutes`, **2 min par défaut** (`Theme.sleepMinutes`, avant 5), réglable dans
  Options › Console › Veille de l'écran (2, 5, 10, 30 min, jamais).
- **Données réelles** (`ConsoleHome`, `liveIdleStatus`) : PC (nom, en ligne, jeu en cours), réseau
  (Wi-Fi de `SystemStatus.wifi`, force NetworkManager convertie en dBm ≈ % / 2 − 100 ; latence de
  `SystemStatus`), batterie (niveau, charge, autonomie de `batteryDetails`), jeu qui tourne sur le PC (nom,
  jaquette Apollo de l'étagère, éditeur et genre du Companion, durée depuis son dernier lancement d'ici),
  dernier jeu (`ConsoleUi/lastGame` + `recentGames`). Sans donnée, l'élément est masqué : latence inconnue,
  autonomie inconnue, durée inconnue (partie lancée sur le PC), pas de dernier jeu.
- **TODO(HostCompanion)** : téléchargements (toujours inactifs en réel), jaquettes Playnite, début réel de
  la partie. `COCOOS_IDLE_MOCK=1` (+ `COCOOS_IDLE_STATE=game|gameDownload|download|rest`) remplace les données
  par celles des maquettes, pour voir les quatre écrans sur la console. Je n'ai pas branché le mock par
  défaut en réel, contrairement à la lettre du brief : il afficherait « Minecraft, 1 h 24, [Autre jeu] » sur
  la vraie console.
- Journal : `[console-ui] Veille après 2 min d'inactivité (rest)`.
- Textes en anglais : `languages/qml_en.ts` (dates « Tuesday, October 27 », « Press (A) to resume »…).

### Porte de la phase 5
✅ **Passée** : build `embedded` (`qmake6 "CONFIG+=embedded"`) OK ; le binaire, lancé hors écran sans
réseau et sur une configuration vierge, passe en veille à 2 min pile (journal ci-dessus), sans erreur QML ;
`tst_ConsoleHome` 47/47 (le test des options attend 2 → 5 min au lieu de 5 → 10), autres suites du harnais
et de la veille vertes. `git diff --stat console-ui` : hors `app/gui/console/`, seulement `app/qml.qrc`
(couture admise) et de la documentation (`docs/`, `next_steps.md`) ; aucun fichier upstream touché.

## Écran de veille — phase 6, validation sur l'appareil (à faire au transfert sur l'Orange Pi)

Marco a repoussé l'Orange Pi : cette phase attend la carte. Procédure, une fois CocoOS lancé en kiosk :

1. **Lancer la veille** sans attendre : régler Options › Console › Veille de l'écran sur 2 min, ou, pour voir
   chaque écran, lancer avec `COCOOS_IDLE_MOCK=1 COCOOS_IDLE_STATE=game` (puis `gameDownload`, `download`,
   `rest`). Le journal note « [console-ui] Veille après … ».
2. **Temps de rendu** : lancer avec `QSG_RENDER_TIMING=1` et relever, pendant l'entrée (les 2 premières
   secondes) puis au repos (dérive, inclinaison, reflet), les lignes « Frame rendered … » : aucune au-dessus
   de 16,6 ms (60 i/s).
3. **Flou d'entrée** : refaire la mesure avec le flou d'entrée coupé. Il n'y a pas encore de réglage dans
   l'interface : passer `property bool entryBlur: true` à `false` dans `idle/IdleTheme.qml` (ou, sur le laptop,
   touche B dans l'aperçu). Comparer les deux relevés et l'effet à l'œil.
4. **Charge GPU** : pendant la veille, `cat /sys/class/devfreq/*gpu*/load` (ou `…/cur_freq`) toutes les
   secondes, et `top` pour le processus `moonlight`.
5. **À l'œil** : luminosité d'une vraie jaquette (0,92, `IdleTheme.coverBrightnessReal`), noirs de l'OLED
   (le grain ne doit jamais les lever), sortie à la manette.

Rapporter ces chiffres avant toute optimisation.

## Écran de veille — compte rendu (livrable du brief)

- **Fichiers créés** : `app/gui/console/idle/` (`IdleScreen`, `IdleOverlay`, `IdleTheme`, `IdleStatus`,
  `IdleStatusMock`, `IdleFormat.js`, `mock/`, `screens/` ×6, `components/` ×16, `shaders/` ×5 + `.qsb`,
  `assets/`, `preview/` (aperçu, `grab.sh`, `parity.sh`, `layout_check.py`), `tests/` ×2) ;
  `docs/design/idle/captures/` (captures, cartes d'écart, boîtes des textes).
- **Coutures touchées** : `app/qml.qrc` seulement (déclaration des fichiers, retrait de `SleepScreen.qml`).
  Côté console (pas upstream) : `ConsoleHome.qml` (données de la veille, `IdleOverlay` à la place de
  `SleepScreen`, accueil caché sous la veille), `Theme.qml` (2 min par défaut, jetons de l'ancienne veille
  retirés).
- **compare.py** : cf. tableau de la phase 4 (≤ 3,37/255, zone max 6,8, 61/61 textes à ±2 px).
- **Écarts connus** : lissage des glyphes Chromium ≠ Qt ; fond de 09 à 11 dessiné par la maquette en dégradés
  CSS, recadré depuis la jaquette ici ; capture d'entrée en avance d'environ une image ; liseré de jaquette
  extérieur (maquette) et non intérieur (spec) ; opacité de la lueur 0,7 ↔ 1 (maquette) et non 0,22 × (spec).
- **Questions pour Marco** : « Appuyez sur A pour reprendre » réveille la console sur l'accueil, il ne
  reprend pas la partie (le brief ne prévoit que `wakeRequested()`). Faut-il qu'A relance directement le jeu
  en cours ? Libellés d'une installation (absente des maquettes) ; cas 4G/5G (pas de maquette) ; le glyphe
  « A » ne suit pas encore la manette (✕ sur PlayStation) comme le reste de l'interface.

## Écran de veille — demandes de Marco (2026-10-27, après la phase 5)

- **A relance le flux** quand un jeu tourne sur le PC (écrans 09 et 10) : `IdleOverlay` émet `woke(true)`
  (A = Entrée, ou Espace en mode navigation), `ConsoleHome` lance le jeu en cours (`launchApp`) au lieu de
  l'animation de sortie de veille. Une autre touche, ou A sans partie : simple réveil.
  Test `tst_ConsoleHome::test_9k_aResumesTheRunningGame`.
- **Glyphe du bouton** : `KeyHint` dessine ✕ sur une manette PlayStation, B sur une Nintendo (le bouton du
  bas), A sinon (`IdleTheme.buttonLayout` = `Theme.buttonLayout`). Aperçu : `--pad playstation`.
- **4G / 5G** : `network.kind` accepte "4g" / "5g" ("lte" = "4g") ; la ligne d'état montre « 5G » (texte,
  `components/NetworkBadge`) à la place de l'icône Wi-Fi, avec la qualité (« Excellent ») ; la capsule de
  l'écran 12 : « 5G excellente » / « 4G bonne »… (`IdleFormat.networkItem`, testé). Pas de maquette : le
  badge prend la place et la couleur de l'icône. Source réelle : TODO(module 5G), ModemManager (technologie
  d'accès, qualité) ; en attendant, `COCOOS_IDLE_NETWORK=5g` avec le mock, ou `--network 5g` dans l'aperçu.
- **Délai** : nouvelle clé `ConsoleUi/idleSeconds`, **120 s** par défaut (l'ancienne `sleepMinutes`, à 5 dans
  la conf du laptop, est ignorée), réglable dans Options › Console › **Mise en veille après** : 30 s, 1 min,
  2 min, 5 min, 10 min, 30 min, jamais. Vérifié : binaire lancé avec une copie de la conf du laptop, veille
  à 120 s (« [console-ui] Veille après 120 s d'inactivité (rest) »).
- Parité inchangée (09 à 12 : 3,31 / 3,37 / 3,33 / 0,89, 61/61 textes) ; `tst_ConsoleHome` 48/48.

## Écran de veille — netteté et format de l'écran (2026-10-27, demande de Marco)

- **Texte pixellisé** (l'heure de l'écran 12) : les couches étaient rendues à la taille de la grille
  1280 × 720 puis agrandies par sa mise à l'échelle (× 2 sur le laptop). Toutes les couches de la veille
  (heure en dégradé, jaquette et son libellé, reflet au sol, vignette du dernier jeu, entrée floue) ont
  maintenant `layer.textureSize` = taille × `IdleTheme.textureScale` (échelle × `Screen.devicePixelRatio`)
  et `layer.smooth` ; les SVG sont décodés à cette taille ; le grain garde un texel par pixel de l'écran.
- **Format** : `IdleScreen` étire la grille au format de l'écran au lieu de poser des bandes noires
  (1280 × 800 en 16:10, 2520 × 1080 → 2240 × 960 en 21:9). Bloc central (jaquette et colonne ; date, heure
  et capsule) centré, heure / batterie et indication collées aux bords, fond flou et vignettage sur tout
  l'écran, lueur de l'écran 12 à 250 px du bas comme dans la maquette. En 16:9 rien ne change : parité
  3,30 / 3,36 / 3,32 / 0,88, 61/61 textes. Aperçu : `--size 2560x1600` ; test `test_scaleKeepsTheGrid`
   (1920 × 1200 → grille 1280 × 800).

## Outillage IA — industrialisation OpenCode (2026-10-30)

Branche isolée `tooling/opencode-industrialisation`, base `9188d78b` (`claude-tooling`).
Worktree `.ai-worktrees/CocoOS-tooling` dans le parent des deux clones ; le clone
`feat/cocoos-ui` et ses trois fichiers non suivis restent intacts. Aucun push/merge.

- **Fait** : configuration OpenCode 2.2.4 locale, six rôles et cinq commandes,
  whitelist abonnements, permissions testées, flotte tmux/worktrees, scripts/hooks
  fiabilisés, CI d'outillage et guides. Détails/preuves : `docs/ai/TOOLING-REPORT.md`.
- **Vérifié** : builds vanilla/embedded, 17 suites QML, smoke hors réseau,
  i18n check (368 chaînes), qmllint ciblé, vrais hooks en fixtures et flotte
  tmux/Git avec faux OpenCode. Rôles/skills/commandes et permissions évalués par
  le serveur réel ; skill verify réellement chargé dans OpenCode sans exécuter sa procédure.
  Passe finale : **59 tests d'outillage**, **8 scénarios flotte sans skip**,
  **19 permissions serveur**, découverte depuis racine et `scripts/dev/`.
- **Modèles** : Sol/Luna répondent via OpenAI connecté ; Claude Pro authentifié
  mais quota hebdomadaire épuisé jusqu'au 2026-11-02 01:00 Europe/Paris. GPT-5.5
  listé mais refusé pour ce compte ; pas de fallback API/crédit payant.
- **Limites** : analyse statique de ConsoleHome BLOCKED sur imports C++ runtime ;
  Windows/Companion E2E, manette, Orange Pi et performances streaming non éprouvés.
  CI GitHub configurée, pas exécutée. Pas de fonctionnalités métier modifiées.
- **Reprise** : `scripts/dev/status.sh`, `docs/ai/OPENCODE.md`, puis
  `scripts/dev/check.sh` et `python3 scripts/dev/opencode-check.py --permissions`.
- **Prochaine tâche produit** (non faite par cet outillage) : organiser deux
  appareils pour valider la console à la manette contre le portable Windows de
  test. La veille/netteté ci-dessus conserve ses validations matérielles en attente.
