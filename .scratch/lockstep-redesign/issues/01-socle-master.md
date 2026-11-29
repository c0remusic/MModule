# Socle du redesign, et la page Master dessus

Type: AFK
Status: done (2026-11-29, vu dans Live à venir)
Blocked by: aucun

## Quoi

Le redesign de l'écran approuvé le 2026-11-29 (maquettes v5 à v10 dans `.scratch/elektron-drums/concepts/`, non
versionnées : `v7-master.html` pour cette page, `v-review-sheet.png` pour les six côte à côte). Ce ticket pose ce que
toutes les pages partagent, et refait Master dessus, première page témoin.

## Décidé

- Écran noir, traits fins blancs, police Barlow Semi Condensed.
- Tailles de texte paires, 12 px au minimum : 12 (étiquettes, numéros), 14, 16 (noms, mots), 18-20 (titres), 30
  (nom en grand).
- Encodeur : 26 u (78 px), anneau de -135 à 135°, arc et point dans la couleur de sa colonne : bleu #2F7BFF, vert
  #19D46E, blanc #F2F2EE, orange #FF6A1A ; valeur 20 px au centre, unité 12 px dessous.
- Un choix à plusieurs options : des mots, celui choisi en blanc, gras, souligné ; jamais de pilule arrondie.
- Sélection : soulignée pour un mot ou une ligne ; cadre blanc pour une case (pas, tranche, nœud).
- Couleurs : les sections, effets et bibliothèques ont la leur ; une piste n'en a pas, elle est une case blanche
  numérotée (22 x 18 px, numéro noir 12 px centré), son nom à côté, centré sur la case.
- Deux panneaux côte à côte : 0,618 / 0,382 de la largeur (279 et 171 u, 6 u d'écart).
- Textes alignés sur une ligne de base.
- Plaque : touches de mode groupées par usage, en couleurs proches des primaires (demandé le 2026-11-29 au lieu
  d'une couleur par touche) : Sound et Seq bleu #1F4FFF (la piste), Master et FX jaune #FFC400 (le mix), Kits et
  Browse vert #00B140 (les fichiers), Menu rouge #E8131B (les réglages) ; Page et Follow gris. Une touche allumée
  brille dans sa couleur. Rendu `v7-prim6` de `t_src/vars_ps.json`. Rejeté le même jour (« pas du tout des
  couleurs primaires, pense Mondrian ») : la variante `v8-mondrian` (bleu, jaune, rouge, blanc, noir) est à valider.
- Master : 16 tranches (case numérotée, vumètre classique vert jusqu'à -12 dB, jaune jusqu'à -3, rouge au-dessus,
  crête tenue, repère de niveau, M S, sortie), 4 retours dans leur couleur, Main en stéréo avec son échelle dB ;
  à droite le compresseur (courbe, seuil, ratio, réduction de gain) et Master drive, 8 encodeurs en 2 x 4.

## Critère de fin

- [x] Capture du plug-in à 1600 x 1000, page Master (`master.png` du test), à côté de `v7-master.html` : mêmes zones,
  mêmes tailles, mêmes couleurs. Écarts assumés : les valeurs suivent le texte des paramètres (« 2.00:1 », « HP 20.0 »,
  « OFF ») ; On/Off dans l'ordre des valeurs (Off, On) ; pas de On/Off pour Master drive, qu'aucun paramètre ne porte
  (Drive à 0 l'éteint).
- [x] Les tests de Master dans `edDrumsEditorTest` réécrits sur la nouvelle mise en page (M et S, seuil sur la courbe,
  mots On/Off, GR repeint dans sa zone), gate vert.
- [x] Les autres pages s'affichent toujours, sur l'ancien dessin.

## Fait

- Retirés de Master : le pan des pistes (il reste sur Sound) et la trace de la réduction de gain (absente de la
  maquette).
