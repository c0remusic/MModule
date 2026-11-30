# Grammaire v17, et la page Master dessus

Type: AFK
Status: ready-for-agent (police fine à confirmer, voir plus bas)
Blocked by: aucun

## Quoi

La grammaire d'écran choisie le 2026-11-30 (maquettes `concepts/v17-*.html` et `v17-lib.js`, captures `v18-*.png`)
remplace celle du ticket 01 (maquettes v5 à v10). Ce ticket pose ce que toutes les pages partagent et refait Master
dessus, première page témoin ; les tickets 02 à 07 s'appuient dessus.

## Décidé

- Deux vues par page : la vue en rangées (une rangée par chose : section, piste, effet, Kit, entrée de bibliothèque)
  et le détail en trait fin, ouvert d'un clic sur une rangée, refermé par « ‹ all … » en tête ou Échap.
- En-tête : nom de la page en gras 20 px, son sujet ou ses onglets en mots, l'état à droite (pattern, transport, CPU).
- Rangée : sa couleur (barre) ou sa case numérotée de piste, son nom, sa grande valeur, son dessin, ses valeurs
  chacune avec son petit dessin (picto) au-dessus de son nom et de sa valeur ; la rangée choisie sur fond #0F0F10.
- Détail : un grand dessin, puis huit valeurs sur deux rangées de quatre, chacune son picto, son nom et sa valeur en
  chiffres fins de 52 px dans la couleur de sa colonne (bleu #2F7BFF, vert #19D46E, blanc #F2F2EE, orange #FF6A1A).
- Choix : des mots, le choisi en blanc et gras, souligné sur le mot lui-même (pas sur l'espace qui le précède).
- Pictos : un par sorte de valeur (`icon()` de `v17-lib.js`), y compris un par effet d'envoi (delay, reverb, chorus,
  phaser).
- Master, vue en rangées : 16 pistes, 4 retours et Main, vumètre de 330 u (vert, jaune, rouge, repère de niveau),
  valeur, M S, sortie ; à droite deux panneaux côte à côte, compresseur (courbe, point de seuil, barre de réduction
  de gain, threshold, ratio, attack, release, makeup, mix, sc filter) et drive (courbe, overdrive ou analog, amount),
  chacun ouvrant son détail.

## À confirmer

- Police des chiffres fins : la maquette prend Segoe UI 200, qui n'est ni partout ni à embarquer. Proposé : Barlow
  Semi Condensed ExtraLight (même famille que le reste, licence OFL), à valider sur capture.

## Critère de fin

- [ ] Capture de Master (rangées et détail) à côté de `v18-master-rows.png` : mêmes zones, mêmes tailles.
- [ ] Les tests de Master réécrits ; gate vert.
