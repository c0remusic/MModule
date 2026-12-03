# Le compagnon Push, un module

Type: AFK
Status: done (2026-12-03)
Blocked by: aucun

## Quoi

`PushLink` ne porte que le transport UDP/OSC ; le protocole (validation des `/lockstep/*`, pas tenus et leur délai,
différences des vues envoyées) vit dans le Processor (`serviceCompanion` et voisins, ~250 lignes, ~20 membres). Les
tests passent par une vraie socket. Les pas tenus débordent dans LIVE (`addLiveLock` lit `m_pushHolds`).

## Décidé (par défaut)

- Un module compagnon : messages entrants, éditions et vues sortantes, pas tenus gardés ; le Processor lui donne le
  séquenceur et le transport, applique ses éditions. Le transport reste `PushLink`.
- LIVE (l'enregistreur) reste dans le Processor ; à revoir après.

## Fait (2026-12-03)

- `edDrumsPushCompanion.*` : `PushCompanion` garde le protocole, ses pas tenus et leur délai, les pas verrouillés à
  dire, ce qu'il a montré ; `hello`, `take` (ce que le compagnon demande, chaque message dans ses bornes ou ignoré),
  `locked`, `send` (les vues là où elles ont changé), `holds`, `holding`. Le Processor ne garde que le transport
  (`PushLink`), fait ce qui est demandé (Track montrée, pattern, LIVE, trigs et mutes) et envoie ce qui sort ; sept
  membres en moins.
- `edDrumsPushCompanionTest`, au garde-fou : le protocole sans socket ni Processor (bonjour, bornes, pas tenus,
  verrouillés dits une fois, vues envoyées seulement changées, compagnon rechargé, silence passé le délai).
- Un écart : plusieurs `/lockstep/pattern` entre deux passages du timer ne font plus qu'une édition, la dernière (une
  chacune avant) ; l'hôte n'enregistrait de toute façon que la dernière valeur.
- LIVE reste au Processor, comme décidé.

## Critère de fin

- Un test du protocole sans socket ni Processor : messages en entrée, éditions et vues comparées.
- Le test existant par socket passe inchangé.
