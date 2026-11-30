# Page Seq : pistes et détail d'une piste

Type: AFK
Status: ready-for-agent
Blocked by: 12

## Quoi

Les vues tracks et détail de `concepts/v17-seq.html` (captures `v18-seq-rows.png`, `v18-seq-line.png`), sur la
grammaire du ticket 12. Remplace la version v6 de ce ticket. Les contrôles du Seq approuvé (`t-ui-spec.md`, Seq)
sont tous là.

## Décidé

- En-tête : onglets tracks et patterns ; pattern, length, scale et swing en valeurs ; live (rond rouge), copy, paste,
  clear.
- Tracks : une rangée par piste, case numérotée, nom, 32 pas par page en cases carrées groupées par quatre, une
  règle au-dessus (un numéro tous les quatre pas, plus clair tous les seize), la ligne de lecture verte ; une piste
  plus courte se répète à partir de son pas 1, ses copies à 55 % ; un point orange sur un pas qui a des Locks ; len,
  lanes, M S, sortie ; « steps 1–32 of 64 ». Gestes du Seq approuvé : clic pose ou retire, glisser peint, double
  clic sur un trig ouvre le détail.
- Détail : « ‹ all Tracks » ; les 16 pas en grand, le pas choisi cadré de blanc ; les lanes de Lock, une ligne par
  paramètre dans la couleur de sa section, × pour l'ôter, une lane de mots pour un choix (filter type) ; « + lock »
  et « lanes n of 4 » ; le pas choisi, ses Locks, copy et paste ; ses huit valeurs (note, length, condition, micro,
  ratchet, speed, vel curve, velocity) en chiffres fins ; vel, accent, slide en mots ; « steps 1–16 of 32 ».

## Critère de fin

- [ ] Captures des deux vues à côté de la maquette.
- [ ] Tests des gestes réécrits ; gate vert.
