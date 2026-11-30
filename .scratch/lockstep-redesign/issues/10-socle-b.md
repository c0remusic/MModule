# Socle B dans l'éditeur

Type: AFK
Status: done (2026-11-30)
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

## Fait

- Les plaques du ticket 09 dessinent l'unité ; chaque lumière est une partie de la plaque allumée posée sur celle au
  repos (`deck_manifest.json` embarqué), un état faible à 30-50 % : page de pas que la piste atteint, piste montrée
  sur PLAY, pas qui joue, pas qui porte des Locks.
- Les pages de l'écran gardent leur repère (écran en 12, 12) et sont décalées de 2, 4 mm vers l'écran de B, au dessin,
  aux clics et aux zones repeintes (`ui::PageDX`, `PageDY`, `Hit::unit`, `Region::unit`, `Editor::toPx` et
  `toPxUnit`) : rien à réécrire avant les tickets 02 à 07.
- Seuil des témoins de sortie : -50 dB sur la crête. MIDI : 150 ms après chaque note de l'hôte
  (`Processor::hostNotes`). USB et ACTIVE allumés tant que le plug-in tourne.
- Chemin de page au-dessus de l'écran : « PAGE · TRACK n » (ou MENU), à l'encre de la plaque.
- Retiré : les anciennes plaques (b0, b1, b2, sa), la couleur de piste sur la touche, le vumètre de l'écran LCD, les
  numéros de pas dessinés (ils sont sur la plaque).

## Critère de fin

- [x] Capture du plug-in à 1920 x 1008 (`master.png`, `sound-lock.png` du test) à côté de `B-fige/deck-hd.png` :
  mêmes zones (les plaques sont celles du rendu).
- [x] Les tests de l'éditeur suivent la nouvelle disposition (touches, pas, Lock, dépôts sur une piste, clics de
  page) ; `edDrumsEditorTest` vert ; gate vert.
- [x] Les témoins vus éteints au repos, MAIN et MIDI allumés sur une note de l'hôte, repeints, éteints dans le
  silence (`activityLights`).
