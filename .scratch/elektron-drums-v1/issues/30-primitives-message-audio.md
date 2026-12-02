# Passages entre fil message et fil audio : des primitives

Type: AFK
Status: done
Assignee: 
Blocked by: 

## Quoi

Revue d'architecture du 2026-11-15 (candidat 4) : le Processor tient six protocoles sans verrou écrits à la main, chacun
avec sa règle de retraite, mêlés à la logique de l'instrument :

- courrier des samples (`publishSample`, `pruneSamples`, lecture dans `processBlock`) ;
- courrier d'audition (`sendAudition`) ;
- triple tampon du séquenceur (`publishSequencer`) ;
- Kits préparés retirés au compte de blocs (`prepareKits`, `m_blocksDone`) ;
- `m_kitSwitched` ;
- files LIVE (deux `AbstractFifo`) ;
- sources partagées gardées par `use_count()`.

Les sortir en deux ou trois primitives génériques, testables seules : boîte « le dernier gagne » à libération différée,
instantané publié (triple tampon), liste « retirer après N blocs ». Le Processor ne garderait que ce qui y passe.

Pas de bug connu derrière : décidé avec l'utilisateur de ne pas y toucher pour l'instant.

## Fait (2026-12-02, demandé par l'utilisateur)

- `edDrums/edDrumsHandoff.h`, sans JUCE : `Mailbox<T, Hold>` (le dernier gagne, libération différée ; `WhileTaking`
  pour samples et slices, que le moteur copie à la prise, `UntilReplaced` pour l'audition, lue en place), `TripleBuffer`
  (le séquenceur), `Retirement` (les Kits lus d'avance, libérés une fois un bloc fini). Le Processor passe par elles.
- Le test de stress (`edDrumsHandoffTest`, au gate) a trouvé deux défauts, corrigés : la retraite des Kits lisait le
  compte de blocs sans barrière après le store (le x86 réordonne store puis load : un Kit pouvait être libéré pendant
  qu'un bloc le lisait encore), et la revue un troisième : le séquenceur rendu au fil message était encore lu par
  `takePlayback` (l'état de lecture est maintenant copié avant le changement de tampon, `Sequencer::Playback`). Les
  trois existaient avant, écrits à la main.
- Laissés hors des primitives : les files LIVE (`juce::AbstractFifo`, déjà une primitive), `m_kitSwitched` (un seul
  pointeur rendu), les sources gardées par `use_count()`.
- Latence et gigue, avant et après, identiques : `edDrumsNoFlashTest` « HitDelay 81 reported, the earliest 1 % of a
  peak 48, jitter 0 at 4 positions » ; `edDrumsVst3HostTest` latence 81, échantillons identiques.

## Critère de fin

- Chaque primitive testée seule, sous stress (deux fils).
- Latence et gigue mesurées avant et après (CLAUDE.md, « Latency »), sans écart.
- Gate vert, `edDrumsVst3HostTest` compris.

## Références

Rapport de revue d'architecture du 2026-11-15. `edDrumsProcessor.h` (membres des courriers), `edDrumsProcessor.cpp`.
