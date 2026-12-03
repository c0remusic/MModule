# Les familles de machines dans l'Engine : mesurer d'abord

Type: AFK
Status: ready-for-agent
Blocked by: aucun

## Quoi

`edDrumsEngine.cpp` teste `Family::` 59 fois ; la même chaîne envoie un réglage ou un LFO à sa famille en deux endroits
(845-854, 1037-1046) ; « la voix s'est-elle tue » est une cascade de familles (1660-1668) ; `Processor.h:139-160`
calcule le rang d'une famille en soustrayant la taille des autres. FM DRUMS (be1e13dd) a touché six fichiers.

## Décidé (par défaut)

- D'abord dédoubler sans changer la forme : la chaîne répétée en une fonction, les rangs des familles en une table.
- Une interface de famille (régler, rendre, se taire, nombre de machines, défauts) seulement si elle ne coûte rien au
  fil audio, mesuré : le pire kit et `edDrumsEngineTest` avant et après. Les voies SSE du Syntakt ne se découpent pas
  par Track : la famille garde ses voies.

## Critère de fin

- La chaîne en un seul endroit ; mesure écrite ici, et la décision sur l'interface qui en découle.
