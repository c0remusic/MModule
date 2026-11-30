# Page Sound

Type: AFK
Status: ready-for-agent
Blocked by: 12

## Quoi

La page Sound de la maquette `concepts/v17-sound.html` (captures `v17-sound-rows.png`, `v17-sound-line.png`,
`v18-sound-rows.png`), sur la grammaire du ticket 12. Remplace la version v5 de ce ticket.

## Décidé

- En-tête : « sound », la case numérotée de la piste montrée et son nom.
- Vue en rangées, une par section dans l'ordre du signal : voice, layer, filter, amp, lfo 1, sends ; eq, drive,
  envelope et lfo 2 sur la seconde page (mots en bas à gauche, points de page à droite). Chaque rangée : sa barre de
  couleur, sa grande valeur, son dessin, ses sept autres valeurs avec leur picto.
- Sends : sa grande valeur est l'envoi delay ; reverb, chorus, phaser ont chacun leur picto, puis out, choke, vel,
  vel amt.
- Un clic sur une rangée ouvre son détail : le dessin en grand, les huit valeurs en chiffres fins, ses choix en mots
  (types de filtre, LP/HP…).

## Critère de fin

- [ ] Capture des deux pages de rangées et d'un détail par section à côté de la maquette.
- [ ] Un clic sur une rangée ouvre sa section, Échap revient ; tests réécrits, gate vert.
