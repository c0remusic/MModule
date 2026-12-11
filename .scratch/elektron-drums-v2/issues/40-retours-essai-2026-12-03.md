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

- Le niveau d'AMP affiché à -84.2 dB sur un kick qu'on entend : vérifier la conversion de `level`. Regardé le
  2026-12-09 : -84.2 dB est LEVEL à 1 ((1/127)², `squared`), la loi même du moteur (`Engine::gainOf`) ; l'affichage
  dit juste. Ce qui jouerait plus fort que LEVEL 1 : un Lock de LEVEL sur les pas, un LFO sur LEVEL (`moved`), ou une
  autre Piste. À refaire dans Live avec le set, sans hypothèse plus sûre dans le code.
- Les menus déroulants ne suivent pas le nouveau design. (Fait le 2026-12-09, voir plus bas.)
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
- 2026-12-09, trois retours du jour. **0 à 100** : une valeur d'une Track (chaîne, couche, machine) dont le texte à 0
  est un temps, une fréquence ou un Q plus grand que rien s'affiche de 0 à 100 (`fromNothing`,
  `edDrumsParameters.cpp`) : l'attaque du filtre, les coupures des filtres et des EQ, RESO, HOLD, DECAY et RELEASE
  d'AMP, le DECAY de la couche, le SRR du Machinedrum, la coupure de HYPER FM et le filtre du Sampler. Ce qui part de 0
  (DELAY et DECAY du filtre, ATTACK d'AMP, FLTW) garde son unité, comme les gains en dB, les demi-tons et les listes ;
  les effets et le master gardent leurs unités (choix de l'utilisateur : « tout pour les machines, pas pour les
  effets/compresseur »). **AMP sur toutes les familles** : `Chain::configure` ne la réserve plus au Syntakt, et
  `Chain::hit` la déclenche sur toute chaîne. `edDrumsAmpTest` : la machine Machinedrum 17 tombe à -40 dB en 105 ms
  sous HOLD 0 et DECAY 20, contre 240 ms seule. L'AMP reste éteinte par défaut hors Syntakt : un set ne change de son
  que là où on l'a allumée. **Le pas choisi et la lecture** : le cadre du pas choisi (le pas 1 à l'ouverture) se
  dessinait sur le trait vert du pas joué et le cachait ; le trait se dessine maintenant après le cadre.
  `edDrumsEditorTest` (`chosenStepPlays`) compte 148 pixels verts sous le pas 1 choisi et joué, contre 2 sans la
  correction.
- 2026-12-09, Seq : agrandir un pattern par une page copiée (choix de l'utilisateur, plutôt qu'un x2). COPY et PASTE
  de Detail prennent la page de 16 pas affichée, pas et Locks, d'une Track à la même ou à une autre ; ceux de la vue
  des Tracks gardent la Track entière. La lumière d'une page au-delà de la longueur de la Track (17-32, 33-48, 49-64)
  allonge la Track jusqu'à la fin de cette page et l'affiche ; elle ne la raccourcit jamais (c'est LEN). De 16 à 32 pas
  : COPY, la lumière 17-32, PASTE. `edDrumsEditorTest` (`pageCopy`).
- 2026-12-09, VOICE : ce qui ne fait rien n'est plus montré (demande de l'utilisateur). Les Machines qu'une machine
  n'utilise pas, grisées jusque-là, sont cachées ; leur case reste vide, chaque Machine gardant sa place. Sur une
  machine Machinedrum (le Sampler à part), NOTE ne joue rien de la voix (`Engine::setNote` ne la lui passe pas) :
  TUNE, qui l'accorde, est la grande valeur de VOICE, et NOTE ne se montre, nommée KEY, que là où un key track la lit
  (FILTER KEY non nul, ou LAYER avec son key track). `edDrumsEditorTest` (`machinePages`, PITCH du ticket 39).
- 2026-12-09, TUNE en note sur Machinedrum (demande de l'utilisateur) : la note où chaque machine se pose une fois
  son glissement fini, tirée du code de sa voix (`tuneNote`, `edDrumsTunePitch.cpp` : le mot que les coefficients
  donnent à l'oscillateur qui porte la hauteur, et le pas que son rendu en tire). 11 machines l'affichent : TRX-BD,
  -SD, -XT, -RS, -CL, -XC, EFM-BD, -SD, -XT, -CP, -CB ; ROUND KICK, TUNE 64, montre B1 (61 Hz). Une première table
  mesurée à l'oreille de YIN, à la fin du Hit, valeurs par défaut, a été remplacée : comparée au code, elle lisait
  TRX-BD, EFM-BD et EFM-XT jusqu'à 1,8 demi-ton trop haut (leur glissement pas fini) et EFM-CB une octave trop bas
  (ses deux porteuses, à 379/256, partagent une période une octave sous la plus basse). Les autres gardent leur
  nombre : bruits ; cymbales et charleys (TRX-CY : Machine 1 est RICH, TRX-CH/OH : GAP ; EFM-HH/CY : TUNE change la
  forme du spectre FM, pas un décalage) ; TRX-CB (deux tons qui s'échangent) ; P-I-BD/-SD (l'écart entre deux TUNE
  est sûr, la hauteur absolue dépend de mots de l'image flash) ; E12 et ROM. `edDrumsTunePitchTest` (dans le gate)
  mesure chaque machine réglée pour que l'oscillateur joue seul dès le début (sans glissement, modulateur, bruit ni
  second ton) à 5 TUNE : 0,15 demi-ton d'écart au plus, borne 0,2. La note est celle de la fin du glissement : un
  kick commence de 6 à 19 demi-tons plus haut (`--moments`).
- 2026-12-09, ROM et E12 rejouaient le milieu de leur sample (vu en mesurant TUNE) : leurs valeurs par défaut, tous
  les boutons à 64, mettaient STRT au milieu et RTRG en marche, le sample relancé environ 32 fois par seconde (un ton
  de 31,7 Hz, une seconde à tout TUNE). La voix n'y était pour rien. Corrigé : une machine ROM part des valeurs du
  Sampler, dont elle partage le lecteur (PTCH 64, DEC 127, HOLD 0, BRR 0, STRT 0, END 127, RTRG 0, RTIM 64), une E12
  de STRT 0 et RTRG 0 (`allDefaults`). ROM-01 dure alors 583, 146 et 39 ms à TUNE 0, 64 et 127 (1000 partout avant) ;
  `edDrumsTunePitchTest` le vérifie sur ROM-01, ROM-13 et E12-SD. La scène d'`edDrumsRateTest` change avec : sa Piste
  12 (une machine du dernier tiers Machinedrum) sur Out 01 et Main, seuls canaux qui bougent ; `Golden` mis à jour.
- 2026-12-09, un seul contrôle de hauteur sur d'autres familles (« pas un seul qui accorde comme on veut ») : là où
  TUNE et NOTE ne font qu'une hauteur, TUNE est caché et PITCH accorde seul (`tuneFold`, `edDrumsEditorSound.cpp`,
  la règle du ticket 39 étendue). En plus du Syntakt, de FM DRUMS et du Sampler en CLEAN : le Sampler en VINTAGE
  (PTCH, 3/8 de demi-ton par valeur), SOPHIE (son TUNE est sa Machine 2, un demi-ton toutes les deux valeurs), et les
  kicks analogiques du Syntakt sauf FM KICK (un demi-ton par valeur). Un TUNE hors de sa référence s'affiche en
  demi-tons entiers dans PITCH ; le toucher met NOTE à la note affichée et laisse dans TUNE ce qui reste d'un
  demi-ton (SOPHIE à TUNE 71, 3,5 demi-tons : NOTE +4 et TUNE 63), le son inchangé, sauf sur VINTAGE : un huitième
  de demi-ton au plus, le tiers d'une valeur. `edDrumsTunePitchTest` : TUNE à ±24 valeurs de sa référence et NOTE au
  même écart jouent les mêmes échantillons (écart sous -300 dB) sur six kicks et SOPHIE ; FM KICK diffère (-0,6 dB :
  son modulateur suit NOTE seule), il garde TUNE. `edDrumsEditorTest` : FUSE et KICK HARD ; `sound-sophie` et
  `sound-sample-vintage` perdent leur case TUNE (vide, les autres à leur place). Gardent TUNE à côté de PITCH :
  OPEN DRUM (ses modulateurs jouent NOTE, pas TUNE), FM KICK, les autres analogiques du Syntakt (TUNE sans échelle
  vérifiée en demi-tons), le Rytm, le Machinedrum (KEY) ; décidé par l'utilisateur : TUNE y reste, sous ce nom.
- 2026-12-09, PITCH s'arrête aux ±24 demi-tons de SOPHIE et VINTAGE (critère du ticket 39) : le moteur n'en joue pas
  plus autour de C4, TUNE et NOTE ensemble (`Engine::playSophie`, VINTAGE `std::clamp`). PITCH affiche la hauteur
  bornée (C2 à C6), un glissé s'arrête au bord, et un toucher sur une hauteur au-delà met NOTE au bord et TUNE à sa
  référence, le son inchangé (`Cell::bound`, `Cell::noteOf`). `edDrumsEditorTest` : FUSE à TUNE 127 (31,5 demi-tons)
  affiche C6 ; un clic puis un glissé vers le haut : TUNE 64, NOTE C6. Les PNG inchangés.
- 2026-12-09, SENDS en dernier dans la vue des sections : les rangées suivent l'ordre de la chaîne (`RowsPage`),
  VOICE, LAYER, FILTER, AMP, EQ, DRIVE sur la première page, LFO 1, LFO 2, SENDS sur la seconde (LFO 1 était en
  première page, EQ et DRIVE en seconde). `sound-rows` et `sound-rows-2` le montrent ; `edDrumsEditorTest` passe.
- 2026-12-09, TYPE du filtre en première page : il suit MODE ou WIDTH, avant ENV AMT (il était douzième, en seconde
  page, que rien n'annonçait). « On ne peut plus le désactiver ni changer de type » : dans le détail, un clic sur TYPE
  ouvre la liste et OFF comme un autre type se choisit, au filtre comme à l'EQ (`edDrumsEditorTest` le vérifie :
  MULTIMODE puis OFF puis STATE VAR, CUTS puis OFF puis 3 BAND). La vue des sections aussi : ses valeurs se règlent
  là où elles sont (une liste par son menu, une valeur glissée), seul le reste de la rangée ouvre la section ; le test
  le fixe (TYPE du filtre à OFF, de l'EQ à CUTS, RESO glissé, les rangées restent). Décidé par l'utilisateur :
  réglables ; elles l'étaient déjà, rien à changer. La cause de l'essai reste inconnue : à revoir dans Live.
- 2026-12-09, les menus dans le design actuel (« les menus déroulants, les sous-menus ne suivent pas ») : la liste qui
  s'ouvre sous une valeur (types, modes, couleurs, Chokes, sons de Track à charger depuis Kits, longueurs et échelles
  de Seq) était l'ancienne grammaire, des cases grises et un texte centré en capitales. Elle s'écrit maintenant comme
  l'écran : le noir sous un filet, des mots sans case, le choisi en encre et souligné comme une rangée de mots ; un
  libellé en capitales passe en minuscules (OFF, LOWPASS 4), un nom et un code d'une lettre (T1) restent tels quels.
  Le menu + LOCK de Seq perd ses cases grises, le panneau du Menu ses capitales (window, audio, without host ; ses
  valeurs en chiffres fins, la taille de la fenêtre telle qu'elle est et non plus 1280 ou 1920). `sound-selector`
  (nouveau), `menu` et `seq-lock-menu` le montrent. Proposition faite sans maquette : à juger dans Live. « Les menus
  s'ouvrent n'importe où » : la liste se posait 16 mm sous le haut de ce qu'on cliquait, ou au-dessus faute de place,
  un écart pensé pour les anciennes cases de 18 mm ; sous une grande valeur fine, elle tombait loin d'elle, et rien
  ne disait ce qu'elle choisissait. Elle prend maintenant la place de ce qu'elle choisit (`Editor::selectInPlace`,
  `selectorLayout`) : le nom gardé où la page l'écrit, en encre, les entrées dessous depuis où commence la valeur
  (jusqu'à 12 par colonne, au moins 4, la liste remontée seulement où 4 ne tiennent pas), le noir sur la valeur
  entière et le dessin de la case laissé à gauche. Ainsi s'ouvrent les valeurs de Sound (détail et rangées), COLOUR
  de Sound, la couleur d'une Track depuis son numéro dans Seq (sous son nom, numéros et pas visibles), LENGTH et
  SCALE de Seq, SIZE du Menu (qui ne marque plus 1280 choisi quand la fenêtre a une taille libre), et depuis le
  2026-12-10 les six autres : les champs d'un pas de Seq (NOTE, LENGTH, CONDITION...), TYPE d'un sample de Browse,
  le son de Track à charger de Kits (sous « track N sound »), les sons de SOPHIE (dans le dessin, sous « sound »),
  GRID des tranches (sous son mot) et CHOKES. Une liste reste dans ce qu'elle choisit quand quatre entrées par
  colonne ou plus y tiennent en quatre colonnes au plus (SOPHIE dans son dessin) ; sinon elle descend, au plus
  jusqu'au-dessus du pied de page (elle coupait « put on Track » de Browse). Colonnes au moins de 10 mm, 4 mm entre
  elles. Lignes de 6 mm au lieu de 7,6. Vus ouverts, chacun sur toute la page : `sound-selector`,
  `sound-rows-selector`, `sound-colour-selector`, `sound-sophie-selector`, `sound-grid-selector`,
  `sound-chokes-selector`, `seq-colour-selector`, `seq-length-selector`, `seq-note-selector`,
  `seq-condition-selector`, `browse-type-selector`, `kits-sound-selector`, `menu-size-selector`.
- 2026-12-10, charger dans Browse (« il faudrait revoir comment on charge un truc sur une machine ») : trois gestes
  chargeaient sur une Track que rien ne nommait hors du pied d'une fiche (un double-clic, un glisser sur un pad, PUT
  ON TRACK et son numéro en case, qui avait l'air d'un bouton et n'en était pas un), et une pastille grise au milieu de
  l'écran le confirmait, par-dessus les faits. Choix de l'utilisateur, les quatre points proposés : l'en-tête de
  Browse nomme la Track où va un chargement, partout sauf Kits (« for Track 1 Sampler », `BrowsePage::drawTarget`),
  un clic sur « Track 1 » ouvrant les seize Tracks à sa place, chacune par sa machine, celle choisie devenant la Track
  montrée ; le pied d'une fiche dit LOAD ON TRACK n (comme LOAD de Kits), puis ON TRACK n en bleu, un état et non plus
  un geste, tant que la machine ou le sample est sur cette Track (`onShownTrack`) ; plus de message après un
  chargement réussi (une machine, un sample, un son de Track, un Kit, depuis Browse comme depuis Kits) : le nom du
  pad, la colonne ON TRACK et le pied le disent ; et les messages (`Editor::toast`, sur toutes les pages) s'écrivent
  dans la ligne de pied, au milieu, sur noir, en Px14, en rouge où quelque chose a échoué (`toast(text, true)`, 26
  appels). Vus : `browse-sample-load`, `browse-samples`, `browse-target-selector`, `sound-toast-error`,
  `kits-pattern`. Les dix messages encore en capitales (Rytm, cible de LFO, verrou d'un sample sur un pas, tranches)
  écrits ensuite en casse de phrase, les noms tels qu'ils sont (« edDrumsNotRytm.syx is not a Rytm sound »).
- Vérifié : les 67 PNG de `edDrumsEditorTest` identiques ; un test nouveau (`paintsByFrame`) découpe chaque page en
  lecture en 340 tuiles qui coupent ce qu'elle dessine, peint chacune seule et la compare à la fenêtre entière (un
  écart de 4 au plus, celui que le rééchantillonnage des plaques donne au bord d'une zone, coupe ou pas) : il voit
  une coupe trop large (29 000 pixels faux quand `Painter` coupe 6 mm trop tôt) ; et la LED PLAY tenue 0,1 s puis
  éteinte 0,05 s après.
- 2026-12-10, Seq : les pas sans trig ne se voyaient pas, noir sur noir (`#1A1A1A` plein, 1,2:1 sur le noir ; un trig
  d'un autre mode `#3A3A3A`, 1,8:1 ; 3:1 demandé pour un contrôle). Un pas sans trig est maintenant son contour
  (`#5A5A58`, 3:1 ; `#2A2A28` au-delà de la longueur), un trig d'un autre mode `#6E6E6A` (4,3:1), ses marques
  sombres dessus ; la vue d'ensemble de même. Patterns : un pattern qui tient des pas contouré, un vide son nom seul
  (`#1A1A1A` contre `#0A0A0A` ne les distinguait que par le nom) ; les entrées de la chaîne contourées. Vérifié :
  `edDrumsEditorTest` passe (0 échec, lancé seul : ctest l'arrêtait à 125 s sur une machine chargée), captures
  `seq`, `seq-overview`, `seq-patterns-chain` regardées.
- 2026-12-10, Sound sur une page, maquettes v10 à v16 (`.scratch/elektron-drums-v2/mockup/`), choix de l'utilisateur :
  plus de plaque, la fenêtre est l'écran (v13 : pages et MAIN en barre du haut, les 16 Tracks en bande du bas) ;
  les sections en tuiles sur une grille fixe de 12 colonnes (v16 : 116 + 16 de gouttière, rangées de valeurs de 56,
  même place pour toute machine, vérifié sur Sampler, OPEN HH et SOPHIE), titres en majuscules, le type à côté du nom,
  les choix sur une ligne sous lui ; FOCUS au clic sur un titre. Pas et Locks : « cells », une case par pas au-dessus
  de sa Track, un clic pour le trig, un clic droit (ou tenu) pour la choisir en Lock, un trait par section qu'elle
  verrouille dans la couleur de la section. Pas codé.
- 2026-12-10, v17 (`mockup/v17-criteria.html`), contre cinq critères de l'utilisateur (édition facile, machines
  chargées sans heurt, séquençage rapide, édition claire, qualité visuelle) et trois recommandations acceptées :
  quatre pages (track, pattern, mix, library) ; une jauge sous chaque valeur ; une couleur par sens (quatre familles
  de sections, rouge = Lock, vert = lecture, couleur de Track dans la bande et l'en-tête). Valeur : glisser vertical
  (Shift fin), molette, double-clic rend la valeur du son ou ôte le Lock. Machine : flèches de l'en-tête, liste des
  douze familles (edDrumsNames.cpp) en place des tuiles. Pas : glisser peint les trigs, clic droit ou glisser droit
  choisit les pas à verrouiller, pages 1-16 à 49-64 et longueur dans l'en-tête. « Tenir un pas pour verrouiller »
  écarté : une seule souris ne peut tenir un pas et tourner une valeur. Pas codé.
- 2026-12-10, v18 (`mockup/v18-pattern.html`), page Pattern sur les règles de la v17 : même grille, barre du haut
  et en-tête (pattern et ses flèches, Kit chargé, swing, pages de pas, longueur commune auto ou fixe). Les 16 Tracks
  une rangée chacune (couleur, numéro, nom ; 16 cases ; longueur et échelle à droite, chaque Track jouant à sa
  place : polymétrie visible). Mêmes gestes : appui pose un trig et glisser peint, clic droit choisit un pas et
  glisser droit plusieurs, sur plusieurs Tracks ; STEP en dessous édite les pas choisis (vélocité, note, longueur,
  micro, ratchets, rate, ratchet vel, condition, accent, slide : le `Step` d'edDrumsSequencer.h). Pas choisi cadré
  blanc, pas rouge : ce ne sont pas des Locks. Sur une case : condition, `x3`, `>` accent, `~` slide, `‹ ›` micro,
  traits des sections verrouillées. Liste des 128 patterns à la place des rangées, banques A-H sur les colonnes des
  pas : clic demande (vert, démarre à la fin du pattern joué), clic droit ajoute à la chaîne, ligne du bas. Pas
  codé.
- 2026-12-11, v19 (`mockup/v19-mix.html`), page Mix sur les mêmes règles : les 16 Tracks sur les rangées de la page
  Pattern (mêmes y), chacune son mètre en travers avec le trait de son niveau (glisser de côté), son niveau, son pan,
  ses quatre envois (delay, reverb, chorus, phaser), son out (Main, Out 1-15), M et S ; Track muette ou hors solo
  grisée. En dessous, une tuile par retour (source au clic, out, niveau et valeur principale, mètre) et le master
  (on/off, modèle du drive, threshold, ratio, drive, volume, réduction de gain). Le nom d'un retour ou du master
  donne la place des rangées à toutes ses valeurs (sources et paramètres d'edDrumsParameters.cpp), plus, pour un
  retour, l'envoi de chaque Track vers lui sur les colonnes des pas. Couleurs : envois magenta (famille colour du
  Track page), pan orange (amp), mètres verts (son qui joue), rouge gardé aux Locks, mute marqué en boîte pleine.
  Pas codé.
- 2026-12-11, v20 (`mockup/v20-library.html`), page Library sur les mêmes règles : bibliothèques de Browse
  (edDrumsEditorBrowse.h : Kits, Track sounds, Locker, Machines, samples par type) dans la première colonne sur les
  lignes des rangées, filtres dessous (source du Locker, famille des Machines, type des samples) ; en-tête : Track où
  va un chargement (clic passe à la suivante) et sa machine, recherche, « plays » des Machines, listen, add folder et
  import pack. Rangées aux y de Pattern et Mix, une colonne de grille par champ (colonnes de `listColumns`), tri au
  clic sur un titre, molette pour défiler, « on track » en boîtes aux couleurs des Tracks. Clic choisit et joue
  (listen), double-clic met sur la Track ; un Kit demande un second clic, il remplace les 16 Tracks. Bande du bas :
  entrée choisie, nom renommable sur place, ses champs, son Hit dessiné avec tête de lecture verte (un Kit : ses 16
  Tracks), actions put on track / load kit, play, rename, keep in locker ou remove source. Pas codé.
  Retours le même jour : Machines filtrées de nouveau par type (kick à other, comme Lockstep), famille dans
  l'en-tête. Texte d'aide « click an entry… double-click… » retiré : où va une entrée se voit. Pied de bande : 16
  pads des Tracks (colonnes de la page Track), chacun couleur, numéro, ce qu'il tient ; entrée choisie, pad sous le
  pointeur cadré blanc montre ce qu'il tiendrait ; clic ou rangée glissée-lâchée dessus l'y met, pad allumé un
  instant. Kit : 16 pads cadrés avec ses Tracks, second clic charge (« replace all 16? »). Fichiers glissés depuis
  l'ordinateur : page cadrée pointillé ; lâchés sur pad, dans Locker et sur cette Track ; ailleurs, dans Locker
  (in this set), choisis. « For Track » de l'en-tête retiré.
- 2026-12-11, v21 (`mockup/v21-four-pages.html`), critique des quatre pages puis priorités 1 à 4 corrigées :
  1. Track sélectionnée partagée : page Track montre celle choisie sur Pattern, Mix, Library (numéro, couleur,
     machine, trigs, longueur, lecture) ; clic sur un pad la sélectionne pour toutes. 2. Un seul bandeau de pads
     (`trackPad`), mêmes colonnes et même y (756) sur Track et Library : couleur, numéro et voyant de Hit, nom, ce
     qu'elle tient. 3. Pattern demandé (« next », liste) cadré blanc, plus vert : vert réservé à ce qui joue.
     4. Gris inactif `#4A4A48` (2,3:1) passé à `#767672` (4,6:1) pour texte. Restent de la critique : neuf tailles
     de texte, double-clic à trois sens, choix nombreux au clic, cibles M/S 22×16, en-tête de Mix sans flèches.
- 2026-12-11, v22 (`mockup/v22-four-pages.html`), priorités 5 à 9 et retours : cinq tailles de texte (26, 22, 18,
  15, 13). Double-clic ne fait plus que remettre une valeur d'origine : numéro d'une Track (Pattern, Mix) ouvre page
  Track, nom la sélectionne ; Library charge par pads. Mots à nombreux choix (out, source, family, kit) ouvrent liste
  sous eux, molette défile toujours. M/S cibles 32×26. Mix : flèches ‹ › entre Tracks. Menu après library dans barre
  du haut (taille, oversampling, tempo d'edDrumsEditorScreen.cpp). Patterns : copy, paste (second clic « paste over
  A01? »), duplicate (copie vers prochain slot vide, demandé ensuite) à côté du nom ; clic droit dans liste : play
  next, copy, paste, duplicate, add to chain. Chaîne : boîtes sur colonnes des pas, on/off, entrée jouée pleine avec
  ligne verte, suivante cadrée, × retire, + ouvre liste en mode ajout (clics ajoutent, liste reste). Chaque pattern
  garde ses pas. Textes d'aide de STEP et de chaîne retirés.
- 2026-12-11, v23 (`mockup/v23-four-pages.html`), « double » : longueur d'une Track ×2, ses pas rejoués dans la
  moitié ajoutée avec tout ce qu'ils portent (trigs, Locks, vélocité, condition, ratchets, micro), jamais au-delà
  de 64 (mot grisé). Un mot, pas « ×2 » : se confondait avec le 1x de scale, qui est une valeur. Sur Pattern : après
  la longueur de chaque rangée (visible sur la Track sélectionnée, au survol de sa longueur sur les autres ; scale
  décalée à +76), et « double all » dans l'en-tête ; sur Track : après sa longueur. Pas de confirmation : rien
  d'effacé.
- 2026-12-11, vocabulaire tranché (`../GLOSSARY.md`) : Track (pas piste), Track sélectionnée, pas choisis (un seul
  ensemble, cadré blanc sur Pattern, rouge sur Track), réglages de pas distincts des Locks, longueur de Track et du
  pattern, doubler, pattern demandé, chaîne et entrée de chaîne (répétitions et fill, comme `ChainEntry` : la v22
  les avait perdus), envoi et effet d'envoi (« returns » de Mix à renommer). LAYER reste titre de tuile.
- 2026-12-11, v24 (`mockup/v24-four-pages.html`) : pas choisis en un seul ensemble (choisis sur Pattern, ils sont
  ceux que Track verrouille, et inversement). Entrées de chaîne avec répétitions (×n, clic ou molette, 1 à 8 ;
  passe jouée « 1/2 ») et fill (mot allumé ou non), boîte sur deux colonnes, sept montrées puis « +n more ». Tout
  mot cliquable prend le pointeur sur 28×26 au moins, dessin inchangé. Numéro de Track en case. Indices au survol
  seulement : pas sur Pattern (à côté de STEP), pas sur Track (en-tête), pattern de liste (clic droit). Paste à
  place fixe, grisé sans copie ; sa question sous lui. « returns » n'était écrit qu'en commentaire : renommé là.
- 2026-12-11, v25 (`mockup/v25-four-pages.html`), fin de deuxième critique (points 4 et 6) : niveau de Mix glissé
  de haut en bas comme toute valeur (Maj plus fin, 240 px pour 0-127), plus de saut au pointeur sous la presse ;
  mètre horizontal inchangé. Flèches ↑ ↓ choisissent Track au-dessus ou en dessous, sur les quatre pages, sauf
  pendant qu'un nom se tape ; ← → laissées libres (leurs ‹ › veulent dire pattern, machine ou Track selon page).
  Point 5 (sélecteur de maquette, mètre figé, valeurs du Sampler) : propre à maquette, rien à faire.
  Retours sur v25 : niveau de main (« -6.0 dB ») écrit sur fin de son mètre, déplacé après lui (1502, mètre finit à
  1492). Tempo revenu dans barre du haut, sorti du menu : « tempo », valeur, « host » ; host allumé par défaut
  (tempo de l'hôte, gris, fixe, comme Processor où playhead gagne), éteint : tempo propre, glissé ou molette, 30 à
  300. Numéros de pas comme sur façade de RD-9 (référence de l'utilisateur) : bande sombre par groupe de 4, écart
  ouvert entre deux, chiffres centrés sous leur pas. Track : bande sous cases (cases 36 → 28 px de haut, ligne de
  lecture entre case et bande). Pattern : bande derrière numéros de colonne. Rejetés avant : numéro dans case,
  trait vertical entre groupes, barre au-dessus de chaque groupe. Ligne « mockup: SAMPLER / VA HIHAT / SOPHIE »
  retirée ; place rendue aux pas : tuiles montent de 104 à 96, écart entre rangées de tuiles 24 → 20, tuiles
  finissent à 672, pas à 700 (28 px d'écart au lieu de 16, plus que entre deux rangées : zone à part), cases 28 px,
  bande de numéros 732-748, pads 760-828 (Track et Library).
