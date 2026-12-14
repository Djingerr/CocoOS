Implémente le mélangeur de volume de CocoOS.

Lis d'abord `docs/design/mixer/CLAUDE_BRIEF.md`, puis `SPEC.md`, `tokens.json` et les
captures de `docs/design/mixer/reference/png/`. La partie PC existe : `GET /v1/audio` et
`POST /v1/audio/{id}` dans HostCompanion (`docs/protocol.md`) ; demande-moi le chemin de
ce worktree.

Le piège principal : le Centre de contrôle n'existe que pendant le flux, quand Qt est
suspendu. Le dessin passe par QPainter (`streampainter`) et le réseau doit tourner sur
son propre fil, comme `MicStreamer`.

Avant tout code : fais l'état des lieux, vérifie les affirmations du brief contre le dépôt,
propose ton plan et pose tes questions. Ensuite, avance phase par phase et ne passe à la
suivante que si sa porte est validée. Rapporte PASS / FAIL / BLOCKED / NON EXÉCUTÉ.
