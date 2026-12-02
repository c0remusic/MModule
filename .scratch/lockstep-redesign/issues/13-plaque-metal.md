# Plaque en métal space grey

Type: HITL
Status: done (2026-12-02)
Blocked by: aucun

## Quoi

La plaque du ticket 09 lisait comme un gris mat plat : métal 0,45, rugosité 0,66, grain plus fin que le pixel, écart
type de 1 niveau sur le deck. L'utilisateur voulait un métal plus convaincant (reflets, grain, chanfreins, ombres des
pads et des touches).

## Décidé

- Variantes côte à côte, même scène, même caméra : microbillé, brossé, satiné (`concepts/v18-var-plate.html`), puis
  l'actuelle et la microbillée sous trois lumières et en perspective, puis la matière actuelle sous une lumière rasante
  par le haut, plus sombre de 6 et 12 %. Les références de l'utilisateur (aluminium anodisé, teenage engineering, un
  hub space grey) avaient en commun un grand dégradé lisse sur chaque face, des arêtes fines très claires, presque
  pas de texture. Trois pistes en sont tirées ; **space grey, dégradé fort** retenu.
- La vue de face orthographique ne reflète que ce qui est au-dessus de la plaque : sans source au-dessus, aucun métal
  ne lit comme du métal. Une boîte à lumière en dégradé, invisible de la caméra, porte le reflet (clair en haut à
  gauche, sombre en bas à droite).

## Fait

- `t_src/concept_scene.py` (hors dépôt, comme le reste du concept) : `FINISH=space` (aluminium anodisé, métal 1,
  rugosité 0,3, grain fin, marbrure de 4 %, usure de `weather()` gardée), un chanfrein diamanté poli de 2,8 mm sur le
  pourtour, une lèvre polie de 0,7 mm autour des puits des touches et de l'écran ; `LIGHT=studio` (lumière principale
  plus petite, ombres des pads plus nettes, boîte à lumière `SWEEP=1.8,0`). Sans ces variables, la scène rend la
  plaque du ticket 09. Rendu : `FINISH=space SWEEP=1.8,0 STATE=off|on ... deck plate 128`, puis `plates_b.py`.
- Plaques @1x et @2x remplacées (1,95 Mo au lieu de 0,95) ; manifeste inchangé, aucune ligne de l'éditeur.
- Niveau moyen de la plaque : 92 sur le deck au lieu de 117, écart type 5 à 9 au lieu de 1.

## Critère de fin

- [x] Hors des 91 parties et de Main, les deux plaques s'accordent : écart moyen 0,27 niveau, 902 pixels au-dessus
  de 8 niveaux (maximum 30) sur 7,7 millions, au lieu de 29. Ce sont les reflets des LED de sortie (y 330-336) et des
  fentes de pages de pas (y 200-210) sur un métal plus brillant, +4 niveaux en moyenne ; la plaque au repos les montre
  éteints.
- [x] `edDrumsEditorTest` vert, ses captures montrent la nouvelle plaque ; « a frame with nothing new repaints
  nothing » vert.
