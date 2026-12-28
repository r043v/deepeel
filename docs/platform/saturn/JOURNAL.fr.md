# Sega Saturn : journal détaillé

## 28 décembre 2026 — carte RAM 8 Mbit (CART-02a)

`--cart-ram-1m` (`saturn_host`, `deepeel saturn`) : ID `$5A`, DRAM0 de 512 Kio à `$22400000`, DRAM1 de 512 Kio à
`$22600000`, rien entre les deux (ST-TECH-47 §3, §5). `--cart-ram-4m` ne change pas. Essais `cart-ram-8m`, fidélité,
bus, HLE, DMA SCU.

## 28 décembre 2026 — couvercle et changement de disque (CD-02a)

Un jeu sur plusieurs disques ne pouvait pas passer au suivant. Le bloc CD a maintenant un couvercle (ST-162 §4.1,
§5.5) : à l'ouverture, `DCHG` et `EFLS` puis l'état `<OPEN>` (06H), tous les champs du rapport à FFH, TOC et
informations de fichiers perdues ; à la fermeture, `<BUSY>` le temps de la relecture, puis `<PAUSE>` à FAD 150, ou
`<NODISC>`. `saturn_change_disc` remplace l'image. `saturn_host` accepte `--disc F` (répétable) et `F9` ouvre puis
referme le couvercle avec le disque suivant. L'état ouvert tient dans le code d'état : format sauvegardé inchangé.
Essais : `saturn_cd`, `saturn_mode2` ; la touche `F9` n'a pas été essayée en jeu, et elle n'est pas enregistrée par
`M0BOY_RECORD`. Chemins modifiés seulement couvercle ouvert ou lecteur vide : NiGHTS n'y passe pas.

## 28 décembre 2026 — Bomberman : les 6 et 54 trames de retard CD (CCR et INTBACK)

Deux causes dans m0boy, aucune dans le lecteur CD.

**CCR écrit en 16 bits.** À la trame 1 160 le jeu écrit le mot `$0011` à `$FFFFFE92` (`pc=06006214`). m0boy découpait
l'écriture en octets : CCR recevait `$00` et le cache du maître restait coupé jusqu'à la fin. Les lectures coûtaient 9 à
11 cycles au lieu de 1 à 3, et la fenêtre de traitement 1 253 → 1 259 en durait 12. Saturnus (`OnChipRegWrite`) et Ymir
(`OnChipRegWriteWord`) prennent l'octet bas du mot sur `$FE92-$FE9E` ; le manuel SH7604 ne décrit que l'accès octet.

**INTBACK état puis périphériques.** Avec `IREG1` bit 1 à 0 (optimisation du temps d'acquisition, ST-169), la première
acquisition demandée par CONTINUE attend elle aussi la fin de trame : SF reste posé. m0boy répondait aussitôt
(phase ≈ 32 857 au lieu de ≈ 364 370), et les 16 paires RESENAB/RESDISA du jeu, qui attendent SF, partaient trop tôt.

**Mesure (film 2615M, sans cartouche).** Les cinq commandes Play tombent aux trames 1 163, 1 169, 1 182, 1 258 et 1 449,
soit à chaque fois l'étiquette de la référence moins un (convention de numérotation de Saturnus). Les secteurs de la
vidéo consommés sont identiques.

**Reste ouvert : Start à 1 850.** Le jeu lit bien Start à cette trame, mais la boucle vidéo ne passe pas par la lecture
des manettes entre 1 848 et 1 853, alors que Saturnus y passe quand Start est tenu : l'introduction continue chez nous
(premier écart d'écran au-delà de 5 % à la trame de référence 1 886). Les appels tombent aux mêmes trames jusqu'à
1 844. `desync cyclediff --costs` (ajouté pour ce cas : coût moyen par instruction, sans alignement) montre encore un
cycle de trop sur certaines instructions du décodage vidéo (`0609534C`, `06095328`, `0609540C`, adresses des nôtres) ;
le lien avec la lecture manquée n'est pas démontré.

**Vérification NiGHTS (film entier, par-dessus la branche de fidélité).** 69 997 trames, dernière identique. Sur les
43 058 trames comparées des deux côtés, 1 506 dépassent 5 % d'écart contre 1 502 avant le correctif ; neuf trames sont
moins bonnes et deux meilleures, avec des valeurs qui se répètent (mêmes images animées prises à une autre phase).
197 tests ciblés : 196 passent ; `saturn_checkpoints` a échoué faute de module `zstandard` sous Python 3.11 et passe
sous Python 3.14.

## 28 décembre 2026 — branche de fidélité vérifiée sur tout NiGHTS

Film 3810M entier (69 997 trames) contre Saturnus 2.2.1 : sur les 42 367 trames comparées à la fois avec et sans ces
corrections, une seule diffère (trame 1018, seuil de 5 %). Coût : sur les 3 000 premières trames, 587,8 G instructions
hôte contre 565,4 G (**recul de 4 %**, `deepeel` sans LTO, `--replay-only`), non expliqué.


## 28 décembre 2026 — Bomberman contre Saturnus, et deux réglages du watch

Film TASVideos 2615M (BizHawk 1.6.1), sans cartouche de sauvegarde : avec `DEEPEEL_SAT_CART=backup`, notre côté demande
où sauvegarder et la référence non. Écrans identiques jusqu'à la trame 1 450 environ. La première commande CD décalée
connue : le Play qui suit la lecture de 168 secteurs lancée à la trame 1 183 part à 1 265 au lieu de 1 259 (6 trames) ;
le Play de la vidéo d'introduction part ensuite à 1 504 au lieu de 1 450, et l'appui Start d'une trame à 1 850 ne coupe
plus l'introduction. Cause du retard de 6 trames : non établie.

Watch : `DEEPEEL_WATCH_STALL_S` règle le délai d'abandon (10 s par défaut, trop court sur une machine chargée) ;
`DEEPEEL_DUMP_AT` écrit aussi ses images au milieu d'un écart durable.

## 2026-12-27 — Partie jouée de la campagne : Start ne faisait rien

- La fenêtre de jeu parle un masque commun (haut, bas, gauche, droite, b1, b2, start, select, c, a, s, d, v) que le
  noyau passait tel quel à la machine : sur Saturn, Start (bit 6) arrivait sur le bouton C. La machine donne désormais
  sa traduction (`DpMachine.human_pad`), Start = bit 7, vérifié à la réception.
- Les touches comptent tant qu'une fenêtre deepeel a le clavier ; `DEEPEEL_PADLOG=1` journalise le focus, le masque et
  la manette à chaque changement.
- Reste : la partie jouée tourne en interprété instrumenté (quelques images par seconde).

## 2026-12-27 — Campagne et jeu sans BIOS : écran noir

- La campagne et `saturn play` prennent le BIOS HLE (`--bios-hle auto`) quand aucun BIOS n'est donné, pour les services
  du BIOS. Correction : l'absence de BIOS n'était **pas** la cause de l'écran noir (un essai sans BIOS joue 502 images
  et envoie ses commandes CD) ; la cause était la seule altération de la RAM ci-dessous.
- La partie jouée à la manette (`--pad-file`) n'est plus jamais altérée par `--ram-mutate` (une sur huit l'était, avec
  un plantage dès le démarrage).
- Éclaireur natif d'une couverture débutante : `port_waits.txt` n'est plus compilé, les tables son et DSP sont
  produites même vides (m0boy).

Notes de version et de campagne, de la plus ancienne à la plus récente. Résumé : [HISTORIQUE.fr.md](HISTORIQUE.fr.md).
Les chiffres sont des observations de l'outil, pas des mesures de matériel.

## 0.520.0 — Saturn : domaines DSY3 complets

`deepeel desync` compare maintenant aussi, natif contre Yabause : `cram`, `vdp2reg`, `vdp1` (VRAM VDP1), `vdp1reg`, `sh2` et `sh2s` (registres des deux SH-2), `scu`, `smpc`, `scsp`. Le patch de l'oracle (`tools/yabause_dsy.patch`) expose les ids 10-15 en ordre bus (big endian). Reste à couvrir : tampon d'image VDP1 et image finale, événements d'interruption côté oracle, second oracle (Ymir) hors `cdlog`.

## 0.521.0 — Saturn : domaine `image`

Domaine DSY3 `image` (320×224, RGB888) natif et Yabause : l'image finale se compare comme n'importe quel état. Le tampon d'image VDP1 n'est pas exporté côté natif (le rendu lit les tables de commandes à l'affichage, pas de tampon).

## 0.525.5 — Saturn : secteurs CD livrés en continu

- Le décalage d'environ 700 trames avec Yabause est le démarrage du vrai BIOS, que notre BIOS HLE saute : trames 441–595 de Yabause = lecture du disque par le BIOS (TOC, secteur 0x18b…), puis ~104 trames d'attente (logo) jusqu'à la première commande du jeu (`75` + `04` init, trame 699, qui correspond à la trame native 1). Les deux journaux sont identiques à partir de là (378 commandes de même durée, 242 contre 245 trames).

- Un secteur toutes les 1/150 s de temps émulé (180523 cycles maître) au lieu de deux rafales par trame. Le journal CD natif suit maintenant Yabause sur trois blocs (378, 2375 puis 222 commandes, au lieu de deux) ; la dérive du décalage d'images passe de 700→560 à 656→610 sur 1000 trames. Les divergences restantes sont des phases de scrutation du jeu (2 trames d'attente chez Yabause contre 3 chez nous).

## 0.525.4 — Saturn : le lecteur CD lit pendant un transfert hôte

- Le flux natif se suspendait pendant un transfert hôte (`xfer=1`) alors que le buffer n'était jamais plein (≤ 27 secteurs) : le débit tombait à 1,4–1,9 secteurs/trame entre les trames 750 et 1250. Le lecteur continue maintenant de lire pendant le transfert (les secteurs s'ajoutent en queue). La dérive de décalage d'images avec Yabause diminue (2000 : 604 → 628). `DEEPEEL_SAT_CDTRACE=1` trace buffer/FAD/transfert à chaque tick.

## 0.525.3 — Saturn : débit CD à 150 secteurs/s

- Le journal CD montre le jeu qui lit 2 secteurs par commande « Get then Delete » côté natif contre 1 côté Yabause : le CD natif livrait 2 secteurs par trame, le lecteur 2x en livre 2,5 (150/s). Le flux cadencé utilise désormais un accumulateur de quarts de secteur (5 par tick, 2 ticks par trame ; `DEEPEEL_SAT_QUARTERS` pour le diagnostic).
- Effet mesuré (appariement d'images natif/Yabause) : le décalage de trames entre les deux, qui dérivait de 600 à 230 sur la cinématique d'intro, reste ≈ 690 → 660 (au lieu de 1,24× plus vite). Reste ≈ 250 trames de plus que les 440 du BIOS HLE avant la trame native 750 (écrans fixes plus longs côté Yabause), non expliqué.

## 0.525.2 — `desync image` par plage ; vitesse de la cinématique d'intro Saturn

- `deepeel desync image A.dsy3 DEBUT-FIN[:PAS] 'dir/%u.ppm'` extrait une plage de trames en un passage (2 s pour 1150 trames).
- Mesure (Saturn Bomberman, intro, Yabause vs noyau, appariement image par image, écart moyen ≈ 2,5/255) : la première commande CD arrive à la trame 441 chez Yabause (vrai BIOS) contre 1 chez nous (HLE) ; ensuite la cinématique native avance ≈ 1,24 fois plus vite que celle de Yabause (natif 800 = Yabause 1406, natif 2750 = Yabause 2982). Cause suspectée : cadence de livraison des secteurs (`SECTORS_PER_TICK`, deux ticks par trame) ; la référence est la vraie Saturn (CD block 2x = 150 secteurs/s), pas Yabause.

## 0.525.1 — DSY3 : écriture des différences par mots de 8 octets

- `put_block3` (diff d'une trame contre la précédente) saute les zones identiques 8 octets à la fois ; même regroupement des différences (écart de 16 octets), fichier identique octet pour octet.
- Saturn, 900 trames avec capture : 33 s → 27,8 s.

## 0.525.0 — Saturn : domaine `image` réellement exporté, `desync image`

- Correctif : `saturn_render` renvoie 0 quand l'image est dessinée (-1 écran éteint) ; l'export du domaine `image` du DSY testait l'inverse et n'écrivait que des images noires. La vidéo native est maintenant comparable à celle de l'oracle.
- Nouvelle sous-commande `deepeel desync image A.dsy3 TRAME OUT.ppm [--width W --height H]` : extrait le bloc `image` d'une trame.
- Premières mesures (écart moyen d'image natif/Yabause, trames 300/600/900/1200/1500/1700) : 80 / 42 / 279 / 289 / 222 / 124 — les deux sont dans l'intro mais pas à la même scène.

## 0.524.2 — Saturn : décodage par table, IRQ par bits

- `saturn_decode` : table de 65536 entrées remplie avant `main` ; `saturn_irq_ready` ne visite que les sources en attente.
- 900 trames : 39,5 s → 33 s ; DSY identique octet pour octet.

## 0.524.1 — Saturn : accélération du cœur (×2)

- `getenv` retiré du chemin par instruction (`DEEPEEL_SAT_WATCHPC` mis en cache) : ≈ 9 % du temps.
- `saturn_peek`/`saturn_poke` : chemin rapide pour la RAM de travail (HWRAM/LWRAM), sans parcourir `bus_offset`.
- `saturn_irq_ready` lit IMS directement ; `saturn_devices_tick` écrit VCNT/HCNT/TVSTAT sans passer par le bus quand l'octet ne change pas.
- 900 trames de Saturn Bomberman : 82 s → 39,5 s ; DSY produit identique octet pour octet.

## 0.524.0 — Saturn : journal d'interruptions `irqlog` (2026-12-04)

Nouveau domaine DSY `irqlog` (natif) : toutes les interruptions prises, SH-2 maître et 68000 son, entrées de 16 octets
(horloge machine, pc interrompu, vecteur, source, CPU, niveau), anneau de 256 comme `cdlog`. Comparable avec
`deepeel desync log A B --domain irqlog` (alignement sur la plus longue suite commune) ; l'oracle ne l'écrit pas encore
(il faut un correctif Yabause/Ymir), donc aujourd'hui il sert à comparer deux exécutions natives et à lire la chronologie.
Complément (même version) : `irqlog` ne contient que le SH-2 maître, `irqlog68` le 68000 son ; `desync log` accepte
`--ignore-word W` (mot 16 bits de l'entrée mis à zéro des deux côtés : horloge = mots 0-1, pc = mots 2-3, source = mot 5).
`tools/ymir_hwtrace` écrit maintenant `irqlog` (tracer `Interrupt` de Ymir, horloge à 0), `sound`, `scsp`, `vdp1`, `vdp1reg`
et `vdp2reg` par lectures sans effet de bord, en plus des cinq domaines précédents. Observation (700 trames, BIOS HLE natif
contre BIOS réel Ymir) : les suites de vecteurs concordent sur 155 entrées puis le natif lève des rafales de vecteur 0x68
(5 en une trame, f67) que Ymir ne lève pas — piste à suivre.
Correctif SCSP (même version) : le mode de boucle d'un slot (LPCTL) était lu dans l'octet haut du registre au lieu de l'octet
bas ; les slots s'arrêtaient à LEA au lieu de boucler et la position `0x7A0` restait figée (0x0F depuis la trame 920), ce qui
figeait l'intro. Observation de l'outil : 8 517 entrées de journal CD à 2 400 trames (4 052 avant, arrêt à la trame 1101) et
l'image native passe à la scène suivante de l'intro. Diagnostics : `DEEPEEL_SAT_WRAMDUMP(_FRAME)`, arrêt des slots avec `DEEPEEL_SAT_SNDDBG`.

## 0.523.0 — Saturn : le 68000 du son est émulé (2026-12-04)

Le Saturn natif n'avait pas de CPU son : le jeu écrit des commandes dans la RAM son (`0x700`) et attend les réponses du
pilote 68000 (`0x7a0`, position de lecture). Le noyau 68000 de m0boy (`md_full_cpu.c`, compilé avec `MD_EXT_BUS`, symboles
renommés `sat68k_*`) tourne maintenant sur la RAM son et les registres SCSP (`saturn_m68k.c`) : timers A/B/C, registres
d'interruption des deux CPU (SCIEB/SCIPD/SCIRE/SCILV, MCIEB/MCIPD/MCIRE, source SCU 6), SNDON/SNDOFF (commandes SMPC
0x06/0x07), moniteur de position des slots (MSLC/CA, KYONEX, pas OCT/FNS, boucle/arrêt à LEA). Pas d'audio ni de DSP.
Observation de l'outil : le pilote du jeu s'exécute (interruptions de timer prises), la RAM son native à la trame 1000
ne diffère plus de Yabause que par `0x7a0` et des données PCM encore en chargement ; la pompe CD ne s'arrête plus à la trame
907 (4 052 entrées de journal CD à 1 300 trames contre 3 727). Diagnostics : `DEEPEEL_SAT_SNDDBG`, `DEEPEEL_SAT_SNDDUMP`
(+ `_FILE`), `DEEPEEL_SAT_WATCHW`, `DEEPEEL_SAT_WATCHSND`.

## 0.522.0 — desync : détail par ligne d'image, `desync hw`

`desync --ranges` détaille le domaine `image` ligne par ligne (pixels différents, premier x). `hwtrace_diff` devient la sous-commande `deepeel desync hw A.hw B.hw` (comparaison des accès aux registres natif/oracle, rapports drift/stall/progress).

## 0.526.0 — hooks BizHawk Saturnus

Le cœur `ss.wbx` de BizHawk exporte `cdlog`, `irqlog`, `sh2`, `sh2s` et `vdp2reg` comme domaines mémoire (`tools/bizhawk_ss_mednafen.patch`, `tools/bizhawk_ss_nyma.patch`) ; `bizhawk_dsy` les écrit dans le DSY1, comparables par `deepeel desync` avec Yabause et Ymir. La découverte passe par défaut par la fenêtre « live coverage » générique avec options communes transmises aux enfants.

## Désynchronisation Saturn

- Le VDP2 applique le défilement par ligne de NBG0 et NBG1 et vérifie les accès aux noms de motifs par banque VRAM. Les rendus logiciel et Vulkan corrigent le décor et les tuiles parasites de l’attract de R-Type Leo v30.

- Le titre de la fenêtre Saturn affiche le numéro de chaque trame présentée.
- Saturn accepte `--cart-ram-4m` en jeu et en exploration pour insérer une cartouche de RAM de 4 Mio.

- La capture DSY3 peut enregistrer les tampons d'affichage et de dessin du VDP1 avec `DEEPEEL_SAT_DSY_VDP1_FB=1`.
- Le VDP2 réplique les écritures CRAM dans les deux banques en mode RGB555 à 1024 couleurs. Les rendus logiciel et Vulkan appliquent les décalages de couleurs de la couche visible. Les rapports DSY nomment les registres VDP2 qui divergent.
- Le HLE Saturn accepte les profils `jp-1.00` et `us-1.00a` sans fichier BIOS. DSY3 compare ces profils au démarrage natif au premier PC de l’IP. Le cache d’état natif est accessible via `--bios-handoff`.
- La capture DSY3 du passage de main est comparable directement avec `deepeel desync`. Le rapport nomme les registres SH-2 et les échéances Saturn qui divergent et indique les domaines fournis par un seul oracle.
- Le mode Saturn `--bios-handoff` ouvre la session au premier PC de l’IP. Le mode jeu conserve SMEM, la RTC et la RAM de sauvegarde interne entre les sessions.
- Le rejeu Saturn exige une correspondance TASVideos et signale les commandes système BKM non prises en charge.
- Le hook Saturnus inscrit dans `irqlog` le cycle SH‑2 de prise de chaque interruption journalisée.
- Le pilote BizHawk peut activer un point de surveillance à partir d’une trame donnée avec `BIZHAWK_SAT_WATCH_FROM`.
- Le VDP1 annule le dessin en cours après une écriture dans ENDR ou un échange de framebuffer. Un dessin annulé ne déclenche plus Draw End.
- `desync log --frame-alignment` signale les différences de cadence entre événements autour de la divergence.
- Le point de capture Saturn `DEEPEEL_SAT_CAPTURE_LINE` produit un échantillon par passage de la ligne choisie. Le rejeu DSY3 conserve aussi l'état du SH‑2 lorsque le noyau signale un arrêt.

Le filtrage des journaux peut cibler l’octet du vecteur IRQ. La comparaison
ponctuelle de deux trames DSY permet d’examiner une plage mémoire à un
décalage choisi.

## Saturn — entrées du rejeu BKM

Le rejeu natif décode l’ordre des boutons du BKM de BizHawk 1.x et transmet
le port 2 au SMPC lorsque le film contient des entrées sur ce port.
Le pilote BizHawk accepte les masques complets des deux manettes. L’écriture
DSY3 détecte en bloc les domaines identiques entre deux trames.

`deepeel desync --domain wram --live-b` cible le domaine choisi dans une
capture BizHawk en cours. `BIZHAWK_SAT_WATCH_WRITE=06000000:4` journalise
les écritures SH-2 qui touchent ces quatre octets, avec le compteur de bus
et le PC brut du pipeline. La reconstruction complète du cœur avec ce
hook reste à valider.


`deepeel desync log` peut comparer depuis une trame choisie dans chaque
capture et signaler le premier écart de la séquence. `--skip-op` retire les
sondages enregistrés par un seul cœur et `--report-word` localise les écarts
de réponse au sein des commandes alignées.

`desync log --only-op` filtre aussi les listes par opcode. Le contexte avant
un écart affiche les deux journaux par paires.

- Saturn accepte les films BK2 Saturnus à manettes numériques et conserve la connexion du second port indiquée dans le film.

- Saturn accepte les CUE à pistes BIN séparées et peut capturer le passage de main à l’IP avec `DEEPEEL_SAT_HANDOFF`.

## Saturn — diagnostic du rejeu de NiGHTS

- Le rejeu TAS Saturn identifié par TASVideos comme BizHawk 2.2.1 démarre avec la mémoire de sauvegarde interne formatée en mémoire vive, comme le cœur de cette version.

- `DEEPEEL_SAT_CHECKPOINTS` relève les registres et la pile du SH-2 maître au premier passage de chaque trame de rejeu sur les PC choisis.

- NiGHTS 3810M, séparation lecture CD et appels BUP sur 820 trames :
  l’écart de la commande 0x0B16 se situe après le dernier secteur. Le jeu
  sonde 0606837C à chaque trame et lit les réponses 0x51 à 0x53 avant la
  commande suivante ; 0x51 rend 0x2C à la trame 592 dans la référence
  contre 0x0A chez deepeel. La ligne `rd begin` de m0boy reporte le PC et
  le PR de l’appelant (`0c884e9`).

- VDP2, logo « Sonic Team » : le défilement vertical par cellule
  (SCRCTL bit 0, table VCSTA) manquait au rendu logiciel et le shader
  Vulkan l'écrasait dès que le défilement Y de la table de lignes était
  actif. Les deux l'appliquent maintenant après le Y de ligne ; la
  capture Vulkan est identique à la référence 2.2.1 (0 pixel différent
  sur la zone 320×224).

- VDP2, défilement par ligne : le zoom lu dans la table LSTA reste en
  vigueur sur tout le groupe `1 << LSS`, comme `CurXCoordInc` de la
  référence 2.2.1. Le rendu logiciel (`saturn_vdp.c`) et le shader Vulkan
  appliquent la même règle ; le test `saturn_vdp` reste vert.

- Le bloc CD de m0boy sépare les fichiers XA selon les filtres du jeu.
  NiGHTS dépasse l’arrêt à la trame 1479. `desync log --saturn-cd`
  décode les plages, les conditions et les connexions des filtres.

- `desync` signale la source possible d’un appel nul SH-2 par chargement
  indexé. `desync sectors` identifie aussi les secteurs XA Form 1 par
  indice dans le BIN, numéro de fichier et canal.

- Le lecteur Saturn lit les secteurs XA Form 1 de la piste 2. `desync`
  repère les appels SH-2 potentiellement nuls et `timeline` tolère les
  journaux vides hors des domaines demandés.
- `desync sectors CAPTURE.dsy PISTE.bin DÉBUT FIN` repère les nouveaux
  secteurs MODE1/2352 visibles en WRAM. Voir [NiGHTS](SYNC.fr.md).

- Sur des captures contenant `sh2` et `wram`, `desync` reconnaît la boucle
  d’attente de CHCR0 ou CHCR1 après huit comparaisons identiques ou à la
  première divergence. Il indique le PC, le canal et le registre à examiner.
- En cas d’arrêt dans la table BUP simulée, la capture Saturn indique
  l’entrée, le PC, PR et R4. Pour un CUE avec identifiant TASVideos explicite,
  `tasdb emu` cherche aussi sur les autres fichiers du disque si la première
  piste ne donne aucun résultat. Voir le [suivi de NiGHTS](SYNC.fr.md).

## Saturn — attentes SMPC et lecture des sauvegardes

Avec m0boy 477a85d, RESENAB et RESDISA prennent effet à la fin de la
commande. Le HLE compte la copie de BUP_Read et accepte les dates
débordantes de BUP_SetDate. Le [journal de NiGHTS](SYNC.fr.md)
localise l'écart de synchronisation autour des attentes du registre SF.

## Saturn — calendrier de sauvegarde et trace des tâches

Le HLE implémente BUP_GetDate. La sonde `DEEPEEL_SAT_PCHIT_TRACE=1`
ajoute l'ordre des passages, PR et les cycles aux compteurs PCHIT.
La [comparaison avec BizHawk](SYNC.fr.md) situe la
divergence des tâches avant Start au choix du journal de NiGHTS.

## Saturn — balayage des ports SMPC

INTBACK publie ses réponses à la fin de chaque phase et attend la sortie
de VBlank pour lire les manettes. Les essais [NiGHTS avec BIOS et HLE](SYNC.fr.md)
retrouvent les mêmes images aux trois points de comparaison. La sélection
du journal reste désynchronisée.

## Saturn — manette et mires 240p

Le SMPC restitue correctement R, X, Y et Z. Le balayage des résolutions
avec R et L est décrit dans le [journal Saturn](SYNC.fr.md).

## Saturn — comparaison vidéo hors ligne

Le rendu CPU et Vulkan de m0boy aligne les composantes RGB555 sur les
bits 7 à 3. `desync saturn-video` expose `rgb_low3` et `ref_low3` pour
repérer les écarts de quantification.

`desync saturn-video` mesure aussi l’effet du décalage de couleur des
plans VDP2 avec `no_bg_offset` et `offset_pixels`. L’option `--cram-frame`
permet de recomposer une scène avec la palette d’une trame antérieure.

`desync saturn-video` recompose le tampon publié sur toute la largeur,
mesure l’écart RGB avec et sans chaque groupe de couches, et peut recaler
les silhouettes sur une référence PPM. Voir [le guide](SYNC.fr.md#comparer-les-couches-saturn-à-une-image-de-référence).

## Saturn — palettes bitmap VDP2

Les bitmaps 4 bits utilisent des banques de 256 entrées sur CPU et Vulkan
(m0boy `892c530`). La mire Color Bars de la 240p Test Suite retrouve ses
sept couleurs à la trame 486. Voir [le diagnostic](SYNC.fr.md).

## Saturn — DMAC minuté et séquence CD de NiGHTS (2026-12-13, nuit)

Le DMAC embarqué des SH-2 est minuté : une unité par `coût(source) + coût(destination)` cycles de bus (6 pour lire la WRAM haute, 3 pour l'y écrire, 5 pour écrire la VDP2), avancée par le tick des périphériques, `TE` à la fin et `IE` pour l'interruption. Le remplissage VRAM de 262 144 mots de NiGHTS (`0604ca00 → 25e00000`) dure ainsi ~6,4 trames et la boucle BIOS `06044ec0` voit bien `CHCR` occupé. Un `Play` rend BUSY pendant le démarrage du pickup puis SEEK (`$0400`) pendant le déplacement. Le seek par défaut suit désormais les specs Sega (Overview Manual §3.6 : accès moyen de 1/3 de course ≤ 500 ms à double vitesse, course linéaire plafonnée, plancher d'une trame), et non plus `cdb.cpp`. L'horloge de Saturnus (`256000 + 2 périodes + abs(delta) * (44100*256)/300000/2`) n'est conservée que comme **patch de compatibilité pour le replay du film**, sélectionné par `saturn_cd_set_reference_seek()` : elle n'a pas de justification matérielle, elle reproduit l'émulateur sur lequel le TAS a été enregistré. Les vraies corrections matérielles remontent dans m0boy, le reste dans la couche de compatibilité TAS de deepeel. Avec ce mode, le second Play `4ddf ff80 0113` est émis (trame 707, référence 708), l'initialisation d'affichage passe de la trame 1195 à **902** (référence 918) et le tick de tâches de 1199 à **895** (référence 912) — l'outil est passé de +277 à −16 trames. Les accès CPU à l'A-bus CS2 (registres et FIFO du bloc CD) paient désormais leurs temps d'attente (8 cycles par accès 16 bits, une lecture CPU comptant deux accès), ce qui rapproche la séquence d'une trame. Reste cet écart d'avance de 16 trames, créé pendant la consommation du flux de 171 secteurs `12c7` (82 trames contre 95) : le drive livre bien 2,48 secteurs/trame dans les deux cas, la boucle chaude `060070xx` coûte 64 cycles/tour chez la référence contre 51 chez deepeel, et la lecture SCSP à 24 cycles a déjà rapproché la séquence de six trames. L'écriture SCSP (19 cycles) fait diverger le boot et n'est pas appliquée. 19/19 tests Saturn, `saturn_240p_info.py` exact. Voir les [mesures sur le TAS 3810M](SYNC.fr.md).

## Saturn — NiGHTS (2026-12-13, nuit)

Le SMPC échantillonne les ports quand la commande INTBACK s'exécute et non à la publication du rapport : le pad décodé par NiGHTS tombe sur les mêmes trames que la référence pour l'appui A. 19 tests Saturn, `saturn_240p_info.py` exact et le balayage `bars` 15/15 à Ymir. La chaîne du journal reste une trame en retard, cause identifiée : le nœud de préparation `060d1b60` (queue de la liste `060fffb0`) est lié à la trame 1296 mais sa fonction n'est remplacée par `0604a4b8` (registration du script d'écran) qu'à la trame 1299 ; il attend ensuite le prochain passage du runner `0600d20a`, qui tourne chaque trame dans la référence mais une trame sur deux dans deepeel (prepare 1301 au lieu de 1300). Le démarrage du menu est daté (référence 923 contre 913) et l'attente DMAC embarqué à `06044ec0` (9 cycles par unité) reste à modéliser ; un prototype de DMAC minuté rapproche les lectures CD mais place le jeu dans une autre phase et retarde le titre, il est retiré. Les boucles HIRQ `06068368` sortent toujours en succès et le compteur `0x51` est déjà à zéro : ni drainage de partition ni attente bloquée. Voir les [mesures sur le TAS 3810M](SYNC.fr.md).

## Saturn — NiGHTS (2026-12-13)

Le rendu CPU VDP1 de m0boy rétablit la nuance Gouraud neutre `0x4210`. Voir les [mesures sur le TAS 3810M](SYNC.fr.md).

Les registres VDP1 passent à `0x05d00000` dans le profil et les traces. La fenêtre `0x05c80000..0x05cfffff` expose deux fois le tampon de dessin. La 240p Test Suite affiche son menu sans redessin forcé.

## Saturn — fenêtre 4:3 et listes VDP1 (14 décembre 2026)

Avec m0boy `a4ba97f`, la fenêtre conserve le format 4:3 lors du passage
en haute résolution. Le rendu logiciel découpe les fonds par ligne et
compose le décor en rotation de NiGHTS. Les moteurs CPU et Vulkan
interrompent les listes de dessin cycliques. Voir le
[diagnostic en jeu](SYNC.fr.md) et ses limites.

## Saturn — cadence vidéo 640/704 (2026-12-14)

La longueur de ligne du VDP2 suit `TVMD.HRESO` : 1708 cycles (427 points) en 320/352, 1820 (455 points) en
640/704, soit 449 204 ou 478 660 cycles par trame de 263 lignes. La valeur fixe précédente (451 308) était 5,7 %
trop courte en 640/704. Validation croisée avec la référence Saturnus sur le TAS NiGHTS 3810M : bascule de mode
aux trames 493-494 et durées de trame identiques. Voir `platform/saturn/MATERIEL.fr.md` et `platform/saturn/SYNC.fr.md`.

## Saturn — bus SH-2 partagé et cache (2026-12-14)

Le runtime modélise désormais le bus SH-2 partagé et le cache SH7604 (4 voies, 4 Kio, lignes de 16 octets) :
lecture work RAM non cachée à 7 cycles, écriture à 4, remplissage par ligne, `MA_until` par CPU, invalidation
croisée sur les écritures CPU/DMA. Sur le TAS NiGHTS 3810M, le tick utile passe de la trame 902 à 908 avec le bus/cache, puis à 907 quand les
registres on-chip SH7604 paient leur coût (boucle FRT de l'esclave : 29 916 itérations/trame contre 29 780 dans
Saturnus). La référence mesure 912. Le port SF accepte désormais l'écriture (elle affirme BUSY, comme Saturnus),
et quatre modèles d'allongement de SF (dispatch à la VBlank suivante, maintien jusqu'à la phase 388 268, latence
fixe de 80 000 cycles, SF à 388 268 avec rapport à la VBlank) ont été essayés : la libération par défaut à la
phase mesurée **388 268** a gagné deux trames (tick 907 -> 909, rafale de copie 906-907 -> 908-909) et aligné
les paires SNDON/SNDOFF 700/703 et 750/800 ; les autres modèles bloquent ou déphasent le rejeu. La sonde d'IRQ
montre que la tâche SMPC `0600629c` est appelée par l'IRQ VBlank (src=0), et le front VBlank a été corrigé à
**424 060** (INTBACK écrit à 432 669 contre 433 752 dans la référence). `DEEPEEL_SAT_BUS_CACHE=0` restaure
l'ancien modèle pour les fixtures ciblées.
Voir `platform/saturn/MATERIEL.fr.md` et `platform/saturn/SYNC.fr.md`.

### Suite complète verte : fixtures SH-2 et bus/cache

`test_sh2_decode` et `test_sh2_divu` attendaient encore le modèle d'accès libres (1 cycle par nop, branche
3/1) alors que le bus/cache SH-2 est actif par défaut : la boucle de 800 nops facturait 8 cycles pièce (FRC
800 au lieu de ~100) et les branches échouaient. Comme `test_saturn_hblank`, ces fixtures ciblées désactivent
désormais `DEEPEEL_SAT_BUS_CACHE` ; la suite complète passe à **248/248** (un test de parité externe reste
ignoré comme avant). Aucun changement runtime, marqueurs de rejeu inchangés (tick 909, copie 908-909).

### Commandes CD : appariement par arguments (2026-12-14)

Nouvel outil `tools/saturn_cdcmd_diff.py` : il reconstruit les commandes CD depuis les quatre écritures
CR1..CR4 (`DEEPEEL_SAT_CDCMD`, `REF_CDLOG`), les apparie par le **quadruplet d'arguments** avec la référence
la plus proche dans ±3 trames, puis compare les instants absolus. Sur la fenêtre de chargement, 15 299 des
15 351 commandes s'apparient avec une médiane de **75 cycles** (op `0x00` : 88, `0x51` : 80) : la conclusion
antérieure « cycle de commandes CD ~2 trames en avance à la trame 880 » venait d'un appariement par index
mélangeant des sélecteurs différents, elle est **infirmée**.

Les populations, en revanche, diffèrent : la référence émet **3 768 Get Status (`0x00`) et 1 912 lectures
`0x51` de plus** (15 351 contre 21 050 au total), à tampon identique (200 blocs) et mêmes sélecteurs. À ~700
cycles par commande cela vaut ≈ **2,8 trames**, l'ordre de l'écart restant : c'est une divergence
comportementale de la boucle de chargement, pas une latence. Piste suivante : instrumenter les
partitions/longueurs lues et la condition de boucle. Le surcoût du décodeur (`06007200`, 92 cycles/itération
ici contre 88) est un vrai bug de fidélité mais rend deepeel plus lent : à corriger après, sinon l'avance
augmente. Détail et classement dans `platform/saturn/SYNC.fr.md`.

### Livraison CD : le drive est fidèle, le jeu prend 10-18 trames (2026-12-14)

Mesure refaite dans le même run de chaque émulateur (trames 0-950), la comparaison précédente venant de
journaux de runs différents : 818 secteurs livrés ici contre 785, 767 FAD communs, 39 FAD livrés ici seulement
(`0x4ddf-0x4e05`). Les 15 `Seek` portent les mêmes FAD et le secteur visé arrive 3-4 trames après le seek des
deux côtés (ex. `12bb` : 676→680 ici, 693→696 dans la référence), donc le drive et le routage sont fidèles.
Ce qui diverge est l'**instant d'émission des commandes par le jeu** : écart nul jusqu'à la trame 526, puis
−10 à −18 trames sur les seeks de 609 à 862 (`4ddf` : 688 contre 706). Les 39 secteurs en trop sont une
conséquence (Play arrivé 18 trames tôt, interrompu par le seek suivant). Conclusion : pas de correctif
« lecture CD » à mettre dans le modèle matériel ; le temps est gagné dans le travail CPU du chargeur entre
les commandes. Un réglage non matériel irait dans la couche de compatibilité TAS, jamais dans le défaut.

### SH-2 : tableau de timing instruction par instruction (2026-12-14)

`docs/platform/saturn/cpu/SH2.md` compile pour les 125 opérations du SH7604 la forme
désassemblée, l'encodage exact (`valeur / masque`, dérivé du tableau de
décodage de Saturnus), et les cycles CPU de notre core face à **trois
oracles** : Saturnus (1 état + bus), Ymir (coût par opération + `AccessCycles`)
et Yabause (`sh->cycles += N` par opcode). L'ensemble valide est vérifié :
53 752 opcodes sur 65 536, 11 784 invalides, identiques au décodeur de
référence.

Le core facture maintenant `MUL.L` 3 états (Ymir ; Yabause 2), `DMULS.L`/
`DMULU.L` 2, `TAS.B` 4 (+ bus), et les branches conditionnelles différées
3/2 états (slot inclus) au lieu de 2/1. Sur la sonde de tick 3810M, l'horloge
passe de 415 147 267 à 415 161 143 cycles à trame égale.

Règle ajoutée à `AGENTS.md` et au document : **un patch ancien est
possiblement faux** — un correctif de fidélité réel peut n'être qu'un
bidouillage partiel du même problème ou un effet de bord, à réexaminer avec
les oracles. Constat immédiat : le tick documenté à 909 ne se reproduit plus
(897, `clock=415161143` contre `420666399`) : un patch intermédiaire a déplacé
la chronologie sans revalidation, il est désormais traité comme suspect.

### SH-2 : profils de compatibilité valués (2026-12-14)

Les timings SH-2 réels restent dans m0boy (`SAT_COMPAT_PROFILE=0`, défaut :
coûts du tableau `docs/platform/saturn/cpu/SH2.md`, bus partagé et cache). La compatibilité de
relecture n'est plus un drapeau Saturnus : `-DDP_SAT_COMPAT=none|saturnus|ymir|yabause`
sélectionne au **compilation** le profil qui remplace les coûts par opération —
`1` Saturnus (1 état + bus, plus le patch VRAM 28/40 et 6/2), `2` Ymir
(`MUL.L` 3, `DMULS/DMULU` 2, `TAS.B` 4 + accès, branches 3/2), `3` Yabause
(`MUL.L` 2, `TAS.B` 4, `TRAPA` 8, `RTE` 4, branches 4/2).
`DP_SATURNUS_TAS_COMPAT=ON` reste un alias de `saturnus`. Le profil est transmis
par `SAT_COMPAT_PROFILE` à la cible runtime ; aucun choix à l'exécution.
Marqueur par défaut inchangé (tick 897, `clock=415161143`).

### SH-2 : timing de toutes les instructions vérifié (2026-12-14)

Le timing par instruction est clos pour le SH-2 : `TRAPA` passe à **5 états +
3 accès** (Ymir), `RTE` est aligné sur Ymir (2 + slot + 2 accès) et la
convention `MAC.W/L` (1 état + 2 accès) est fixée. `saturn_sh2_extra_cycles()`
et `saturn_sh2_branch_states()` exposent la décision, et
`tests/test_sh2_timing.c` la vérifie pour les **quatre profils**
(`SAT_COMPAT_PROFILE=0` matériel, `1` Saturnus, `2` Ymir, `3` Yabause) ; les
quatre builds compilent et passent. Le patch de compatibilité Saturnus a été
régénéré sur le `sh2.c` courant (il s'appliquait au mauvais endroit après les
modifications). Marqueur par défaut inchangé (tick 897, `clock=415161143`).

Nouveau document `docs/platform/saturn/cpu/SATURN-CHIPS.md` : inventaire et timing du 68000 son,
du SCSP, du SCU DSP (**non modélisé**), du VDP1 (16 250 cycles fixes), du VDP2
(1 708/1 820 cycles/ligne, VBlank 424 060/14 560), du SMPC, du bloc CD et du
DMA, avec les oracles disponibles et l'ordre de travail.

### Documentation Saturn réorganisée sous `docs/platform/saturn/` (2026-12-14)

La doc Saturn quitte la racine de `docs/` : `docs/platform/saturn/README.fr.md`
est le point d'entrée (état actuel de tout, commandes, profils de compatibilité,
règles générales, index), `MATERIEL.fr.md` la référence matérielle,
`SYNC.fr.md` le journal des recherches de synchronisation (NiGHTS 3810M puis
Clockwork Knight/Bomberman), `PERF-CONTEXTE.fr.md` le journal de performance, et
`cpu/SH2.md` + `cpu/SATURN-CHIPS.md` le timing des processeurs et des puces.
Les anciens `docs/SATURN*.md` et `docs/cpu/*.md` sont supprimés ; les liens
internes et `AGENTS.md` pointent vers les nouveaux chemins.

### SCU DSP : interpréteur complet (2026-12-14)

Le DSP 32 bits du SCU n'est plus un trou : `saturn_scudsp.c` exécute les
programmes au rythme d'**une instruction tous les deux cycles maître** (14,3
MHz), avec les 256 mots de RAM programme, les quatre banques de 64 mots, AC et
P sur 48 bits, les bus X/Y/D1, les instructions `MVI`/`JMP`/`LPS`/`BTM`/
`END`/`ENDI`, le **slot de retard** de tout branchement et les transferts DMA
vers les bus A/B/travail (pas, `hold`, `format`, synchronisation timer 0 comme
Saturnus). Les ports `$180080` (contrôle et statut, effacement de V/END et de
l'interruption DSP), `$180084`, `$180088` et `$18008C` sont branchés sur le bus
SH-2. `ENDI` lève la source SCU 5.

`tests/test_saturn_scu_dsp` vérifie l'ALU par le bus D1, `MVI`, le branchement
conditionnel à slot de retard, le port de données et une rafale DMA vers la
work RAM. La suite Saturn + SH-2 passe **30/30**.

Sur le rejeu NiGHTS 3810M, le jeu démarre un programme DSP à la trame 206 qui se
termine par `END` au PC 33 ; le marqueur reste **tick 897, `clock=415161143`**
(observation de l'outil). Reste à comparer les résultats du programme avec
Saturnus sur une scène qui l'exploite, et à traiter séparément le DSP interne du
SCSP (réverbération).

### 68000 son : timing par opcode documenté (2026-12-14)

Le timing du 68000 son est désormais documenté et épinglé. Le cœur Mega Drive
facture la table du **manuel MC68000** (section 8) : coût de base et calcul
d'adresse effective, puis ce qui dépend des données (branche, `DBcc`, `Scc`,
décalages, `MOVEM`, `MULU/MULS`, `DIVU/DIVS`). `tests/test_saturn_m68k_timing`
vérifie les valeurs de référence (`NOP` 4, `MOVEQ` 4, `BRA` 10, `BSR` 18,
`RTS` 16, `JSR (An)` 16, `JSR abs.l` 20, `TRAP` 34, `MULU` 38 + données…).

La comparaison avec les oracles est consignée : Saturnus ne facture aucun coût
de base (0 par instruction, 2/4 cycles par accès) et son `m68k.cpp` porte le
TODO « Fix instruction timings (currently execute too fast) » ; le C68K de
Yabause ne cadence pas le 68000 son. Le défaut reste donc la table matérielle ;
aucun profil de compatibilité 68k n'est ajouté sans besoin mesuré.

### VDP1 : l'estimation d'un instantané ne suffit pas (2026-12-14)

Un compteur de durée par commande (16 cycles par fetch + 12 par ligne + pixels,
comme `vdp1_sprite.cpp`) a été instrumenté puis retiré : au moment du `PTMR`,
le rendu instantané ne voit qu'un `END` (coût 16) alors que la référence met
~16 250 cycles. La liste est donc écrite après le départ du tracé, et une durée
par commande exige un parcours de la liste au fil des cycles (fetch paresseux),
pas une estimation sur un instantané. La constante 16 250 reste en place.

### VDP1 : parcours de liste au fil des cycles (2026-12-14)

Le VDP1 ne dessine plus la liste d'un bloc avec un Draw End différé de
16 250 cycles. Il **parcourt la liste au fil des cycles**, comme Saturnus :
16 cycles par fetch de commande, puis le coût du rastériseur (12 par ligne,
1 par pixel pas-à-pas, +5 si le mode lit le mot de destination, +4 gouraud,
+16 CLUT). Le crédit est plafonné à 263 cycles par avancée, `END` lève le Draw
End (EDSR.CEF + SCU source 20), une commande invalide arrête la liste sans
interruption et `ENDR` l'abandonne. Sur le rejeu NiGHTS, les coûts par commande
reproduisent exactement l'oracle (15 580 et 3 648 pour les deux sprites).

L'échange de buffers et le démarrage automatique suivent le premier front
horizontal après le VBlank OUT (Saturnus `vbcdpending`), soit `9 × ligne`
(16 380) au lieu du saut de trame. L'IRQ `src=20` sort donc à la phase
16 381-16 384, contre 16 225-16 297 pour la référence ; l'ancienne constante de
16 250 cycles était un effet de bord qui compensait ce départ trop tôt. Les
mesures l'avaient déjà signalé : au `PTMR` la liste du rejeu ne contient qu'un
`END`, alors que la référence « met 16 250 cycles » — en réalité le Draw End est
levé tout de suite et l'interruption n'est acceptée qu'après le gestionnaire de
bordure. Le marqueur NiGHTS ne bouge pas (tick 897, `clock=415161143`).

### GB/GBC : `deepeel desync gb-boot` (2026-12-14)

Le comparateur de boot du chantier HLE GBC
([`docs/platform/gbc/HLE.fr.md`](../gbc/HLE.fr.md)). Il exécute un
vrai boot ROM jusqu'à la passation dans la machine m0boy, puis un second
boot sur une machine neuve — le HLE quand un build le lie, sinon une seconde
image — et compare l'état domaine par domaine (`regs`, `clock`, `io`, `ie`,
`vram0/1`, `oam`, `hram`, `wram`, état sérialisé complet) : premier domaine
et premier octet divergents. Options `--dmg-mode`, `--gba-cgb`,
`--buttons`, `--log` (trace du relevé), `--max-frames` (un boot verrouillé
est comparé à la trame de budget).

Observations de l'outil : DMG Rev 1 et CGB Rev 1 contre eux-mêmes sont
identiques, y compris l'état sérialisé ; la passation reproduit le relevé
(DMG trame 335, CGB trame 186). Le patch Gambatte 2.3 (`--gba-cgb`) passe
bien à `BC=$0100` mais **ne raccourcit pas le boot** dans notre machine
(186 trames) : l'interprétation « saute l'animation » est à revoir.

26 décembre 2026 — fenêtre de campagne : une tuile par emplacement de worker, gardée avec sa dernière image (plus de clignotement ni de tuiles qui se resserrent).

26 décembre 2026 — campagne : les runs au hasard partent d'un point commun (`start.state`, premier écran non uni de
l'attract) et martèlent Start/A pendant 600 trames ; plus de snapshot d'un écran uni ; seuls les gains d'un run
produisent des snapshots (`--snap-live`, `--snap-first`, `--tap-frames`). La fenêtre affiche un journal du superviseur.

## Saturn — VDP1 High Speed Shrink (16 décembre 2026, 0.596.2)

- PMOD bit 12 : une rangée plus courte que sa texture ne lit que les colonnes paires ou impaires (FBCR EOS), sans arrêt sur end code (m0boy, CPU et shader Vulkan). `test_saturn_vulkan` compare les deux parités.

## Saturn — herbe de NiGHTS : le cache SH-2 suit les écritures hors work RAM (16 décembre 2026, 0.596.1)

- NiGHTS décompresse ses textures directement en VRAM VDP1 et relit sa propre sortie par la fenêtre cachée `05cxxxxx`. m0boy ne mettait la ligne de cache à jour que pour la work RAM : les copies arrière relisaient d'anciens octets (tirets crème sur l'herbe).
- Correctif dans m0boy (`runtime/sh2.c`), test `saturn_cache`. À la trame 2000, la VRAM `0x60000–0x7cf00` passe de 1894 octets différents de Saturnus à 0.

## Saturn — comparaison des passages à une instruction (20 décembre 2026)

`deepeel desync cyclediff A.ct B.ct --probe 0602ec24:0602ec28 r7` compare le registre avant chaque passage aux deux PC hexadécimaux. Le premier écart donne le numéro du passage, les trames et les valeurs. Aligner le début des captures sur la même séquence de travail. La sonde apparie les passages par rang, sans imposer une correspondance des numéros de trame. Elle signale aussi les passages en trop et renvoie 2 si les deux PC sont absents.

## Saturn — un contexte par SH-2, états sauvés étiquetés (20 décembre 2026)

- deepeel se construit contre les deux dispositions du runtime m0boy : l'ancienne (un contexte échangé entre les deux SH-2) et la nouvelle « un contexte par SH-2 » (`SATURN_HAS_SH2_CORES`, m0boy `18c715e`). La même suite Saturn/SH-2 passe dans les deux cas (17 sur 29). La capture brute de l'état machine (domaine DSY `satstate`) est écrite dans la disposition d'échange du runtime, celle que tous les lecteurs connaissent.
- Un état sauvé (instantanés, spool et forks du noyau) commence par une étiquette nommant sa disposition, et le cache de démarrage porte son numéro. Un état écrit dans l'autre disposition est refusé avec un message au lieu d'être lu comme un autre rangement des mêmes octets : les états sauvés avant cette version sont à régénérer.

## Saturn — couverture matérielle (20 décembre 2026)

Les copies DMA restent observées en visionnage léger. La SCU distingue palette et RAM son. Les descripteurs indirects et lectures DMA du DSP contribuent avec le runtime m0boy correspondant.

## Saturn — observation NiGHTS (20 décembre 2026)

Le rejeu de couverture respecte le décalage automatique après le BIOS comme la capture DSY. La carte accepte le premier relevé incrémental même si la taille du disque était inconnue au lancement.

Profil de sites SH-2 par PC en rejeu DSY et campagne facultative limitée au film et à l’attract, suivis de l’analyse statique. Voir [le suivi](AVANCEMENT.fr.md).

## Saturn — Clockwork Knight, défilement des décors pendant les boss (21 décembre 2026)

Le rendu logiciel et Vulkan de m0boy conserve désormais les huit bits
fractionnaires de SCX et SCY des plans NBG0 et NBG1 jusqu’après le calcul
du zoom, même sans table de défilement par ligne. Saturnus fait cette
addition dans `CurXScrollIF` et `CurYScrollIF` (`vdp2_render.cpp`).
Le test `saturn_vulkan` vérifie le passage au pixel suivant sur chaque axe
avec une origine et un incrément d’un demi-pixel.

Clockwork Knight USA (3S), TASVideos 4236M, reprises courtes des états du
watch. Après découpe des huit lignes de marge en haut et en bas de l’image
Saturnus, le rendu Vulkan corrigé reproduit exactement les images de référence
8 382, 18 089, 27 201, 28 019, 28 163 et 39 143 aux mêmes positions de rejeu.
À 27 201, il faut reproduire le relâchement de A pendant la reprise.
Pour 7 863, 17 841 et 30 151, l’image identique est respectivement deux,
une et une trames plus loin que celle retenue par le watch initial.
Le décalage temporel reste distinct du défaut de rendu. À 44 401, le
correctif ne change pas l’image. Ces observations ne valident pas la
synchronisation du film entier.

## Saturn — HLE : calibration du boot complet sur DSY réelles longues (21 décembre 2026, 0.608.0, complément)

- Captures DSY4 longues du BIOS réel US 1.00a sur NiGHTS :
  - sans RTC, 1500 trames : noir 1–92 (`TVMD=0000`, 68–80/83+ allumé),
    apparition 93–122, puis boucle d'animation de période 96 trames
    (2 trames/image, 59 images uniques) jusqu'à 1500 sans passage IP ;
  - avec `DEEPEEL_SAT_RTC=1994-01-01T00:00:00,0`, 800 trames : TVMD éteint
    1–104, allumé dès 105, image croissante 109→348, plein 348–558,
    extinction 559–560, séquence 561–688, extinction 689–691, `TVMD=8101`
    à 692 puis `0101` à 709.
- Profil HLE recalé : 104 trames sombres (`TVMD=0000`), 456 trames d'intro
  générée, 128 trames d'écran de sécurité, passation trame 688 (proche de
  l'extinction réelle 689 et du mode 8101 à 692) ; les visuels demeurent
  synthétiques, sans parité pixel DSY. Tests `saturn_hle_services` mis à jour
  sur ces bornes.
- Format public de carte d'aire sonore implémenté : unités 8 octets
  (ID/type/numéro, adresse 20 bits, marque L bit7, taille 20 bits), fins
  `0xFF`, sélection P1 de `$08` via `$B153`, copie CRNT `$500` et résolution
  des banques de séquence `type1/P2` dans `$A000..$AFFF` ; test de
  multi-cartes/absente/banque mappée. Le flux de séquence interne et le DSP/mixer
  matériel complets restent non décodés (limites documentées dans HLE.md).
- Décodage du flux de séquence public ST-066 : banque (compte + offsets
  32 bits), en-tête de chanson, piste régulière avec Note On (bits
  d'omission, gate/step étendus), Rest, Loop Start, End, pression/programme/
  pitch bend/contrôles et extensions ; notes/vélocités pilotent la synthèse
  (test banque synthétique `$18000`, notes 72→84). Reserve/Reference et le
  format SCSPBIN des banques de tonalité restent limités/documentés.
- Format public SCSPBIN des banques de tonalité décodé (tableau d'offsets,
  mixers 18 octets, voix et couches de 32 octets : base note, fine tune signé,
  registres SCSP) et branché sur la synthèse : mixer send/pan et base
  note/fine tune modifient le slot SCSP ; test banque SCSPBIN `$10000`
  (base 65/-4, mixer 0x8f) validant pitch et registre send/pan.
- Complément même version : ST-066 Reserve `82` et Reference `83` décodés
  (statut répété sans octet de tête, groupe rejoué avec compteur d'événements)
  et testés (banque `$18000` : pitch bend + Reserve, notes 72/84/60 puis
  Reference de la note 60, pitch `0x0340`→`0x0120`→`0x0160`→`0x0160`).
  Structure SCSPBIN publique complète décodée : table d'offsets, mixers de
  18 octets EFSDL/EFPAN sélectionnés par `87`, VL 10 octets, PEG 10 octets,
  PLFO 4 octets, voix (bend/porta/couches/biais signé), couches 32 octets
  (23 registres SCSP, GN, numéros VL/PEG/PLFO) et données d'onde ; le
  niveau/pan direct `$16`, la conversion VL de vélocité et la route mixer `$17`
  pilotent le slot synthétique (test banque `$10000` à deux mixers : pitch
  `0x0364`→`0x0144`, send/pan `0x6f`, route `0x6e`→`0x51`).
- Campagnes DSY étendues (HLE `us-1.00a`, 30 trames, rc 0) sur les jeux
  réels disponibles : `jackycar.iso`, `bestentry/trck2.iso`, `240pSuite.iso`,
  `sonicbosstechdemo/game.iso`, `sweeper/game.iso`, `telocation/game.iso`,
  `utenyaa/build.iso` (captures 123–366 Ko) ; et les 7 profils sur
  `jackycar.iso` (30 trames, rc 0, 123 380–123 383 octets). Aucun film TAS
  Saturn local : parité TAS restant à fournir.
- Revalidation après ce lot : `jackycar.iso` et `bestentry/trck2.iso`
  (30 trames, rc 0) identiques octet pour octet aux captures précédentes
  (123 383 et 366 218 octets) ; `240pSuite.iso` 30 trames rc 0 (312 357 o).
- Complément même version : taux EG à index 6 bits (`base KRS/octave/FNS +
  2×R`, borne 0..63, KRS=15 off) et pas fractionnaire Q12 (index62 =
  128/1024 d'atténuation/échantillon, ÷2 tous les 4 index) ; interpolation
  linéaire PCM 8/16 bits et phase FM fractionnaire. Tests ajoutés :
  AR=1/KRS=15 → 1022+4080/4096 après un échantillon ; FNS=512 pas 1,5 →
  rampe `$0000,$1000,$2000` donne `$1800`. La comparaison des captures DSY
  réelles du boot reste défavorable (pixels générés différents, sans
  assets BIOS en clean-room).
- Complément même version : LFO matériel SCSP par slot dans
  `saturn_scsp_sound.c` (LFORE/LFOF/PLFOWS/PLFOS/ALFOWS/ALFOS, fréquences
  publiques ST-077 4.21, formes 4.22/4.23 et sensibilités 4.24 : ALFO
  jusqu'à 24 dB d'atténuation EG, PLFO ±7..494 cents sur le pas de phase).
  Tests `saturn_scsp_sound` : ALFO carré+ALFOS7 → sortie `$0410`, LFORE
  remet la phase à 0 → `$4000`, PLFO carré+PLFOS7 → pas de phase 1359 puis
  685.
- Source sonore SCSP (`saturn_scsp_sound.c`) : EG ADSR 10 bits à 4 états
  (attaque AR/EGHOLD, décroissance 1 vers DL avec D1R, décroissance 2 D2R=0
  maintien, release RR sur KEY_OFF, KRS), TL selon la table publique ST-077
  4.18 (bit4=1/2), SDIR, KEY_ON/OFF via KYONEX/KYONB ; sources PCM 8/16 bits
  (SBCTL, LPCTL boucles off/normal/reverse/alternate), bruit LFSR 16 bits,
  zéro interne/silence ; FM par SOUS deux générations, MDXSL/MDYSL
  (dernière `1C..3B`, précédente sinon), moyenne (XD+YD)/2 et MDL
  (0..4 nul, 5 = décalage 32 mots). Tests `saturn_scsp_sound` : ADSR/TL/
  EGHOLD, FM `MDL=4` → `$0200` contre `MDL=5` X/Y mixte → `$0A00`, bruit et
  zéro. Pilote HLE : AR=31/RR=31/KRS=15/SDIR=0/TL=0 (EG actif). Suite
  Saturn **28/28** ; revalidation DSY `jackycar.iso`/`trck2.iso` : domaines
  identiques (desync identical over 30 frame(s)), hash d'état changé.
- Complément même version : DSP SCSP 128 pas émulé (`saturn_scsp_dsp.c`) —
  MPRO/COEF/MADRS, ring buffer RBP/RBL avec wrap/DEC, lecture pipelinisée,
  conversion linéaire/float 16 bits, TEMP/MEMS/MIXS/EFREG/EXTS, accumulateur
  26 bits, décalages ; mixer matériel complet (DISDL/DIPAN direct par slot
  `$16`, ISEL/IMXL vers MIXS, EFREG0..15 via slots 0..15 `$17`, EXTS0/1 via
  slots 16/17, MVOL). Tests `saturn_scsp_dsp` (passage slot8→DSP→EFREG8,
  EFSDL/EFPAN/IMXL, ring wrap `$2005`/RBP=1→`$200A`, MWT `$1232`, pack/unpack
  `$200000`↔`$0800`). L'onde SCSPBIN (SA/LSA/LEA) et les tables PEG/PLFO
  non nulles modulent désormais la synthèse HLE (approximation PEG/PLFO
  testée par changement/restauration ; onde banque `$10000` à `$10100`).
  Suite Saturn **27/27**. Revalidation DSY `jackycar.iso`/`trck2.iso` :
  domaines identiques (desync identical over 30 frame(s)), hash d'état changé.

## Saturn — HLE : synthèse sonore étendue et campagnes DSY (21 décembre 2026, 0.608.0)

- Synthèse sonore interne étendue : 8 tables d'ondes générées, boîtes aux
  lettres banque/song/priorité (`01`), pan (`0E`), effet (`83`), mélangeur
  (`87`), trim (`88`) et volume (`05`) ; pitch/table par voix, panoramique
  stéréo et inversion mélangeur, tests callback couvrant ces contrôles.
- Complément même version : table de banques de séquences générée (`$C000`,
  16 banques × 16 chansons × 4 pas) avec avancement de note toutes les
  400 k cycles, et effet de délai simple (bit 3 de `83`, tampon 1024
  échantillons) appliqué au mixage SCSP ; tests de progression de banque et
  de queue d'écho après arrêt ajoutés.
- Validation 0.607.0 confirmée : `deepeel saturn explore --bios-hle us-1.00a
  --hle-boot full` (30 M pas, fixture) OK et capture DSY NiGHTS réelle
  `/tmp/nights_hle.dsy` (60 trames, 579 014 octets) produite.

## Saturn — HLE : confrontation boot généré / DSY réel et campagnes bornées (21 décembre 2026, 0.608.0, complément)

- Captures DSY4 du BIOS réel US 1.00a contre le HLE `--hle-boot full` :
  sur la fixture 73 trames, le réel garde `TVMD=0000` et une image noire aux
  trames 1–69 puis `TVMD=8000` à la trame 70 (image noire jusqu'à 73), alors
  que le HLE affiche son écran généré (`TVMD=8000`, 71 680 pixels non noirs)
  dès la trame 1 et passe à l'écran de sécurité à la trame 60 ; sur NiGHTS
  60 trames, le réel reste noir/`TVMD=0000`, le HLE est coloré et défile.
  Écart visuel et de chronologie consigné dans `docs/platform/saturn/HLE.md`.
- Campagnes DSY : NiGHTS 60 trames direct (`580 277` octets) et full intro
  (`511 009` octets) rc 0 ; les 7 profils en `--hle-boot full` 3 trames sur
  la fixture rc 0 (`24 800–24 804` octets chacun). L'IP synthétique de la
  fixture s'arrête à la trame 4 en mode direct, donc les campagnes DSY
  complètes sur jeux réels restent à faire.

## Saturn — HLE : synthèse sonore interne (20 décembre 2026 / 21 décembre 2026, 0.607.0)

- Le pilote 68000 généré acquitte la commande de volume de séquence `05` vers
  une boîte aux lettres `$B120+voix` ; le boot génère la table d'onde `$B000`,
  les volumes initiaux et le niveau maître. `saturn_hle_sound_mix` mappe les
  statuts de séquence actifs vers les slots PCM SCSP 0..7 (pitch par voix,
  boucle 16 bits), applique volume de voix et maître, coupe/réactive sur
  pause/continue/stop. Tests de sortie audio réelle au callback ajoutés.
- Reconstruction `deepeel 0.607.0` et validation CLI/DSY associées.

## Saturn — HLE : boot complet généré (20 décembre 2026, 0.606.0)

- Mode `--hle-boot full` (API `saturn_hle_boot_mode`) : phases déclaratives
  par profil (60 trames d'intro animée + 120 trames d'écran de sécurité avec
  barre de progression) sur un bitmap VDP2 RGB555 généré par le HLE, police
  5×7 propre, aucun octet BIOS. À la trame 180, restauration des registres
  VDP2 et de l'état CPU de passation, effacement de la VRAM générée et départ
  du jeu. Le boot rapide direct reste le défaut.
- `saturn_hle_boot_phase`/`saturn_hle_boot_frame` exposent la phase ; tests
  synthétiques ajoutés (`saturn_hle_services`). Détail et limites dans
  `docs/platform/saturn/HLE.md`.

## Saturn — suite Saturn complète 26/26 (20 décembre 2026, 0.605.0)

- `saturn_devices.c` : écriture IST SCU corrigée (`irq_pending = (irq_pending
  & ~scu_sources) | pending`) ; la précédence de `&=` empêchait de propager
  les bits pendants restaurés (`saturn_scu_dma`).
- Tests Saturn réalignés sur le modèle courant : B-bus SH-2 2×24 cycles
  (`saturn_sound_byte_0/1`, `saturn_hblank`), esclave 2/2 (`saturn_slave`),
  cache/écritures postées (`saturn_bus`, `saturn_native`), scènes VDP1
  synthétiques sans motifs de puissance ni effacement implicite au
  StartDrawing (`saturn_vdp`, `saturn_vulkan`).
- Résultat : `ctest -R '^saturn'` passe **26/26**.

## Saturn — HLE : pilote sonore exécuté par le 68000 généré (20 décembre 2026, 0.604.0)

- Le pilote sonore HLE n'est plus un service C parallèle : le boot génère un
  programme 68000 de 484 octets à `$1000` (balayage des 8 blocs `$700`,
  poignée de main code/drapeau temporel `$4A0`, commandes
  `01/02/03/04/06/08/10/80/81/82/89`, statuts voix `$780`, carte
  `$A000`→`$500`, slots SCSP 16/17, volume `$100401`, contrôle `$418`).
  `saturn_hle_sound_tick` est retiré ; le 68000 sous SNDON exécute les
  commandes et les tests le vérifient par leurs effets.
- Profil `/home/m/dev/m0boy`, aucun octet de driver BIOS recopié ; tests HLE
  ciblés verts.

## Saturn — HLE : contrat sonore documenté et helpers alignés (20 décembre 2026, 0.603.0)

- Le HLE sonore suit la spécification publique du pilote Saturn : table
  système `$400/$440`, interface système `$480` (drapeau temporel `$4A0`),
  huit blocs de commande `$700–$77F`, statuts `$780–$7FF` ; commandes
  séquence/CD-DA/volume/carte d'aire/contrôle matériel, poignée de main par
  code ou drapeau. Le 68000 généré reste une boucle `BRA.S` à `$1000` (pile
  `$A000`), active au hand-off comme sur le BIOS réel.
- Relevé oracle du BIOS US 1.00a (fixture, hors dépôt) : table système sonore
  `$440..$454`, pointeur `$412=$480`, carte `$500=$A000`, vecteurs 68000
  `$A000/$1000`. Appels directs : `$30DC/$1904` (`r0=0,r1=$1A4,r2=0,
  r3=$FFFFFF0F`), `$3126` (`r0=0,r2=$200,r3=$40D6`), `$18FE`/`$2650`
  (`r2=$20,r3=$40D6`), `$31F4` en attente après 4 M pas. Handlers corrigés,
  `$1904` n'invente plus de commande `$08`.
- Tests HLE ciblés verts (4/4) ; suite Saturn 17/26 avec les 9 échecs connus
  hors HLE ; `deepeel saturn explore --bios-hle us-1.00a` OK sur fixture et
  NiGHTS borné. Limites et journal dans `docs/platform/saturn/HLE.md`.

## Saturn — HLE : services système et helpers publiés (20 décembre 2026, 0.602.0)

- `SYS_GETSINT`/`SYS_SETSINT` (dont sélection de la table esclave par `Num+$100`),
  `SYS_GETUINT`/`SYS_SETUINT`, `SYS_SETSCUIM`/`SYS_CHGSCUIM`/`SYS_GETSCUIM`
  suivent les spécifications Sega (VBR, table SCU `$06000900`, ombre/IMS/IST/AIACK).
- Les helpers publiés (langue/zone, horloge/RTC, état CD/disque/tampon,
  vidéo, commande son/répertoire/état, remise de priorité, init SCU, VBlank,
  NMI) et la table publique ont des effets concrets ; les alias japonais sont
  enregistrés. Détail et limites dans `docs/platform/saturn/HLE.md`.
- Relevé oracle du BIOS US 1.00a hors dépôt sur la fixture Saturn : les
  pointeurs de la zone de travail correspondent à la table générée et les
  champs scalaires `$240/$248/$254/$260/$290/$338/$33C/$3C0` ont été alignés.
  `deepeel` a été relinké via `build-nolto` et un démarrage/exploration NiGHTS
  HLE borné ne produit aucune erreur de service. Des appels directs des
  routines réelles (harnais hors dépôt) ont corrigé `$1A18` en `SYS_EXECDMP`
  sans retour, `$1874/$18A8/$1912` en erreur `$FFFFFFFF`, `$18FE/$2650` en
  erreur `$FFFFFFFE` et `$1A3C` en retour `$FFFFFFFF` sans toucher `r1-r3`.
- Contrat sonore HLE : vecteurs 68000 générés (pile `$07FFF0`, PC `$0800`),
  boucle `bra.s .`, commande `$700` servie même sous SNDON ; tests ajoutés pour
  le rechargement de répertoire avec le 68000 actif.

## Saturn — HLE par services sans BIOS (20 décembre 2026, 0.601.0)

- `saturn_bios_hle.c` et `k_work_area[]` sont retirés du runtime m0boy : la
  zone de travail, les vecteurs et les stubs SH-2 sont générés par descripteurs
  de profils (`saturn_hle_*.c`). Aucun octet de BIOS n'est embarqué.
- Dispatch avant fetch des services publiés (ROM et alias de travail) en
  interprété et natif ; `SYS_*`, PER/BUP, chargement du jeu et `SYS_CHKMPEG`
  ne tombent plus en `BAD_FETCH`. Profils enregistrés `jp/us/eu 1.00/1.01`
  avec sélection par zone et `--bios-hle auto`.
- Le boot lit l'IP et le premier fichier racine du disque brut ; les tests
  `saturn_hle`, `saturn_hle_services`, `saturn_bup` et `saturn_cd` passent.
  Détail, faits et limites dans `docs/platform/saturn/HLE.md`.

## Saturn — éclaireurs natifs (23 décembre 2026)

`--scouts DOSSIER` fait partir l'exploration des états enregistrés par le jeu recompilé. NiGHTS en 60 s : 90 319 octets
exécutés contre 29 978. Dans une exécution bornée, une file de gros états pleine reporte les fourches et les compte au
lieu d'écrire sur disque. Détail et réserves : `docs/platform/saturn/COUVERTURE.fr.md`.

## Saturn — fichiers du disque dans la couverture, son des bruitages (23 décembre 2026)

`deepeel saturn explore` lit le système de fichiers du CD : formats reconnus et marqués, flux (vidéo, son) hors de
l'espace ROM, bilan par type et liste complète avec `--disc-files FICHIER`. Les racines statiques SH-2 ne sont
cherchées que dans l'image chargée. Côté m0boy : durées d'enveloppe SCSP de Sega et horloge 28,6 MHz en BIOS HLE.
Détail : `docs/platform/saturn/COUVERTURE.fr.md` et `MATERIEL.fr.md`.

## Saturn — couverture : copies d'état incrémentales, sessions et coupe exacte (23 décembre 2026)

L'exploration Saturn sans option passe de 862 à 29 850 octets naturels en 60 s sur NiGHTS (8 jobs), et de 16 à
212 registres touchés. Session d'attente active par défaut, budget de 200 millions de pas, état exact étendu au
SH-2 esclave, au 68000, aux DMA et au DSP du SCU, clés de coupe propres à chaque session. Les instantanés ne
copient que les pages écrites et la file garde des différences de pages (états d'au moins 1 Mio, toutes
plateformes). Détail : `docs/platform/saturn/COUVERTURE.fr.md`.

## Saturn : éclaireur natif dans la campagne (24 décembre 2026)

La campagne Saturn construit, avec le seul compilateur, une version du jeu sans fenêtre, son, Vulkan ni HD, et la lance
dans une case comme les éclaireurs GB et NES. La première est construite dès que le statique a trouvé du code ; si elle
ne trouve plus rien, la suivante attend que la couverture plafonne. Chaque bloc exécuté pour la première fois remonte par
le tube avec la mémoire qui l'entoure : deepeel retrouve son origine dans les fichiers du disque et marque la plage
(`# rom X+N`). Les états envoyés servent de points de départ à l'explorateur (`--from-state` les lit aussi).
`DEEPEEL_SAT_NATIVE` et `tools/saturn_native.py` sont retirés. Essai de 20 s par disque, depuis le démarrage, sur six
disques libres ou du commerce : 4 à 10 états, 17 à 78 Ko de blocs exécutés dont plus de 99 % retrouvés sur le disque.
Ce sont des observations de l'outil ; le gain sur la couverture d'une campagne entière n'a pas été mesuré.

## Saturn : fichiers du CD typés par leur usage (0.612.2, 24 décembre 2026)

`--disc-uses FICHIER` lit ce qu'un film a montré des fichiers du CD en mémoire (relevé `SATURN_FILE_USES` du lecteur
m0boy) et type ceux dont le format n'est pas connu. NiGHTS : 35 des 89 PRS inconnus sont des images, 26 des données de
travail, 28 n'ont pas été vus. Détail : `docs/platform/saturn/COUVERTURE.fr.md`.

## Saturn : chargement des états par différences (24 décembre 2026)

Le noyau charge et tasse les états en attente en ne traitant que les pages écrites (`DpMachine.load_over`,
`written_over`). NiGHTS, un job, 6 millions de pas : 24,3 s contre 36,1 s, sorties identiques. Les autres machines ne
changent pas. Détail : `docs/platform/saturn/COUVERTURE.fr.md`.

## Saturn : campagne avec attract, sessions aléatoires et images en haute résolution (26 décembre 2026)

- Fenêtre : la mémoire d'affichage partagée et son lecteur acceptent toute image rendue par une machine (704 × 512).
  Au-delà de 512 points, les tuiles Saturn étaient illisibles et affichaient 0 image/s.
- Avant la première construction native : les films, l'attract et deux sessions aléatoires parties du démarrage (avec
  Start), sans fourches. La construction attend 1 000 trames d'attract puis 60 s sans rien de nouveau, tous confondus.
- Lire pour la première fois un secteur de flux (vidéo, son), absent de la carte de la ROM, compte comme un progrès.
- Manette Saturn : Start et les boutons d'un film ont leurs propres bits ; plusieurs éclaireurs, reconstruits quand la
  couverture a assez grandi ; la limite de mémoire d'un enfant est triplée sur Saturn.

## 0.618.0 — Saturn : l'analyse statique du disque revient, dans deepeel

Les commits `ee577d27` et `462ecb86` de m0boy avaient supprimé l'analyse du disque sans la déplacer : une régression
(sans elle, les instructions interprétées sur le film NiGHTS passaient de 37 k à 30,1 M, mesure de `e27ed48f`).
`deepeel saturn static IMAGE [--profile COUVERTURE]... [--bios BIOS] -o FICHIER` la refait et écrit de la couverture v1 :

- code SH-2 de chaque fichier du disque (décompressé s'il est en PRS) : `@adresse ~code ~code ~fichier`, drapeaux
  `32+4` (jamais exécuté) ou `32+1` (vu par le profil), `2` pour les têtes de fonctions ; le troisième jeton `~` garde
  un fichier par image, pour que deux overlays ressemblants ne soient pas confondus ;
- formes que les programmes écrivent sur leurs propres instructions ;
- pilotes son 68000 entiers (lignes de données `8+0x40`) et les têtes suivies depuis leurs vecteurs (`0x40`) ;
- programmes du DSP d'effets (`8+0x80`).

Le profil des sessions dit où les fichiers sont chargés : le passer avec `--profile`. `deepeel ROM` lance l'analyse
(`static.sh2`, BIOS pris dans `SATURN_BIOS`) avant de construire le jeu, et `m0recomp` la lit telle quelle.

Comparaison avec l'ancienne implémentation (disque NiGHTS, profil de 2500 trames, 22 306 lignes) : code SH-2 du
portage identique octet pour octet (19 images, 224 073 instructions, 186 367 jamais exécutées). Son : 4 734
instructions 68000 contre 4 592, sur-ensemble strict (aucune manquante) car le décodeur 68000 de deepeel accepte des
formes que l'émetteur refusait et la marche continue au-delà. Observations de l'outil, pas des mesures de matériel.
Essais : `saturn_static` (adresses de chargement, feuilles, code auto-modifié, tables de pointeurs) et
`saturn_static_disc` (disque synthétique jamais joué, jusqu'au code du portage).

## Fidélité SH-2 et SCU d'après les documents Sega (27 décembre 2026)

Six corrections du cœur Saturn de m0boy, chacune avec un essai vu en échec (`tests/test_saturn_fidelity.c`) : PC
empilé par une erreur d'adresse, capture FRC dans ICR, bits RUP et WUP du DMA SCU, facteurs de démarrage Timer 0 et
Timer 1, lecture de la RAM cart par DMA SCU, compte 0 d'un DMA du DSP. Verdicts dans `CONFORMITE.fr.md` §3. Film NiGHTS
(12 000 trames, hôte interprète) : état identique hors ICR. Portage natif non reconstruit.

## Fidélité SCSP, horloges, HLE et VDP2 d'après les documents Sega (27 décembre 2026)

Cœur Saturn de m0boy, visible dans les rapports et la fenêtre : mélangeur d'entrée du DSP son (`ISEL`, `IMXL`), DMA
interne du SCSP, bits d'interruption SCSP écrits par le SH-2, `KYONEX` depuis le SH-2, commande son HLE `SOUND ALL OFF`,
horloge maître PAL (son et CD), gradation, RBG1, tables de coefficients et défilement vertical par cellule partagé dans
le rendu logiciel, gradation, limite de RBG1 et couleur de ligne des coefficients dans le shader, bit `ODD` de TVSTAT en
entrelacement, interruptions HBlank et VBlank du SH-2 esclave. Chaque écart de l’audit a une ligne dans
`CONFORMITE.fr.md` (§2 et §5).

## Relecture du §5 de la conformité : SH-2, SCU, SMPC, bloc CD (27 décembre 2026)

Les lignes reprises sans relecture dans `CONFORMITE.fr.md` §5 sont jugées sur le code et les documents. Corrigé dans
m0boy, visible dans les rapports et la fenêtre : exceptions d'instruction illégale et de lecture d'instruction à une
adresse impaire (l'exploration arrête toujours le chemin), `SR` inchangé sur erreur d'adresse, drapeaux FTCSR, relecture
des OCR, interruption de débordement DIVU, bits 4-3 de WTCSR, table de DMA indirect de plus de 256 entrées, DMA du DSP
vers les registres VDP2, NMIREQ, répétition des pistes CD, pause tampon plein, longueurs de secteur autres que 2048.
Film NiGHTS rejoué en entier par le portage natif (HLE, 69 110 trames) : journal de trames identique à `main7`.

## HCNT (27 décembre 2026)

`HCNT` rendait la moitié de la valeur (ST-058 tableau 2.3) : en 320/352 points le point occupe les bits 9-1, en
640/704 le point haute résolution les bits 9-0. Visible dans les rapports et la fenêtre (verdict 12-02c, `saturn_hblank`).
`VCNT` inchangé : le tableau 2.4 le décale aussi, contre les implémentations établies sur matériel.

## 27 décembre 2026 · F0 · Multiplieur SH-2

Départs deepeel `5e27c659` (modifications locales GBA et communes présentes)
et m0boy `b4c4baf2`. Reproduction locale, serveur OpenCode indisponible
sur le port 4096. Même séquence avant et après correction du test, en
réutilisant les quatre répertoires pour la seconde compilation.

```sh
d=$(mktemp -d /tmp/satF0.XXXX)
for p in none saturnus ymir yabause; do
    cmake -S . -B "$d/$p" -DDP_SAT_COMPAT="$p"
    cmake --build "$d/$p" -j4 --target test_sh2_timing
    ctest --test-dir "$d/$p" -R '^sh2_timing$' -V
done
```

Dans Saturnus (`output/nights/ref/waterbox/ss/sh7095.inc`, lignes 2252,
2324 et 3610, et `sh7095_ops.inc` de BizHawk `c8f69fd987`), `MUL.L`
avance le temps d’un cycle avant le fetch. MA prend le maximum de
l’ancien MA, de MM et du temps d’entrée augmenté de deux. MM vaut ensuite
MA + 4. Le fetch ordinaire attend MA quand le bit 1 du PC est nul.
Le chemin avec cache de `sh2.c` applique déjà cette règle aux profils 0
et 1. L’attente de zéro cycle supplémentaire reste exacte pour
`saturn_sh2_extra_cycles`, mais omettait ce traitement dans le pas complet.

Avant, seul Saturnus échoue (+2 au lieu de 0 par rapport au NOP).
Après, 4/4 sur `sh2_timing`. Cache actif, trois instructions à partir de
`0x06004000`. Chaque colonne donne les trois observations successives.

| Profil | Cycles cumulés hors dette | Dette | MA | MM | Coût du pas avec dette |
|---|---|---|---|---|---|
| none, saturnus | 3, 3, 3 | 0, 2, 8 | 2, 6, 10 | 6, 10, 14 | 3, 2, 6 |
| ymir | 3, 3, 3 | 0, 3, 6 | 0, 0, 0 | 0, 0, 0 | 3, 3, 3 |
| yabause | 2, 2, 2 | 0, 2, 4 | 0, 0, 0 | 0, 0, 0 | 2, 2, 2 |

Le NOP coûte un cycle par pas. Le test vérifie les écarts et les deux
échéances. Aucun changement du runtime, aucun essai sur jeu ou matériel.

## 27 décembre 2026 · F1 · Exceptions du 68000

Départs deepeel `d01f7ef0`, m0boy `b4c4baf2`. Builds F0 réutilisés avec
les changements locaux GBA et communs. Exécution locale, port 4096 fermé.

```sh
d=/tmp/satF0.z6Yh
cc -O2 ../m0boy/tests/m68k_illegal_test.c -o "$d/illegal" && "$d/illegal"
for p in none saturnus ymir yabause; do
    cmake --build "$d/$p" -j6 --target test_saturn_m68k_timing
    ctest --test-dir "$d/$p" -R '^saturn_m68k_timing$' --output-on-failure
    DEEPEEL_SAT_SNDDBG=1 ctest --test-dir "$d/$p" -R '^saturn_m68k_timing$'
done
```

Le cœur partagé reconnaît 19 721 encodages illégaux sur 65 536 et vérifie
34 cycles sans attente. Sur `none`, attendre 34 dans la machine échouait
sur les trois cas. Les lectures de l’opcode et du vecteur ajoutent 3 × 2
cycles sur le bus Saturn. Aucun changement du runtime.

Huit essais réussis, accès direct puis bus instrumenté. CTest impose
`SATURN_SND_SLICE=1` et un délai de 5 s. Après 3 cycles maître, les mots
`$103D`, `$A123`, `$F456` conduisent respectivement aux vecteurs 4, 10, 11
avec SR `$2700` et PC fautif `$1234` empilés. Après 607 cycles maître
supplémentaires, le gestionnaire a exécuté STOP, le timer A compte
un échantillon et le reliquat est nul.

L’émetteur `recompiler/src/cpu/m68k/emitter.cpp` refuse ces encodages
via `m68k_legal`. Ils restent interprétés, sans variante native à comparer.
Aucun état WipEout identifiable par nom dans les deux dépôts ou `/tmp`.
Le premier opcode de la campagne reste inconnu.

## 27 décembre 2026 · F2 · Traces des quatre profils

Départs deepeel `fb887b81`, m0boy `b4c4baf2`, modifications GBA et
communes déjà présentes. Builds F0 séparés, sans port généré. Après
épuisement du quota temporaire pendant la compilation, déplacement vers
`output/sat-f2/builds` et conservation du chemin CMake par lien symbolique.
Recette équivalente depuis un répertoire neuf, fixture de `build/tests`.

```sh
o=$(mktemp -d output/sat-f2.XXXXXX)
for p in none saturnus ymir yabause; do
    d="$o/builds/$p"
    cmake -S . -B "$d" -DDP_SAT_COMPAT="$p"
    cmake --build "$d" -j4 --target deepeel
    python3 tests/saturn_checkpoints.py "$d/deepeel" build/tests/fix_saturn_cd.iso
done
python3 tools/saturn_profiles.py "$o/builds" build/tests/fix_saturn_cd.iso "$o/cd" 2 > "$o/cd.txt"
for run in nights repeat; do
    python3 tools/saturn_profiles.py "$o/builds" output/nights/*.cue "$o/$run" 60 \
        --pcs 06004000,060041ee,060059ea,0604cbee,0604ccd8,060056e0,0600572c,0604cc2a > "$o/$run.txt"
done
cmp "$o/nights.txt" "$o/repeat.txt"
for p in none saturnus ymir yabause; do
    for f in events bus state; do
        cmp "$o/nights/$p/$f" "$o/repeat/$p/$f"
    done
done
```

Quatre tests de checkpoints réussis avec rejet d’un bus tronqué.
Les deux séries NiGHTS donnent le même rapport et douze paires de
fichiers identiques octet par octet. Chaque essai dispose de sa propre
NVRAM vierge, sans film. L’outil combine `DEEPEEL_SAT_CHECKPOINTS`,
`DP_SATURN_HWTRACE`, `DEEPEEL_EVLOG` et DSY4. Les lignes `_payload`
comparent le CPU, le PC et les paramètres sans la trame ni le cycle.
[Écarts par domaine](SYNC.fr.md#27-décembre-2026--f2--premiers-écarts-entre-profils).

## 27 décembre 2026 · Revalidation F0 à F2

Départs deepeel `06b184e6`, m0boy `699d0433`. Les branches contiennent
les sommets publiés `83103eea` et `c4716c7e`. Rebase annulé après conflit
du journal. Travaux GBA et GP32 en parallèle, hors du lot Saturn.

Reprendre la recette F2 ci-dessus avec `o=$(mktemp -d /tmp/satrecheck.XXXX)`
et remplacer la construction dans la boucle par les commandes suivantes.

```sh
cmake --build "$d" -j10 --target deepeel test_sh2_timing test_saturn_m68k_timing
cmake --build "$d" -j6 --target test_saturn_hblank
ctest --test-dir "$d" -R '^(sh2_timing|saturn_m68k_timing|saturn_hblank)$' --output-on-failure
```

Avant correction du test, seul Saturnus échouait sur les deux alias
de TVSTAT. La lecture prend bien 41 cycles. Le cumul après BRA et NOP
vaut 43 sur Saturnus et 44 ailleurs, conformément à `bra_states` dans
`test_sh2_timing.c`. Seule l’attente du test change. Les 12 tests CTest
et les quatre contrôles Python passent. Les deux rapports NiGHTS et les
douze paires de traces sont identiques entre répétitions. Comparaison
aux anciens rapports par `diff -u output/sat-f2/cd.txt "$o/cd.txt"` et
de même pour `nights.txt`. Seul HCNT change dans les premiers écarts
(voir SYNC). Rapports locaux dans `output/sat-f2/recheck-699d0433/`.

## 27 décembre 2026 · C1, couverture de BF/S

Départ deepeel `db98dccc`, m0boy `52141f4d`. Travail local sans délégation.
La fixture `fix_saturn.bin` combine BF/S et JMP @R1. Avec
`build/deepeel saturn explore build/tests/fix_saturn.bin --load 0x06004000 --max-steps 1000 --attract-frames 0`,
le rapport indique une coupure indirecte forcée. À reprendre au lot des
sauts indirects. La nouvelle fixture isole BF/S avec deux sorties locales
et désactive aussi les sessions. Une fourche, les deux sources sur le
slot et les deux bras attendus, sans modification du noyau.

```sh
cmake -S . -B build
cmake --build build --target test_saturn_delay deepeel -j6
ctest --test-dir build -R '^saturn_(delay|iso_explore|raw_explore|v1_coverage)$' --output-on-failure
```

Quatre tests réussis. Suite C1, IRQ maître et esclave.

## 27 décembre 2026 · C1, retards d’IRQ SH-2

Départ deepeel `9439d137`, m0boy `52141f4d`. Le crochet ne consultait
que le maître, avec 13 sources SCU, et le compteur de retard ne diminuait
pas. Correction dans l’adaptateur Saturn, avec prise en compte du pipeline
et du retard de l’esclave dans l’empreinte d’état. Runtime m0boy inchangé.

```sh
cmake --build build --target test_saturn_delay deepeel -j6
cmake --build build --target test_saturn_irq test_saturn_hblank test_saturn_slave test_saturn_scout -j6
ctest --test-dir build -R '^saturn_(irq|delay|slave|hblank|scout|iso_explore|raw_explore|v1_coverage)$' --output-on-failure
```

8/8 réussis. Sans sessions, 500 pas dont 40 au maximum par chemin,
13 fourches simples observées par CPU, sources 0x4002 sur les gestionnaires.
Les retards de 1 à 3 instructions sont testés directement sur les instantanés.
Deux IRQ simultanées restent sélectionnables indépendamment.
Voir les [limites de la fixture](COUVERTURE.fr.md). Suite C1, sondes TVSTAT.

## 27 décembre 2026 · C1, sonde TVSTAT

Départ deepeel `58cd8367`, m0boy `52141f4d`. Avant correction, six variantes
en file mais aucun octet exécuté à l’offset 0x40. Le bus ignore l’écriture
de `saturn_poke` sur TVSTAT. L’adaptateur modifie désormais le seul
instantané de la variante, sans toucher à m0boy.

Fixture sans sessions, 500 pas au total, 24 par chemin et un armement
par site. Avec sonde, six cibles exécutées dont cinq supplémentaires.
Sans sonde, seule la cible ODD est exécutée. Voir [le détail](COUVERTURE.fr.md).
Après épuisement du quota de /tmp, reprise de l’édition de liens dans le build.

```sh
cmake -S . -B build
mkdir -p build/c1-tmp
export TMPDIR="$PWD/build/c1-tmp"
cmake --build build --target test_saturn_tvstat deepeel test_saturn_irq test_saturn_delay test_saturn_hblank test_saturn_slave test_saturn_scout -j4
ctest --test-dir build -R '^saturn_(tvstat|irq|delay|slave|hblank|scout|iso_explore|raw_explore|v1_coverage)$' --output-on-failure
```

9/9 tests réussis. Suite C1, sauts indirects.

## 27 décembre 2026 · C1, JMP indirect après BF/S

Départ deepeel `36d8a059`, m0boy `db4ae7a3`. Fixture existante
`fix_saturn.bin`, sans sessions, 1 000 pas au total et 32 par chemin.
Une fourche dans chaque configuration. Une coupure indirecte par défaut,
aucune avec `--no-taint-cut`. Les deux valeurs de R1 et les sources sont
[contrôlées séparément](COUVERTURE.fr.md). Noyau et runtime inchangés.

```sh
cmake -S . -B build
cmake --build build --target test_saturn_indirect -j6
ctest --test-dir build -R '^saturn_(indirect|tvstat|irq|delay|slave|hblank|scout|iso_explore|raw_explore|v1_coverage)$' --output-on-failure
```

10/10 tests réussis, dont neuf tests déjà construits au lot précédent.
Suite C1, tables indexées.

## 27 décembre 2026 · C1, pointeurs longs SH-2

Départ deepeel `2237c875`, m0boy `db4ae7a3`. Travail local dans un
worktree dédié, catalogue OpenCode inaccessible au démarrage du serveur.
Sur la fixture synthétique, avant correction, zéro table et zéro fourche.
`code_table_targets` lisait à 0x4040 au lieu de 0x06004040 et rejetait
les pointeurs dont l’octet haut était non nul. Le masque suit désormais
`ptr_width` (3 pour le 68000, 4 pour le SH-2). Sans sessions, 1 000 pas,
32 par chemin, trois entrées par parcours, zéro ou trois fourches selon
`no_dispatch_forks`. Voir [les sources par cible](COUVERTURE.fr.md).

```sh
cmake --build build --target test_saturn_indirect test_core test_coverage test_m68k_code_table deepeel -j6
ctest --test-dir build -R '^(core|coverage|m68k_code_table|saturn_(indirect|tvstat|irq|delay|slave|hblank|scout|iso_explore|raw_explore|v1_coverage))$' --output-on-failure
```

13/13 tests ciblés réussis. Suite C1, BRAF.

## 27 décembre 2026 · C1, table relative BRAF

Départ deepeel `e25f690c`, m0boy `db4ae7a3`. Fixture et test préparés
dans un worktree dédié. Le serveur OpenCode a quitté avec le code 1 avant
la consultation du catalogue. Après saturation du quota temporaire dans
le worktree, validation locale dans le build principal avec TMPDIR déplacé.

```sh
mkdir -p build/braf-tmp
TMPDIR=$PWD/build/braf-tmp cmake --build build --target test_saturn_indirect -j3
ctest --test-dir build -R '^(core|coverage|m68k_code_table|saturn_(indirect|tvstat|irq|delay|slave|hblank|scout|iso_explore|raw_explore|v1_coverage))$' --output-on-failure -j3
```

13/13 réussis. Sans sessions, 1 000 pas, 32 par chemin, trois entrées
par parcours et zéro ou trois fourches selon `no_dispatch_forks`.
Les déplacements négatifs et positifs donnent les [sources attendues](COUVERTURE.fr.md).
Aucune modification du moteur. Suite C1, graines statiques SH-2.

## 27 décembre 2026 · C1, graines statiques SH-2

Départ deepeel `cc92bcbc`, m0boy `db4ae7a3`. Préparation dans un worktree
dédié, validation dans le build principal. Démarrage du serveur OpenCode
en échec. Sans sessions, 1 000 pas, 32 par chemin, zéro puis deux graines
selon la présence de l’image. La première assertion attendait à tort
`DP_CORE_STATIC`. Le parcours sans preuve d’exécution depuis une graine
utilise `prov`, conformément à `closure_run`. Les 16 octets candidats
restent provisoires, les huit du témoin restent vierges. Moteur inchangé.

```sh
mkdir -p build/braf-tmp
TMPDIR=$PWD/build/braf-tmp cmake --build build --target test_saturn_indirect -j3
ctest --test-dir build -R '^(core|coverage|m68k_code_table|saturn_(indirect|tvstat|irq|delay|slave|hblank|scout|iso_explore|raw_explore|v1_coverage))$' --output-on-failure -j3
```

13/13 réussis. Suite C1, écrasement RAM.

## 27 décembre 2026 · C1, mot remplacé en WRAM

Départ deepeel `4fc55746`, m0boy `db4ae7a3`. Préparation dans un worktree
dédié et validation locale dans le build principal. Le serveur OpenCode
a quitté avec le code 1 avant consultation du catalogue. Deux images
synthétiques, sans sessions, 1 000 pas, 32 par chemin.

```sh
cmake -S . -B build
mkdir -p build/braf-tmp
TMPDIR=$PWD/build/braf-tmp cmake --build build --target test_saturn_wram -j4
ctest --test-dir build -R '^(core|coverage|m68k_code_table|saturn_(wram|indirect|tvstat|irq|delay|slave|hblank|scout|iso_explore|raw_explore|v1_coverage))$' --output-on-failure -j3
```

14/14 réussis. Une instruction hors image après MOV.W, zéro sans écriture.
Les deux octets remplacés perdent leur attribution, les six voisins la
conservent. [Résultats détaillés](COUVERTURE.fr.md). Moteur inchangé.
Suite C1, écriture partielle et réécriture identique.

## 0.621.0 — Saturn : les films dans l'éclaireur natif

`deepeel native-replay` et la campagne jouent les films Saturn dans le jeu recompilé (m0boy : pads de 8 octets par trame vidéo, sans LTO). NiGHTS `3810M` : 6 min au lieu de 121 min au noyau, mais désynchronisé à partir de la trame 10 267 (LRAM) ; mesures dans `docs/COUVERTURE.fr.md` §2.9.

## 28 décembre 2026 · fentes bleues au loin en haute définition (Sega Rally)

Signalées en jeu : « des trous au loin sur la piste ». Elles n'apparaissaient qu'en rendu Vulkan agrandi ; le
logiciel et l'échelle 1 ne les avaient pas. Cause : `vdp1_raster.vert` élargissait les quads texturés d'un décalage
par coin choisi d'après la boîte englobante, ce qui ouvrait des fentes entre quads déformés voisins. Chaque bord est
maintenant poussé vers les pixels qu'il couvre (droite et bas), avec un éventail aux coins (m0boy `1c1ed20c`).

Vérification : rejeu déterministe d'une course enregistrée à la manette, échelle 4. Les rayures des collines et de la
piste lointaine disparaissent en grande partie ; images logicielles et échelle 1 inchangées au pixel aux 13 trames
comparées. Les 7 tests `saturn_vdp1_gpu*` et `saturn_smooth` passent (lavapipe). **Il reste de petites fentes
allongées** en haute définition au loin, là où l'arrondi à l'échelle 1 les cache ; un point présent aussi à
l'échelle 1 vient de la géométrie du jeu. Pas de test dédié à ces fentes.

Non résolu : les spectateurs devant les barrières. L'image est la même en natif, en interprété, en logiciel et en
Vulkan ; elle suit donc l'ordre des commandes VDP1 que le jeu produit sous notre émulation, pas encore comparé à une
référence.
## 27 décembre 2026 · C1, écriture partielle et réécriture identique en WRAM

Départ deepeel `77a72df0`, m0boy `915bacc6`. Quatre paires de fixtures
synthétiques (`wram_hi`, `wram_lo`, `wram_bytes`, `wram_same`) et leurs
témoins sans écriture. Sans sessions, 1 000 pas au total, 32 par chemin.
Chaque image est amenée à 0x06004020, `rom_index` est contrôlé par octet
puis R2 après le pas ; une machine neuve mesure ensuite la couverture.

MOV.B sur l’octet haut laisse l’octet bas naturel et sourcé, sans début
d’instruction ni coup dans `hits`. MOV.B sur l’octet bas laisse l’octet
haut début d’instruction naturel et compté. L’écriture haute puis basse
contrôle l’état intermédiaire ; la réécriture identique par littéral
conserve les deux origines. Parce que `outside_rom` examine le seul octet
de tête du PC, l’écriture basse laisse `exec_outside` à 0 alors que la
couverture par octet perd l’octet modifié.

L’attribution copie→ROM de `outside_rom` comptait à tort une écriture
haute partielle dans `exec_wram_rom`, car l’octet bas encore indexé dans
l’image correspondait à son octet source. Le filtre `rom_index >= 0`
rétablit `exec_wram_rom` à 0 dans les cinq cas. Voir
[le détail](COUVERTURE.fr.md).

```sh
unset DISPLAY WAYLAND_DISPLAY
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
export TMPDIR=/run/media/m/Windows/nights/br/tmp
cmake -S . -B /run/media/m/Windows/nights/br/plan -G Ninja \
  -DDP_LTO=OFF -DSATURN_LTO=OFF -DBUILD_LTO=OFF \
  -DM0BOY_DIR=/run/media/m/Windows/nights/plan/m0boy
cmake --build /run/media/m/Windows/nights/br/plan --target test_saturn_wram -j1
ctest --test-dir /run/media/m/Windows/nights/br/plan -R '^saturn_wram$' --output-on-failure -j1
ctest --test-dir /run/media/m/Windows/nights/br/plan -R 'core|coverage|saturn|sh2' --output-on-failure -j1
```

Le Python 3.11 choisi par défaut n'avait pas `zstandard` pour `saturn_checkpoints` ;
la reconfiguration avec `-DPython3_EXECUTABLE=/usr/bin/python3.14` corrige ce point.
Passe complète : 195/195 réussis, 100 % (seul `saturn_memmap_parity` est sauté,
table matérielle externe absente). Prochaine action C1, catalogue commun.

## 27 décembre 2026 · C1, catalogue commun pour Saturn

Départ deepeel `3c08bf50`, m0boy `915bacc6`. Le catalogue commun est
décliné ligne par ligne dans [la couverture](COUVERTURE.fr.md) : 44 lignes,
10 ✅, 22 ◐, 7 ✗ et 5 sans objet, chacune avec mécanisme, fixture ou test
et résultat. Les tests Saturn existants couvrent les branches retardées,
les deux IRQ, la sonde TVSTAT, les sauts et tables indirects, les graines
statiques et les cinq cas d’écriture WRAM. Aucun changement du moteur.

Lacunes documentées : pas de sonde d’entrée (D10), de test de copie DMA
dans le noyau (D5), de coupe non-sens et de rampe de padding SH-2
(D13/D14), de frères de copie ni de rejeu de décodeur (S5/S6), de semis
de vecteurs (G1, `--seed-vectors` retiré), d’arbre de choix (F2), de
contrôle d’identité des films (J3), de mode humain (J5), de cartouche CS0
(K2). Les options `--ctx-cap`, `--ctx-live`, `--seed-vectors`,
`--second-pass`, `--tree` et `--export-state` sont retirées du noyau.
Les lignes ◐ ont le mécanisme commun sans fixture Saturn dédiée.

```sh
unset DISPLAY WAYLAND_DISPLAY
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
export TMPDIR=/run/media/m/Windows/nights/br/tmp
ctest --test-dir /run/media/m/Windows/nights/br/plan \
  -R 'saturn_(delay|irq|tvstat|indirect|wram|v1_coverage|static|static_disc)|sh2|core_outputs' \
  --output-on-failure -j1
```

13/13 tests ciblés réussis (9,7 s), moteur inchangé. Prochaine action C2,
vérifier la frontière (continu, interruption/reprise, spool forcé,
mode illimité) et mesurer le débit à huit jobs.

## 27 décembre 2026 · C2, frontière et reprise Saturn

Départ deepeel `1b7622df`, m0boy `915bacc6`. Nouvelle fixture synthétique
`fix_saturn_frontier.bin` : trois `BT` à T=0 vers 0x20/0x40/0x60, voie
naturelle vers 0x80 et `SLEEP`. Le test `saturn_c2` exécute l'image plate
sans sessions ni fermeture, inférence ou spéculation, et compare les
ensembles d'octets (`--cov` sans les coups) et de débuts (`--summary`).
Budget fixe 1 000 pas, 1 000 par chemin.

| Passage | Steps | Chemins | Forks | Saturation | Spool / restant | Frontière | Résultat |
|---|---|---|---|---|---|---|---|
| Continu `--queue-max 1000` | 17 | 4 | 3 | 0 | 0 / 0 | vidée | 38 octets, 19 débuts |
| Borné `--max-total 6 --queue-max 1` | 6 | 1 | 3 | 1 | 3 / 3 | 4 sauvés | 12 octets |
| Même borné `--queue-max 1000` | 6 | 1 | 3 | 1 | 0 / 0 | 4 sauvés | mêmes ensembles |
| Reprise `--resume` 1 000 pas | 19 | 5 | 0 | 0 | 3 / 0 | 4 repris | 38 octets, mêmes ensembles |
| Continu `--queue-max 1` | 17 | 4 | 3 | 0 | 2 / 0 | vidée | mêmes ensembles |
| `--unbounded --queue-max 1` | 17 | 4 | 3 | 0 | 2 / 0 | vidée | mêmes ensembles |

La frontière bornée contient 0x0600400c (suite naturelle) et les trois bras
forcés 0x06004020/0x06004040/0x06004060. La saturation 1 vient du budget
`--max-total 6` ; `pending_dropped` et `deferred` valent 0, les 26 octets
manquants appartiennent aux quatre chemins différés, et la reprise les
retrouve tous sans perte. Le mode illimité draine le spool forcé.

Débit, cinq répétitions à huit jobs sur `fix_saturn_cd.iso` (`--no-sessions
--attract-frames 0 --max-total 1000000`, machine partagée) : temps médian
0,948 s (étendue 0,362–4,521), pas 800 066 (700 066–900 066), RSS maximal
541 384 Kio (508 848–579 464), disque 1 216 175 octets (1 116 629–1 307 472),
délais > 60 s : 0/5. Nouveaux octets par source, identiques aux cinq essais :
naturel 136, forcé 0, lecture 66, copie 36, statique 0.

```sh
unset DISPLAY WAYLAND_DISPLAY
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
export TMPDIR=/run/media/m/Windows/nights/br/tmp
cmake --build /run/media/m/Windows/nights/br/plan --target fixtures -j1
ctest --test-dir /run/media/m/Windows/nights/br/plan -R '^saturn_c2$' --output-on-failure -j1
/usr/bin/python3.14 tests/saturn_c2.py \
  /run/media/m/Windows/nights/br/plan/deepeel \
  /run/media/m/Windows/nights/br/plan/tests/fix_saturn_frontier.bin \
  /run/media/m/Windows/nights/br/plan/tests/fix_saturn_cd.iso --throughput
```

1/1 test réussi. Prochaine action R1, mesurer le modèle fidèle.

## 27 décembre 2026 · R1, mesure du modèle fidèle

Départ deepeel `5f11dbcd`, m0boy `915bacc6` ; compteurs ajoutés dans
m0boy `79019d32` (`SATURN_NATIVE_STATS` : mots natifs, opcodes natifs,
interprétées, appels/sorties/redémarrages/arrêts de région, refus de
garde, replis par CPU). Fixture `fix_saturn_cd.iso`, couverture courte
`short.sh2` de 6 lignes et 6 opcodes (SHA-256 `d94db001…92692a7`),
projet `m0recomp --target desktop` construit avec `SATURN_FAITHFUL=ON`,
`SATURN_LTO=OFF`, `M0BOY_LTO=OFF`, `-j1`, en Release. Séquences de
100 000 et 900 000 pas, sans fenêtre ni son.

| Séquence | Mode | Natifs | Interprétées | CPU (s) | Mur (s) | RSS (Kio) |
|---|---|---|---|---|---|---|
| Courte v1 | natif | 23 660 | 111 817 | 0,0285 | 0,0289 | 20 028 |
| Courte v1 | interp | 0 | 135 477 | 0,0288 | 0,0292 | 22 076 |
| Complète v1 | natif | 556 993 | 1 178 484 | 0,0750 | 0,0849 | 22 868 |
| Complète v1 | interp | 0 | 1 735 477 | 0,0578 | 0,0586 | 23 892 |
| Rejeu v2 | natif | 835 489 | 899 988 | 0,0727 | 0,0735 | 24 916 |
| Rejeu v2 | interp | 0 | 1 735 477 | 0,0597 | 0,0607 | 25 940 |

v1 : 2 appels de région, 1 redémarrage, 1 sortie, 0 arrêt, 0 refus de
garde ; 899 995 replis sans région et 1 hors chaîne. `found.code` :
31 mots (815 octets, SHA-256 `4034e351…00525d`), 25 mots (50 octets)
nouveaux ; réinjecté en v2 (27 opcodes natifs au lieu de 5), il réduit
les instructions interprétées de 278 496 sans changer la sortie, la RAM
ni `found.code` rejoué (0 octet nouveau). Variante (NOP 0x0009 remplacé
par `MOV R0,R0` 0x6003 à 0x06002e04) : 1 refus de garde, 1 repli
`variant`, sortie et RAM identiques à l’interpréteur. Aucun premier
écart. GPU 0 (sans rendu) ; configuration 0,941/0,926 s, compilation
56,161/57,885 s (CPU 51,413/53,405 s, RSS 317 116/314 592 Kio), binaire
2 441 832 octets, C généré 6 515 203/6 515 748 octets.

```sh
unset DISPLAY WAYLAND_DISPLAY
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
export TMPDIR=/run/media/m/Windows/nights/br/tmp
ctest --test-dir /run/media/m/Windows/nights/br/plan -R '^saturn_r1$' --output-on-failure -j1
```

1/1 test réussi (105,9 s). Prochaine action R2, reconnaître les attentes.

## 27 décembre 2026 · R2, attentes SH-2

Départ deepeel `527dfc60`, m0boy `79019d32` ; changement m0boy `9cde8302`.
`wait_kind` dans `recompiler/src/saturn_port.h` classe les boucles
reconnues en `vblank`, `hblank`, `timer`, `drawing`, `dma`, `cd`, `sound`,
`shared` ou `ambiguous`, inscrit la catégorie dans `port_waits.txt` et
en commentaire des appels `P_IDLE`/`P_WAIT`. Le pilote
`tests/saturn_wait_rows.py` couvre les huit catégories, une boucle
ambiguë (R1 non initialisé) et une boucle de calcul (R1=5, R2 += R1).
Le test `saturn_wait` vérifie l'inventaire et exécute le code généré
contre l'interpréteur sur les deux SH-2 : sortie de boucle `shared`
(R0=1, R2=0x5a, PC de fin), calcul intact (R1=0, R2=15), états et WRAM
identiques. Sur `cd.sh2`, six boucles HIRQ sont classées `cd` et la
boucle d'appel 0x0600407a reste `ambiguous`.

```sh
unset DISPLAY WAYLAND_DISPLAY
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
export TMPDIR=/run/media/m/Windows/nights/br/tmp
cmake -S . -B /run/media/m/Windows/nights/br/plan/m0-r2 -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTS=ON -DSATURN_LTO=OFF -DM0BOY_LTO=OFF
cmake --build /run/media/m/Windows/nights/br/plan/m0-r2 --target saturn_wait_test -j1
ctest --test-dir /run/media/m/Windows/nights/br/plan/m0-r2 \
  -R '^saturn_wait$|^saturn_port_cuts$' --output-on-failure -j1
```

2/2 tests réussis. Prochaine action R3, retirer le décompte des cycles du
code traduit et tracer les IRQ sur une scène à effet par ligne.

## 27 décembre 2026 · R3, synchronisation native et IRQ par ligne

Départ deepeel `6e36a8b2`, m0boy `9cde8302` ; changement m0boy `9c139ba5`.
Sous `SATURN_NATIVE_SYNC=1`, `P_COST` est réduit à `((void)0)`, `P_IDLE`
à `port_idle`, `P_WAIT` à `port_sleep` et `P_DELAY` à `port_delay` ; le C
préprocessé du pilote le confirme (`port_idle(s, 6)`,
`port_delay(s, (c->r[1]), 5)`). La scène `saturn_sync` (boucle TVSTAT
HBlank, gestionnaires HBlank/VBlank à compteurs WRAM, IMS sources 0 et
2, SR sans masque) donne une trame : 224 IRQ HBlank source 2 vecteur
0x42 (clocks 1712, 3417, …, 382593, écart ~1708) puis 1 VBlank source 0
vecteur 0x40 à 397966 ; compteurs 224 et 1, ordre monotone. La boucle de
temporisation à 100 tours est inventoriée `delay 6030202-… kind=timer`,
1 appel natif avec `port_delay` contre 302 interprétés, même état final
R1=0.

```sh
unset DISPLAY WAYLAND_DISPLAY
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
export TMPDIR=/run/media/m/Windows/nights/br/tmp
cmake --build /run/media/m/Windows/nights/br/plan/m0-r2 --target saturn_sync_test -j1
ctest --test-dir /run/media/m/Windows/nights/br/plan/m0-r2 \
  -R '^(saturn_sync|saturn_wait|saturn_port_cuts)$' --output-on-failure -j1
```

3/3 tests réussis. Prochaine action R4, résoudre les accès périphériques
en appels natifs et comparer données, drapeaux, IRQ et image.

## 28 décembre 2026 · relecture du plan Saturn (C1 à R3) avant publication

Corrections de relecture : dans le registre IST du SCU, V-Blank occupe les bits 0 et 1 et H-Blank le bit 2
(l'inventaire des attentes classait une attente H-Blank en V-Blank) ; les compteurs de R1 n'existent plus que sous
`-DSATURN_STATS=ON`, pour ne pas ajouter un test par instruction.

Tests : deepeel `core|coverage|saturn|sh2`, 197 tests, un seul échec (`saturn_hle`, antérieur au plan et corrigé par
`bd0bc71d`). m0boy, 7 tests ciblés : 6 réussis. **`saturn_dma_end` échoue**, sur `main` comme avec le plan : les 4 cas
avec le SH-2 esclave actif finissent avec le drapeau à 0 et le maître en `pc=0`. Il dure aussi environ 14 minutes.
Cause et date d'apparition non cherchées.

**Suite, même jour : `saturn_dma_end` est réparé.** Le défaut était dans le test, pas dans la machine : depuis
`968b1d4d` l'esclave reçoit H-Blank-in et V-Blank-in (Sega, *Using Dual CPUs* 2.3), et le test le lançait avec
`SR=0` sans table de vecteurs. Il masque maintenant ces interruptions ; il passe en moins d'une seconde.
## 28 décembre 2026 · R4, périphériques natifs et fin de DMA programmée

Départ deepeel `b615c8aa`, m0boy `9c139ba5` ; changement m0boy `2f91b234`.
Le travail a été repris dans un worktree isolé `m0boy-r4` sur `plan-saturn`
(branche `plan-saturn` de `memscan-r4`) et construit dans
`/run/media/m/Windows/nights/br/plan/m0-r4` pour ne pas toucher à la
branche `plan-pub` en cours dans le répertoire principal.

- Émetteur : propagation de constantes par bloc (littéraux `MOV.L/MOV.W
  @(disp,PC)`, `MOV #`, `ADD #`, `MOV Rm,Rn`, mises à jour pré/post) ;
  les accès à une adresse de périphérique connue deviennent
  `P_*_DEV(a, constante)`. Runtime : `P_*_DEV` passe par
  `port_read_dev`/`port_write_dev` et retombe sur l'accès général si la
  valeur du registre diffère. `dev/port_code_1.c` contient 25 sites
  directs sur 16 adresses (SCU `05FE0040..54`, IST/IMS ; SMPC `100063` ;
  CD `589000C` ; son `5A04000` ; VDP `5F80000/AC/AE`, `5E40000/7F000`).
- DMA sous `SATURN_NATIVE_SYNC` : copie directe `saturn_copy_block`
  conservée pour les transferts compatibles ; `saturn_dma_end_schedule`
  enregistre l'échéance, `saturn_dma_end_next` borne la tranche et
  `saturn_dma_end_process` lève IRQ/IST à l'échéance. Un transfert de
  4 096 octets vers la VRAM VDP2 prend 2 048 cycles ; l'IRQ source 9
  vecteur `0x49` niveau 6 est journalisée à l'horloge 3 367 au lieu du
  début (vers 1 319).
- `saturn_dev` : sondes avant `001F001F` / IST 0 / IMS `FFFFFDFF` /
  SMPC 1 / CD `0010` / son `1234` / VDP `4321` ; pendant, données
  `7C00557A` déjà là, IST bit 9 à 0, compteur d'IRQ 0 ; gestionnaire avec
  drapeau « running » à 1 et mêmes données, compteur d'IRQ 1 ; après,
  copie identique sur 4 096 octets et image `F80000` → `0000F8`.
  Inventaire pilote : 2 blocs d'attente (dont le drapeau partagé
  `kind=shared`), 0 inconnue.

```sh
unset DISPLAY WAYLAND_DISPLAY
export SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
export TMPDIR=/run/media/m/Windows/nights/br/tmp
cmake -S /run/media/m/Windows/nights/plan/m0boy-r4 \
  -B /run/media/m/Windows/nights/br/plan/m0-r4 -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTS=ON -DSATURN_LTO=OFF \
  -DM0BOY_LTO=OFF -DPython3_EXECUTABLE=/usr/bin/python3.14
cmake --build /run/media/m/Windows/nights/br/plan/m0-r4 \
  --target saturn_dev_test saturn_sync_test saturn_wait_test -j1
ctest --test-dir /run/media/m/Windows/nights/br/plan/m0-r4 \
  -R '^(saturn_dev|saturn_sync|saturn_wait|saturn_port_cuts)$' \
  --output-on-failure -j1
```

4/4 tests réussis (0,07 s, 0,03 s, 0,02 s, 0,02 s). Contrôle
supplémentaire : `saturn_dma_end` (modèle cycle, non modifié par R4)
échoue aussi à l'identique sur `plan-saturn` propre dans ce build ;
écart préexistant, non attribué à R4. Limites consignées dans
[la couverture](COUVERTURE.fr.md#r4--accès-périphériques-natifs-et-fin-de-dma-programmée-28-décembre-2026) :
copie directe publiée d'un coup, file de fin hors état sérialisé,
résolution limitée aux constantes d'un bloc. Prochaine action R5,
fonctions C et conventions d'appel.

## 28 décembre 2026 · R5, fonctions C directes et registres locaux

Départ deepeel `57e5d4e6`, m0boy `2f91b234` ; changement m0boy `14854692`.
Toujours dans les worktrees `m0boy-r4`/`memscan-r4` et le build
`/run/media/m/Windows/nights/br/plan/m0-r4`.

- Émetteur : fonctions `f<id>` externes avec prototypes des seules cibles
  d'appels directs ; GPR utilisés en variables locales, `LOAD` depuis
  `c->r` et `SAVE` vers `c->r` aux entrées, appels et retours ; `T/Q/M`
  par `c->sr`, `MACH/MACL/PR/GBR` dans le contexte. Appels `BSR` vers une
  cible unique : `port_region_ready` puis appel C direct `f<id>`, compteur
  `port_direct_calls` ; repli `port_call` compté par
  `port_dispatcher_calls`.
- Pilote `saturn_fn` : chaîne main→F1→F2→F3 (R4=10, R5=20, R6=30,
  F2 +2, F1 +1) avec sauvegarde/restauration de PR (`4F22`/`4F26`) et
  attente dans F2 du drapeau posé par le gestionnaire HBlank (source 2,
  vecteur 0x42, 224 IRQ sur une trame). Mesures : R0=63, R4=10,
  `600D`, drapeau 1, 224 HBlank, directs=3, aiguilleur=0. C généré :
  8 régions, 53 instructions, 14 entrées, 3 prototypes, 3 sites directs,
  locales `uint32_t rN` et matérialisations `c->r[n]`.
- Première exécution du pilote en échec : PR écrasé par l'appel imbriqué
  (F1 revenait sur l'adresse de retour de F2) ; corrigé par les
  sauvegardes PR du code invité, résultat 63.
- Régressions ciblées après changement des locales/émetteur : 7/7 verts
  (`saturn_fn`, `saturn_dev`, `saturn_sync`, `saturn_wait`,
  `saturn_port_cuts`, `saturn_port` 21,72 s, `saturn_bus_port` 5,51 s).
  Limites : cibles directes uniques seulement, appels indirects/overlays
  par l'aiguilleur, matérialisation conservatrice des registres utilisés.

```sh
ctest --test-dir /run/media/m/Windows/nights/br/plan/m0-r4 \
  -R '^(saturn_fn|saturn_dev|saturn_sync|saturn_wait|saturn_port_cuts|saturn_port|saturn_bus_port)$' \
  --output-on-failure -j1
```

Prochaine action R6, concurrence (SH-2 esclave sur son fil) et son.

## 28 décembre 2026 · R6, fil dédié au SH-2 esclave et son sous charge

Départ deepeel `fa30b56f`, m0boy `14854692` ; changement m0boy `57b5cfda`.
Travail dans les worktrees `m0boy-r4`/`memscan-r4`, build
`/run/media/m/Windows/nights/br/plan/m0-r4`.

- `SATURN_SLAVE_THREAD` : fil pthread dédié à `port_slave_body`, soumission
  mutex/condition à chaque `port_slave`, compteurs
  `port_slave_thread_jobs`/`port_slave_thread_id` ; option OFF par défaut,
  cible `saturn_r6_test` compilée avec. Le fil maître attend la fin de
  chaque tâche : sérialisation déterministe, pas de recouvrement.
- `saturn_r6_rows.py` : SH-2 maître/esclave avec journal M1/S1/M2/S2/M3 et
  boîte aux lettres ; 4 régions SH, 77 instructions, 20 entrées ; tâche
  68000 son `7007 5200 11C0 2000 60F8` traduite (port_sound.c : 1 programme,
  1 région, 4 instructions) et `sat68k_holds(0x1000)` vrai ; CDDA/SCSP
  EXTS0 (slot 16 route `0xE0`, volume `0x0F`) pour des échantillons non nuls.
- `saturn_r6` (4 exécutions : 2 sans charge, 2 avec 2 fils burner) :
  journal identique `00004D31 00005331 00004D32 00005332 00004D33`, boîte
  `12345678`, `600D`, `D0D0`, octet son `A5`→`80`, 264 tâches sur le fil
  esclave, identifiant distinct du principal, 737 échantillons, empreinte
  `8c4a221ed8a82d87` sur gauche et droite, 0,0030–0,0043 s, aucun blocage.
- Régressions et équivalents : 8/8 verts (`saturn_r6`, `saturn_fn`,
  `saturn_dev`, `saturn_sync`, `saturn_wait`, `saturn_port_cuts`,
  `saturn_dsp_port` 24 programmes DSP ×3 000 échantillons identiques à
  l'interpréteur, `saturn_sound_cpu`). Limites : pas de parallélisme
  simultané ni gain mesuré (charge sans effet notable sur 3–4 ms), son/DSP
  encore sur le fil maître, tâches synthétiques seulement.

```sh
ctest --test-dir /run/media/m/Windows/nights/br/plan/m0-r4 \
  -R '^(saturn_r6|saturn_fn|saturn_dev|saturn_sync|saturn_wait|saturn_port_cuts|saturn_dsp_port|saturn_sound_cpu)$' \
  --output-on-failure -j1 --timeout 60
```

Prochaine action R7, identité du code dynamique et replis signalés.

## 28 décembre 2026 · R7, cibles indirectes, replis et rejeu des variantes

Départ deepeel `0a5957f4`, m0boy `57b5cfda` ; changement m0boy `86062669`.
Travail dans les worktrees `m0boy-r4`/`memscan-r4`, build
`/run/media/m/Windows/nights/br/plan/m0-r4`.

- Runtime/émetteur : `port_resolve_fn` pour les appels indirects et
  directs non uniques, compteur `port_indirect_calls` ; compteurs de
  replis (`fallbacks`, `fb_variant/noregion/unknown/call`), mode
  `SATURN_PORT_STRICT` (`strict_failed`, premier repli imprimé) ;
  `saturn_port_flush_misses()` ; les runs `interp_only` ne versent plus
  dans `SATURN_PORT_MISS`.
- `saturn_r7` : normal OBS 1/2, directs=1, indirects=1, dispatcher=0,
  replis=0 ; variante `MOV #7` au même PC 0x06030300 : OBS 7/2, directs=0,
  indirects=1, dispatcher=1, replis=3, strict=1 ; diagnostic égal au run
  interprète (WRAM/PC/R0) ; cible inconnue 0x06030500 : OBS 1/9, replis=3,
  strict=1 ; miss.txt = 4 rangées (0x06030300/02, 0x06030500/02).
- `saturn_r7_replay` : l'émetteur sur `r7/rows.txt` + `miss.txt` donne
  2 images, 6 régions, 25 instructions, 10 entrées, 1 patch (`case 0xe001u`
  et `case 0xe007u`) ; rejeu compilé : variante 7/2 native (directs=1,
  indirects=1, replis=0, strict=0), cible 0x06030500 devenue native (1/9,
  indirects=1, replay=0, strict=0), nouvelle cible 0x06030600 toujours
  signalée (replis=3, strict=1).
- Régressions ciblées : 10/10 vertes (`saturn_r7`, `saturn_r7_replay`,
  `saturn_r6`, `saturn_fn`, `saturn_dev`, `saturn_sync`, `saturn_wait`,
  `saturn_port_cuts`, `saturn_dsp_port`, `saturn_sound_cpu`).

```sh
ctest --test-dir /run/media/m/Windows/nights/br/plan/m0-r4 \
  -R '^(saturn_r7|saturn_r7_replay|saturn_r6|saturn_fn|saturn_dev|saturn_sync|saturn_wait|saturn_port_cuts|saturn_dsp_port|saturn_sound_cpu)$' \
  --output-on-failure -j1 --timeout 60
```

Limites : comptage par instruction interprétée, orchestration de campagne
non automatisée sur jeu complet, strict non relié à un échec applicatif
global, variantes synthétiques seulement. Prochaine action R8, tentative
de jeu complet et mesure honnête des écarts.

## 28 décembre 2026 · R8/R9, essai de jeu complet et généralisation non satisfaits

Départ deepeel `600e8a67`, m0boy `86062669`. Profil utilisé :
`/run/media/m/Windows/nights/nightscov/full/code-19490-7f340c36b000.partial.cov`
(64 002 lignes, 3,9 Mo) + `targets/saturn/games/nights.edits`.
Émission dans `/tmp/opencode/r8probe` : 3 images, 1 255 régions,
68 016 instructions, 11 199 entrées, 12 parties, 4 patches, 663 appels
directs, 17/39 édits ; attentes 75 blocs, 11 boucles, 1 délai,
121 non reconnues.

```sh
cmake -S /run/media/m/Windows/nights/plan/m0boy-r4 \
  -B /run/media/m/Windows/nights/br/plan/m0-r8 -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTS=OFF -DSATURN_LTO=OFF \
  -DM0BOY_LTO=OFF -DSATURN_PORT_DIR=/tmp/opencode/r8probe \
  -DSATURN_NATIVE_SYNC=ON
cmake --build /run/media/m/Windows/nights/br/plan/m0-r8 --target saturn_host -j1
saturn_host "$cue" --bios-hle us-1.00a --mute --nvram /tmp/opencode/r8c.nvram \
  --pads /tmp/opencode/r8_300.pads --dump /tmp/opencode/r8c.ram
```

Résultat 300 trames d'entrée nulle : arrêt trame 186, 88 833 890 cycles,
147 IRQ, 8 172 commandes CD, 1 049 312 aiguillages dont 295 050 interprétés
(28,1 %), 848 583 lectures et 699 101 écritures lentes, 73 écritures de
code, 276 activations, 15 abandons de région, 51 636 tranches, soupape
31 fois (0x06007072 ×12, 0x0600704c ×7, 0x060071ea ×4), 549 instructions
manquantes. Essai strict 20 trames : premier repli raison 4 à 0x06000794,
14 191 aiguillages / 536 interprétés, soupape 0x06004024. Le
`Nights...cue.found.code` créé à côté du CUE a été supprimé ; dumps et
NVRAM sont restés dans `/tmp`.

R8 est déclaré **non satisfait** : aucune validation démarrage à froid,
menus, niveaux, transitions, échec, fin, sauvegarde et reprise ; zéro
interprété/zéro repli non atteint ; profil partiel seulement ; mode
fidèle non comparé. R9 est **non commencé** : disque WipEout présent
hors dépôt mais aucun profil/build/contrôle du second titre. Aucun
changement de code pour R8/R9 ; seuls les 10 tests synthétiques R2–R7
restent verts.

## 28 décembre 2026 · relecture de R4 à R7 avant publication

12 tests ciblés m0boy réussis après rebase. R5 (appels directs) change le C généré de tout port : NiGHTS a été
généré par l'ancien et le nouveau générateur (même profil, mêmes entrées nulles, 6000 trames). Image finale
identique, 14 532 interruptions des deux côtés, 4 octets de RAM différents (11 à la trame 600), 7 cycles d'écart :
un décalage de temps du port, non une divergence qui grandit. Sans jeu à la manette ni comparaison au mode fidèle.
Limites relevées : `SATURN_SLAVE_THREAD` (désactivé) n'apporte aucun parallélisme ; sous `SATURN_NATIVE_SYNC`, une
fin de DMA en attente n'est pas dans l'état sauvegardé.

## 28 décembre 2026 · Sega Rally, étape 0 — audit statique

[Plan permanent, commandes et empreintes](PLAN-SEGA-RALLY.fr.md). Lecture de
m0boy `1c1ed20c` et deepeel `2cdf12db` via `git show`. Trois fichiers du projet
généré identiques par `cmp` aux sources examinées. Vérification des entrées par
`sha256sum`. Le parcours VDP1 est partagé et le fichier GPU est écrit à taille fixe.
Pas de rejeu ni de nouveau verdict visuel. Campagne intacte. Pause avant la
constitution des captures de référence à l’étape 1.

## 28 décembre 2026 · Sega Rally, étape 1 — témoins de course

[Plan et recette du témoin](PLAN-SEGA-RALLY.fr.md). Données sous
`output/rally-step1.zRm4` (ignoré), sans écriture dans la campagne. Exécutable
fourni, SHA-256 `5b04847eeb8c94015974ca5bd34a5288b49870cc94e05854a8518057ecd548c3`.
Référence vidéo m0boy `1c1ed20c`. Arbre memscan `ee9f2fa6`, sources de
`desync` et du producteur Saturnus identiques à `2cdf12db` avant ajout du
convertisseur. Utilisation du binaire local `build/deepeel` (SHA-256
`55e7fc0866e315fc6395399e42c93569f7bd388d18f7d975b2f007000b0ba78e`).
Pas de recompilation du jeu. Sans périphérique /dev/dri, SDL hors écran,
son factice et Vulkan. Le premier essai sous le nom game.chd a échoué à
l’ouverture du cache. Un lien par essai portant le nom complet du CHD permet
de lire le cache et de confiner les profils à la sortie.

Les 45 120 octets donnent 5 640 entrées numériques, sans attente, appliquées
avant chaque trame. Premier Start à la trame 434 (origine 1). La sauvegarde
DPSATNV v1 est acceptée à chaque lancement. Ses 32 Kio utiles correspondent
au formatage de Saturnus, réglages SMPC nuls, horloge au 01/01/1994 à 00:07:13 UTC.
Le convertisseur SAT1 testé restitue les mêmes octets que les bandes utilisées
avec 0 et 600 trames neutres. Saturnus 2.2.1 utilise le CUE multi-pistes du
cache du CHD européen, détection automatique de région et BIOS US 1.00a.

Commandes depuis memscan, avec les scripts locaux conservés dans le dossier
de mesure. Les répertoires de sortie des scripts de rejeu doivent être neufs.
`pack.c` encapsule les PPM en DSY4 (image RGB888 et dimensions) et DSC1
(RGB565) sans effectuer de comparaison.

```bash
r=$PWD/output/rally-step1.zRm4
bash tools/saturn_ref/build.sh "$r/satref"
gcc -O2 -Idesync/include "$r/pack.c" build/desync/libdsy4.a -lzstd -pthread -o "$r/pack"
python3 tools/saturn_ref/test_window_pads.py
for i in 0 600; do
  python3 tools/saturn_ref/window_pads.py /run/media/m/Windows/nights/rally/race.{pads,nvram.start} "$r/check$i.sat1" --lead-in "$i"
done
cd "$r"
bash replay.sh c
bash replay.sh d
bash repeat.sh
bash boot.sh boot
bash ref.sh ref0 0
bash start-ref.sh start600 600
bash late-native.sh finish
bash late.sh ref600 600
for i in 0 600; do cmp "check$i.sat1" "ref$i/race.sat1"; done
bash pack.sh boot ref0 start600
../../build/deepeel desync screens boot.scr ref0.scr --range 48 --window 8 --pct 2 --tol 8
../../build/deepeel desync screens boot.scr start600.scr --window 8 --range 48
bash compare.sh
```

`deepeel desync c.dsy d.dsy --domain image` et son équivalent sur
`cgpu.dsy` et `dgpu.dsy` donnent chacun 19/19 images identiques. Contrôle
ponctuel, sans conclusion sur les trames intermédiaires. Le logiciel fournit
352 × 256 en course et le fichier GPU 320 × 224. Les quatre tests du convertisseur
passent. Sans préambule, les images de démarrage échantillonnées tous les 25
pas de 100 à 450 concordent en RGB565 avec 700 à 1050, puis l’appariement
échoue au seuil de 2 % des cellules et à la tolérance 8.

Avec 600 trames neutres, `boot600.log` donne 51/64 échantillons communs
aux seuils par défaut. Décalages observés +600, +625, +600. Dernier segment
natif 775–1525, puis aucun calage de 1550 à 1675 sur cet échantillon.
Premier essai tardif interrompu à 5059 (code 143), relancé à paramètres
identiques avec `feed2` et `ref2.log`, terminé à 6240. Les contrôles de
lecture DSY par comparaison de chaque fichier avec lui-même comptent
64 images pour `finish.dsy` et 841 pour `ref600.dsy`.

`bash compare.sh | tee comparison.log` teste les 30 images natives 5000–5145
au pas de 5 contre chaque phase au même pas de Saturnus 5400–6240, par
`deepeel desync screens last.scr subset.scr --window 6 --range 160`.
Aucun segment commun aux seuils par défaut. Ce résultat ne permet pas
de juger l’ordre des primitives. Repères de piste et de barrières inscrits
au plan à partir de `deepeel desync image finish.dsy 5080-5130:5 'barriere-%u.ppm' --width 352 --height 256`
et des extractions natives de la ligne droite. Pause dans l’étape 1.
Reprendre le calage autour de 1300–1700 avant toute correction graphique.

### 28 décembre 2026 · Sega Rally, étape 1 — calage trame par trame

Même paire de travail `ee9f2fa6` / `86d78b47`, mêmes exécutables deepeel et
natif vérifiés par SHA-256, Saturnus du dossier précédent
(`ff2ef699f0b42f4acb32de5883207e332dc8ec463f9d2280f4ee5978c07c01a4`).
Même recette hors écran, NVRAM recopiée à chaque lancement, 600 trames
neutres côté Saturnus. Premier lot sous /tmp, quota atteint pendant la
conversion, conversion ref refaite puis transfert sur le disque Windows.
Suite et nouvelles traces directement sur ce disque hors campagne.

Scripts conservés sous `/run/media/m/Windows/nights/rally-step1-xZtb`.
Pour reproduire, utiliser un dossier neuf par lot avec les scripts, pack
et satref du dossier de mesure. Le second lot collecte tous les n1*.
Commandes de mesure puis de lecture depuis le dossier consolidé :

```bash
bash run.sh
bash extend.sh
bash check.sh
d=/home/m/dev/memscan/build/deepeel
for a in native ref native2 ref2; do "$d" desync "$a.dsy" "$a.dsy" --domain image; done
for s in '' 2; do
  for n in 24 60; do "$d" desync screens "native$s.scr" "ref$s.scr" --window "$n" --range 160; done
done
bash compare-check.sh >check.log 2>&1
```

Les quatre contrôles de lecture comptent 401, 501, 256 et 342 images.
Sur 1300–1700 contre 1850–2350, fenêtre 60, 319/401 communes, décalage
+601 jusqu’à 1411, trou puis +608 à partir de 1484, +607 à 1586, +608
en fin de plage. Fenêtre 24, 292/401. Extension 1701–1956 contre
2309–2650, 177/256 et 220/256 respectivement pour 60 et 24. Les deux
fenêtres indiquent +607 sur 1817–1875. Dès 1876 les résultats deviennent
fragiles. Seule la fenêtre courte retrouve 1900–1940. Le segment final
1948–1956 à +605 ne contient que neuf images dont huit non identiques.

Avec `--window 24 --range 160 --pct 2 --tol 8`, dernière image commune
1584, aucune sur le second lot. Contrôle du rejeu instrumenté :

```bash
./pack repeat.dsy repeat.scr ncheck/race-sw*.ppm
./pack sample.dsy sample.scr native/race-sw{1525,1550}.ppm native2/race-sw1956.ppm
"$d" desync sample.dsy repeat.dsy --domain image
"$d" desync evdiff port2.ev oracle2.ev --kinds sector --align
```

3/3 identiques. Écarter les premières traces nlog/elog et events.log
(quota). Seuls ncheck/echeck et check.log font foi. Le convertisseur
local convert.py encode les événements en DRP1 et evlog sans comparaison.
Trame native en cours +1, référence −600, un tick par trame. Chaque bloc
DSY contient le nombre puis huit places de 32 bits petit-boutistes.
À 1300 les premières FAD sont 0x42a et 0x429. Après saut du premier
événement Saturnus, evdiff signale un tick d’écart à 0x42c puis un écart
de contenu à 1323 contre 1326 (0x471 contre 0x1c14). Vérifier que les
deux sondes incluent les mêmes phases de lecture et de recherche.
Sur 498 écritures de commande INTBACK appariées, premier écart à 1343
contre 1346, maximum absolu sept trames. La sonde REF_SMPCLOG enregistre
l’écriture avant exécution. Elle ne fournit ni la lecture effective
(IREG[1] & 8, InputLagged) ni les octets publiés. Le producteur DSY du
port fourni est hors fenêtre et ne propose pas ces domaines. Adaptateur
à compléter avant attribution causale. Pause en étape 1.

### 28 décembre 2026 · Sega Rally, étape 1 — sondes INTBACK et livraison CD

Base ee9f2fa6 / 86d78b47, projet généré de camp2 lu seul, objets Saturnus
waterbox locaux. Diagnostic f982f3df. Scripts et résultats conservés dans
`output/rally-io`. Reproduction dans un dossier vide sans espaces, depuis le dépôt :

```bash
w=$(mktemp -d)
cp output/rally-io/*.sh "$w/"
cd "$w"
bash build.sh
bash run.sh
bash compare.sh 1250 >check.log 2>&1
d=/home/m/dev/memscan/build/deepeel
"$d" desync evdiff p.ev r.ev --from 1584 --kinds report
/tmp/rally.xZtb/pack repeat.dsy repeat.scr port/race-sw*.ppm
"$d" desync /run/media/m/Windows/nights/rally-step1-xZtb/sample.dsy repeat.dsy --domain image
```

NVRAM de départ recopiée, 600 neutres, décalages +1 et −600, ordre
forcé désactivé. Les trois images natives 1525, 1550, 1956 restent identiques.
Le patch appliqué sur copies reproduit les trois sources instrumentées (cmp).

Sur 1250–1956, 546 livraisons CD appariées sans différence de contenu.
La divergence de FAD à 1323 disparaît avec la sonde avant incrément.
Première différence temporelle à 0x1c14, 1325 contre 1326, maximum sept
trames. Les 498 demandes appariées commencent à 1343 contre 1346.
Après alignement initial de trois trames, premier écart résiduel à
1424 contre 1428. Par rang, après 176 rapports, 1627 neutre contre
1634 bouton B actif. À trame égale dès 1584, 373 rapports identiques
jusqu’à 1956. Cela exclut un écart des octets publiés sur cet intervalle.
La phase de jeu à laquelle ils sont consommés reste à mesurer.
Pas de paire en course validée, aucune conclusion sur l’ordre VDP1.
Pause en étape 1.

### 28 décembre 2026 · Sega Rally, étape 1 — recherche CD et transitions

Base f982f3df / m0boy 86d78b47, diagnostic 4ca3b021. Même projet camp2
lu seul et mêmes objets waterbox locaux. Scripts, exécutables et traces
sur le disque Windows hors campagne. NVRAM recopiée, ordre forcé désactivé,
600 neutres, natif 1956 et Saturnus 2650. Commandes de reproduction
dans une copie neuve des scripts, en adaptant w dans check.sh :

```bash
w=/run/media/m/Windows/nights/rally-seek-g0de
(cd "$w" && bash build.sh && bash run.sh && bash probe.sh)
TMPDIR="$w" cmake --build build --target deepeel -j3
python3 tools/saturn_ref/test_io_events.py
(cd output/rally-seek && bash check.sh >check.log 2>&1)
s=/run/media/m/Windows/nights/rally-step1-xZtb
for n in '' 2; do
  build/deepeel desync screens "$s/native$n.scr" "$s/ref$n.scr" --changes --range 160 --pct 50
done
```

Liaison réussie après saturation du quota de /tmp, test Python réussi.
Patch essayé sur copies, saturn_cd.c identique à la sonde de port2.
Sur 1250–1956 (+1, −600), evdiff compare séparément les classes.
Pour la première recherche de 0x1c14, début 1323 des deux côtés,
sortie 1325 des deux côtés, livraison 1325 contre 1326. Le contrôle
supplémentaire --tshift 1 sert uniquement à afficher les premières
paires égales via leurs numéros de trame bruts. Le port remplit dès
expiration, Saturnus attend le prochain événement de lecture. La nouvelle
commande de même cible arrive à 1338 contre 1340. Les 546 livraisons
concordent en contenu, 320 diffèrent en temps, maximum sept trames.
Les 373 rapports restent identiques à partir de 1584 avec 600 neutres.

Sur les captures continues précédentes, grille 30×20 et tolérance 24,
premier changement après 1584 au seuil de 25 % à 1649 (25,50 %)
contre 2260 (29,17 %). À 50 %, première rupture à 1653 contre 2261
(82 % et 86,67 %), puis 1789 contre 2390 (57,33 % et 57,67 %).
Ces repères suggèrent +608 puis +601. Décaler seulement les traces
Saturnus de −608 ou −601 donne un premier rapport B actif contre neutre
à 1626 ou 1633 respectivement. Aucun rejeu avec bande modifiée ici.
Ces transitions ne prouvent pas une scène commune en course. Pause en étape 1.

### 28 décembre 2026 · Sega Rally, étape 1 — huit neutres avant B

deepeel 4ca3b021, m0boy 86d78b47. Saturnus repris de rally-seek-g0de,
natif inchangé (port2 et captures rally-step1-xZtb). Script replay.sh
conservé avec la capture. Reproduction depuis le dépôt dans un dossier neuf :

```bash
w=/run/media/m/Windows/nights/rally-pad-jo6z
n=$(mktemp -d /run/media/m/Windows/nights/rally-pad-XXXX)
cp "$w"/{satref,pack,pack.sh,replay.sh} "$n/"
(cd "$n" && REF_PERLOG=1 REF_SECDELIV=1 REF_SEEKLOG=1 bash replay.sh ref8 600 && bash pack.sh ref8)
python3 tools/saturn_ref/test_window_pads.py
python3 tools/saturn_ref/test_io_events.py
(cd output/rally-pad-jo6z && sed "s|^w=.*|w=$n|" check.sh | bash >check.log 2>&1)
```

Cinq tests réussis. Bande SAT1 vérifiée identique à la précédente
avec 16 octets nuls insérés à l’octet 4478 (origine zéro). Premier B
à 2242 au lieu de 2234. À temps Saturnus égal sur 1850–2556, evdiff
retrouve le premier écart de rapport à 2234 et les mêmes 8 commandes,
9 sorties de recherche et 546 livraisons CD aux mêmes trames.
Contre le natif à +608, 373 rapports identiques de 1584 à 1956.

ref8.dsy et ref8.scr couvrent 2180–2650. Après échec d’écriture du
découpage dans /tmp, lots recréés sous output. Grille 30×20, tolérance
24, range 160. Premier lot partiel utilisé uniquement pour les transitions.
À 50 %, 1653/2261 (82 et 86,67 %) puis 1789/2398 (57,33 et 57 %).
La seconde rupture recule de huit trames, la première reste fixe.
À 25 %, screens rapproche 1701–1788 à +608 puis 1789–1956 à +609,
sans image identique. À 5 %, 235/256 dont des segments à +607,
à 1 % seulement 22/256. Le contrôle strict entre les deux rejeux
Saturnus sur 2309–2650 ne trouve aucun segment. Aucun calage fixe
validé en course. Pause en étape 1 avant le changement à 2604.

### 28 décembre 2026 · Sega Rally, étape 1 — transition 1995/2604

deepeel 4ca3b021 puis 19c02a48, m0boy 86d78b47. Rejeu isolé
avec host2 de rally-seek-g0de, satref et bande de rally-pad-jo6z
(SAT1 identique par cmp). Scripts conservés. Depuis le dépôt :

```bash
w=/run/media/m/Windows/nights/rally-next-qHan
n=$(mktemp -d /run/media/m/Windows/nights/rally-next-XXXX)
cp "$w"/{run.sh,boot.sh,replay.sh,host2,satref,pack,pack.sh} "$n/"
(cd "$n" && bash run.sh)
export TMPDIR=$PWD/build
(cd build && make -f desync/CMakeFiles/libdesync.dir/build.make desync/libdesync.a -j4 &&
 sed 's/-flto=auto/-flto=4/;s/-o deepeel /-o rally-check /;s|dependency-file=CMakeFiles/deepeel.dir/link.d|dependency-file=rally-check.d|' CMakeFiles/deepeel.dir/link.txt | bash)
python3 desync/tests/desync_screens.py build/rally-test
python3 tools/saturn_ref/test_window_pads.py
python3 tools/saturn_ref/test_io_events.py
(cd output/rally-next-qHan && sed "s|^w=.*|w=$n|" check.sh | bash >check.log 2>&1)
(cd output/rally-pad-jo6z && ../../build/rally-check desync screens /run/media/m/Windows/nights/rally-step1-xZtb/ref2.scr tmp.*/ref2.scr --range 160 --tol 0 --pct 0)
```

Quota /tmp atteint, liaison séparée dans build. rally-test lance
rally-check desync. Tests synthétiques réussis. Correction générique
de screens : au seuil zéro, deux grilles égales sont acceptées.
Un segment ne peut plus débuter avant B (ancien affichage 4113–2807
à 5 %). Le contrôle des bandes différentes sur 2309–2650 reste sans
segment. À bande égale, les 85 images Saturnus 2566–2650 concordent
dans screens et dans le domaine image de desync.

native3.dsy et ref3.dsy, 1957–2200 contre 2566–2850. evdiff report
(+1, −608) donne 617/617 de 1584 à 2200 dont 244/244 sur le nouveau
lot. Grille 30×20, tolérance 24, range 160. Seule transition à 25 %
à 1995 (33,17 %) contre 2604 (33,67 %). 244/244 à +609 au seuil
de 25 %, aucune identité exacte. À 10 %, passage à +607 dès 2171.
À 5 et 1 %, 1957–1958 hors segment, 1959–2200 à +607 avec deux
écarts, soit 240/244. La fenêtre débute trop tard côté Saturnus
pour tester +607 dès 1957. Pause avant validation en course.

### 28 décembre 2026 · Sega Rally, étape 1 — entrées autour de 2171

deepeel 19c02a48 (rally-check existant), m0boy 86d78b47.
Volume Windows démonté, authentification requise. Contrôle local des
traces précédentes, sans nouveau rejeu. Les événements report ont t=f.
La référence est déjà ramenée à +608, donc i=−1 teste +609 et i=1 teste +607.

```bash
python3 desync/tests/desync_screens.py build/rally-test
python3 tools/saturn_ref/test_io_events.py
cd output/rally-next-qHan
../../build/rally-check desync old.dsy new.dsy --domain image
for i in -1 0 1; do
  awk -v i="$i" '{f=substr($2,3)+i; $2="f="f; $3="t="f; print}' r.ev > "shift$i.ev"
  for start in 2141 2171; do
    ../../build/rally-check desync evdiff p.ev "shift$i.ev" --kinds report --from "$start" --context 1
  done
done
```

Tests réussis, 85 images Saturnus identiques. À +608, 60/60 rapports
identiques depuis 2141 et 30/30 depuis 2171. À +609, premier écart
à 2160 puis à 2171 sur la seconde fenêtre. À +607, respectivement
2161 et 2172. Le passage visuel à +607 au seuil de 10 % ne justifie
donc aucun décalage des entrées. Images natives continues indisponibles
localement pour refaire le contrôle visuel. Pause avant extension à 2450.

### 28 décembre 2026 · Sega Rally, étape 1 — recouvrement 2141–2200 et extension à 2450

deepeel 19c02a48, m0boy 86d78b47, mêmes exécutables que rally-next-qHan.
Après remontage du volume Windows, rejeu hors campagne sous rally-align-I0Wp.
Commandes depuis le dépôt, avec le script de contrôle conservé dans output :

```bash
(
set -eu
cd /run/media/m/Windows/nights
n=$(mktemp -d "$PWD/rally-align-XXXX")
echo "$n"
cp rally-next-qHan/{boot.sh,replay.sh,host2,satref,pack,pack.sh} "$n/"
sed 's/2566/2748/g;s/2850/3100/g;s/1957/2141/g;s/2200/2450/g;s/native3/native4/g;s/ref3/ref4/g' rally-next-qHan/run.sh > "$n/run.sh"
cd "$n"
bash run.sh
cmp ref4/race.sat1 ../rally-pad-jo6z/ref8/race.sat1
)
python3 tools/saturn_ref/test_window_pads.py
python3 tools/saturn_ref/test_io_events.py
python3 desync/tests/desync_screens.py build/rally-test
(cd output/rally-align-I0Wp && bash check.sh >check.log 2>&1)
```

Bande identique par cmp, tests réussis. desync --domain image confirme les
60 images natives et les 103 images Saturnus de recouvrement à l’identique
entre rejeux du même moteur. io_events.py (+1, −608, 1250–2450) puis
evdiff --kinds report --from 1584 donnent 867/867, dont 310/310 depuis 2141.

desync screens sur native4.scr et ref4.scr (310 contre 353, grille 30×20,
tolérance 24, --range 160 --changes --pct 25 puis 10, 5 et 1).
Contrôle fixe avec --range 0 --window 10 sur les 60 premières images
contre trois extraits Saturnus commençant à 2748, 2749 et 2750.
À 1 et 5 %, seul +607 donne un segment (60/60, aucune identité exacte).
Sur le lot entier, +607 fixe et recherche libre donnent une dernière image
rapprochée à 2210 (1 %) et 2212 (5 %). À 25 % en recherche libre,
252/310, trou à 2227–2271. Cinq transitions Saturnus à 2882, 2884,
2886, 2888 et 2890, aucune native à ce seuil. À 10 %, cinq pics natifs
à 2273, 2275, 2277, 2279 et 2281 (19,33 à 22,33 %), soit un décalage
possible de +609 à contrôler. Aucune conclusion sur le rendu en course.

### 28 décembre 2026 · Sega Rally, étape 1 — rupture à 2211

deepeel 19c02a48, m0boy 86d78b47, captures rally-align-I0Wp inchangées.
Reconstitution des extraits SCR depuis les PPM des mêmes captures.
Le script local régénère les DRP avant chaque ingest qui les consomme.

```bash
cd output/rally-align-I0Wp
bash focus.sh >focus.log
bash focus.sh >repeat.log
cmp focus.log repeat.log
```

Résultats reproduits. Sur 2190–2300, desync screens --range 0 --window 4
--changes, grille 30×20, tolérance 24, décalages +607 à +611. Seul +607
donne un segment à 1 % (jusqu’à 2210) et à 5 % (jusqu’à 2212).
Sur les paires isolées, 2211 passe à 5 % pour +607 et +608, à 1 %
pour aucun des cinq décalages. À +609 les pics de changement de
2273 à 2281 par pas de deux coïncident avec ceux de 2882 à 2890.
Pour chacune des cinq paires, screens sur une image échoue à 35 %
et passe à 40 %. Aucun des cinq décalages ne passe à 30 % sur
ces pics. Cette cadence commune ne valide donc pas un calage à +609.

Sur 2190–2450, io_events.py (+1 et −608, plage 1250–2450) puis
desync evdiff --from 2190 donnent 261 demandes poll et 261 rapports
report identiques. Avec --seek, desync ingest puis desync --domain
sur secdeliv, seekcmd et seekplay donnent 261 trames identiques par
domaine, sans événement apparié. Ce contrôle ne tranche pas les effets
des lectures antérieures. Aucun changement de moteur.

### 28 décembre 2026 · Sega Rally, étape 1 — WRAM de 2190 à 2220

deepeel 19c02a48, m0boy local 86d78b47, projet généré camp2 et objets
rally-seek-g0de inchangés. host2 n’ouvre le flux DRP1 que hors fenêtre.
Dans une copie locale, probe.sh recompile saturn_window.c et relie les
objets existants. Appel à saturn_desync_frame juste après capture_frames,
après saturn_run et avant present. Côté Saturnus, SATREF_RAMDIR après
FrameAdvance et la capture PPM. WRAM haute de 1 Mio en ordre Saturn,
trames 2798–2828 renumérotées de −608 à l’ingestion. Aucun changement
dans le projet généré. Scripts locaux à recopier dans un dossier vide
pour rejouer depuis la racine du dépôt.

```bash
python3 tools/saturn_ref/test_window_pads.py
python3 tools/saturn_ref/test_io_events.py
n=$(mktemp -d "$PWD/output/rally-ram-XXXX")
cp output/rally-ram-UgX0/{native,probe,reference,check,io}.sh "$n/"
cp /run/media/m/Windows/nights/rally-align-I0Wp/{boot.sh,replay.sh,satref,host2} "$n/"
cd "$n"
bash reference.sh
bash probe.sh
bash io.sh >io.log
bash check.sh >check.log 2>&1
bash check.sh >repeat.log 2>&1
cmp check.log repeat.log
../../build/rally-check desync n.dsy r.dsy --domain wram --from 2210 --baseline --persist 3 --until 2220 --show 1000 >persist.log
awk '/since f2211 /{s+=$5} END{print s}' persist.log
```

Résultats dans output/rally-ram-UgX0. Cinq tests Python réussis.
Bande identique à ref8. Sans journal CD Saturnus, io.sh limite la copie
locale du convertisseur à poll et report. evdiff confirme 31/31 de chaque.
desync --domain image confirme les 31 images de chaque moteur contre
rally-align-I0Wp. Deux analyses identiques.

À 2190, 33 857 octets diffèrent déjà. Après masquage de ces octets,
1 088 écarts à 2191. Avec 2210 comme référence initiale, 1 795 nouveaux
écarts à 2211, dont 866 persistent jusqu’à 2213 et 147 jusqu’à 2220
(85 plages regroupées, première +c106d..+c1079). À 2220, 736 octets
diffèrent depuis au moins trois trames, toutes dates de début confondues.
La première plage est ordonnée par adresse. Elle ne désigne ni la première
écriture ni une cause établie de la rupture vidéo.

### 28 décembre 2026 · Sega Rally, étape 1 — changements WRAM

Même témoin camp2 et Saturnus que rally-ram-UgX0. deepeel 19c02a48
puis diagnostic 8971642d, m0boy local 86d78b47. Les tests d’ascendance
2cdf12db et 1c1ed20c échouent sur les arbres locaux. Mesure sur les
objets historiques conservés, aucune modification du moteur.

```bash
python3 tools/saturn_ref/test_write_events.py
n=$(mktemp -d "$PWD/output/rally-write-XXXX")
cp output/rally-write-ldnO/{*.sh,watch.gdb,host2,satref} "$n/"
cd "$n"
REF_WATCHW=060c106c:e bash reference.sh
DEEPEEL_SAT_WATCHW=060c106c:14 bash probe.sh
sed 's/ -s watched/ -s traced/' debug.sh | bash
../../build/rally-check desync ingest d.drp d.dsy
../../build/rally-check desync n.dsy d.dsy --domain wram
bash check.sh >check.log 2>&1
bash io.sh >io.log
bash compare.sh >diff.log
```

Deux tests réussis. Sonde d’environnement absente du port. GDB sur
copie locale après 2189, quatre mots alignés 060c106c–060c107b,
trame native +1, Saturnus −608. WRAM identique avec et sans GDB
sur 31 trames. Images des deux rejeux identiques aux témoins respectifs,
31 polls et rapports concordants. Les 64 changements natifs viennent
du maître f9411, PC de bloc et PR 06018bb0, aucun changement DMA
observé. Saturnus donne les PC 06018bbc/bbe/bc0/bc2 et ce même PR.
Les stores sans changement échappent à GDB.

evdiff --no-pc après --schedule, 60 changements appariés par rang,
36 décalés de 1 à 2 trames, premier à 2193/2192. Quatre changements
natifs sans paire en fin de comparaison. Dès 2190, premier mot
004d0006 contre 004a0006. --align retrouve deux mots égaux à 2194
puis 005afffc contre 0059fffc. À 2211, ff7efffa contre 00310004
à +607 et 002f0003 à +609. À +608 le prochain changement Saturnus
est à 2212. Une différence de cadence précède la rupture, sans établir
la cause des valeurs différentes ou du désaccord vidéo.

### 28 décembre 2026 · Sega Rally, étape 1 — sources de 06018bb0

deepeel 8971642d puis 7284b86e, mêmes objets camp2, m0boy local
86d78b47 et Saturnus 2.2.1. Les scripts locaux de output/rally-src-2Vz6
recompilent des copies de port_code_31.c et ss.cpp. PR 06018bb0,
premier store à 060c106c. Au port, après les quatre lectures et avant
les stores, trame +1. Chez Saturnus, au premier store, trame −608.
Chaque événement operand donne dans pc le PR commun, dans a le pointeur
r10 à r13, dans b son rang 0 à 3 et dans v le registre r0 à r3.
Un tick vaut une trame. Le bloc copie ces mots directement à r7+12..24.

```bash
(
 cd build
 cc -O2 -I../desync/include -c ../desync/src/desync/evdiff.c -o rally-ev.o
 sed 's|-Wl,--dependency-file=[^ ]*|rally-ev.o|;s/-o deepeel /-o rally-src /;s/-flto=auto/-flto=4/' CMakeFiles/deepeel.dir/link.txt | bash
)
python3 desync/tests/desync_evdiff.py build/rally-src desync
n=$(mktemp -d "$PWD/output/rally-src-XXXX")
cp output/rally-src-2Vz6/*.sh "$n/"
cd "$n"
bash port.sh
bash refbuild.sh
bash check.sh >check.log 2>&1
sed 's/--from 2190/--from 2100/' io.sh | bash
for k in n r; do
 ../../build/rally-check desync "$k.dsy" "../rally-write-ldnO/$k.dsy" --domain wram
done
bash compare.sh >diff.log
bash compare.sh >repeat.log
cmp diff.log repeat.log
```

Test synthétique réussi. Même bande ref8, 121 polls et rapports identiques
de 2100 à 2220. Pour chaque moteur, images et WRAM identiques aux témoins
respectifs sur les 31 trames 2190–2220. 244 lectures par moteur, 61 appels.
Les 16 premières lectures concordent. À 2108, r10 vaut 060d8030 des deux
côtés, r0 vaut ffa80000 contre ffa90000. Avec --no-value, les 44 premières
adresses concordent à trame égale. Puis 060d8030 à 2123 contre 060d8100
à 2122. À 2190, 060d80e0 contre 060d8100. La différence de valeur est
donc visible en amont de la copie avant le premier écart de pointeur de
cette fenêtre. L’identité de l’objet source et la cause vidéo restent ouvertes.

### 28 décembre 2026 · Sega Rally, étape 1 — producteur de 060d8030

deepeel 7284b86e et convertisseur f0a7bd85, m0boy local 86d78b47,
même témoin camp2 et Saturnus 2.2.1. Scripts et sorties conservés
dans output/rally-prod-Ly45. Réutilisation de rally-src-2Vz6/code.o.
Sondes dès 2090, trame du port +1 et Saturnus −608. GDB sur le mot
entier pour identifier le bloc, puis copie de port_code_110.c pour
les registres au store haut, y compris les réécritures identiques.
Saturnus observe les stores de la plage dans une copie de ss.cpp.

```bash
python3 -m unittest discover -s tools/saturn_ref -p 'test_*events.py'
n=$(mktemp -d "$PWD/output/rally-prod-XXXX")
cp output/rally-prod-Ly45/{*.sh,watch.gdb} "$n/"
cd "$n"
bash refbuild.sh >build.log 2>&1
bash debug.sh
bash regs.sh >regs.log 2>&1
bash verify.sh >verify.log 2>&1
bash match.sh >match.log
bash inputs.sh >inputs.log
bash inputs.sh >repeat.log
cmp inputs.log repeat.log
d=../../build/rally-src
"$d" desync regs.dsy n.dsy --domain wram
"$d" desync evdiff regport/play.log watched/play.log --kinds operand
"$d" desync evdiff ng.ev rg.ev --from 2108 --kinds rank,reg0
"$d" desync evdiff ng.ev rg.ev --from 2108 --kinds reg1,reg2
python3 -c 'print([(0xfff1104b-2**32)*r>>32 for r in (0x5d486,0x5d126)])'
```

Six tests réussis. Rejeux GDB et Saturnus conformes aux témoins respectifs
sur 31 images, 31 WRAM et 244 lectures. 121 polls et rapports communs.
Le port instrumenté reproduit aussi les 31 WRAM et 244 lectures du port
sous GDB. Deux analyses identiques. Les cinq lectures du mot haut de
2100 à 2108 retrouvent leur producteur dans la même trame. GDB indique
f23839, PC de boucle 060199a8. Bloc de calcul 060199b2, PC Saturnus
rapporté au store haut 060199c8. PR 0601994c et rang par trame concordent
cinq fois. À 2108, rang 3. Ce rang ne prouve pas l’identité de l’objet.

r1 commun aux cinq paires. r2, r3 et r6 diffèrent dès 2100. r3 vaut alors
0005b2a9 contre 0005af70. À 2108, avec r1=fff1104b, r3=0005d486 contre
0005d126 donne exactement −88 contre −87 après multiplication signée et
extraction des 32 bits hauts. Le store de 16 bits écrit ffa8 contre ffa9.
r2 sert au second produit. L’origine de r3 et le lien vidéo restent ouverts.

### 28 décembre 2026 · Sega Rally, étape 1 — avant la division

Même témoin camp2, m0boy 86d78b47, deepeel f0a7bd85 et convertisseur
cca27d39, Saturnus 2.2.1. Les deux tests d’ascendance du plan échouent
sur les arbres locaux. Diagnostic sur les témoins historiques uniquement.
Scripts et captures conservés sous output/rally-div-Rv1o.

```bash
python3 -m unittest discover -s tools/saturn_ref -p 'test_*events.py'
n=$(mktemp -d "$PWD/output/rally-div-XXXX")
cp output/rally-div-Rv1o/*.sh "$n/"
cd "$n"
bash refbuild.sh >build.log 2>&1 & pid=$!
bash regs.sh >regs.log 2>&1
wait "$pid"
bash control.sh
bash compare-reg.sh >all.log
bash filtered.sh >filtered.log
bash even.sh >even.log
```

Neuf tests passent. ref8 identique, 121 polls et 121 rapports concordent
à +608 depuis 2100. Images et WRAM 2190–2220 reproduites pour chaque
moteur. PC Saturnus corrigé de quatre octets. Sur 2100–2108, 260 passages
natifs à 0601998e contre 289 de référence, ces derniers sur trames paires.
Ne pas apparier en continu. À 060199a6 le PC de référence repasse dans
la boucle. Filtrer PR 0601994c, r10=060d8000 ET r11=4 avant le rang 3
par trame. Sans r11, le résultat ne reproduit pas le store précédent.

Sur les cinq trames paires, evdiff confirme r7=ffffff00, r4=060d1030
et les mêmes écritures à +16 et +20 (e0 et zéro à 2100). À +0, r3
issu de [r4+44] diffère cinq fois, 0027500d contre 0027665a à 2100,
00266bb6 contre 00268201 à 2108. r6 issu de [r4+28] diffère aussi
(fffe1e81 contre fffe1e23 à 2108). Après lecture à +28 de r7, les cinq
paires r3 reproduisent celles du store précédent, dont 5d486 contre
5d126 à 2108. L’écart précède donc la division. Le rang et les pointeurs
ne garantissent pas la même génération de données.

### 28 décembre 2026 · Sega Rally, étape 1 — écriture après trois MAC.L

deepeel cca27d39, diagnostic 078d3c99, même camp2, m0boy local
86d78b47 et Saturnus 2.2.1. Témoins historiques hors campagne.
Sorties et scripts dans output/rally-depth-owz2.

```bash
python3 -m unittest discover -s tools/saturn_ref -p 'test_*events.py'
n=$(mktemp -d "$PWD/output/rally-depth-XXXX")
cp output/rally-depth-owz2/{*.sh,watch.gdb} "$n/"
cd "$n"
bash refbuild.sh >build.log 2>&1 & pid=$!
bash debug2.sh
bash writer.sh >writer.log 2>&1
wait "$pid"
bash audit.sh
bash control.sh
bash pair.sh >pair.log
bash pair.sh >repeat.log
cmp pair.log repeat.log
```

GDB nécessite ptrace (premier essai refusé, reprise autorisée dans
watched2). Surveillance dès 2090. Les 3946 changements observés pour
f16782 et PR 0601c734 concordent avec les stores de la copie instrumentée
de port_code_71.c. Cette sonde native est limitée à la boucle 06017e34.
Saturnus observe les deux adresses dans ss.cpp. Même ref8, 121 polls
et 121 rapports concordants à +608. Reproduction des 31 images et WRAM
de chaque moteur, WRAM également identique entre GDB et port instrumenté.
Dix tests passent, deux analyses identiques.

Même sélection qu’au relevé précédent avec r4=060d1030. Sur les cinq
trames paires 2100–2108, les deux mots sont écrits dans la trame de
lecture, au même rang par adresse et PR. À 2108, rang 12, PR 0601c734,
PC 06017e48 (06017e4c brut Saturnus, correction −4). À 060d105c, r5
vaut 00b536fd contre 00b54d48, résultat 00266bb6 contre 00268201.
À 060d104c, r5 vaut 000292fc contre 0002929e, résultat fffe1e81 contre
fffe1e23. Le bloc lit r5 à la destination avant addition. Pour chacune
des dix paires, evdiff confirme que le résultat moins r5 modulo 2³²
concorde. Cela ne démontre pas l’égalité des produits individuels.
L’écart est présent avant cette mise à jour. L’origine vidéo reste ouverte.

### 28 décembre 2026 · Sega Rally, étape 1 — copie avant les MAC.L

deepeel 078d3c99 puis diagnostic a0caaae1, m0boy local 86d78b47.
Même projet camp2, capture Saturnus 2.2.1 ref8 de rally-depth-owz2.
Scripts conservés dans output/rally-copy-P6Qi. Reproduction depuis la racine :

```bash
python3 -m unittest discover -s tools/saturn_ref -p 'test_*events.py'
n=$(mktemp -d "$PWD/output/rally-copy-XXXX")
cp output/rally-depth-owz2/{writer,regs,probe,native,boot}.sh "$n/"
cp output/rally-copy-P6Qi/{copy,link,pair,verify}.sh "$n/"
cd "$n"
ln -s ../rally-depth-owz2/ref ref
ln -s complete measured
bash copy.sh >run.log 2>&1
bash link.sh
bash verify.sh
```

Le premier lien ne remplaçait pas les objets de la bibliothèque statique.
Seul full de link.sh sert à la mesure. Sondes dès 2090 dans f28982 et à
l’entrée de saturn_poke_ram (valeur complète avant les écritures par octet).
11 tests passent. Les 31 images et WRAM natives 2190–2220 reproduisent
le témoin. 121 polls et 121 rapports concordent à +608. Deux analyses
identiques. Même sélection que précédemment, avec --previous-via reg5.
Sur les cinq trames paires 2100–2108, evdiff confirme pour les deux
destinations les mêmes rangs, âges et pointeurs r4 et r5.

À 2108, rang 12, PR 0601c72c, r4=060d1030 et r5=060d1000.
Le store 06017dd0 (Saturnus −4) copie r2 de +28 à 060d104c,
000292fc contre 0002929e. Le store du slot de retour 06017de0
(RTS à 06017dde) copie r3 de +44 à 060d105c, 00b536fd contre
00b54d48. Saturnus signale ici 0601c72e, conservé brut car le PC
suit le retour. Appariement par destination, PR, rang et trame.
Dans les deux cas, la valeur écrite est celle du registre source.
La sonde ne couvre pas tous les producteurs possibles de WRAM.

### 28 décembre 2026 · Sega Rally, étape 1 — dernière écriture avant la copie

Reprise de la session GPT interrompue (deepeel a0caaae1, mêmes captures). Scripts et sorties dans
`output/rally-parent-6qfM` (`instrument.sh`, `link.sh`, puis `bash pair.sh >pair.log`).
`register_events.py --copy-from` choisit à chaque trame le rang mesuré sur la copie (11 à 2100, 12 ensuite) et vérifie
que le registre lu vaut bien la valeur copiée : r2 (06017dd0) et r3 (06017de0, Saturnus 06017ddc) concordent aux cinq
trames paires 2100–2108, dans les deux moteurs. `python3 -m unittest discover -s tools/saturn_ref -p 'test_*events.py'` :
12 tests réussis.

La dernière écriture de `060d101c` et de `060d102c` est la même des deux côtés : `06017e48`, PR `06017e28`, rang 1.
Le bloc `06017e34` fait trois `MAC.L` entre une ligne de matrice (`060d1010`–`060d1018`, resp. `060d1020`–`060d1028`)
et le vecteur `06001fe0`–`06001fe8`, puis ajoute l'ancienne valeur de la destination. Les pointeurs concordent. À la
trame 2108 le résultat vaut 000292fc contre 0002929e et 00b536fd contre 00b54d48 (natif contre Saturnus). r6 et r7
diffèrent aussi à cet instant ; leur rôle n'est pas établi. L'âge de l'écriture vaut 0 trame en natif, 1 sur Saturnus.
La sonde ne dit pas encore si l'écart vient de la matrice, du vecteur ou des deux. L'origine vidéo reste ouverte.

### 28 décembre 2026 · Sega Rally, étapes 1 à 3 — entrées du produit et verdict sur les spectateurs

Sorties locales `output/rally-vec` (points de surveillance matériels en natif, sonde d'écritures dans Saturnus).
Nouvel outil `tools/saturn_ref/input_events.py` : à chaque écriture d'un résultat, les dernières valeurs écrites dans
ses entrées (`python3 input_events.py LOG CIBLE ENTRÉE... [--pc PC]`, puis `deepeel desync evdiff`). Au produit de
`06017e34`, les deux lignes de matrice (`060d1010`–`1018`, `060d1024`–`1028`) sont identiques aux trames 2100–2108 ;
seuls les deuxième et troisième mots du vecteur diffèrent (`06001fe4`, `06001fe8`, arguments r6 et r7 de `06017e1c`,
appelé avec retour en `0600fc3e`). Saturnus construit ces données une trame plus tôt que le port.

**Verdict spectateurs : aucune retouche.** Comparaison à l'œil des trames natives 2208 et 2220 avec les trames
Saturnus 2816 et 2828 (+608) : Saturnus dessine lui aussi des parties de spectateurs par-dessus les barrières
(buste coupé puis jambes devant à 2208 ; jambes devant le panneau YMGT à 2220). Le VDP1 dessine dans l'ordre de la
liste produite par le jeu, sans tampon de profondeur. Les deux vues sont décalées de quelques pixels : ce n'est pas
une égalité au pixel, et la console réelle n'est pas mesurée. L'écart de position entre les moteurs, qui vient de
l'état du jeu, reste ouvert comme question de synchronisation du port ; il ne concerne pas l'occultation.

### 28 décembre 2026 · Sega Rally, étape 6 — capture F5

La capture `-gpu*.ppm` et la capture d'écran de `saturn_window.c` recopiaient en dur 320×224 : Sega Rally Europe
affiche 352×256. Elles lisent maintenant l'image composée à sa taille (`saturn_vulkan_render`). Rejeu de la course
(hôte interprété, lavapipe, échelle 1) aux trames 600 et 1500 : GPU et logiciel en 352×256, identiques au pixel.
Les marges (16:9) ne sont pas dans cette image ; elles restent dans la sortie `-x<échelle>`. Aucun test automatique
ajouté. Le binaire jouable `br/rally-native` n'est pas reconstruit.

### 28 décembre 2026 · Sega Rally, étape 5 — marges du mode large

Rejeu de la bande de course sur l'hôte interprété (lavapipe, échelle 1, `SATURN_WIDE=16:9`), trames 600, 1500 et
2208 ; la sortie `-x1` fait 468×256. La course interprétée montre ici la démonstration, pas la trame native 2208.
La zone centrale est identique au logiciel à la trame 600 (2D). En 3D elle diffère : 25 414 et 26 718 points sur
90 112, dont 1 808 et 3 277 avec un écart de plus de 48 niveaux ; aucun décalage. Avec des marges, l'image vient du
tracé agrandi (`vdp1_raster`), même à l'échelle 1 ; le tampon de la machine, lui, reste exact. Dans les marges, des
pans de décor manquent (ciel ou fond à la place) : le jeu ne dessine pas hors de son écran et Sega Rally n'a pas de
retouches `games/*.edits`. Sans retouches, le mode large montre donc des trous. Le laisser désactivé par défaut pour
ces jeux reste à décider par le propriétaire.

### 28 décembre 2026 · Sega Rally, étape 7 — partie jouée de la campagne : son rétabli, cadence mesurée

**Son.** La machine Saturn de deepeel n'avait pas `audio_read` : la partie jouée (`--pad-file`) ne sortait aucun son.
Ajouté (`src/mach/saturn_machine.c`), ce qui sert aussi aux fenêtres de comparaison (`core_screen.c`). Vérifié avec
`SDL_AUDIODRIVER=disk` : 369 441 échantillons non nuls sur 75 s. Aucun test automatique ajouté.

**Cadence.** Même commande que la fenêtre de campagne (`deepeel saturn explore … --jobs 1 --observe --pad-file`),
sortie isolée, démonstration : 10,9 images/s entre 25 et 65 s ; un cœur occupé à 100 %, environ 3 millions
d'instructions invitées par seconde (journal de la campagne en course : 2,1). `perf` sur 20 s : collecte (`run_path`,
`obs_*`, `rom_index`, `type_write`, `flow`, `state_hash`…) et exécution de l'interpréteur (`step_inner`, `bus_access`,
`saturn_devices_tick`…) se partagent l'essentiel ; ni l'affichage ni l'attente n'y pèsent. À cette cadence le son reste
haché. Un réglage ne suffit pas pour atteindre 60 images/s : il faut que la partie jouée exécute le programme
recompilé en collectant la couverture, ce qui reste à faire.

### 28 décembre 2026 · Sega Rally, étape 4 — test de jointure des fentes HD

Ajouté à `tests/saturn_vdp1_gpu_test.c` (m0boy) : 200 maillages de sprites déformés texturés, à arêtes communes, sur
fond contrasté, lus dans l'image agrandie ; à plus d'un point à l'intérieur du contour aucun ne doit rester au fond,
à plus de deux à l'extérieur rien ne doit être dessiné. Actif dans les tests à échelle supérieure à 1. Avec le shader
d'avant `1c1ed20c` : 3 points ouverts à ×2 et 29 à ×4 ; maintenant : 0. Des trapèzes réguliers ou de grandes cellules
ne montraient pas le défaut. `ctest -R 'saturn_vdp1_gpu|saturn_smooth'` : 7/7 (lavapipe).

**Écart restant.** Avec d'autres graines, un point reste parfois ouvert (1 sur 1,4 million) dans un quad concave : le
shader traite le contour comme convexe. Non corrigé. La course n'a pas été recapturée à ×1, ×2 et ×4 pour cette étape.

## 28 décembre 2026 · seconde passe Saturn : fermeture des écarts confirmés

Passe sur les branches locales `fid-saturn` de `memscan` (base `b7eaa9d3`) et `m0boy` (base `4a0738ed`),
sans push, sans toucher Sega Rally ni `/home/m/dev`. Chaque écart confirmé encore « à faire » est corrigé avec son test
ou écarté avec sa raison dans `CONFORMITE.fr.md` ; l'en-tête et les §3 et §5 ne laissent plus aucun « à faire ».

Corrections :

- **MEM-01a / CART-03a / SCU-01e** — cartouche ROM de données CS0 (`$02000000`, cache `$22000000`) et sources DMA
  A-bus ROM/dummy : m0boy `99428b80`, tests memscan `bea88dab` (`saturn_fidelity_cart-rom`,
  `saturn_fidelity_dma-abus-sources`) et option hôte `720f0347` (`--cart-rom`) ; ST-TECH-46 §1/§6, ST-097 §1.2,
  ST-210 n° 1.
- **SMPC-03a** — `SYSRES` (`$0D`) : reset général après 100 ms, HLE et BIOS, RAM de sauvegarde conservée ; m0boy
  `dd6ff68e`, test `d100ddd8` (`saturn_fidelity_sysres`) ; ST-169 §2.3.
- **SMPC-06a / 06b** — souris (`$E3`), SEGA Tap et SATURN 6P Multitap : m0boy `3fe9af19`, test `1a864966`
  (`saturn_pad`) ; ST-169 tableaux 3.7, 3.16, 3.17, 3.21.
- **SCU-04a / 04b / SCU-02a** — Timer 0 remis à zéro à VBlank OUT et incrémenté à chaque HBlank (T0C 0 au VBlank OUT,
  1..263 sur les lignes), Timer 1 avec T1S rechargé au HBlank (0 = 512) et décompte à 7 MHz (4 horloges maître), T1MD
  bit 8, facteur DMA 5 sur le front montant de Sound Request sans relance tant qu'il reste haut ; m0boy `96f9cd94`,
  test `6e2bc041` (`saturn_fidelity_scu-timers`, `saturn_fidelity_dma-sound-request`, mise à jour `saturn_hblank`) ;
  ST-097 §2.2 figures 2.12-2.14, ST-210 n° 21/30/31. Les IRQ HBlank source 2 restent sur les lignes actives.
- **V1-6** — modes rotation 16/8 et HDTV de `TVMR` : dessin, effacement et rendu dans le logiciel et Vulkan ; m0boy
  `dd334b03`, test `saturn_vdp1_manual_test` étendu (effacement TVM), `saturn_vdp2_effects_test` et nouveau
  `saturn_tvmr_test` (parité logiciel/Vulkan) ; doc memscan `f5d923b2` ; ST-013 §4.1 tableau 4.2 et §4.4, ST-058
  §6.4. La graine de reset `TVMR` passe de `0x0003` à `0x0000`, car TVM 3 est la rotation 8 dans ST-013 et non le
  16 bits par défaut.
- **Fixture `saturn_dma_end`** — `31e9f9c5` : l'esclave du test masque HBlank-in et VBlank-in (`SR=0xf0`), comme sur
  main (`61dcdd55`) ; sans table de vecteurs il partait en fuite. Le test échouait déjà sur la base `4a0738ed`.

Écartés avec leur raison : **SCU-05a / CART-02c** (attentes A-bus programmables, accès instantané plus permissif,
aucun jeu du commerce identifié n'en dépend ; ST-097 §3.6) et **CD-06b** (Seek calé sur le modèle Saturnus, ST-162
§4.2 ne fixe que la position et des bornes ; aucun jeu identifié n'exige l'état intermédiaire).

Vérifications :

- m0boy (`/run/media/m/Windows/nights/br/fid/m0boy-build`) : `ctest -R '^saturn'` hors `saturn_code`,
  `saturn_unseen_disc`, `saturn_port`, `saturn_wait` et `saturn_sync` donne 40/40 réussis, dont
  `saturn_vdp1_manual_*`, `saturn_vdp2_effects`, `saturn_tvmr`, `saturn_deinterlace`, `saturn_vdp1_gpu_*` et
  `saturn_vdp2_gpu*`. `saturn_code` échoue de façon identique sur la base `4a0738ed` (divergence JIT/interpréteur
  préexistante, cas 12) ; `saturn_unseen_disc` demande `bin/m0recomp` ; `saturn_port`, `saturn_wait` et
  `saturn_sync` n'ont pas été rejoués.
- memscan (`/run/media/m/Windows/nights/br/fid/memscan-build`) : `ctest -R '^saturn'` donne 62/66 réussis, 1 sauté
  (`saturn_memmap_parity`), 3 échecs d'environnement hors modèle : `saturn_checkpoints` (module Python `zstandard`
  ou Python 3.14 absent), `saturn_r1` et `saturn_static_disc` (`bin/m0recomp` non construit). Tous les tests Saturn du
  modèle passent, dont les nouveaux `saturn_fidelity_*` et `saturn_pad`, `saturn_hblank`, `saturn_vdp`, `saturn_bus`,
  `saturn_hle_services`.
- NiGHTS (image US 3D Control Pad, `--bios-hle auto`, film `n1.pads`, 12 000 premières trames) : log final et dump
  `SaturnStateDump` identiques octet pour octet entre `4a0738ed` et `fid-saturn` (`pc=060b990a`,
  `cycles=5743580370`, `irqs=36134`, `hash=aeaafafc55d2f40f`).
- Aucune ROM, aucun BIOS ni sortie de jeu dans les dépôts ; disque Windows à environ 3923 Mio libres après les builds.

## 28 décembre 2026 · relecture de la passe Saturn : état, phase Timer 0, graine TVMR

Rebasage des branches locales `fid-saturn` sur `origin/main` (m0boy `2337bc2f`) et `origin/master` (memscan
`dcc6fb5e`) ; le conflit de journal a gardé les deux suites d'entrées. Aucun push, aucune écriture sous
`/home/m/dev`.

- **État non sauvegardé (m0boy `97a33a13`, tests `a32923c2` / memscan `d2af0a14`)** : `scu_timer0_count`,
  `scu_timer1_value`, `scu_timer1_cycles`, `scu_timer0_line`, `sound_req`, `vdp1_erase_tvm` et
  `system_reset_pending` vivent maintenant dans `SaturnState` et dans `SaturnStateDump`, dans les trous de
  padding existants. Vérification `pahole` avant/après : `SaturnState` 8 499 680 octets et `SaturnStateDump`
  8 499 648 octets, 99 champs existants de l'état vivant et 109 du dump aux mêmes offsets et tailles (aucun
  déplacement) ; nouveaux offsets vivants 12084, 13165, 4224780, 4224782, 4224795, 4224803, 4291025, et dump 748,
  12635, 4224252, 4224254, 4224267, 4224275, 4291009. `saturn_state_dump()` copie les sept champs dans
  l'échange ; un `SaturnState` brut écrit par l'ancien binaire (`oldstate.scout`, 8 499 712 octets avec en-tête)
  se relit et continue avec le nouveau : `saturn_scout_read=1`. Le test `saturn_state` (m0boy) et
  `saturn_fidelity_state-save` (memscan) sauvegardent au milieu d'une ligne avec Timer 0 (`T0C=5`) et Timer 1
  (`T1S=64`) actifs, continuent 80 000 pas, rechargent par `saturn_scout_take` et rejouent en comparant chaque
  IRQ (horloge, source, vecteur, PC). Il échoue sur l'ancienne bibliothèque (`FAIL: same number of interrupts
  after reload and replay`) et passe après ; `saturn_state_dump` vérifie en plus les tailles, offsets et la copie
  des sept champs dans `SaturnStateDump`.
- **Phase du Timer 0 (mesurée, changement conservé)** : référence Saturnus 2.2.1 (`satref`, BIOS US 1.00a, film
  TAS 3810M, 12 000 trames, masques SAT1 identiques octet pour octet à l'ancien `watch_saturn.masks` complet)
  capturée par `deepeel desync ingest`. Candidats `origin/main` (`memscan` + `m0boy` d'origine) puis
  `fid-saturn` avec la même commande (`saturn explore --bios BIOS --tas movie --tas-emu "BizHawk 2.2.1"
  --replay-only --jobs 1 --no-event-probes --no-closure --max-total 2000000000 --dsy CAND --dsy-frames 12000
  --dsy-no-image`, `DEEPEEL_SAT_CART=backup DP_TAS_PAD_SHIFT=0 DP_TAS_PAD_SHIFT_FROM=auto`). Les résultats sont
  identiques pour les deux versions : `deepeel desync CAND REF --domain wram --from 1` donne le premier écart à
  la trame 44 (26 octets, zone de travail BIOS) ; `--from 400 --ignore wram:0x1c00-0x2900 --ignore
  wram:0x662c0-0x662d0 --ignore wram:0xffe00-0xfffff --ignore wram:0xdc000-0xec000 --persist 200` donne le même
  premier écart persistant depuis la trame 705 (4 octets `+0xc8f94..0xc8f95` et `+0xc9068..0xc9069` : `6e 72`
  contre `fb 0d` et `6e 7b` contre `fb 16`) ; en ignorant aussi ces quatre octets, les deux versions donnent la
  trame 3537 (5 octets `+0xec90f..0xec913`). Comparaison directe `origin/main` contre `fid-saturn` : `wram`
  identique octet pour octet jusqu'à la trame 8519 incluse, premier écart à la trame 8520 (`+0xffedb`, `c8`
  contre `c6`) ; à cette trame Saturnus vaut `d4`, donc `origin/main` y diffère déjà aussi. Aucun recul contre la
  référence : la phase du Timer 0 reste celle de VBlank-OUT.
- **Graine TVMR 3 → 0 (mesurée, graine 0 conservée)** : sonde sur le BIOS réel US 1.00a et le disque NiGHTS,
  en forçant `TVMR=0x03` après le reset avant de lancer le BIOS. Le BIOS écrit `TVMR=0x0000` (et `TVMR+0=0x00`)
  aux trames 43, 77, 422, 555 et 558 ; au point d'entrée IP `0x06002e00` (trame 680, pas 188 747 089), `TVMR`
  vaut `0x00`. La graine `0x0000` correspond donc bien à l'état laissé par le BIOS réel.
- **Tests** : m0boy `saturn_state`, `saturn_state_dump`, `saturn_bus`, `saturn_tvmr`, `saturn_vdp1_manual_*`,
  `saturn_vdp2_effects`, `saturn_dma_end` : 11/11. memscan : 26 cas `saturn_fidelity_*` (dont `state-save`),
  `saturn_hblank`, `saturn_pad`, `saturn_bus`, `saturn_vdp` : 30/30. Les autres tests Saturn n'ont pas été
  rejoués dans cette relecture.
