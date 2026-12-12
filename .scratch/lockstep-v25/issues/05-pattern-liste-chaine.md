# 05: Page Pattern : liste et chaîne

**What to build:** sur la page pattern, la liste des 128 patterns à la place des rangées (banques A-H), comme la
v25 : clic demande un pattern (cadré blanc, démarre à la fin du pattern joué), copy, paste (second clic « paste over
A01? »), duplicate vers le prochain slot vide ; clic droit : play next, copy, paste, duplicate, add to chain. La
chaîne : boîtes d'entrée sur les colonnes des pas, on/off, entrée jouée pleine, suivante cadrée, répétitions (1 à 8,
clic ou molette, passe jouée « 1/2 ») et fill, × retire, + ajoute. Remplace l'onglet Patterns de Seq.

**Blocked by:** 04

**Status:** done

- [x] Pattern demandé joue à la fin du pattern en cours ; le test le vérifie sur le séquenceur.
- [x] Copy, paste, duplicate gardent pas, réglages et Locks.
- [x] Chaîne : répétitions et fill écrits dans `ChainEntry` et joués.
- [x] Places comparées à la maquette ; frame sans changement : rien repeint ; garde-fou vert.

## Notes

- Le nom du pattern joué ouvre la liste ; ses flèches demandent le pattern non vide d'avant ou d'après (n'importe
  lequel quand aucun autre ne tient rien). Un pattern se demande par le paramètre « pattern », comme un hôte ;
  « next » montre celui demandé tant qu'il n'a pas démarré (le fil audio), sinon l'entrée suivante de la chaîne.
- Liste : 8 banques une rangée chacune, tous les 64 px depuis 124, sur les colonnes des pas. Le séquenceur ne nomme pas
  les patterns : la deuxième ligne dit « empty » ou combien de Tracks jouent. Clic droit : play next, copy, paste
  (si copié), duplicate, add to chain, dans la liste de l'éditeur.
- DUPLICATE copie dans le prochain slot vide après lui (en faisant le tour des banques), puis le demande. PASTE dans
  l'en-tête demande un second clic ; dans le menu il colle tout de suite, comme la maquette.
- Chaîne : au plus 7 entrées montrées, le reste compté ; répétitions 1 à 8 (clic qui reboucle, molette) ; ON demande
  la chaîne, OFF la termine à la fin du pattern joué, qui continue (`Processor::endChain`). La chaîne suit la position
  de l'hôte depuis 0 (`Sequencer::setChain`), pas l'instant où elle prend la main.
- Un pattern demandé passe aussi par `Processor::askPattern`, qui le demande même quand le paramètre le nomme déjà
  (la chaîne ou OFF ont demandé autre chose depuis). OFF montre « ends » jusqu'à la fin du pattern joué ; un clic
  alors garde la chaîne. PASTE oublie sa question quand un autre pattern démarre, à COPY et à une demande. Échap ferme
  la liste.
- Laissé (revue) : au-delà de 7 entrées, les suivantes se comptent sans se régler ici ; transport arrêté, le pattern
  demandé démarre au départ (règle du séquenceur), « next » le montre ; DUPLICATE prend pour vide un pattern sans trig
  ni Lock ; le code de pattern et de chaîne de Seq reste le sien jusqu'au ticket 08.
- Le sélecteur de Kit de l'en-tête de la maquette n'est pas dans ce ticket. Les mots rows et seq passent au bout de la
  ligne de la chaîne jusqu'au ticket 08.
