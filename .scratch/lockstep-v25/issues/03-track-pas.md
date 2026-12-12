# 03: Page Track : rangée de pas

**What to build:** sous les tuiles de la page track, la rangée de pas de la Track sélectionnée, comme la v25 : un
appui pose ou ôte un trig et le glisser peint ; clic droit (ou glisser droit) choisit les pas, cadrés rouge, et les
valeurs tournées alors deviennent des Locks sur eux ; un trait par section verrouillée sur chaque pas, dans la
couleur de la section ; ligne de lecture verte ; numéros sous les pas sur une bande par groupe de quatre ; pages de
pas, longueur de Track et doubler dans l'en-tête. Remplace le Detail de Seq pour la Track sélectionnée.

**Blocked by:** 02

**Status:** done

- [x] Trigs posés, ôtés et peints ; le pattern du Processor le reflète.
- [x] Pas choisis : une valeur tournée pose un Lock sur chacun ; double-clic l'ôte ; Esc vide le choix.
- [x] Doubler rejoue les pas avec tout ce qu'ils portent, jamais au-delà de 64 (mot grisé alors).
- [x] La lecture se voit sur un pas choisi.
- [x] Places comparées à la maquette ; frame sans changement : rien repeint ; garde-fou vert.

## Notes

- La rangée sous les tuiles, dans les colonnes des pads : cases de 28 à 700 px, trait vert à 729 ; bande et numéros
  à 736-752, à égale distance des pas et des pads (8 px ; la maquette mettait 4 et 12, demandé le 2026-12-12). Les
  bandes de Lock des 16 Tracks, parties au ticket 02, reviennent ici pour la Track sélectionnée.
- Bouton droit : seule une zone qui le prend le reçoit (`Hit::right`) ; ailleurs il reste sans effet, comme avant.
  Appuyer et glisser à droite choisit ou relâche les pas, ce que décide la première case touchée.
- Un pas choisi porte une barre rouge en haut de sa case, comme un pad la couleur de sa Track, et non le cadre rouge
  de la maquette (demandé le 2026-12-12).
- Un pas porte un trait par section qu'il verrouille, dans l'ordre du son ; Machine 1-24 comptent pour la voix.
- DOUBLE copie les pas 1 à n sur n+1 à 2n avec réglages et Locks (`Pattern::copyStepsFrom`), puis double la longueur ;
  grisé et sans effet au-delà de 64. Une page au-delà de la longueur allonge la Track jusqu'à sa fin.
- La longueur s'affiche sans se régler ici, comme dans la maquette : la page Pattern (ticket 04) la règle par Track.
