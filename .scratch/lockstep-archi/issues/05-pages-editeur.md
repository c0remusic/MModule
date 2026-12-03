# Les pages de l'éditeur, des modules

Type: AFK
Status: en cours : FX, Kits, Master et Browse faits (2026-12-03), Seq et Sound restent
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
- 2026-12-03, FX module : `FxPage` (`edDrumsEditorFx.h`) garde son état (l'effet montré, le détail, sa page), donne
  sa clé, se construit, se dessine et donne ses zones ; `Editor` n'en garde que `showFx` et `fxPage()`, par où les
  tests lisent les zones. La page ne voit d'`Editor` que `PageHost` (`edDrumsEditorPageHost.h`) : le Processor, le
  choix et la valeur d'un paramètre, une zone cliquable, une cellule, un regard, « état changé », le haut, les mm en
  pixels. `SoundItem` passe dans `ui` (alias dans `Editor`).
- Vérifié : les 67 PNG identiques à la référence pixel pour pixel, sur deux rendus. Les écarts de somme MD5 notés
  plus haut (Browse, et parfois Sound) viennent de l'encodage des PNG, pas des pixels : les deux rendus de référence
  sont identiques pixel pour pixel eux aussi.
- 2026-12-03, Kits module : `KitsPage` (`edDrumsEditorKits.h/.cpp`, ~450 lignes sorties de
  `edDrumsEditorScreen.cpp`) garde son état (le Slot choisi, la page des rangées, le détail, le mot armé) et ses mots ;
  `Editor` n'en garde que `showKits` et `kitsPage()`. `PageHost` gagne ce qu'une page d'actions demande : la Track
  montrée et ses paramètres, un message, un fichier choisi, une liste, le champ de nom, le son d'une Track sauvé et
  chargé. `slotNumber` passe dans `edDrumsEditorScreen.h` (Browse le lit aussi). Les 67 PNG identiques pixel pour
  pixel.
- 2026-12-03, Master module : `MasterPage` (`edDrumsEditorMaster.h/.cpp`, ~420 lignes sorties) garde son état (le
  détail, la valeur du seuil pendant qu'on traîne sa courbe, la crête tenue de chaque vu-mètre, sortie d'`Editor`).
  `PageHost` gagne une cellule faite par la page, une Track montrée, le réveil du master. `cellOf` et `hashOf` passent
  dans `edDrumsEditorScreen.h` (Sound les lit aussi). Les 67 PNG identiques pixel pour pixel.
- 2026-12-03, Browse dans son fichier (`edDrumsEditorBrowse.cpp`, 1 310 lignes sorties telles quelles) : sa
  géométrie, ses zones pour les tests, sa liste, ses rangées, ses mots, son dessin et son détail. Restent dans
  `edDrumsEditorScreen.cpp` le champ de nom et la liste que les pages partagent, et les zones de Sound et du
  sélecteur qui étaient rangées là. L'état de Browse reste membre d'`Editor` : `Editor` le lit hors de la page (champ
  de recherche, molette, glisser vers une Track, double-clic, Locker, choix d'un sample pour un Lock ou un layer), à
  sortir à l'étape suivante. Les 67 PNG identiques pixel pour pixel.
- 2026-12-03, Browse module : `BrowsePage` (`edDrumsEditorBrowse.h`) garde son état (la bibliothèque, le filtre, la
  famille et la source de Machines, la recherche, le tri, l'entrée et son détail, le défilement, l'écoute, le glisser,
  la source armée, ce que l'audition a joué, les rangées construites et le drapeau de la molette), sorti d'`Editor`.
  `Editor` garde les champs de recherche et de nom, la lecture du Locker, le choix d'un sample pour un Lock ou un
  layer et le dépôt sur une Track ; il appelle la page depuis la molette, la recherche, le double-clic, la cellule
  Machine, `pickSample`, `importRytmSound` et `startLocker`. `PageHost` gagne `redraw`, `setNormalised`,
  `machineName`, `pickingStep`, `pickingLayer`, `putSample`, `dropTrack`, `dropSample`, `chooseFolder` (31 méthodes).
  Les tests lisent la page par `browsePage()`. Les 67 PNG identiques pixel pour pixel.
- 2026-12-03, Seq dans son fichier (`edDrumsEditorSeq.cpp`, ~2 000 lignes sorties de `edDrumsEditorScreen.cpp`) :
  le Detail d'une Track, les tracks et les patterns, avec leurs aides de l'espace anonyme (en-tête, rangée de trigs,
  lignes de Locks, listes d'un pas, conditions). Tel quel, sauf 19 lignes repliées à 120 colonnes. `patternName` et
  `soundColour`, que Sound ou d'autres lisent aussi, passent dans `edDrumsEditorScreen.h`. L'état de Seq reste membre
  d'`Editor`, à sortir à l'étape suivante. Les 67 PNG identiques pixel pour pixel. Restent dans l'espace anonyme de
  `edDrumsEditorScreen.cpp` `SG`, `SC`, `beatA`, `beatB`, `beat`, `fitted` et `dashed`, que rien ne lit : code mort antérieur, signalé.
- `PageHost` compte 22 méthodes après trois pages, une seule implémentation : à surveiller avec Browse, Seq et Sound,
  qui demanderont plus (les gestes d'une cellule, le glisser vers une Track, les Locks).
- Interface `Page` commune pas encore écrite : tant que quatre pages restent des fonctions d'`Editor`, le `switch` de
  `layout` et de `drawPage` ne s'en simplifie pas. Elle viendra quand les pages seront toutes des modules.

## Critère de fin

- Les six pages modules ; `edDrumsEditor.h` sans l'état des pages.
- Images identiques, tests verts, coût d'une frame inchangé (`edDrumsPerfBench`).
