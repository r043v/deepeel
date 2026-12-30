# Neo Geo MVS : journal détaillé

Notes de version et de campagne, de la plus ancienne à la plus récente. Résumé : [HISTORIQUE.fr.md](HISTORIQUE.fr.md).
Les chiffres sont des observations de l'outil, pas des mesures de matériel.

## Neo Geo MVS

Le pilote BizHawk 2.9.1 capture les états natifs MAME en DSY3 et alimente
le Watch de deepeel. La commande `desync run --boot-profile` peut démarrer
m0boy à partir d'un profil de sortie du BIOS généré avec
`tools/neogeo_boot_profile.py`. Le profil conserve le numéro de trame du
film et la position du faisceau au moment de la capture.

## 0.564.0 : rejeux de films

- Un film arrêté avant sa fin écrit quand même son rapport (`interrupted=1`) et son image de synthèse : trame atteinte, écrans, dernier octet nouveau. La campagne le rejoue au lancement suivant.
- Neo Geo : avec un film, le `neogeo.zip` posé à côté de la ROM est utilisé. Le BIOS HLE désynchronise certains jeux (Top Hunter reste à l’écran titre) ; sans `neogeo.zip`, un avertissement le signale.
- `desync watch` : plus de plafond de pas, et un écart doit durer 60 trames (les émulateurs démarrent à quelques trames d’écart).

## 0.583.0 : Metal Slug $10D4B2/B3 est une transitoire de tri

- `$10D4B2/B3` (f736) est écrit par le tri de table `$05B298 move.l d1,0(a0,d7.w)`
  (`A0=$10D4A4`, `D7=$0E`). La valeur `01 14` / `00 24` à f736 redevient
  `01 20` des deux côtés à f735 et f737, puis `01 74` à f738 : c'est une
  transitoire d'un enregistrement, pas une divergence persistante.
- Avec la règle d'état TAS (pile BIOS et compteur de boucle `$106EE0` exclus),
  les trames 730–739 de Metal Slug ne gardent aucun écart durable.

## 0.582.0 : $106EE1 de Metal Slug est un compteur de boucle de phase

- `DP_NG_WATCHW=106EE1` localise `$101FE2 addq.w #1,$106EE0` : l'octet est incrémenté
  à chaque itération d'une boucle d'attente, donc sa valeur à la frontière dépend de
  la phase CPU. Avec la pile BIOS et ce couple exclus, les trames 730 et 731 de Metal
  Slug comparent `wram=0`. La trame 736 ouvre une nouvelle divergence `$10D4B2/B3`.

## 0.581.0 : écrivain de $10F275 identifié (pile du BIOS)

- `DP_NG_WATCHW=ADDR` trace les écritures 68k de la Neo Geo avec le PC et les
  registres. Sur Metal Slug, `$10F275` est écrit par le `movem.l` du VBlank BIOS
  (`$C1165C`, `A7=$10F278`) : c'est un registre sauvegardé sur la pile, pas un
  compteur de jeu. Avec la règle d'état TAS (pile exclue), la trame 730 compare
  `wram=0` entre la référence et le candidat.

## 27/12/2026 — 68000 recompilé : une interruption masquée coupait les tranches

`main_execute` (m0boy) ne formait une tranche de plus d'une instruction que si aucune interruption n'était en
attente. Une demande masquée (la VBlank pendant qu'un gestionnaire tourne sans l'avoir encore acquittée, ou un
programme au masque 7) imposait donc une entrée et une sortie de région par instruction. Seule une demande que
le masque laisse passer raccourcit maintenant la tranche : toute écriture de SR la termine déjà. Mêmes cycles,
mêmes compteurs, `cov_loop_neogeo` et `ng_port_end_to_end` verts.

`bench_neogeo68k` : la charge de référence devient une boucle `DIVU` (mêmes trames, vingt fois moins
d'instructions) au lieu d'un `BRA` sur lui-même, dont le saut d'attente coûtait plus que la boucle mesurée.
Instructions hôte par instruction invitée avec cette référence : 207,56 avant, 21,61 après.

## Contre-vérification de l'audit (m0boy)

Les miroirs des ports Z80 sont décodés et l'écriture d'un octet en palette touche les deux moitiés du mot
([neogeo-conformite](../../audits/neogeo-conformite.fr.md)). Le boot HLE finit à la trame 281.

## 28/12/2026 — empreinte d'état de l'hôte recompilé

`neogeo_host` imprime `state_hash` (FNV-1a de l'état de la carte, du 68000 et du Z80 son) sur sa
ligne d'état. `ng_port_end_to_end` et `cov_loop_neogeo` le comparent à l'interpréteur
(`--interp`), avec l'image et le son.


## 28/12/2026 — Z80 son : chaque instruction est une entrée, R en local

Profil `perf` sur `bench_neogeo` : la boucle traduite coûtait environ 24 instructions hôte par
instruction, mais le Z80 s'arrête à chaque évènement (arrêt précis sur les cycles) au milieu de
la région ; seules les têtes de couverture étant des entrées du répartiteur, la reprise
tombait dans l'interpréteur (3 176 instructions interprétées et 1 591 tentatives de chaîne sur
5 trames). `z80_emitter.cpp` active `options.entry_all = true` : chaque instruction a son cas
dans le `switch` et son entrée dans `ng_z80_lookup`. `neogeo_z80.h` redéfinit `ADV` et `SYNC`
pour accumuler les rafraîchissements dans `sg_rf_` et les replier dans `Z.r` par
`SG_R_FLUSH` avant un évènement, une lecture de R, un helper générique ou un retour.

Mesures `perf stat -e instructions:u`, cartouche synthétique du banc, 5 trames :
- sans LTO dans nos builds : 42,49 → 21,24 (interpréteur 124,05) ;
- avec le LTO par défaut du script `bench_platforms.py` : 40,08 → 21,19 (interpréteur 104,84) ;
- micro-banc du seul code traduit : 24,07 → 21,74, après une hausse transitoire à 26,4
  attribuée aux étiquettes/entrées de reprise ; le `switch` et la table de hachage grossissent
  avec le nombre d'instructions (coût mémoire/flash non mesuré sur ROM réelle).
Hash d'état `463c4c3a43fb8c30` identique à `--interp` sur la cartouche du banc à 5 trames ;
`neogeo_host` imprime maintenant `state_hash`. Tests : `neogeo_z80_random` (nouveau, 4 graines,
profils complet et aminci, trames 5 et 11), `cov_loop_neogeo`, `ng_port_end_to_end` verts.

## 2026-12-28 — deux banques au même PC (plan 68000, M1)

Témoin `ng_banks_chain` : couverture deepeel d'une cartouche à deux banques, puis m0recomp fidèle et portage. Le portage
exécutait la banque A après sélection de B par un appel direct ; corrigé dans m0boy. Limites dans le
[plan 68000](../RECOMPILATION-M68K.fr.md).

## 2026-12-28 — banques natives et trace desync (plan 68000, M2)

`neogeo_host` écrit ses trames en DRP1 (`DEEPEEL_REF_PIPE`) : `deepeel desync` compare natif et `--interp`. Le 68000 est
traduit pour chaque banque de la fenêtre `$200000` que la couverture nomme, plus seulement la première ; la ligne de
génération indique le nombre de banques. Détail et limites : [plan 68000](../RECOMPILATION-M68K.fr.md).

## 29 décembre 2026 — démarrage à froid et identification du BIOS

Le journal d’exploration indique la clé demandée et le CRC32 de la puce
effectivement chargée, reconstitué dans l’ordre des octets de l’archive.
Sur Top Hunter 6651M, euro 9036d879 contre HLE euro, la première trame commune
diffère en WRAM et au PC (282), puis en image (285). Le blocage au titre reste
à vérifier. Commandes et test local dans le [plan M68K](../RECOMPILATION-M68K.fr.md).

## 29 décembre 2026 — Top Hunter 6651M, démarrage à froid

Le [plan M68K](../RECOMPILATION-M68K.fr.md) détaille les captures BizHawk
2.9.1 et m0boy euro. Le test neogeo_cold_boot.py accepte en quatrième argument
la référence 279–1200. USER_REQUEST concorde avec le BIOS réel sur toute cette
plage. À 570 le HLE manque $03 puis reste à $06 dès 571. Le correctif desync
1223ea73 permet de suivre cet octet avec timeline --domain wram --extract 0xfd81.

## 29 décembre 2026 — PC des accès du 68000

Sur une capture `--dsy-events`, `deepeel desync events CAPTURE --with-pc --device main --address 0x10fd81`
affiche le PC de l’instruction dont l’événement EXEC suit l’accès au même cycle, même si le filtre
exclut son adresse. `pc=?` indique une attribution indisponible, notamment sur les autres périphériques.

## 29 décembre 2026 — Cycles du BIOS

`deepeel desync events A.dsy --compare-bios-cycles B.dsy` compare le cycle absolu de la première exécution de chaque adresse BIOS commune par trame. Les opcodes peuvent différer en HLE. Pour une boucle, vérifier les passages suivants avec `--exec --address` avant de conclure à un décalage de sortie.

## 29 décembre 2026 — Dernier passage dans le BIOS

`deepeel desync events A.dsy --compare-bios-last-cycles B.dsy` compare le dernier cycle d’exécution de chaque adresse BIOS commune par trame. Une concordance ne garantit ni le même nombre de passages ni la même trace interne.

## 30 décembre 2026 — Z80 son traduit à partir de la couverture d'exécution

Top Hunter, vrai BIOS, 1 800 trames, sans rendu. La couverture deepeel du 68000 ne contient pas de code Z80 : le
générateur n'en traduisait que 19 instructions. Avec une seconde couverture relevée par `M0_COVERAGE` sur la
construction précise, 2 696 instructions (74 régions) sont traduites : 14,72 → 11,36 G instructions hôte (−23 %),
portage et précis, même `state_hash=0e20227a02d54c28`. Restent interprétées 7,7 M instructions 68000, imputées au vrai
BIOS que le générateur ne traduit pas (la construction vise le BIOS HLE, avec lequel Top Hunter diverge encore) :
non vérifié par un profil d'adresses. Côté deepeel, à faire : que l'exploration émette aussi le code Z80 (mode
`--cpu z80`) dans la couverture du jeu.

## 30 décembre 2026 — numérotation des banques et `EI`

Le générateur Neo Geo ne chargeait que la cartouche : les banques de la couverture (P, BIOS, M1, SM1) étaient décalées,
des lignes 68000 du BIOS passaient pour du Z80 et les lignes son étaient perdues. Il charge désormais `--bios` ou le
`neogeo.zip` voisin. `EI` est traduit (la boucle d'attente de la M1 commence par lui). Top Hunter, 1 800 trames, sans
rendu : 11,36 → 9,28 G instructions hôte, Z80 interprété 5,0 M → 72 000, même `state_hash=0e20227a02d54c28`.
Tests Neo Geo 7/7. Reste : 7,7 M instructions 68000 interprétées.
