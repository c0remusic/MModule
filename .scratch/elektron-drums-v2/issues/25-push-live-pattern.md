# Compagnon Push : mode LIVE et choix de pattern

Type: AFK puis HITL
Status: done (essai sur Push à venir)
Assignee: Claude (session 2026-11-28)
Blocked by: 24

## Quoi

Second temps du compagnon : le mode LIVE et le choix de pattern depuis Push.

## Critère de fin

- Test UDP : changement de pattern et entrée LIVE reçus et rendus.
- Essai de l'utilisateur sur Push.
- Gate vert.

## Décisions (2026-11-28, avec l'utilisateur)

- **Grille fixe, sans mode** : rangée 5 = les 8 banques A-H, rangées 6-7 = les 16 patterns de la banque montrée,
  rangée 8 = commandes (LIVE sur son dernier pad, les 7 autres réservés). Patterns : jouant blanc, demandé vert,
  avec trigs bleu, vide gris foncé. Banques : montrée blanche, celle du pattern jouant bleue, autres gris foncé.
- **Chemin du choix** : `/lockstep/pattern p` ; Lockstep règle le paramètre Pattern comme une edit, comme l'éditeur.
  Il part à la fin du pattern jouant (transport arrêté : au départ du transport) ; Live l'enregistre s'il enregistre
  l'automation.
- **Touche LIVE** : un pad, rouge allumé ; `/lockstep/live 0|1`, Lockstep renvoie l'état, que le pad suit aussi quand
  l'éditeur bascule LIVE.
- **Pads de pistes en LIVE** : ils jouent leur piste à la vélocité du pad, note 36 + piste sur le MIDI du compagnon
  (timing de Live, pas le minuteur), note-off au relâcher ; le LIVE de Lockstep les enregistre. La piste affichée ne
  change pas ; la touche Mute mute toujours ; choisir une piste : LIVE éteint. Spec v2 §8 amendée.
- **Pas tenu en LIVE** : la tenue gagne, le pas jouant n'est pas locké.

## Avancement (2026-11-28)

- Lockstep : `serviceCompanion` prend `/lockstep/pattern` et `/lockstep/live`, envoie
  `/lockstep/patterns jouant demandé live f1..f128` quand il change ; `askedPattern()` lit le pattern demandé du
  séquenceur du fil audio (`Sequencer::requestedPattern`). Pas tenu en LIVE : `takeRelays` l'avait déjà (ticket 24).
- Compagnon : banques, patterns, touche LIVE, pads de pistes joués en LIVE (notes coupées au désarmement).
- Test : `edDrumsProcessorTest` `companionLive` : patterns après hello (B02 seul avec trigs), LIVE allumé ; B02 demandé
  pendant A01, demandé puis joué à la fin de A01, son trig entendu là d'abord, compagnon prévenu ; note de la piste 3
  enregistrée au pas 4 ; pas 9 tenu en LIVE, relais tourné transport en marche : lock du pas 9 seul, Kit intact ;
  LIVE éteint par le compagnon.
- Reste l'essai sur Push : banques et patterns, demande en cours de lecture, touche LIVE, jeu des pistes en LIVE.

## Références

Spécification v2, §8 (`../elektron-drums/spec-v2.md`) ; ses tickets de décision dans `../lockstep-post-v1/issues/`.
