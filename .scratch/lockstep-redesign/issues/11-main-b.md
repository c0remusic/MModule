# Main en alu tourné

Type: AFK
Status: done (2026-11-30)
Blocked by: 09, 10

## Quoi

Le bouton Main du concept B (566, 251, diamètre 26 mm) devient le contrôle du volume principal (`master_volume`, le
même paramètre que la tranche Main de la page Master) : il tourne, et son arc de tirets montre le niveau.

## Décidé

- Chapeau en alu tourné : une série d'images (filmstrip) rendue avec la plaque, même lumière, le reflet en éventail
  fixe et le point qui tourne, de -135 à 135°.
- Arc de tirets orange autour : le niveau de sortie de Main, allumé tiret par tiret ; tirets éteints dans la plaque,
  allumés en découpe. Échelle imprimée −∞, −24, −12, −6, 0.
- Glisser vertical et molette comme les autres encodeurs ; double clic à la valeur par défaut.

## Fait

- Pas de série d'images : le chapeau est tourné, symétrique autour de son axe sous une lumière fixe, donc chaque image
  serait la même au point près. Les plaques sont rendues sans le point (`STATE` dans `concept_scene.py`) et l'éditeur
  le dessine (0,84 mm, à 7,95 mm du centre) à l'angle de `master_volume`, de -135 à 135°.
- L'arc : le premier point toujours allumé, puis un tiret par pas du niveau de Main sur l'échelle imprimée (−∞, −24,
  −12, −6, 0 dB aux positions 0 ; 0,36 ; 0,64 ; 0,82 ; 1), chaque tiret une partie de la plaque allumée. Le reflet des
  tirets sur l'alu reste hors des plaques (la zone `knob_mm` vient toujours de la plaque au repos).
- Glisser : le sens le plus long du geste, 60 mm pour la course, Maj dix fois plus fin, un seul geste hôte ; double
  clic : la valeur par défaut.

## Critère de fin

- [x] Le point garde son contraste sur toute la course : noir sur alu clair, le chapeau étant le même à tout angle.
- [x] Capture du bouton (`out_concepts/knob-compare.png`) à côté de `B-fige/deck-hd.png`.
- [x] Le volume suit le bouton dans un test (`mainKnob` : glissé, un geste, double clic, arc repeint quand Main
  sonne) ; gate vert.
