# 08: Retrait des anciennes pages

**What to build:** une fois les quatre pages en place, l'éditeur ne garde plus rien de l'ancien : pages Sound, Seq,
Master, Fx, Kits et Browse retirées. Les tests de l'éditeur ne visent que les quatre pages. (Les images des plaques,
leurs sprites, `deck_manifest.json` et le code qui les dessinait sont partis au ticket 01, qui les laissait sans
usage.)

**Blocked by:** 02, 03, 04, 05, 06, 07

**Status:** in-progress (Master, Fx et Kits retirées ; Seq attend une décision)

- [ ] Aucun fichier ni asset des anciennes pages ou des plaques ne reste au build.
- [ ] `coverage()` : chaque paramètre a un contrôle sur les quatre pages.
- [ ] Taille du plug-in et coût d'une frame repeinte mesurés avant et après.
- [ ] Garde-fou vert sans test sauté.

## Notes

- Première partie (2026-12-13) : pages Master, Fx et Kits retirées, avec leurs fichiers. Mix et la Library font tout
  ce qu'elles faisaient (tickets 06 et 07) ; leurs tests passent sur Mix et la Library, ou sont ceux de `mixPage` et
  `libraryPage`. `screen::effectValues` passe dans le fichier partagé. Les mots mix et library n'ont plus de page
  à côté. La page Sound était déjà devenue Track (ticket 02).
- Taille du plug-in (Lockstep.vst3, Release) : 15 747 072 octets avant, 15 644 672 après (100 Ko de moins).
  Coût d'une frame repeinte en entier, mesuré par `edDrumsEditorTest` sur Track et Seq (les deux pages qu'il mesure) :
  11,7 et 6,1 ms avant, 10,8 et 5,8 ms après, l'écart dans le bruit de la machine.
- Seq reste, sous le mot pattern. Ce qu'elle seule fait, et que la maquette v25 ne place nulle part :
  - LIVE (enregistrer en jouant) ;
  - copier, coller, effacer, décaler, remplir une Track ou une page de pas (COPY, PASTE, CLEAR, SHIFT, FILL) ;
  - les lanes de Lock : la valeur verrouillée de chaque pas, par paramètre, + LOCK et leur X ;
  - la lane SAMPLE : choisir dans la Library le sample d'un pas, et celui de la couche Rytm ;
  - VEL, ACCENT, SLIDE pas à pas sur une rangée ;
  - MIDI EXPORT d'un pattern, EMPTY de la chaîne.
  Les retirer est une décision de produit : à trancher avant la seconde partie (leur donner une place sur Track ou
  Pattern, ou les laisser partir).
- `edDrumsPerfBench`, hors du garde-fou, ne compilait plus depuis le ticket 02 (page Sound) : il parcourt maintenant
  les cinq pages.
- Laissé pour la seconde partie (revue) : les looks de cellule que plus rien ne crée (Field, Title, Button, Segments,
  Fader, Small, Encoder, Words, Level, Row) et leurs branches dans `drawCell`, le glisser et les curseurs ; `block`,
  `Block`, `drawBlockTitle` et `drawHeader`, déjà sans appelant avant ce ticket ; `fits()` du test ne vérifie que les
  looks Cell et Plain, donc rien sur Mix ni la Library ; `wakeMaster` peut quitter `PageHost`.
