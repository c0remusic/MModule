# Aperçu des machines dans Browse

Type: HITL
Status: done
Blocked by: 07

## Quoi

Browse montre « No preview yet » pour une machine. La maquette `v10-browse.html` y dessine la forme d'onde d'un coup
de la machine : il faut le rendre, hors du thread audio.

## À trancher

- Quel coup : la machine avec ses paramètres par défaut, ou avec ceux de la piste montrée ?
- À quelle vélocité (la maquette dit « Preview, velocity 100 »), et sur combien de temps.
- Le rendu se fait-il sur un moteur à part, comme l'aperçu de MoDule (`mdDrums/mdDrumsHitPreview.*`) ?
- L'écoute au clic joue-t-elle ce rendu ?

## Décidé (2026-12-02, avec l'utilisateur)

- Le coup : la machine à ses paramètres par défaut, chaîne neutre (ni LFO ni envoi) : les machines se comparent à
  armes égales, l'aperçu ne dépend pas de la piste montrée.
- Vélocité 127 ; le coup coupé sous -60 dBFS, entre 50 ms et 2 s (les bornes de l'aperçu VOICE).
- Rendu sur un moteur d'aperçu à part (`HitPreview`, une instance pour les machines, à côté de celle de VOICE),
  hors du thread audio. Les rangées Machines aussi : chaque machine rendue une fois, l'une après l'autre en fond
  quand Machines s'affiche (le détail ouvert d'abord, puis les rangées visibles, puis le reste), gardée en mémoire.
- ▶ (rangée et détail) joue ce rendu sur Main, comme une audition de sample ; le détail ajoute length et peak
  mesurés sur le rendu. Pitch reste absent.

## Fait (2026-12-02)

- Une seconde instance de `HitPreview` pour les machines ; `Processor::previewMachines` les demande une à une depuis le
  tick de l'éditeur tant que Machines s'affiche (le détail ouvert, les rangées visibles, puis le reste), chacune
  gardée comme sample. Une machine muette à ses défauts (le Sampler sans sample) ou dont le rendu échoue dit « no
  sound at its defaults » et ne joue rien.
- Bloc audio de 256 mesuré par le test de l'éditeur, un coup toutes les huit blocs : 0,334 ms en moyenne (pire
  0,897) sans rendu, 0,350 ms (pire 1,727) pendant le rendu des machines, pour 5,805 ms de son (2026-12-02).
- Ouvert : les dessins des rangées gardent le niveau réel (une machine calme paraît plate) ; chaque instance garde
  ses propres rendus.

## Critère de fin

- [x] Décisions prises.
- [x] La forme d'onde d'une machine choisie s'affiche sans bloquer l'audio (temps du bloc audio mesuré avant et
  après) ; test, gate vert.
