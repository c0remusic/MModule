# Lockstep : approfondir les modules

Type: carte de construction
Demandé le 2026-12-03 (« go pour tout »), d'après la revue d'architecture du même jour (six candidats, rapport hors
dépôt). Vocabulaire : module, interface, profondeur, couture, adaptateur, levier, localité ; domaine : le glossaire de
`../lockstep-post-v1/GLOSSARY.md`.

## Règles pour chaque ticket

- Aucun changement de son ni de comportement : les tests existants passent sans être réécrits (sauf ce qui appelait une
  interface supprimée, déplacé tel quel), et un test nouveau passe par l'interface du module, sans Processor quand c'est
  possible.
- Le coût du fil audio mesuré avant et après (`edDrumsPerfBench`, `edDrumsWorstKitCost`) quand le ticket le touche.
- Revue de code, garde-fou, commit avec son ticket, push.

## Ordre

1. [Le son d'une Track, un module](issues/01-son-de-track.md)
2. [Un lecteur versionné des états, Kits, sons et patterns](issues/02-lecteur-versionne.md) — après 1
3. [Une table des paramètres de Track vers le moteur](issues/03-table-parametres.md)
4. [Le compagnon Push, un module](issues/04-compagnon-push.md)
5. [Les pages de l'éditeur, des modules](issues/05-pages-editeur.md) — page par page
6. [Les familles de machines dans l'Engine : mesurer d'abord](issues/06-familles-engine.md)
