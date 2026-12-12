# 04: Page Pattern : rangées des Tracks

**What to build:** la page pattern de la v25 : les 16 Tracks une rangée chacune (couleur, numéro, nom, ses pas,
longueur et échelle à droite, chaque Track jouant à sa place). Mêmes gestes que la page track ; les pas choisis
sont le même ensemble que ceux que la page track verrouille, sur une ou plusieurs Tracks. STEP en dessous édite les
réglages de pas des pas choisis (vélocité, note, longueur, micro, ratchets, rate, condition, accent, slide). En-tête :
pages de pas, longueur du pattern (auto ou fixe), swing, « double all ». Doubler par rangée. Remplace la vue Tracks
et le Detail de Seq.

**Blocked by:** 03

**Status:** done

- [x] Pas choisis sur Pattern, verrouillés sur Track : même ensemble, vérifié par le test dans les deux sens.
- [x] STEP écrit les réglages de chaque pas choisi ; les marques sur la case suivent (condition, ×n, accent, slide,
      micro).
- [x] Polymétrie : longueur et échelle par Track ; longueur du pattern auto = la plus longue.
- [x] Numéro de Track ouvre la page track, nom la sélectionne.
- [x] Places comparées à la maquette ; frame sans changement : rien repeint ; garde-fou vert.

## Notes

- Les pas choisis sont un seul ensemble pour toutes les Tracks, que la page Pattern et la page Track partagent : la
  page Track verrouille ceux de sa Track, STEP les règle tous. Changer de Track ne les vide plus ; aller sur une autre
  page que Track ou Pattern les vide, comme Échap et un clic hors des pas.
- Rangées comme la maquette (patternRows) : pas de 148 à 1452 px, 26 de haut tous les 32 depuis 136 ; numéros sur leurs
  bandes à 111 ; longueur, DOUBLE (Track sélectionnée seulement) et échelle dans la dernière colonne. La longueur se
  glisse (8 px par pas) ou se règle à la molette, l'échelle avance d'un cran au clic.
- Une case porte en noir les marques de son pas : condition, ×n, accent (>), slide (~), micro (› ou ‹) ; un trait par
  section qu'il verrouille ; le pas joué est éclairé et souligné de vert, chaque Track à sa place.
- STEP montre le premier pas choisi et écrit chaque pas choisi : un nombre se glisse (240 px pour 127 valeurs, Shift
  cinq fois plus fin), la molette avance d'une unité, un double-clic rend la valeur d'un pas neuf ; CONDITION ouvre sa
  liste, ACCENT et SLIDE basculent au clic. Sans pas choisi STEP est grisé.
- En-tête : swing (50 à 80 %), pages de pas, longueur du pattern AUTO (la plus longue, en mesures) ou fixe au clic,
  DOUBLE ALL (chaque Track qui peut doubler). `Hit::wheel` donne la molette à une zone.
- LENGTH de STEP va de 0 (inf : la note n'est pas coupée, comme Seq la nomme ; la maquette disait « hit ») à 64 pas,
  par huitièmes de pas. Les réglages de rangée et d'en-tête gardent les pas choisis ; une écriture n'a lieu que si la
  valeur change.
- DOUBLE par rangée sur la Track sélectionnée seule (un clic sur son nom la sélectionne) ; la maquette le révèle au
  survol des autres rangées, laissé de côté. `Pattern::doubleTrack` sert les trois DOUBLE.
- Laissé pour plus tard (revue) : le dessin d'une case de pas est écrit deux fois, page Track et page Pattern ; la
  section d'un paramètre passe par l'hôte jusqu'à la page Track.
- Seq reste à côté de Pattern sous le mot pattern jusqu'au ticket 08 ; son lien est sur la ligne d'en-tête de Pattern,
  à gauche, où le ticket 05 met le pattern joué.
