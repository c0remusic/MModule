# Socle B dans l'éditeur

Type: AFK
Status: ready-for-agent
Blocked by: 09

## Quoi

L'éditeur passe à la disposition du concept B : fenêtre 1920 x 1008, écran à gauche, rangée des 16 pistes dessous,
deck à droite. Tout ce que l'ancienne plaque faisait marche au même titre sur la nouvelle.

## Décidé

- Unité 640 x 336 mm, 3 px/mm ; la mise à l'échelle existante de l'éditeur suit la nouvelle largeur.
- Écran en 14, 16 (466 x 230,5) : les pages s'y dessinent sans changer de taille.
- Bandeau au-dessus de l'écran : LED ACTIVE à gauche, chemin de la page (« Sound · Track 1 · Filter ») à droite,
  centrés entre le bord et le cadre.
- Par piste (pas 466 / 16 depuis x 14) : petit écran du nom (y 258,5, nom centré, écrit par l'éditeur), LED PLAY
  (y 268), pas (y 289), fente LOCK (y 307,5) ; clics et états repris de l'ancienne rangée.
- Deck : Menu, six touches de page avec leur LED, Page et Follow, quatre fentes de pages de pas (1–16 à 49–64),
  témoins d'activité. Chaque touche a son rectangle de clic, aucun sous 14 px à 75 %.
- Témoins : MAIN et OUT 1–15 allumés tant que du son sort (crêtes de sortie existantes, seuil à fixer et dire), MIDI à
  chaque note reçue de l'hôte (tenu un court instant), USB allumé tant que le plug-in tourne.

## Critère de fin

- [ ] Capture du plug-in à 1920 x 1008 à côté de `B-fige/deck-hd.png` réduit : mêmes zones.
- [ ] Les tests de l'éditeur suivent la nouvelle disposition (clics des touches, pas, Lock, Play) ; gate vert.
- [ ] Les témoins vus allumés et éteints dans un test (note reçue, son sur Main, silence).
