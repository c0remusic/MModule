# 05: Page Pattern : liste et chaîne

**What to build:** sur la page pattern, la liste des 128 patterns à la place des rangées (banques A-H), comme la
v25 : clic demande un pattern (cadré blanc, démarre à la fin du pattern joué), copy, paste (second clic « paste over
A01? »), duplicate vers le prochain slot vide ; clic droit : play next, copy, paste, duplicate, add to chain. La
chaîne : boîtes d'entrée sur les colonnes des pas, on/off, entrée jouée pleine, suivante cadrée, répétitions (1 à 8,
clic ou molette, passe jouée « 1/2 ») et fill, × retire, + ajoute. Remplace l'onglet Patterns de Seq.

**Blocked by:** 04

**Status:** ready-for-agent

- [ ] Pattern demandé joue à la fin du pattern en cours ; le test le vérifie sur le séquenceur.
- [ ] Copy, paste, duplicate gardent pas, réglages et Locks.
- [ ] Chaîne : répétitions et fill écrits dans `ChainEntry` et joués.
- [ ] Places comparées à la maquette ; frame sans changement : rien repeint ; garde-fou vert.
