# Page Kits

Type: AFK
Status: done
Blocked by: 12

## Quoi

La page Kits de `concepts/v17-kits.html` (captures `v17-kits-rows.png`, `v17-kits-line.png`), sur la grammaire du
ticket 12. Remplace la version v9 de ce ticket ; ce que faisait la page reste (Load, Save, Rename, Delete, Import,
Export, et Pattern 1 : charger le Kit au début du pattern ou garder le Kit).

## Décidé

- En-tête : « Kits », « Bank, 64 Slots, n Kits ».
- Vue en rangées : un Slot par rangée, son numéro, son nom (« empty » s'il est vide), « playing » en orange et
  « edited » pour le Kit joué, les seize machines du Kit en petits dessins ; quatre pages de Slots (points de page).
- Détail d'un Kit : « ‹ all Kits », son nom en grand, playing · edited ; ses 16 pistes en quatre rangées de quatre
  (case numérotée, nom, dessin de sa machine) ; à droite kit (load, save, rename), pattern 1 (load kit, keep kit),
  file (import, export), delete en rouge.
- Ce qui perd quelque chose demande un second clic, le mot en rouge avec un « ? ». Un Slot vide ouvre save here et
  import, avec une ligne d'aide.

## Fait (2026-12-01)

- Rangées : seize Slots par page, quatre pages ; chaque machine dessinée par son type (kick, snare, hat, clap, tom,
  cymbale, perc, synth), lue dans le fichier du Slot et migrée selon sa version comme au chargement.
- Détail : en plus de la maquette, gardés sur Kits (décidé le 2026-12-01) : import / export du pattern sous « pattern n »,
  et « track n sound » save / load. « kit file » pour l'import / export du Kit. Quand le pattern charge un autre Slot,
  son numéro suit « pattern n ».
- Second clic, le mot en rouge avec « ? » : delete ; load sur un Kit joué modifié ; save sur le Kit d'un autre Slot ;
  import sur un Kit.
- Ouvert : le champ de rename n'a pas la taille du nom ; « track n sound » ne dit plus combien de sons a la
  bibliothèque.

## Critère de fin

- [x] Captures des rangées, d'un Kit plein et d'un Slot vide à côté de la maquette.
- [x] Tests de la page réécrits ; gate vert.
