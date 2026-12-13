# Lockstep : l'éditeur passe aux quatre pages de la v25

## Destination

L'éditeur de Lockstep dessine les quatre pages de la maquette v25 (Track, Pattern, Mix, Library) sur toute la
fenêtre, sans plaques ; les six pages actuelles (Sound, Seq, Master, Fx, Kits, Browse) et les images des plaques sont
retirées ; chaque paramètre garde un contrôle ; garde-fou vert sans test sauté.

## Notes

- Référence : `.scratch/elektron-drums-v2/mockup/v25-four-pages.html` (1600 × 840) et ses décisions dans
  `.scratch/elektron-drums-v2/issues/40-retours-essai-2026-12-03.md` (entrées v17 à v25). Vocabulaire :
  `.scratch/elektron-drums-v2/GLOSSARY.md`. Pas de HANDOFF séparé : la maquette porte les coordonnées.
- La maquette a le rapport de la fenêtre (1600 × 840 et 640 × 336 mm : 1,905) : un pixel de maquette vaut 0,4 mm de
  l'unité de `ui::Painter`. Même police (Barlow).
- L'éditeur actuel (relevé du 2026-12-11) : un seul `paint()` par `ui::Painter` en millimètres, régions repeintes
  sur hachage, `Cell` liées aux paramètres, glisser relatif (Shift fin), double-clic rend la valeur d'origine, pas de
  touches ni de clic droit, molette dans Browse seule. Les tests cliquent sur les zones que donnent les accesseurs de
  l'éditeur (`cellArea`, `rowArea`), jamais sur des coordonnées en dur.
- Règles : `karpathy-guidelines` ; avant le garde-fou de chaque ticket, `/code-review`, revue d'architecture
  (`mattpocock-skills:codebase-design`), puis `/simplify`. Une frame sans changement ne repeint rien, sur chaque page.
- Hors de ce chantier, restés au ticket 40 : VOICE et TUNE sur les familles Machinedrum, AMP hors Syntakt, banque
  de samples Elektron.

## Tickets

- [01 Fenêtre sans plaques, barre du haut](issues/01-fenetre-barre-du-haut.md) — fait (plaques et assets retirés)
- [02 Page Track : en-tête, tuiles, pads](issues/02-track-tuiles-pads.md) — fait (Sound devient Track ; bandes de Lock au 03)
- [03 Page Track : rangée de pas](issues/03-track-pas.md) — fait (rangée de pas, choix au bouton droit, DOUBLE)
- [04 Page Pattern : rangées des Tracks](issues/04-pattern-rangees.md) — fait (rangées, STEP, pas choisis partagés)
- [05 Page Pattern : liste et chaîne](issues/05-pattern-liste-chaine.md) — fait (liste, copier-coller, chaîne)
- [06 Page Mix](issues/06-mix.md) — fait (rangées, tuiles, focus)
- [07 Page Library](issues/07-library.md) — fait (bibliothèques, bande, pads ; Kits dedans)
- [08 Retrait des anciennes pages](issues/08-retrait.md) — fait (Seq retirée, ses fonctions placées sur Track, Pattern et la barre)
