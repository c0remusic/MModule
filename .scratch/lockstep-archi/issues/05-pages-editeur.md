# Les pages de l'éditeur, des modules

Type: AFK
Status: en cours : FX fait (2026-12-03), cinq pages restent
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

## Fait

- 2026-12-03, FX : la page dans son fichier (`edDrumsEditorFx.cpp`, 475 lignes sorties de `edDrumsEditorScreen.cpp`),
  sa géométrie, ses zones pour les tests, ses cellules, son dessin ; sa part de `layoutKey` (`fxKey`) à côté de ce qui
  la lit. Ce que les pages partagent (le pied, ses points de page, la casse des mots, les sorties, les couleurs des
  retours) passe dans `edDrumsEditorScreen.h`, que le fichier de chaque page inclut.
- Vérifié pixel pour pixel : les 67 PNG de `edDrumsEditorTest` avant et après, identiques sauf trois de Browse qui
  varient d'un rendu à l'autre sans changement (deux rendus de référence le montrent : leurs aperçus se rendent sur
  un fil à part).
- Pas encore : l'état de la page sorti d'`Editor` (`m_fx`, `m_fxDetail`, `m_fxPage` restent ses membres) ; un hôte
  de page qui ne donnerait à une page que ses outils (cellules, zones, regard). À décider avant les pages suivantes,
  qui sont plus grosses (Browse ~1 700 lignes, Seq, Sound).

## Critère de fin

- Les six pages modules ; `edDrumsEditor.h` sans l'état des pages.
- Images identiques, tests verts, coût d'une frame inchangé (`edDrumsPerfBench`).
