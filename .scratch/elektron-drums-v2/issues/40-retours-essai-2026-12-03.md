# Retours de l'essai du 2026-12-03

Type: HITL
Status: en cours : les frames au rythme de l'écran (2026-12-04), le reste à trier
Blocked by: aucun

Essai de Lockstep dans Live le 2026-12-03, après le ticket 05 de `lockstep-archi`. Chaque retour est noté tel que
l'utilisateur l'a dit, puis ce que le code en dit quand on l'a regardé.

## Causes trouvées dans le code

- **L'ADSR d'AMP sans effet.** `Chain::configure` (`edDrumsChain.cpp:651`) n'applique l'enveloppe d'amplitude
  qu'aux machines Syntakt (`s.amp.on && m_syntakt`). Une machine Machinedrum ou maison garde sa propre enveloppe,
  comme le dit le commentaire de `soundItems` (`edDrumsEditorScreen.cpp:697`), mais l'écran montre « amp env on »
  et ses temps sans les griser. À trancher : griser ou cacher ces temps hors Syntakt, ou appliquer l'enveloppe à
  toutes les familles.
- **L'attaque du filtre à 0.667 ms.** C'est la valeur 0 : l'enveloppe du filtre Syntakt avance d'un bloc de 32
  échantillons à 48 kHz (`st::envelopeAttackBlocks`, `edDrumsParameters.cpp:363`), un bloc au moins, soit
  0,667 ms. Pas un bug ; l'afficher « 0 ms » au minimum est une question d'affichage.
- **Pitch et tune toujours deux contrôles.** Le ticket 39 a fait de PITCH (NOTE) le grand chiffre de VOICE, mais
  TUNE (Machine 1) reste la première valeur de la machine. Son relevé le dit : sur les machines Machinedrum, TUNE
  n'a pas d'échelle en demi-tons et NOTE n'y joue rien. Reste à décider ce que montre VOICE sur ces familles.

- **L'interface paraît saccadée.** L'éditeur se redessine à 30 Hz (`startTimerHz(30)`, `edDrumsEditor.cpp:177`),
  la moitié d'un écran à 60 Hz. Monter à 60 Hz double le coût de dessin à l'écran : mesurer d'abord une frame
  pleine avec `edDrumsPerfBench` et ce que coûte un repaint de toute la fenêtre, puis décider (60 Hz partout, ou
  60 Hz seulement pour ce qui bouge : vumètres, LED, lecture). L'écran de l'utilisateur est à 165 Hz : un
  timer fixe ne suivra jamais l'écran. Piste : `juce::VBlankAttachment` (présent dans ce JUCE,
  `juce_VBlankAttachment.h`), qui appelle la frame à chaque rafraîchissement de l'écran, avec une frame qui ne
  redessine que ce qui a changé ; le coût par frame décide si 165 Hz tient.

## À regarder

- Le niveau d'AMP affiché à -84.2 dB sur un kick qu'on entend : vérifier la conversion de `level`.
- Les menus déroulants ne suivent pas le nouveau design.
- Charger un kit ouvre un autre sous-menu, très peu lisible.
- Filtre et EQ : une fois un type choisi, on ne peut plus le désactiver ni changer de type. Le type du filtre
  devrait être en première page.
- Le raccourci pour changer de page : l'afficher plus clairement et le rendre plus facile à utiliser.
- Les valeurs ne bougent pas dans l'interface quand des Locks les jouent.
- Le dessin du filtre et de l'EQ ne suit pas les valeurs pendant qu'on les tourne.
- DRIVE : placer les contrôles de drive 1 et de drive 2 chacun dans sa section.
- LFO : certains contrôles restent en petit alors qu'il reste de la place.
- Vue de toutes les sections : SENDS en dernier.
- La forme d'onde de VOICE n'est pas claire.
- Lanes d'automation : pas alignées avec les pas ; on ne voit pas comment ajouter un pas ; un clic sur une lane
  devrait permettre de changer sa destination.
- Compresseur : la réduction de gain devrait tenir son maximum, pas se mettre à jour en direct (illisible).
- FX : le texte des effets déborde sur le dessin (les noms des modes de CHORUS sur sa courbe).
- La banque de samples Elektron n'est toujours pas là. BROWSE, Machines, filtre « samples » : « No machine of
  these. »
- Plaque B : FOLLOW n'a pas de LED ; les flèches à gauche de PAGE et à droite de FOLLOW laissent croire que PAGE
  agit sur les deux boutons.
- La LED de MAIN (pied de la plaque B) s'affiche mal. Les LED du pied (OUT 1-15, MAIN, MIDI, USB) sont peu
  visibles, ne bougent pas avec ce qui joue, et paraissent étranges.
- Dans l'ensemble : les bords de la plaque touchent les bords de la fenêtre, ce qui paraît étrange (pas de marge
  autour de l'objet).

Retours du 2026-12-09 :

- Décidé : l'attaque du filtre s'affiche de 0 à 100, comme toute valeur dont le minimum réel n'est pas 0.
- AMP ne semble toujours pas agir sur le son (voir l'ADSR plus haut, Syntakt seul).
- Seq : on ne peut pas dupliquer un pattern, pour l'agrandir par exemple.
- Le chargement des samples et des machines n'est toujours pas clair.
- Seq : un pas sélectionné ne montre pas le passage de la lecture sur sa case.
- VOICE : toujours deux paramètres pour accorder une voix (PITCH et TUNE), pas un seul qui accorde comme on veut.
- Les sous-menus ne suivent toujours pas le design actuel.
- Question ouverte : ne garder que l'écran pour l'interface, dans la même direction artistique, avec plus de
  contrôles et sans pages.

## Fait

- 2026-12-04, les frames au rythme de l'écran. Mesuré d'abord (`edDrumsPerfBench`, qui dessine maintenant ce que
  chaque frame repeint, comme la fenêtre) : la frame coûte 30 à 90 µs, le dessin presque tout. Toute la fenêtre
  (1920 x 1008) 12,5 ms ; ce qu'une frame repeint en jouant, à 60 Hz, 10 ms sur Master (ses vu-mètres, chaque
  frame), 4,6 ms sur Seq, 4,8 ms sur Kits, 4 ms sur Browse, 1,2 ms sur Sound et FX : une petite zone coûtait presque
  la page entière. Deux causes : la fenêtre repeint en une seule fois toutes ses zones, et les bornes d'un vu-mètre
  sur l'écran et d'une LED sous lui couvrent tout ce qui est entre eux ; et la page traçait tout, même hors de ce
  qu'elle repeint (chemins de `poly`, textes, cellules). Corrigé : `Editor::paint` dessine chaque zone qu'une frame a
  repeinte à part, puis le reste de ce que la fenêtre demande ; `Painter` ne trace pas un rectangle, un cadre, une
  ligne, un chemin, un point ni un texte qui tombe hors de la zone (un texte pris aussi large qu'une hauteur de glyphe
  par caractère). Les cellules ne sont pas sautées en bloc : certaines dessinent hors de leur zone (le nom d'un
  encodeur sous lui, la valeur longue d'un champ). Puis la frame suit l'écran : `juce::VBlankAttachment` à la place
  du timer à 30 Hz, au plus 180 frames par seconde (un écran à 240 ou 360 Hz en donne une toutes les deux vblanks ou
  plus : le fil des messages est celui de l'hôte), et ce qui s'éteint avec le temps (la LED PLAY d'une Track, 0,8 par
  30e de seconde) s'éteint selon le temps passé entre deux frames, plus selon leur nombre.
- Mesuré à 172 frames par seconde (une par bloc de 256, l'écran à 165 Hz de l'utilisateur) en jouant, le fil des
  messages pris : Sound 3,5 % d'un cœur, FX 2,7 %, Kits 3,9 %, Seq 11 %, Browse 19,4 %, Master 39,9 % (2,2 ms par
  frame, chaque frame), sur une machine chargée. Master à 165 Hz coûte un peu plus qu'à 30 Hz (10 ms x 30, 30 %).
  Browse en lecture repeint 285 frames sur 1 378, 4,3 ms chacune : quoi, pas encore regardé.
- 2026-12-04, Master. Sa zone des vu-mètres couvrait les 21 tranches, nom, case, M et S compris : découpée en une
  zone par barre et une par valeur (la valeur d'un retour, son texte en dB, n'y était pas surveillée : elle l'est).
  Peinte zone par zone, chacune refaisait tout le parcours de la fenêtre (plaques, cellules, page) : 4,0 ms par
  frame, le double d'avant. `Editor::paint` dessine donc en une passe tout ce que les frames ont marqué, et `Painter`
  saute ce qui ne touche aucun de ses rectangles (`Painter::within`, en pixels de la fenêtre), plus seulement ce qui
  sort de leurs bornes ; le reste de ce que la fenêtre demande, morceau par morceau comme avant. Master en lecture à
  172 Hz : 0,82 ms par frame, 15,6 % d'un cœur (2,1 ms, 38 % avant), la fenêtre entière à 13,6 ms pendant la mesure.
  Seq reste à 4,3 ms par frame repeinte (12,8 %), Browse à 4,4 ms (18,6 %).
- 2026-12-04, Seq. Ses deux vues mettaient le pas joué dans la zone de tout l'écran : l'écran entier se repeignait à
  chaque pas (chaque pas de n'importe quelle Track sur la vue des Tracks). Le trait vert du pas joué a maintenant sa
  zone : une par rangée sur la vue des Tracks, la ligne sous les 16 pas sur celle d'une Track. Seq en lecture à
  172 Hz (vue des Tracks, celle qui s'ouvre) : 0,64 ms par frame repeinte, 2,6 % d'un cœur (4,3 ms, 12,8 % avant).
  `paintsByFrame` passe aussi par la vue des pas d'une Track ; sans ces zones il voit 2 368 et 296 pixels restés.
- 2026-12-04, Browse. Il s'ouvre sur les machines, dont un fil rend le son une à une (une centaine en 8 s) : chaque
  son arrivé repeignait l'écran entier (285 frames repeintes sur 1 378 en lecture, contre 200 sur les autres pages).
  Et la page dessinait toutes ses rangées à chaque passe, même pour une LED des plaques : textes coupés à leur colonne
  (une mesure par caractère retiré) et dessin de chaque son (un parcours du son par colonne), avant que `Painter` ne
  saute ce qu'ils tracent. Le son arrivé ne repeint plus que la colonne des dessins (la zone qui suit déjà
  l'audition ; l'écran entier seulement pour celui du détail ouvert), et une rangée hors de ce que la passe repeint
  est sautée (`Painter::misses`, public). Browse en lecture à 172 Hz : 0,86 ms par frame repeinte, 214 frames, 4,1 %
  d'un cœur (3,2 à 4,3 ms, 14 à 18 % avant, la machine aussi chargée). `paintsByFrame` laisse arriver des sons entre
  ses frames sur Browse ; sans la nouvelle zone il voit 3 518 pixels restés.
- 2026-12-04, JUCE 9. Lockstep ne se sert que de JUCE et des moteurs : il se construit à part, sur JUCE 9.0.6
  (`source/JUCE9`, `-Dgearmulator_LOCKSTEP=ON`, `temp/cmake_lockstep`), MoDule et ST Drums restant sur le fork en 7.0 ;
  le gate construit les deux et passe les tests `edDrums*` dans le second. Compilé sans changement ; les 67 PNG
  identiques à ceux de JUCE 7. Sous Windows, JUCE 9 fait d'une `juce::Image` un bitmap Direct2D : les tests qui
  comparent des pixels et le bench dessinent dans une image en mémoire (`SoftwareImageType`), sinon chaque passe copie
  l'image entre la carte et la mémoire (7 ms) et les bords d'un chemin sous une coupe diffèrent du même chemin entier.
  La mise en forme du texte de JUCE 9 (HarfBuzz) coûtait cher : Master 1,3 à 1,6 ms par frame repeinte contre 0,8 sous
  JUCE 7, dont la moitié à mesurer des largeurs de texte. `Painter` garde chaque ligne de texte mise en forme (police,
  taille, texte) : Master 0,60 ms, Browse 0,75 ms, mesurés dans le bench en mémoire. La fenêtre elle-même, sur le rendu
  logiciel ou Direct2D (le défaut de JUCE 9), est mesurée par le bench (`window, ...`), mais la machine était trop
  chargée pour trancher : à refaire au calme, ou dans Live.
- 2026-12-04, la fenêtre se redimensionne librement, par son coin ou le cadre de l'hôte, dans les proportions de la
  plaque (640 x 336), de 960 à 3840 pixels de large ; le menu garde 1280 et 1920. L'état du set garde la largeur
  (`editorWidth`) : l'éditeur suivant s'ouvre à la taille laissée. `edDrumsEditorTest` (`resizing`) le vérifie.
  Direct2D contre le rendu logiciel, mesurés au calme dans une fenêtre (bench, `window, ...`, temps du fil des
  messages) : à égalité, l'écart d'une mesure à l'autre plus grand que l'écart entre eux (Master 0,8 à 1,2 ms par
  frame de plus que la boucle seule, sur l'un comme sur l'autre). JUCE 9 garde Direct2D, son défaut.
- 2026-12-04, Master. Mesuré par parties dans le bench en mémoire : les lignes de Master prenaient 160 à 210 µs d'une
  frame repeinte, dont 120 à 165 pour les noms des machines, pourtant hors des zones repeintes. `Painter::hidden`
  estimait la largeur d'un texte à une hauteur de glyphe par caractère : un nom long débordait sur la barre de son
  mètre, et chaque nom était mis en forme et dessiné à chaque frame, coupé. L'estimation reste le premier tri (elle
  ne coûte rien) ; un texte qu'elle garde est mesuré tel que sa police le pose (le cache, 0,4 µs) avant d'être
  dessiné. Master en lecture : 0,37 ms par frame repeinte au lieu de 0,44, 7,3 % d'un cœur au lieu de 8,5. Dans la
  fenêtre, le reste tient hors de notre dessin : JUCE peint l'enveloppe des zones repeintes (250 000 à 300 000 pixels
  sur Master, des mètres en haut au GR en bas) dans une image puis la copie, près de 0,7 ms par frame sur le rendu
  logiciel. Les 67 PNG identiques, sauf `sound-lock` (7 pixels à un niveau près) ; `browse-sounds` et
  `sound-names-lofi-kick` changent d'une exécution à l'autre du même code (sons arrivés ou non).
- 2026-12-04, l'essai dans Live : l'interface cassée. Live donne à la fenêtre une taille hors des proportions de la
  plaque (1924 x 990 sur la capture) quand on tire son cadre. La plaque était étirée à la fenêtre, et tout ce qui se
  dessine dessus mis à l'échelle de sa seule largeur : noms des Tracks sous leurs cases, chiffres des pads décalés,
  textes du bas hors de la plaque. Une seule échelle désormais, la plus grande où l'unité tient entière
  (`Editor::scale`, le plus petit des deux rapports), la plaque dessinée à cette échelle, du noir à côté.
  `edDrumsEditorTest` (`resizing`) le vérifie : à 1920 x 960 l'éditeur dessine comme à 1829 x 960, noir au-delà ;
  sans la correction, 887 591 pixels diffèrent. Le champ SEARCH de Browse fait maintenant 240 pixels à 1920, 80 unités
  exactement, au lieu de 241.
- 2026-12-04, Master lit ses mètres, les valeurs des retours en dB et la réduction de gain 60 fois par seconde, non à
  chaque frame, et les dessine tels que lus : chaque frame qui les repeint repeint toute la hauteur de la fenêtre entre
  eux. La première barre surveillée décide pour la frame, sur une grille d'un 60e de seconde. Master en lecture, bench
  en mémoire : 231 frames repeintes sur 1 378, 2,3 % d'un cœur au lieu de 7,3. La fenêtre n'a pu être mesurée, la
  machine chargée (Live ouvert).
- 2026-12-04, l'arc de MAIN s'allumait par moitiés : les parts de ses 27 tirets font 6 unités de côté pour un pas de
  3,3, et chaque tiret allumé copiait la moitié du suivant depuis la plaque allumée. L'arc allumé se dessine
  maintenant dans un secteur d'anneau autour du bouton, jusqu'à mi-chemin entre le dernier tiret allumé et le suivant.
  `mainKnob` le vérifie : 19 tirets allumés entiers, les autres intacts ; sans la correction le 20e l'était à 47 %.
- Un test nouveau dans `paintsByFrame` : chaque page en lecture, dessinée entière une fois puis 20 frames ne
  peignant que ce qu'elles repeignent, doit finir comme la fenêtre dessinée entière. Il a trouvé un bug d'avant : la
  zone de l'en-tête (`Editor::buildHardware`) s'arrêtait au-dessus des jambages de « playing », qui restaient de
  « stopped » quand la lecture partait (20 pixels) ; elle descend d'une unité. Il voit une barre de Master surveillée
  moitié trop courte (760 pixels).
- Vérifié : les 67 PNG de `edDrumsEditorTest` identiques ; un test nouveau (`paintsByFrame`) découpe chaque page en
  lecture en 340 tuiles qui coupent ce qu'elle dessine, peint chacune seule et la compare à la fenêtre entière (un
  écart de 4 au plus, celui que le rééchantillonnage des plaques donne au bord d'une zone, coupe ou pas) : il voit
  une coupe trop large (29 000 pixels faux quand `Painter` coupe 6 mm trop tôt) ; et la LED PLAY tenue 0,1 s puis
  éteinte 0,05 s après.
