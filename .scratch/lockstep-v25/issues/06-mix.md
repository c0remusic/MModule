# 06: Page Mix

**What to build:** la page mix de la v25 : les 16 Tracks sur les rangées de Pattern, chacune son mètre en travers
avec le trait de son niveau, son niveau (glissé de haut en bas comme toute valeur), son pan, ses quatre envois, son
out (liste sous le mot), M et S ; Track muette ou hors solo grisée. En dessous, une tuile par effet d'envoi et le
master ; le nom d'un effet d'envoi ou du master donne la place des rangées à toutes ses valeurs, et pour un effet
d'envoi l'envoi de chaque Track vers lui. Flèches ‹ › entre Tracks. Remplace Master et Fx.

**Blocked by:** 01

**Status:** ready-for-agent

- [ ] Toutes les valeurs de Master et Fx ont une place ; `coverage()` passe sans elles.
- [ ] Mètres suivent les sorties ; réduction de gain du master tient son maximum (ticket 40).
- [ ] M, S et out écrits dans le séquenceur et les paramètres ; le test le vérifie.
- [ ] Places comparées à la maquette ; frame sans changement : rien repeint hors mètres ; garde-fou vert.
