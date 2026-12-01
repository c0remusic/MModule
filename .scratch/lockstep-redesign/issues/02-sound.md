# Page Sound

Type: AFK
Status: done, but Échap (see the end criterion)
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

## Fait (2026-12-01)

- Neuf sections : voice, layer, filter (son enveloppe dedans, pas de section envelope), amp, eq, drive, lfo 1, lfo 2,
  sends. Rangées : voice, layer, filter, amp, lfo 1, sends ; puis eq, drive, lfo 2.
- Voice : grande valeur PITCH ; détail = pages de la machine (alignées, non tassées) puis une page à elle (pitch,
  chokes, vel target, vel amt, repeat gap et sa note). Choke et vel restent donc dans voice, pas dans sends.
- Détail : chaîne des neuf en haut (flèches, celle montrée encadrée), dessin en travers, huit valeurs fines par page,
  mots au pied (grain, load/clear, mode d'amp, formes et sync de LFO, assign), points de page. « ‹ all sections »
  revient aux rangées.
- La navigation dans Sound garde ASSIGN armé et les pas en édition de Lock.
- Sans retour : l'indicateur OS (suréchantillonnage) de l'ancienne page Sound ; il reste dans le Menu.

## Critère de fin

- [x] Capture des deux pages de rangées et d'un détail par section à côté de la maquette.
- [ ] Un clic sur une rangée ouvre sa section ; Échap ne revient pas encore : l'éditeur ne prend jamais le focus
  clavier, et le prendre change ce que l'hôte reçoit (Espace). À trancher.
- [x] Tests réécrits, gate vert.
