# Plaques du concept B

Type: AFK
Status: done (2026-11-30)
Blocked by: aucun

## Quoi

Le concept B (« deck latéral »), figé le 2026-11-30, rendu en plaques et découpes pour l'éditeur, comme les plaques
actuelles (`b0`, `b1`, `b2`, `sa`) l'ont été pour l'ancienne disposition. Il remplace la plaque et les touches de mode
du ticket 01 (couleurs primaires, provisoires).

## Décidé

- Source : `t_src/concept_scene_B_fige.py`, fonction `deck()`, rendus de référence dans `concepts/B-fige/` ; zones en
  mm en tête de `concepts/HANDOFF.md`. Rien du concept n'entre dans le dépôt, seulement les images qu'il produit.
- Fenêtre 1920 x 1008 : l'unité de 640 x 336 mm à 3 px/mm, @2x à 6 px/mm. L'écran garde 466 x 230,5 mm, donc les
  pixels des pages v17 (1398 x 692).
- Vue de face orthographique, même lumière, même transformée (AgX) que les rendus de référence ; l'écran laissé vide
  (noir), l'éditeur le dessine.
- Une plaque au repos (tout éteint) et une plaque des états allumés ; les découpes en sont tirées : LED des six pages,
  Menu, quatre fentes de pages de pas, PLAY et LOCK par piste, pas allumé (coque, halo et pad rouge), témoins OUT 1–15,
  MAIN, MIDI, USB, LED ACTIVE.
- Les petits écrans des noms de pistes et les noms eux-mêmes ne sont pas dans la plaque : vitres noires, l'éditeur
  écrit les noms.
- Un manifeste (mm et pixels de chaque découpe, plaque d'origine), comme `t_assets/manifest.json`.

## Fait

- Rendus par `t_src/concept_scene.py` (vue `plate`, `STATE=off` ou `on` : tout éteint ou tout allumé, écran noir,
  noms et chemin de page laissés à l'éditeur), écrits par `t_src/plates_b.py`.
- Les découpes sont des rectangles de la plaque allumée, pas des fichiers : `deck_manifest.json` donne en mm l'écran,
  les 16 vitres des noms, la zone de Main (`knob_mm`, ticket 11) et 91 parties (ACTIVE, six pages, quatre pages de
  pas, PLAY, pas et LOCK des 16 pistes, quatre témoins, 27 tirets de Main et son point de départ). Menu n'a pas de
  LED : il n'a pas de découpe.
- Le chapeau de Main était bombé en apparence (sa face montait de 0,1 mm et l'ombrage lissé y prolongeait le
  chanfrein) : face plate, ombrée à plat, remarqué par l'utilisateur pendant le ticket.

## Critère de fin

- [x] Plaques @1x et @2x dans `resources/lockstep/` (`deck_off_*`, `deck_on_*`, JPEG qualité 90) : 0,95 Mo en tout.
- [x] Plaque au repos contre `B-fige/deck-hd.png` réduit à 1920 x 1008, hors écran, noms, chemin, lumières et chapeau
  de Main (aplati depuis) : écart moyen 0,95 niveau, 99 % des pixels sous 13,7.
- [x] Hors des 91 parties et de la zone de Main, les deux plaques s'accordent : écart moyen 0,29 niveau, 29 pixels
  au-dessus de 8 niveaux (maximum 14) sur 7,7 millions. Les reflets des tirets sur l'alu de Main sont les seules
  vraies fuites ; ils restent dans `knob_mm`.
