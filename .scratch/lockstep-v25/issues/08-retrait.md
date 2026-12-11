# 08: Retrait des anciennes pages

**What to build:** une fois les quatre pages en place, l'éditeur ne garde plus rien de l'ancien : pages Sound, Seq,
Master, Fx, Kits et Browse retirées. Les tests de l'éditeur ne visent que les quatre pages. (Les images des plaques,
leurs sprites, `deck_manifest.json` et le code qui les dessinait sont partis au ticket 01, qui les laissait sans
usage.)

**Blocked by:** 02, 03, 04, 05, 06, 07

**Status:** ready-for-agent

- [ ] Aucun fichier ni asset des anciennes pages ou des plaques ne reste au build.
- [ ] `coverage()` : chaque paramètre a un contrôle sur les quatre pages.
- [ ] Taille du plug-in et coût d'une frame repeinte mesurés avant et après.
- [ ] Garde-fou vert sans test sauté.
