# 06: Page Mix

**What to build:** la page mix de la v25 : les 16 Tracks sur les rangées de Pattern, chacune son mètre en travers
avec le trait de son niveau, son niveau (glissé de haut en bas comme toute valeur), son pan, ses quatre envois, son
out (liste sous le mot), M et S ; Track muette ou hors solo grisée. En dessous, une tuile par effet d'envoi et le
master ; le nom d'un effet d'envoi ou du master donne la place des rangées à toutes ses valeurs, et pour un effet
d'envoi l'envoi de chaque Track vers lui. Flèches ‹ › entre Tracks. Remplace Master et Fx.

**Blocked by:** 01

**Status:** done

- [x] Toutes les valeurs de Master et Fx ont une place ; `coverage()` passe sans elles.
- [x] Mètres suivent les sorties ; réduction de gain du master tient son maximum (ticket 40).
- [x] M, S et out écrits dans le séquenceur et les paramètres ; le test le vérifie.
- [x] Places comparées à la maquette ; frame sans changement : rien repeint hors mètres ; garde-fou vert.

## Notes

- Le mot mix ouvre Mix ; master et fx restent au bout de son en-tête jusqu'au ticket 08, qui retire les anciennes
  pages. `coverage()` passe sur Mix seul : chaque effet d'envoi dans son focus (valeurs cachées par sa source
  comprises), le master dans le sien avec oversampling.
- Rangées : mètre de la Track (son pic après le niveau, avant le pan) sous le trait de son niveau, glissé comme une
  valeur de tuile ; pan et envois en nombre sur leur jauge ; out en mot, liste au clic, molette ; M et S écrits dans
  le séquenceur (`setMute`, `setSolo`). Track muette ou hors solo grisée. L'en-tête efface mutes ou solos d'un clic.
- Tuiles : source et out de chaque effet d'envoi, ses deux valeurs (niveau, puis temps, decay, profondeur ou vitesse
  selon sa source), mètre de son retour ; master : on/off, modèle de drive, threshold, ratio, drive, volume, réduction
  de gain tenue à son plus profond une seconde. Mètres lus 60 fois par seconde, comme Master.
- Focus d'un effet d'envoi : ses sources en mots (clic), ses valeurs sur la grille, « sent by » : l'envoi de chaque
  Track sur les colonnes des pas. Son nom le ferme, Échap aussi. La molette règle toute valeur sous le pointeur, comme
  sur la page Track.
- Out : main en gris, une Out en encre, que la Track sonne ou non (maquette).
- Laissé (revue) : grille v25 (colonnes, rangées, en-tête de Track) et lecture des mètres copiées de Pattern et
  Master, à partager quand le ticket 08 retire Master et Fx ; la jauge de « sent by » est 3 px plus haut que la
  maquette (celle d'une rangée tombe juste).
