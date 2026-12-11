# 01: Fenêtre sans plaques, barre du haut

**What to build:** l'éditeur s'ouvre sur un écran qui prend toute la fenêtre, sans plaques ni touches dessinées. En
haut, la barre de la v25 : LOCKSTEP, les quatre pages (track, pattern, mix, library) puis menu (taille,
oversampling), le pattern joué, le tempo avec host (host allumé : tempo de l'hôte, gris et fixe ; éteint : tempo
propre glissé ou à la molette, 30 à 300), le mètre du main et son niveau en dB après lui. Les flèches haut et bas
choisissent la Track au-dessus ou en dessous sur toutes les pages, sauf pendant qu'un nom se tape. Tant que les
nouvelles pages n'existent pas, chaque mot ouvre l'ancienne page qui lui correspond, dessinée dans la place sous la
barre : track → Sound, pattern → Seq, mix → Master (Fx atteignable depuis elle), library → Browse (Kits atteignable
depuis elle).

**Blocked by:** None (can start immediately)

**Status:** done

- [x] Plus d'image de plaque ni de sprite dessinés ; la fenêtre garde ses tailles et son rapport.
- [x] Barre du haut aux places de la maquette, mesurée par le test contre ses boîtes.
- [x] Tempo : host suit l'hôte, éteint il se glisse et se règle à la molette ; le test le vérifie.
- [x] ↑ ↓ changent la Track sélectionnée (celle que le Processor montre), sauf dans une saisie de texte.
- [x] Chaque mot de page ouvre une page qui marche ; `coverage()` passe toujours.
- [x] Frame sans changement : rien repeint ; garde-fou vert.

## Notes de réalisation

- Plaques, sprites et `deck_manifest.json` retirés ici plutôt qu'au ticket 08 : la fenêtre sans plaques les laisse
  sans usage, et un asset orphelin pèse sur le binaire sans rien dessiner. Le ticket 08 garde le retrait des anciennes
  pages.
- La bande des Tracks et les pages de pas restent dessinées à plat (rectangles, noms, points PLAY) jusqu'aux tickets
  02 et 03, qui les redessinent selon la v25. Les en-têtes des anciennes pages répètent encore le pattern que la barre
  montre ; ils partent avec elles.
- `tempo_host` (ID ajouté en fin de `edDrumsParameterIds.txt`) : allumé, le bloc joue le tempo du playhead et la barre
  l'affiche (`Processor::playedTempo`, le paramètre `tempo` tant qu'aucun bloc n'a joué) ; éteint, le séquenceur
  tient sa propre horloge, partie de la position de l'hôte au départ du transport puis avancée au tempo propre, pour
  que pas, LFO et notes LIVE suivent une seule ligne de temps. Le test le vérifie : hôte à 120, tempo propre 60, le
  pas joué après une seconde est le 3e ou 4e, pas le 7e ou 8e.
- ↑ ↓ : l'éditeur prend le focus clavier. JUCE renvoie à la fenêtre de l'hôte les touches qu'il ne traite pas
  (`forwardMessageToParent`), donc Espace démarre toujours le transport de Live. Une saisie de texte (recherche,
  renommage) garde ses flèches : le `TextEditor` focalisé les consomme ; aucun test ne le vérifie.
- Textes de la barre : Barlow Semi Condensed de l'éditeur, non Barlow de la maquette, et sans l'espacement des lettres
  de LOCKSTEP ; tailles non arrondies (`Painter::textV25`) pour tenir les positions de la maquette.
- Coût d'une frame : le test l'imprime désormais sur une image logicielle, comme la peint une fenêtre (13,3 à
  10,1 ms par repeint complet sur Sound, 8,5 à 5,7 sur Seq). Sur l'image native de JUCE 9 (Direct2D, relue en
  mémoire), qu'il mesurait avant, le repeint passait de 22 à environ 270 ms sans plaques, alors qu'une vraie fenêtre
  sur le bureau repeignait les mêmes pages au rythme de l'écran (190 repeints en 3 s) : surcoût de relecture du
  snapshot, que nulle fenêtre ne paie, et 20 s de plus à chaque garde-fou.
