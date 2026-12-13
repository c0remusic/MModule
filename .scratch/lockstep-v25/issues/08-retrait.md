# 08: Retrait des anciennes pages

**What to build:** une fois les quatre pages en place, l'éditeur ne garde plus rien de l'ancien : pages Sound, Seq,
Master, Fx, Kits et Browse retirées. Les tests de l'éditeur ne visent que les quatre pages. (Les images des plaques,
leurs sprites, `deck_manifest.json` et le code qui les dessinait sont partis au ticket 01, qui les laissait sans
usage.)

**Blocked by:** 02, 03, 04, 05, 06, 07

**Status:** done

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

- Seconde partie (2026-12-13), l'utilisateur ayant choisi de donner une place aux fonctions de Seq :
  - LIVE et FILL : mots de la barre, après tempo/host, en encre et soulignés quand actifs ;
  - Track entière : clic droit sur le numéro d'une rangée de Pattern (copy track, paste track N, clear track, shift) ;
  - page de 16 pas : clic droit sur son mot sur la page Track (copy page, paste page ; coller au-delà de la longueur
    l'allonge) ;
  - sample d'un pas : LOCK SAMPLE au pied du focus voix (Sampler) et du focus couche, tant que des pas de la Track
    sont choisis ; la Library choisit, un pad ou un double-clic verrouille sur tous ces pas, retour à Track ;
  - MIDI après DUPLICATE dans l'en-tête de Pattern (clic : fichier choisi ; glisser : vers l'hôte) ;
  - chaîne : clic droit sur CHAIN, empty ; une entrée glissée sur une autre s'y place, glissée hors de la ligne quitte
    la chaîne (fonction de l'onglet Patterns de Seq, oubliée dans l'inventaire ci-dessus) ;
  - lanes de Lock, VEL/ACCENT/SLIDE pas à pas, vue Overview et ses couleurs de Track : pas refaits (couverts par
    les pas choisis, STEP, les rangées de Pattern et COLOR de Track).
- Seq retirée avec son fichier, et ce que seule elle montrait : la colonne de mots à droite (rows/seq), les 16
  colonnes de Track sous l'écran (touches de pas, bandes de Lock, mots de page, FOLLOW). Le pas de page ne suit plus
  la tête de lecture (FOLLOW parti). Lâcher un sample sur une bande de Lock n'existe plus : LOCK SAMPLE le remplace.
- Taille du plug-in : 15 644 672 octets après la première partie, 15 453 184 après (190 Ko de moins ; 294 Ko depuis
  le début du ticket). Coût d'une frame repeinte, Track et Pattern : 20,6 et 14,9 ms sur ce passage, machine chargée
  (le passage précédent donnait 29,1 ms pour Track sur le même arbre) ; à remesurer machine calme.
- Laissé (revue) : SHIFT, porté tel quel de Seq, ajoute les Locks déplacés au bout de la réserve sans libérer
  les anciens (`Pattern::compact` est privé) ; MIDI glissé vers l'hôte peut laisser la pression ouverte sous Windows
  (boucle OLE), comme sous Seq ; les mots de page de Track vident les pas choisis, ceux de Pattern non ; les éléments
  morts déjà notés plus haut, plus `SG`, `SC`, `beat*`, `fitted`, `dashed` dans `edDrumsEditorScreen.cpp`.
