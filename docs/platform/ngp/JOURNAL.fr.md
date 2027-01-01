# Neo Geo Pocket : journal détaillé

Notes de version et de campagne, de la plus ancienne à la plus récente. Résumé : [HISTORIQUE.fr.md](HISTORIQUE.fr.md).
Les chiffres sont des observations de l'outil, pas des mesures de matériel.

## 0.442.2 — NGP : multiplications et divisions entre registres

- Le runtime TLCS-900H (m0boy, `e88c35f`) n’implémentait pas `MUL`, `MULS`,
  `DIV` et `DIVS` sous leur forme registre : la session depuis le démarrage de
  Metal Slug mettait le CPU en défaut (`MUL XWA,BC`). Observation de l’outil,
  4 minutes de campagne : 4,3 % puis 9,4 % de la ROM « known without suspects ».
- Mesuré aussi : la part de fourches de la campagne (`CAMP_FORK_SHARE` 1, 2 ou 4)
  ne change pas la couverture au-delà du bruit (Super Mario Bros., Alex Kidd) ;
  la valeur 4 est conservée.

## 0.614.8 — NGP : la flash cartouche termine l'effacement (film Metal Slug 2nd Mission)

Défaut signalé : « le tas NGP est complètement noir ». Avec le film BizHawk 2.2
(`NeoPop`) de Metal Slug 2nd Mission, les trames 100 et 200 montrent 23 et 9
couleurs, puis la trame 250 est d'un seul noir (et le reste). La trace du
processeur et de l'espace de travail BIOS montre que le jeu arrive au bout de
son amorce et appelle sa routine de sauvegarde copiée en WRAM `$6E00` (depuis
`$295BCF`) : elle envoie la séquence de flash parallèle `AA` à `$205555`, `55`
à `$202AAA`, `F0`, puis `AA`/`55`/`80`, `AA`/`55`, et `30` à `$3FA000` pour
effacer le secteur, puis scrute `$3FA000` jusqu'à lire `$FF`. Le runtime m0boy
(`targets/ngp/runtime/ngp.c`) prenait les écritures `AA`/`55` pour un unique
verrou d'écriture et écrivait l'octet de commande `30` comme une donnée dans
l'image ROM : le secteur ne devenait jamais `$FF`, la boucle de scrutation
tournait sans fin (`PC` restait au milieu de la routine entre deux trames) et
l'écran restait noir (la fenêtre K2GE à largeur nulle n'était qu'un symptôme
de ce blocage).

Correction (m0boy `61c275f9`) : machine à états des commandes flash
(déverrouillage `AA`/`55`, remise à zéro `F0`, préparation d'effacement `80`,
effacement d'un secteur de 8 Kio par `30`, programme `A0` d'un octet), les
octets de commande ne touchent plus la ROM. Test synthétique ajouté :
`fix_ngp_flash.ngp` (`tests/fixtures/ngp.py`) vérifie dans `test_ngp` que
l'effacement rend `$FF`, que le reste du secteur est effacé et que `A0`
programme `$42` au bon endroit.

La commande de reproduction exacte demande la résolution TASVideos du film
(`deepeel tasdb sync --systems NGP`, ou `--tas-emu "BizHawk 2.2"` hors ligne) ;
avec la base locale, elle passe et donne après correction les trames 100, 200,
250, 450 et 800 à 23, 9, 25, 2 et 32 couleurs (écran titre, choix des options,
écran titre, « MISSION 1 — THE FRONT LINE », jeu).

Rejeu du film :

- Rejeu complet avec les options de la reproduction et `--tas-emu "BizHawk 2.2"`
  (4 min 20 s, 699 527 273 pas, 1 chemin, 0 fourche, 52 844 octets ROM
  naturels) : le film va jusqu'à la trame 54330 sur 54331 (arrêt demandé par
  `--save-frames`), sans faute ni blocage. Les captures montrent le titre, le
  menu SET UP, l'écran « MISSION 1 — THE FRONT LINE », le jeu, la RESCUE LIST,
  d'autres scènes de jeu puis le retour aux menus et au jeu (23, 9, 25, 2, 32,
  30, 9, 34, 26, 32, 9, 23 et 33 couleurs aux trames échantillonnées). C'est une
  vérification de continuité de l'outil, sans comparaison image par image à
  une référence BizHawk dans ce dossier.

Ce qui reste, observé ou non vérifié :

- Les réglages de synchronisation du BK2 NGP (`Language: 0`, `InitialTime:
  2017-07-17T00:00:00`, `UseRealTime: true`) ne sont pas lus par
  `dpmovie.c` (`pad_movie_load` ne prend que la manette) : le runtime garde la
  langue anglaise (`$6F87 = 1`) et une horloge RTC figée au 1er janvier 2026.
  Le jeu lit `$6F87` une fois à la trame 146 (aiguillage de sauvegarde) et
  n'a lu aucune RTC dans les 3 000 premières trames tracées ; la
  correspondance exacte de l'énumération `Language` de BizHawk avec l'octet
  BIOS reste à confirmer avant de propager ce réglage.
- La flash ne modélise ni l'identifiant/autoselect (`90`), ni les bits d'état
  occupé/permutation pendant un effacement : l'effacement est instantané et
  rend `$FF` immédiatement. Les séquences d'effacement et de programme du jeu
  réel passent ; les jeux qui lisent l'identifiant de la puce ou chronomètrent
  l'effacement restent hors de ce modèle.
- Le port de communication SIO reste absent, la RTC reste une lecture statique
  et la persistance flash côté m0boy n'est testée que par l'aller-retour de
  fichier `.ngpflash`.

## 27/12/2026 — décodeur TLCS-900H : la taille des opérandes registre

Le décodeur de deepeel ne donnait une taille qu'aux formes mémoire : les préfixes de registre `C8-EF`
étaient traités comme des octets. `ADD WA,#nn` (`D8 C8`) comptait 3 octets au lieu de 4 (de même `LD`,
`MUL`, `DIV` à immédiat 16 ou 32 bits), et `LDX` (`F7`) 7 au lieu de 6. Les octets restants n'étaient pas
marqués exécutés ; le désassemblage spéculatif y posait une tête, que `m0recomp` compilait en coupant le
bloc exécuté. Longueurs vérifiées contre le processeur sur tous les couples (premier octet, octet
d'opération) non branchants : 30 728 formes, aucun écart.

Le noyau retire aussi, sur toutes les plateformes, une tête qu'aucun passage n'a exécutée quand elle
tombe dans les octets d'une instruction exécutée (`drop_inner_starts`).

`bench_ngp` (instructions hôte par instruction invitée, `instructions:u`) : 59,32 avant, 26,35 après
(26,14 avec les têtes d'une trace de l'hôte).


## 27/12/2026 — NGP : corrections de la contre-vérification de l'audit

Détail et verdicts : [ngp-conformite](../../audits/ngp-conformite.fr.md). Visible dans les rapports : les vecteurs
`$6FE4` et `$6FE8` s'appellent désormais `TX0` et `RX0` (ils étaient inversés). Côté runtime m0boy, `HALT`
est réveillé par les interruptions et les timers vont deux fois plus vite : les couvertures et empreintes NGP
antérieures ne sont plus comparables.


## 01/01/2027 — NGP : le micro-DMA respecte le masque d'interruption

Côté runtime m0boy, une requête de micro-DMA est de niveau 6 : sous le masque 7 (`DI`, ou routine d'interruption de
niveau 6) elle est retenue et servie quand le masque baisse. `DMAxV` ne garde que cinq bits. Les couvertures et
empreintes NGP qui passent par le micro-DMA peuvent différer des précédentes. La durée du transfert n'est toujours pas
comptée. Test : `ngp_fidelity_test` ; non vérifié sur ROM réelle.

## 2027-01-01 — flash de la cartouche : géométrie des blocs

Dans le runtime NGP de m0boy (partagé avec deepeel), l'effacement ne couvrait que 8 Kio quel que soit le bloc. Il suit
désormais la puce (4, 8 ou 16 Mbit, deux puces à 32 Mbit) : blocs de 64 Kio, les 64 derniers Kio découpés en 32+8+8+16.
`VECT_FLASHERS` efface le bloc demandé (puce RA3, numéro RB3) au lieu du seul bloc 31 d'une puce 16 Mbit, la seconde
puce se déverrouille avec ses propres adresses et une programmation ne fait plus que baisser des bits. Cas ajouté à
`ngp_fidelity_test` ; `ctest -R '^ngp'` (m0boy, 4 tests) et `ngp` (deepeel) passent. Aucune sauvegarde de jeu réel
essayée. Identifiants (`0x90`), effacement de puce et protection restent absents.
