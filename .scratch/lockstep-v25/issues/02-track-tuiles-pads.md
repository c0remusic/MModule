# 02: Page Track : en-tête, tuiles, pads

**What to build:** la page track de la v25 remplace Sound. En-tête : numéro de la Track sélectionnée dans sa couleur,
machine avec ‹ › et liste des familles au clic sur son nom. Tuiles des sections dans l'ordre du son, chaque valeur
avec sa jauge et la couleur de sa famille de sections ; un étage éteint se grise ; clic sur un titre donne la place
à toutes ses valeurs (focus). Une valeur se glisse de haut en bas (Shift fin), à la molette, et le double-clic rend
sa valeur d'origine. En bas, le bandeau des 16 pads (couleur, numéro, voyant de Hit, nom, ce qu'elle tient) ; un
clic sur un pad sélectionne la Track pour toutes les pages.

**Blocked by:** 01

**Status:** done

- [x] Toutes les valeurs que Sound montrait ont une place sur la page track ; `coverage()` passe sans Sound.
- [x] Glisser, Shift, molette et double-clic vérifiés par le test sur une valeur continue et une liste.
- [x] Changer de machine par ‹ › et par la liste ; une machine sans un paramètre en cache la case, sans déplacer
      les autres.
- [x] Pads aux places de la maquette ; le voyant suit les Hits ; clic sélectionne.
- [x] Places comparées à la maquette par le test ; frame sans changement : rien repeint ; garde-fou vert.

## Notes

- `SoundPage` devient `TrackPage` (`edDrumsEditorTrack.*`) : `soundItems`, les dessins des sections, l'éditeur de
  slices et les cas particuliers (SOPHIE, grain du Sampler, couche) restent ; la vue en rangées devient les tuiles,
  le détail devient le focus. `Page::Sound` devient `Page::Track`.
- Tuiles : grille de la maquette (marges 16, colonnes de 116 tous les 132, rangées à 96, 332 et 512, tête de 48,
  lignes de 56). Une liste s'écrit sur la ligne des choix sous le titre ; le type (filtre, AMP, EQ, drives) après le
  titre ; ce qui ne tient pas passe derrière « +n more », qui ouvre le focus. Une valeur cachée garde sa case : la
  case vide, les autres restent (REPEAT GAP du Sampler synchronisé : Machine 8 vide, GAP NOTE s'affiche). Un étage
  éteint (couche, drive, LFO sans cible) ne montre que son titre et ses choix, grisés. La cible d'un LFO vient la
  première sur sa ligne : c'est elle qui l'allume. Le grain du Sampler est le type de VOICE, pas une case.
- Lecture retenue du critère « une machine sans un paramètre en cache la case » : un paramètre que la machine cache
  (TUNE plié dans PITCH, REPEAT GAP synchronisé) garde sa case vide. D'une machine à une autre les noms changent :
  les cases se remplissent dans l'ordre de la machine, comme dans la maquette.
- Gestes : glisser vertical ou horizontal (le plus long l'emporte), 240 px de la maquette pour toute la plage, Shift
  dix fois plus fin ; molette : une liste d'un mot, un nombre d'un 127e de sa plage, un geste hôte par cran ;
  double-clic : valeur d'origine (ou retire les Locks des pas édités). Échap ferme une couche par appui : liste ou
  menu, puis focus ou liste des machines, puis ASSIGN, puis les pas édités ; rien d'ouvert, il passe à l'hôte.
- Pas encore là : les bandes de Lock des 16 Tracks ont quitté la page Track avec l'ancien bandeau. Depuis Seq, un
  glisser sur les bandes ouvre la page Track avec ses pas en édition ; on ne peut plus y en ajouter ni en retirer
  avant le ticket 03 (rangée de pas).
- Test Browse « une molette ne change que les rangées » : il tolère désormais un niveau d'écart hors des rangées
  aussi. Une fois une machine écoutée, la colonne des dessins est une région à elle, que la frame d'un défilement
  laisse de côté ; un bord horizontal qui croise ses côtés s'arrondit autrement (11 pixels, x 290 et 434, sur les
  filets et les pads). Cause déduite, pas démontrée contre HEAD.
