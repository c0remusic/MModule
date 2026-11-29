# Aperçu des machines dans Browse

Type: HITL
Status: ready-for-human (décisions à prendre)
Blocked by: 07

## Quoi

Browse montre « No preview yet » pour une machine. La maquette `v10-browse.html` y dessine la forme d'onde d'un coup
de la machine : il faut le rendre, hors du thread audio.

## À trancher

- Quel coup : la machine avec ses paramètres par défaut, ou avec ceux de la piste montrée ?
- À quelle vélocité (la maquette dit « Preview, velocity 100 »), et sur combien de temps.
- Le rendu se fait-il sur un moteur à part, comme l'aperçu de MoDule (`mdDrums/mdDrumsHitPreview.*`) ?
- L'écoute au clic joue-t-elle ce rendu ?

## Critère de fin

- [ ] Décisions prises.
- [ ] La forme d'onde d'une machine choisie s'affiche sans bloquer l'audio (temps du bloc audio mesuré avant et
  après) ; test, gate vert.
