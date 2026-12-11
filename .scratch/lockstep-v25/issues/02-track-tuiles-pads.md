# 02: Page Track : en-tête, tuiles, pads

**What to build:** la page track de la v25 remplace Sound. En-tête : numéro de la Track sélectionnée dans sa couleur,
machine avec ‹ › et liste des familles au clic sur son nom. Tuiles des sections dans l'ordre du son, chaque valeur
avec sa jauge et la couleur de sa famille de sections ; un étage éteint se grise ; clic sur un titre donne la place
à toutes ses valeurs (focus). Une valeur se glisse de haut en bas (Shift fin), à la molette, et le double-clic rend
sa valeur d'origine. En bas, le bandeau des 16 pads (couleur, numéro, voyant de Hit, nom, ce qu'elle tient) ; un
clic sur un pad sélectionne la Track pour toutes les pages.

**Blocked by:** 01

**Status:** ready-for-agent

- [ ] Toutes les valeurs que Sound montrait ont une place sur la page track ; `coverage()` passe sans Sound.
- [ ] Glisser, Shift, molette et double-clic vérifiés par le test sur une valeur continue et une liste.
- [ ] Changer de machine par ‹ › et par la liste ; une machine sans un paramètre en cache la case, sans déplacer
      les autres.
- [ ] Pads aux places de la maquette ; le voyant suit les Hits ; clic sélectionne.
- [ ] Places comparées à la maquette par le test ; frame sans changement : rien repeint ; garde-fou vert.
