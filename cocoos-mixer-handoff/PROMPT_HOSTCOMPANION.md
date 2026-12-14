Complète `/v1/audio` pour le mélangeur de la console. Commence par `docs/protocol.md`
(source de vérité), puis le code et les tests. Changement rétrocompatible.

1. Ajoute la capacité `"audio"` à `GET /v1/info` (`InfoEndpoints.cs`).
2. Ajoute `active` (bool) à chaque appli : une de ses sessions émet du son en ce moment
   (crête NAudio `AudioMeterInformation` au-dessus d'un seuil, sur une courte fenêtre pour
   que la valeur ne clignote pas).
3. Ajoute `game` (bool) : l'application du jeu en cours. Le PID de lancement peut être
   faux quand un launcher détache le jeu (CLAUDE.md §9.3) : propose ta méthode avant de la
   coder. Dans le doute, `false`. Le jeu en tête de liste.

Étends `AudioMixerTests`, compile en Release sur DJINGER, puis, avec mon accord, déploie
et vérifie `GET /v1/audio` avec un jeu et Discord ouverts.
