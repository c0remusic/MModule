# Le compagnon Push, un module

Type: AFK
Status: ready-for-agent
Blocked by: aucun

## Quoi

`PushLink` ne porte que le transport UDP/OSC ; le protocole (validation des `/lockstep/*`, pas tenus et leur délai,
différences des vues envoyées) vit dans le Processor (`serviceCompanion` et voisins, ~250 lignes, ~20 membres). Les
tests passent par une vraie socket. Les pas tenus débordent dans LIVE (`addLiveLock` lit `m_pushHolds`).

## Décidé (par défaut)

- Un module compagnon : messages entrants, éditions et vues sortantes, pas tenus gardés ; le Processor lui donne le
  séquenceur et le transport, applique ses éditions. Le transport reste `PushLink`.
- LIVE (l'enregistreur) reste dans le Processor ; à revoir après.

## Critère de fin

- Un test du protocole sans socket ni Processor : messages en entrée, éditions et vues comparées.
- Le test existant par socket passe inchangé.
