# Page Seq : pistes et détail d'une piste

Type: AFK
Status: done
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

## Fait (2026-12-01)

- Seq s'ouvre sur tracks ; nom d'une rangée ou double clic sur un trig ouvre le détail ; « ‹ all Tracks » revient.
- En-tête commun aux trois vues : pattern, length (du pattern), scale (de la piste montrée), swing ; live, copy,
  paste, clear, plus shift et fill gardés (absents de la maquette, mais contrôles du Seq approuvé).
- Détail : trois lanes par page, « lanes a–b of n » les tourne ; chaque lane a ses 16 pas propres (x 130 à la
  droite), comme la maquette, non alignés sur les grandes cases. velocity devient un champ du pas.
- Tracks : len (longueur de la piste, glisser), lanes, M S, sortie ; « steps 1–32 of n » tourne les pages.
- Double clic dont le premier clic change de page (lane SAMPLE vers Browse) : le second ne fait plus rien sur la
  nouvelle page (il tombait sur la LIBRARY de Browse).
- Plus montrés : longueur de piste dans le détail (dans tracks seulement), CHAIN n/m dans l'en-tête (patterns le
  montre). Le corps de patterns reste l'ancien jusqu'au ticket 04.

## Critère de fin

- [x] Captures des deux vues à côté de la maquette.
- [x] Tests des gestes réécrits ; gate vert.
