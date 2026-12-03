# Le son d'une Track, un module

Type: AFK
Status: done (2026-12-03), en partie : voir Fait
Blocked by: aucun

## Quoi

Ce qu'une Track joue hors de ses paramètres (son sample, celui de sa couche, ses slices, sa fin Rytm) vit en quatre
tableaux parallèles, copiés quatre fois dans le Processor (Track jouée, Kit mémorisé pour `kitDiffers`, `PreparedKit`,
aperçu), et une douzaine de fonctions les parcourent à la main : `readSound`, `rememberKit`, `prepareKits`,
`takeKitSwitch`, `switchKit`, `loadTrackSound`, `auditionTrackSound`, `previewTrack`, `prepareToPlay`, les boîtes de
`processBlock`, `kitDiffers`, `trackSoundOf`. `rytmEnd` y paraît 32 fois.

## Décidé (par défaut)

- Un module qui possède la valeur d'une Track (les deux samples et leurs références, slices, fin Rytm) : la lire et
  l'écrire en XML, comparer deux valeurs, la donner à un moteur (joué, aperçu, ponctuel) par une seule entrée.
- Les quatre copies deviennent quatre valeurs du même type ; les fonctions ci-dessus l'appellent.
- Garder les règles de fil (boîtes, retraite des sources) telles quelles dans un premier temps : le module dit quoi
  donner, le Processor garde le quand. Les déplacer derrière le module est un second pas, s'il reste simple.

## Fait (2026-12-03)

- `Processor::KitSamples` : les samples des 32 emplacements et leurs références, les slices et les fins Rytm des 16
  Tracks. La Track jouée (`m_played`), le Kit mémorisé (`m_kit`) et le Kit lu d'avance (`PreparedKit::sounds`) en sont
  trois valeurs, à la place de onze tableaux parallèles.
- Une lecture (`kitSamplesIn`, état, Kit ou son de Track) au lieu de six boucles écrites à la main (`readSound`,
  `rememberKit`, `prepareKits`, `loadTrackSound`, `auditionTrackSound` et la reprise d'un Kit basculé), une comparaison
  (`same`) au lieu de celle de `kitDiffers`, une copie (`copy`) pour `takeKitSwitch`. `rytmEnds()` supprimée ; les fins
  Rytm de la Track jouée ont maintenant une copie du fil message (`m_played.rytmEnds`) à côté de celle du fil audio,
  écrites ensemble.
- Pas fait, et pourquoi : l'entrée unique vers un moteur (les trois moteurs reçoivent encore leurs samples chacun à sa
  façon : boîtes du fil audio, copies de l'aperçu, moteur ponctuel de l'audition) et les règles de fil derrière le
  module ; le test du module sans Processor (`kitSamplesIn` lit les samples d'usine par la Library du Processor). À
  reprendre si un nouvel élément par Track arrive.
- Vérifié : tests du Processor, de l'éditeur, NoFlash, VST3 et du Locker inchangés et verts.

## Critère de fin

- Les tests du Processor, de l'éditeur, NoFlash, VST3 passent sans changement de comportement.
- Un test du module sans Processor : aller-retour XML, égalité, application à un `Engine` nu.
- `rytmEnd` ne paraît plus qu'au module et à ses appelants directs.
