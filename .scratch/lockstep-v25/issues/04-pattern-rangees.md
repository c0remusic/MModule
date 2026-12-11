# 04: Page Pattern : rangées des Tracks

**What to build:** la page pattern de la v25 : les 16 Tracks une rangée chacune (couleur, numéro, nom, ses pas,
longueur et échelle à droite, chaque Track jouant à sa place). Mêmes gestes que la page track ; les pas choisis
sont le même ensemble que ceux que la page track verrouille, sur une ou plusieurs Tracks. STEP en dessous édite les
réglages de pas des pas choisis (vélocité, note, longueur, micro, ratchets, rate, condition, accent, slide). En-tête :
pages de pas, longueur du pattern (auto ou fixe), swing, « double all ». Doubler par rangée. Remplace la vue Tracks
et le Detail de Seq.

**Blocked by:** 03

**Status:** ready-for-agent

- [ ] Pas choisis sur Pattern, verrouillés sur Track : même ensemble, vérifié par le test dans les deux sens.
- [ ] STEP écrit les réglages de chaque pas choisi ; les marques sur la case suivent (condition, ×n, accent, slide,
      micro).
- [ ] Polymétrie : longueur et échelle par Track ; longueur du pattern auto = la plus longue.
- [ ] Numéro de Track ouvre la page track, nom la sélectionne.
- [ ] Places comparées à la maquette ; frame sans changement : rien repeint ; garde-fou vert.
