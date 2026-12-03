# Une table des paramètres de Track vers le moteur

Type: AFK
Status: abandonné (2026-12-03), voir la fin
Blocked by: aucun

## Quoi

Ajouter un paramètre de Track demande un champ de `TrackParameters`, un `watch()`, une branche de `giveTrack`, un
`LockKind` et sa cible (`buildLockTargets`), un cas d'`applyTarget`, une ligne de `markDue`. `applyTarget` répète par
`LockKind` ce que `giveTrack` fait déjà (2d7c4fed a touché 19 fichiers).

## Décidé (par défaut)

- Une seule description, par paramètre, de ce qu'il donne au moteur, servie au bloc (`giveTrack`) et aux Locks
  (`applyTarget`) : les deux ne peuvent plus diverger.
- `Locks` et son `Sink` ne bougent pas (déjà profonds, deux adaptateurs).
- Le coût du bloc mesuré avant et après : pas plus cher (le lot 2 l'a mis à 4,5 µs à l'arrêt).

## Critère de fin

- `applyTarget` et `giveTrack` lisent la même table ; un test qui pose une Lock de chaque sorte et compare le moteur
  à la même valeur donnée par l'hôte.

## Abandonné (2026-12-03), après lecture

`applyTarget` est un aiguillage de douze lignes, une branche par `LockKind`, chacune un réglage du moteur que
`giveTrack` appelle aussi, mais derrière sa détection de changement (la chaîne, les LFO et la couche donnés entiers
quand une de leurs valeurs a bougé). Une table commune ne retirerait que ces douze lignes : le champ de
`TrackParameters`, le `watch()` et la sorte de Lock resteraient à écrire pour un paramètre nouveau. Elle toucherait
en revanche `giveTrack`, le chemin du bloc que le lot 2 de performance a mis à 4,5 µs à l'arrêt. Pas de gain qui
paie le risque ; à reprendre si une sorte de Lock nouvelle double encore la logique.
