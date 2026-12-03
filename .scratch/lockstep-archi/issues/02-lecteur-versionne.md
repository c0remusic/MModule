# Un lecteur versionné des états, Kits, sons et patterns

Type: AFK
Status: done (2026-12-03)
Blocked by: 01

## Quoi

Les montées de version (`takeRoms`, `takePageOrder`, `takeGrain`, `takeSliceMode`, `takePageOrderLocks`) sont appelées
dans la même suite à trois entrées (`setStateInformation`, `readKit`, `soundAsKit`) et `takePageOrderLocks` à part. Une
version nouvelle doit être rappelée partout ; un oubli ne se voit que sur un vieux fichier.

## Décidé (par défaut)

- Une seule fonction de montée par sorte de document (état, Kit, son de Track, pattern) qui le rend à la forme
  courante ; les entrées l'appellent une fois. Les montées elles-mêmes inchangées.
- Testable sur des fixtures XML seules : un document de chaque version connue monté, comparé à sa forme courante.

## Fait (2026-12-03)

- `Processor::takeVersion` : un état, un Kit ou un son de Track à la version courante, les quatre montées dans leur
  ordre ; `setStateInformation`, `readKit` et `soundAsKit` l'appellent une fois chacune. Un pattern seul garde
  `takePageOrderLocks`, son unique montée, appelée de `takePageOrder` (patterns d'un état) et d'`importPattern`.
- Pas de fixtures XML nouvelles : les tests du Processor lisent déjà des états et des Kits anciens (ROM, ordre des
  pages, grain, mode de slice) et passent inchangés.

## Critère de fin

- Plus aucune suite d'appels `take*` hors du lecteur.
- Un test sur fixtures, sans Processor si les montées n'en dépendent pas ; sinon avec, mais par le lecteur.
