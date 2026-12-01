# Page Seq : patterns

Type: AFK
Status: done
Blocked by: 03

## Quoi

L'onglet patterns de `concepts/v17-seq.html` (capture `v18-seq-patterns.png`), maquetté le 2026-11-30. Remplace la
version de ce ticket qui attendait sa maquette ; la vue Overview est devenue la vue tracks du ticket 03.

## Décidé

- Les 128 patterns, huit banques A à H de seize, la lettre de la banque à gauche ; le pattern joué plein blanc, le
  suivant cadré de blanc avec « next » (il part à la fin de la mesure), un pattern vide plus sombre.
- Un clic choisit ; glisser une case dans la chaîne l'y insère ; une entrée de la chaîne glissée change de place,
  lâchée hors de la chaîne elle part (gestes du Seq approuvé).
- Dessous : « chain », ses entrées, celle qui joue en vert, « + » ; « request » à droite.

## Fait (2026-12-01)

- Grille de la maquette ; le pattern choisi cadré de gris, sa place dans la chaîne en vert dans sa case.
- Chaîne : dix entrées par page (« entries a–b of n » tourne), chacune avec −, + et fill dessous, ×n ou la passe
  en cours ; « + » ajoute le pattern choisi. À droite : empty, play, midi export (glissable vers l'hôte), request.
- APPEND ON retiré : « + » le remplace (un clic de plus par entrée). À rouvrir si le mode manque.
- Sur cet onglet, copy, paste, clear de l'en-tête prennent le pattern choisi ; shift n'y est pas.

## Critère de fin

- [x] Capture à côté de la maquette.
- [x] Choix, insertion et retrait dans la chaîne testés ; gate vert.
