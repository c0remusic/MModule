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

**Status:** ready-for-agent

- [ ] Plus d'image de plaque ni de sprite dessinés ; la fenêtre garde ses tailles et son rapport.
- [ ] Barre du haut aux places de la maquette, mesurée par le test contre ses boîtes.
- [ ] Tempo : host suit l'hôte, éteint il se glisse et se règle à la molette ; le test le vérifie.
- [ ] ↑ ↓ changent la Track sélectionnée (celle que le Processor montre), sauf dans une saisie de texte.
- [ ] Chaque mot de page ouvre une page qui marche ; `coverage()` passe toujours.
- [ ] Frame sans changement : rien repeint ; garde-fou vert.
