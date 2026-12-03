# Les pages de l'éditeur, des modules

Type: AFK
Status: done (2026-12-03)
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
  `edDrumsEditorScreen.cpp` `SG`, `SC`, `beatA`, `beatB`, `beat`, `fitted` et `dashed`, que rien ne lit : code mort
  antérieur, signalé.
- 2026-12-03, Seq module : `SeqPage` (`edDrumsEditorSeq.h`) garde son état (le pas et la vue du Detail, les lignes de
  Locks et leur défilement, le menu + LOCK, la ligne armée, l'onglet, la page de l'Overview, le pattern choisi et la
  page de la chaîne, les presse-papiers et l'annulation, le geste sur la grille, les lignes et les entrées
  construites), sorti d'`Editor` (`edDrumsEditor.h` passe de 497 à 408 lignes). Sa part de clé : `key()` toujours,
  `contentKey()` quand la page est montrée. `Editor` garde `showSeqTab` et `seqPage()` ; il appelle la page quand la
  Track montrée change (`trackChanged`), au changement de page (`shutMenu`), au tick (`followRow`), au clic (la ligne
  armée), quand le pattern change (`refreshLines`) et quand un Lock est choisi (`showStep`). `ui::Press` passe dans
  `PageHost` avec `press()` ; `PageHost` gagne aussi le pattern et son édition, un trig, la page de pas et le suivi,
  l'export MIDI d'un pattern (son FileChooser reste à l'`Editor`) et le glisser d'un fichier hors de la fenêtre, la
  Machine d'une Track, le nom d'un Lock, les couleurs, le choix d'un sample pour un Lock (47 méthodes). `choiceOf`
  passe dans `edDrumsEditorScreen.h` (Browse en gardait une copie). Un comportement change : le double-clic qui annule
  sur la vue des Tracks montre la Track par `showTrack`, qui ferme aussi le menu + LOCK et remet le défilement des
  Locks à zéro, comme tout autre changement de Track. Ce changement relance le layout sous le double-clic, qui
  libérait la fonction en cours d'appel (`mouseDown` l'appelait dans `m_hits`) : `mouseDown` en appelle maintenant une
  copie, et un test nouveau rejoue ce double-clic sur une autre Track. Les 67 PNG identiques pixel pour pixel.
- 2026-12-03, Sound dans son fichier (`edDrumsEditorSound.cpp`, 1 212 lignes sorties de `edDrumsEditorScreen.cpp`,
  qui garde 546 lignes) : les rangées et le détail, les cellules, les dessins des sections, les zones de test
  (`voiceArea`, `sliceGridArea` compris), avec leurs aides de l'espace anonyme (géométrie, `tuneReference`, noms des
  cibles, réponse du filtre, forme du LFO). Ligne pour ligne : les lignes d'avant se retrouvent toutes dans les deux
  fichiers, seuls les en-têtes changent. L'état de Sound reste membre d'`Editor`, à sortir à l'étape suivante. Les
  67 PNG identiques pixel pour pixel.
- 2026-12-03, Sound module : `SoundPage` (`edDrumsEditorSound.h`) garde son état (la section montrée, la page des
  rangées, la page du détail, la marque de SLICE tenue), sorti d'`Editor`, avec ses `soundItems`, son dessin, SLICE et
  ses zones ; sa part de clé (`key()`). `Editor` garde `showSoundSection`, `showSoundRows`, `showMachinePage` (qui
  donnent aussi le focus aux blocs de la voix) et `soundPage()`, par où les tests lisent les zones. L'ASSIGN des LFO
  reste à `Editor` (`m_assign`) : il vise des cellules et colore leurs noms hors de la page. `addSoundCell` revient
  dans `edDrumsEditorScreen.cpp` (Master l'appelle aussi). `PageHost` gagne le grain du Sampler et sa page, le choix
  d'un sample, la vue de Sound montrée, l'ASSIGN armé (54 méthodes). Les 67 PNG identiques pixel pour pixel.
- 2026-12-03, interface commune : `ScreenPage` (`edDrumsEditorPageHost.h`) donne `key`, `contentKey`, `build` et
  `draw` ; les six pages en héritent. `Editor` les tient dans `m_pages`, dans l'ordre de `Page` : la clé de layout
  prend la clé de chacune et le contenu de celle montrée, `layout` et `drawPage` appellent celle montrée, les deux
  `switch` tombent. Les 67 PNG identiques pixel pour pixel. Signalé, pas touché : `Editor::redesigned()` nomme les
  six pages, donc vaut toujours vrai.
- `edDrumsPerfBench` le 2026-12-03 avec Ableton Live ouvert : toutes les pages plus lentes d'un tiers environ qu'au
  relevé du 2026-12-02 (Sound au repos 66 µs la frame contre 50, Kits 43 contre 30), Kits compris, que rien n'a
  touché depuis : la charge de la machine, pas encore une preuve. À refaire Live fermé avant de clore le ticket.
- `edDrumsPerfBench` le 2026-12-03, Live fermé, avant le ticket (`4e86133f`) et après (`f8c34c5d`), trois passes
  chacun en alternance, médianes : chaque page au repos et en lecture entre -2 % et +6 % (Sound au repos 50,9 µs la
  frame contre 50,3, Seq 45,4 contre 44,4, Browse en lecture 101,3 contre 101,0, Kits en lecture 31,5 contre 33,5),
  le pas de molette de Browse 3,0 ms contre 3,1, les plages des passes se recouvrant partout : coût d'une frame
  inchangé. Le relevé Live ouvert était bien la charge de la machine.
- `PageHost` compte 47 méthodes après cinq pages, une seule implémentation : large, mais chaque méthode sert une page.
  Sound la fera grossir encore ; à regrouper après Sound, quand on verra ce que les pages partagent.

## Critère de fin

- Les six pages modules ; `edDrumsEditor.h` sans l'état des pages.
- Images identiques, tests verts, coût d'une frame inchangé (`edDrumsPerfBench`).
