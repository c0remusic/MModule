# Page Browse

Type: AFK
Status: ready-for-agent
Blocked by: 12

## Quoi

La page Browse de `concepts/v17-browse.html` (captures `v18-browse-rows.png`, `v18-browse-line.png`), sur la
grammaire du ticket 12. Remplace la version v10 de ce ticket. Le dessin d'une machine attend le ticket 08 : d'ici
là sa place reste vide.

## Décidé

- En-tête : les bibliothèques en mots (Kits, Track sounds, Locker, Machines, Samples by type), la choisie soulignée ;
  dessous les catégories en mots ; à droite « listen while choosing » on ou off (joue l'entrée choisie à chaque
  changement).
- Liste : titres de colonne cliquables, un clic trie par la colonne, un second inverse (▴ ▾) ; colonnes name, type,
  machine, engine (Syntakt ou Machinedrum), length, pitch, peak, on Track (case numérotée de la piste qui la joue).
  Dessin court (140 u) de l'entrée.
- Écoute : un ▶ en tête de chaque ligne joue l'entrée sans quitter la liste, ❚❚ et une tête de lecture sur le dessin
  pendant qu'elle joue ; un clic sur la ligne ouvre son détail.
- Détail : « ‹ all Machines », le nom en grand, machine · engine ; un grand bouton play (velocity 100) ; le dessin
  en grand ; length, peak, pitch, rate, type, machine, plays on, engine en chiffres fins ; « put on Track » et la
  case de la piste montrée, Entrée fait de même.

## Critère de fin

- [ ] Captures de Machines (rangées triées par machine, détail) et de Locker à côté de la maquette.
- [ ] Tri, écoute et « put on Track » testés ; gate vert.
