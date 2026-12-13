# 07: Page Library

**What to build:** la page library de la v25 : les bibliothèques (Kits, Track sounds, Locker, Machines, samples par
type) dans la première colonne, filtres dessous, recherche et famille dans l'en-tête ; rangées avec une colonne par
champ, tri au clic sur un titre, molette ; clic choisit et joue (listen). Bande du bas : entrée choisie, nom
renommable sur place, ses champs, son Hit dessiné avec tête de lecture. Les 16 pads de la page track servent de
cibles : clic ou rangée lâchée sur un pad y met l'entrée ; un Kit cadre les 16 pads et charge au second clic.
Fichiers lâchés depuis l'ordinateur : sur un pad, dans le Locker et sur cette Track ; ailleurs, dans le Locker.
Remplace Browse et Kits.

**Blocked by:** 02

**Status:** done

- [x] Ce que Browse et Kits faisaient (charger, sauver, renommer, importer, exporter) a une place.
- [x] Glisser-déposer interne et fichiers externes vérifiés par le test.
- [x] Recherche, tri et filtres sur une bibliothèque de test.
- [x] Places comparées à la maquette ; frame sans changement : rien repeint ; garde-fou vert.

## Notes

- Le mot library ouvre la page ; browse et kits restent sur sa ligne de tête, après la recherche, jusqu'au ticket 08.
  `BrowsePage` garde son nom jusque-là. La Library peint sur le noir de la fenêtre comme Pattern et Mix
  (`redesigned()` ne la compte plus) : l'écran noir des anciennes pages couvrait ces mots.
- Kits : save new (premier Slot vide) et import dans l'en-tête ; sur l'entrée choisie, dans la bande : load at A01 (le
  Kit que le pattern charge à son début, un second clic le rend), save here (redemandé si un autre Kit y est), rename
  sur place, export, delete (redemandé). Un pad cadre les 16 avec la machine que chacune prendrait, le second clic
  charge ; un double-clic sur la rangée charge aussitôt.
- Track sounds : save track n dans l'en-tête ; pas de renommage (aucune API pour un son de Track).
- Locker : add folder et import pack dans l'en-tête ; une source cliquée une seconde fois se renomme sur place ;
  remove source sur l'entrée choisie (redemandé pour une copie), keep in locker pour une entrée d'IN THIS SET.
- Pattern : import et export d'un pattern passent au menu du bouton droit de la liste de Pattern.
- Pads : clic avec une entrée choisie, ou rangée lâchée : l'entrée sur sa Track ; sans entrée choisie, le clic
  choisit la Track. Les pads sont ceux de la page Track (`screen::padBox`, `drawPad`).
- Écart : un fichier lâché depuis l'ordinateur va sur la Track du pad, ou sur la Track choisie ailleurs dans la page,
  et apparaît dans IN THIS SET ; keep in locker l'y garde. Il n'existe pas d'appel pour ranger un seul fichier dans le
  Locker (add folder lie un dossier entier). Un dossier lâché reste add folder.
- Une Lock de sample ne se pose plus en lâchant une rangée sur la bande de pas : la Library n'en montre pas.
- La molette fait défiler les rangées de deux, pointeur au-dessus d'elles ; le compte 1-16 of n est repeint avec elles.
- Choisir le sample d'un pas (lane SAMPLE de Seq) : un pad, ou un double-clic sur la rangée, le verrouille sur ce pas.
- Laissé (revue) : un renommage en cours (source ou nom de la bande) cache aussi l'autre texte ; la clé de contenu
  hache empreintes et machines des 16 Tracks pour chaque bibliothèque ; `fields`, `bandWords` et `chosenRow` sont
  recalculés au dessin comme à la construction ; la boîte d'un titre trié est écrite deux fois (`sortArea`, `build`).
  À reprendre au ticket 08 avec le renommage de `BrowsePage`.
