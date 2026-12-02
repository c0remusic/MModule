# Page Browse

Type: AFK
Status: done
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

## Fait (2026-12-02)

Décidé avec l'utilisateur le 2026-12-02 :
- Colonnes par bibliothèque : Kits name, slot, saved, state ; Track sounds name, machine, saved ; Locker et Samples
  by type name, type, source, length, rate, channels, on Track ; Machines name, type, family, plays, on Track. La
  colonne engine de la maquette nommerait une marque : remplacée par family et plays (synthesis ou samples).
- Locker : ses sources en mots sur la ligne des catégories, puis add folder et import pack ; une source choisie une
  seconde fois ouvre sa fiche (samples, space, types, path ; rename, remove source avec second clic rouge quand il
  efface une copie).
- Machines : trois lignes de mots, les types, les familles, all / synthesis / samples.
- Gestes : ▶ écoute sans quitter la liste (❚❚ et tête de lecture sur le dessin), un clic ouvre le détail (et
  l'écoute si listen while choosing est on), un double-clic met sur la piste montrée, glisser vers un pad ou une
  bande de pas garde son rôle ; en choisissant le sample d'un pas, le survol écoute.

Ouvert : Entrée ne met pas sur la piste (pas de focus clavier, comme Échap) ; le dessin d'une machine attend le
ticket 08 ; le total du Locker (copié, sources) n'est plus affiché ; une audition arrêtée par l'hôte en plein jeu
reste affichée comme jouant jusqu'au bloc suivant.

## Critère de fin

- [x] Captures de Machines (rangées triées, détail) et de Locker.
- [x] Tri, écoute et « put on Track » testés ; gate vert.
