# Les pages de l'éditeur, des modules

Type: AFK
Status: ready-for-agent
Blocked by: aucun

## Quoi

Chaque page (Sound, Seq, Master, FX, Kits, Browse) est éclatée : son état en membres d'`Editor`, un `build*` et un
`draw*` dans `edDrumsEditorScreen.cpp` (6 400 lignes), sa part d'une `layoutKey()` tenue à la main (13 commits depuis
novembre), 39 accesseurs `*Area()` pour les tests. Un état lu par le build mais oublié par la clé donne une mise en page
périmée sans que rien ne le dise. `browsePlayArea` recalcule la boîte que `buildBrowse` pose.

## Décidé (par défaut)

- Page par page, la plus petite d'abord (FX, Kits, Master, puis Browse, Seq, Sound) : chaque page devient un module
  qui garde son état, se construit, se dessine, donne sa part de clé et ses zones ; `Editor` devient l'hôte (plaque,
  tick, routage, menu).
- Les zones d'une page viennent de ce qu'elle a construit, plus recalculées ; les accesseurs de test passent par la
  page.
- Pixel pour pixel : les PNG de `edDrumsEditorTest` identiques avant et après chaque page.

## Critère de fin

- Les six pages modules ; `edDrumsEditor.h` sans l'état des pages.
- Images identiques, tests verts, coût d'une frame inchangé (`edDrumsPerfBench`).
