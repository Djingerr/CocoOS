Nouveau chantier : l'interface du micro (passthrough, coupure, panneau, réglages).

Tout est dans `docs/design/micro/`. Lis dans cet ordre : `CLAUDE.md` (s'il a changé depuis ta
dernière lecture), puis `docs/design/micro/CLAUDE_BRIEF.md`, `SPEC.md`, `tokens.json`, et regarde
les captures de `docs/design/micro/reference/png/`.

Avant tout code :
1. Localise l'implémentation du passthrough micro que j'ai ajoutée et explique-moi en quelques
   lignes comment elle marche (capture, envoi, où brancher le niveau, la coupure et le gain).
2. Fais l'état des lieux du menu en jeu (`backend/streammenu` + `streampainter`), de la
   `StatusBar` et des Réglages tels qu'ils sont aujourd'hui.
3. Propose un plan phase par phase (celui du brief, adapté à l'existant), avec la liste des
   fichiers créés / modifiés et toute couture upstream éventuelle.
4. Pose-moi les questions de la fin du brief.

N'écris pas de code avant que j'aie validé le plan. Travaille sur une branche `feat/micro-ui`
partie de `console-ui`, et tiens `next_steps.md` à jour à chaque porte.
