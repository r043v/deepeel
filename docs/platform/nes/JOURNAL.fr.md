# NES : journal détaillé

Notes de version et de campagne, de la plus ancienne à la plus récente. Résumé : [HISTORIQUE.fr.md](HISTORIQUE.fr.md).
Les chiffres sont des observations de l'outil, pas des mesures de matériel.

## 2026-12-30 — précis par défaut

`--system nes` génère désormais le mode précis ; le mode rapide reste `--nes-port`. L'intermédiaire ne tenait pas
l'empreinte de l'interpréteur sur DuckTales (1 800 trames), le précis la tient sur SMB et DuckTales. Instructions hôte
en millions, interpréteur / intermédiaire / précis : SMB 1 360 / 189 / 223 ; DuckTales 1 662 / 266 / 271.

## 0.53.0

J5 (partiel) : le pont NES (`src/mach/nesmach.c`) gère désormais CNROM
(mapper 3 : écriture en $8000+ = banque CHR 8 Kio) et AxROM (mapper 7 :
banque PRG de 32 Kio) en plus de NROM/UxROM. Le registre est ajouté à
l'image d'état (4 octets) et au hash d'état exact ; `rom_index` suit les
fenêtres réelles (`bank_base`/`fixed_base`), toujours en tranches de
16 Kio. Le journal des banques note un changement de banque CHR
(fenêtre 1). Les cartouches MMC1 et MMC3 restent refusées avec un
message : le runtime m0boy n'a que deux fenêtres PRG de 16 Kio et un CHR
plat de 8 Kio, il faut l'étendre (dépôt voisin). Observation de l'outil.

## 0.54.0

J5 (suite) : CHR ROM indexée côté NES. Le rapport gagne une ligne `chr:`
(taille, tiles de fond et de sprites référencées, lectures `$2007`). Les
tiles sont déduites à chaque fin de frame de l'état du PPU (nametables
quand le fond est activé, OAM quand les sprites le sont, pages de
`$2000`), sans modifier le runtime m0boy ; la clé est
`banque CHR * 8 Kio + adresse de motif`, donc stable sous CNROM. Les
cartouches CHR-RAM n'ont pas de carte CHR. Observation de l'outil : une
tile affichée à un instant donné, pas une mesure du matériel.

## 0.55.0

J5 (suite) : MMC1 (mapper 1) et MMC3 (mapper 4) au pont NES. Les fenêtres
sont composées côté deepeel : tranches de 8 Kio pour la PRG, de 1 Kio pour
la CHR ; `rom_index` et la CHR indexée suivent ces tranches (clé =
décalage linéaire dans la ROM). Registres : port série MMC1 (modes PRG
16/32 Kio, CHR 4/8 Kio), paires MMC3 (R0–R7, inversions PRG/CHR). Le
journal des banques distingue la fenêtre PRG $8000 (0), $C000 (1) et la
CHR (2). Le runtime m0boy gagne 8 Kio de PRG-RAM en $6000-$7FFF (modif
locale du dépôt voisin, non poussée). **Non modélisés** : le compteur
d'IRQ de scanline MMC3 (`$C000-$E001`) et le miroir MMC1/MMC3 ; les IRQ
MMC3 ne sont donc pas explorées. Observation de l'outil.

## 0.79.0

NES : `--entry bank:addr` (répétable, 32 max) n'est plus une option morte.
Chaque entrée est une graine racine (reset, banque commutable et PC posés par
`dp_nesmach_enter`) ; NROM n'accepte que la banque 0, UxROM toute banque
valide, les cartes ponteuses (CNROM, AxROM) refusent. Le rapport indique
`entries: seeded N refused M` : un refus n'est jamais silencieux. Test
`nes_entry`. Cellule G3 NES de la matrice §2.1 : reste ◐ (`--seed-banks`
absent sur NES, seul `--entry` est acquis).

## 0.80.0

NES : `--seed-banks` sème chaque banque commutable à `$8000` (UxROM ; une
graine par banque, y compris la banque fixe ; sans effet sur NROM et refusé
par les cartes ponteuses, compté dans `entries`). Fixture `fix_nes_uxrom.nes`
(4 banques, CHR-RAM) : sans l'option 1 chemin / 1 section, avec 5 chemins /
4 sections. Test `nes_seed_banks`. Cellule G3 NES de la matrice §2.1 passée
à ✅. Observations de l'outil (`--max-steps 1000`, boucle d'attente).

## 0.81.0

NES : sondes de lecture manette (D10). Au premier `STA/STX/STY $4016` d'un site
(une visite par site, borné par la taille de la PRG), l'explorateur forke un
état par bouton isolé (A, B, Select, Start, haut, bas, gauche, droite) ; le
masque courant est sauté ; la déduplication par état exact élimine les
doublons. Rapport : `pad probes: N forks at M sites, refused K` ; `--no-p1-fork`
les désactive. Limite : le runtime NES ne lit que la manette 0 (port 1 sans
chemin de lecture), et les combinaisons de boutons ne sont pas sondées, donc
D10 NES reste ◐. Fixture `fix_nes_pad.nes`, test `nes_pad_probe` (16 forks sur
2 sites : strobe à 1 puis à 0).

## 0.82.0

NES : cibles indirectes observées (D12, partiel). Chaque `JMP ($xxxx)`
exécuté lit sa cible sur le bus (alias de page 6502 compris) ; sites et
couples (site, cible) distincts sont comptés, ensembles bornés à 65 536 couples
avec un compteur de débordement. Rapport : `indirect jumps: N sites, M
targets, overflow K`. Les cibles sont déjà exécutées par le chemin naturel ;
il n'y a pas encore de second passage qui les sème depuis d'autres états, d'où
◐. Fixture `fix_nes_ind.nes`, test `nes_indirect`.

## 0.83.0

NES : copies par boucle CPU (D4, partiel). Une écriture `$2007` (PPUDATA)
précédée, dans les 4 pas, d'une lecture de donnée PRG est une copie ROM→VRAM :
les octets contigus du même `pc` sont fusionnés en un seul enregistrement
(canal 3, champ `len`), les cellules source portent `DP_NES_COPIED`. Rapport :
`cpu loop copy bytes N` et `ch3 src … len L`. Limites : la destination est
l'adresse PPU au moment de l'écriture ; les boucles vers la RAM (WRAM/OAM par
le CPU) et les sources RAM ne sont pas suivies, d'où ◐. Fixture
`fix_nes_cpucopy.nes` (16 octets), test `nes_cpu_copy`.

## 0.84.0

NES : scan de padding et inférence de trous (S1/S7, partiels). Après
l'exploration, les plages d'un même octet non touchées (`$00`/`$FF` dès 8
octets, autres dès 32) sont du padding (`DP_NES_PAD`, classe `padding`) ; les
trous ≤ 3 octets entre cellules de code sont du code inféré, les trous ≤ 1024
adjacents à du padding du padding inféré, les autres trous ≤ 1024 adjacents à
du classé des données inférées. Ce sont des inférences, jamais des
observations (classes `inferred-*`). Rapport :
`padding N bytes; inferred code/data/padding`. Pas encore de tables de
pointeurs (S1 reste ◐). Test `nes_padding`.

## 0.85.0

NES : fermeture statique de flot (S2, partielle). Pour chaque instruction
exécutée dont la cible (`jmp`, `jsr`, branche) n'a jamais été exécutée,
l'explorateur décode linéairement depuis la cible jusqu'à un `jmp`/`rts`/`rti`/
indirect/jam et marque les cellules `DP_NES_STATIC` (classe `code-static`),
sans jamais les compter comme observées (la couverture « touched » les exclut,
ainsi que le padding). Une cible dans la fenêtre 16 Kio de la source se résout
dans la banque de la source ; les autres fenêtres utilisent le mapping final.
Bornes : une visite par cellule, 4096 instructions par balayage ; les
saturations sont comptées (`cap hits`). Rapport : `static closure: N bytes
from M roots, cap hits K`. Limites : pas de suivi de constantes (S3), pas de
tables de sauts (S4), les cibles inter-banques UxROM dépendent du mapping
final. Fixture `fix_nes_static.nes`, test `nes_static`.

## 0.86.0

NES : tables de pointeurs / de sauts (S1/S4, partielles). Autour d'une cellule
lue comme donnée, une suite d'au moins 2 mots 16 bits alignés dont chacun
pointe sur une instruction exécutée par un chemin est une table (classe
`table`, inférence, 256 entrées max par table). Résolution d'un mot : NROM
linéaire ; UxROM `$C000+` dans la banque fixe, `$8000–$BFFF` dans la banque de
la table ; autres cartes ignorées. Les cibles non exécutées ne sont pas
retenues (ancrage sur l'observé), donc une table dont les cibles n'ont jamais
tourné n'est pas vue. Rapport : `pointer tables: N tables, M bytes`. Fixture
`fix_nes_table.nes`, test `nes_table`.

## 0.87.0

NES : glissade de padding (D14, partielle). Un chemin qui exécute `$00` (brk)
ou `$FF` au début d'une plage de 8 octets identiques de la PRG a quitté le
code : il est coupé et compté (`padding cuts: N`), jamais silencieusement. Les
plages de `$EA` (nop) ne sont pas coupées (traînes de nop légitimes). Pas de
HALT sur 6502, donc pas de chien de garde équivalent : D14 reste ◐. Fixture
`fix_nes_slide.nes`, test `nes_slide`.

## 0.88.0

NES : accès aux registres par registre (D3). Les lectures et les écritures de
`$2000–$3FFF` (PPU, miroirs repliés sur `$2000–$2007`) et de `$4000–$401F`
(APU, DMA, manettes) sont comptées par registre (`io_reg_reads`,
`io_reg_writes`, 40 emplacements) ; le rapport imprime `io reads N` et une
ligne `reg $XXXX reads R writes W` par registre touché. Corrige l'ancien
compteur d'écritures, dont l'indice `(addr − $2000) & $3F` mélangeait le
registre `$2000` et `$4000`. Test `nes_ioreg`. Observations de l'outil (le
nombre de lectures suit les chemins explorés, pas une fréquence matérielle).

## 0.89.0

NES : identité ROM des films (J3). `dp_nes_tas_identity` compare le SHA-1 du
film (bk2) à celui de la ROM, fichier entier ou sans l'en-tête iNES de 16
octets (majuscules acceptées). Verdict : même ROM, ROM différente (le film est
rejoué quand même, avec un avertissement), ou SHA-1 non enregistré (fm2). Le
rapport imprime `tas identity: same ROM N, different ROM N, not recorded N`.
Test unitaire `test_tas_identity` dans `nes`.

## 0.90.0

NES : graines de vecteurs (G1, partielle). `--seed-vectors` ajoute comme
racines les cibles des vecteurs NMI (`$FFFA`) et IRQ/BRK (`$FFFE`), lus dans
la dernière banque (fixe sur UxROM). Une cible sous `$8000` est refusée et
comptée. Rapport : `vector seeds: N`. Le vecteur de reset reste la racine par
défaut ; les vecteurs dépendant d'une bascule de banque ne sont pas résolus.
Test `nes_seed_vectors`.

## 0.93.0

NES : frères de copie (S5, partielle). Une copie ROM→VRAM/OAM d'au moins 16
octets (OAM DMA : 256 ; boucle CPU : longueur coalescée) prouve que sa source
est de la donnée. Si l'adresse CPU de la source est un mot d'une table lue en
données, les autres entrées sont les sources du même chargeur : elles
reçoivent la longueur observée (bornée à la banque de 16 Kio sur UxROM) et la
classe `inf-data`. Au plus 64 entrées par table (saturation comptée), plages
sur code naturel refusées et comptées, l'observation gagne toujours. Rapport :
`copy siblings: N tables; N ranges (N bytes); N refused…; N tables cut at the
cap`. Fixture `fix_nes_sibling.nes`, test `nes_sibling`. Reste ◐ : pas les
copies DMC, pas de résolution pour les mappeurs à pont (1/3/4/7).

## 0.94.0

NES : second passage (G4, partielle). `--second-pass` : après le premier
drainage, les cibles des `jmp`/`jsr`/branches exécutés que nul chemin n'a
exécutées (les racines de la fermeture statique) sont entrées comme racines
forcées (banque de la cible dans la fenêtre `$8000–$BFFF`, banque fixe
au-delà), puis la file est drainée une seconde fois sous le même budget total.
Au plus 256 graines ; refus d'entrée, racines au-delà du plafond et graines
sont comptés : `second pass: N seeds, N refused, N roots over the cap`.
Sur `fix_nes_static.nes` (2 pas) la racine statique devient exécutée (forcée)
et la fermeture statique n'a plus de racine. Reste ◐ : un seul second passage,
pas de budgets en cascade, indirects non semés. Test `nes_second_pass`.

## 0.97.0

NES : provenance des octets de RAM (S3, partielle). Chaque écriture en RAM
(`$0000–$07FF`) faite dans les 4 pas qui suivent une lecture de donnée PRG
retient la cellule PRG d'origine (dernier écrivain, tous chemins confondus :
approximation, pas une provenance par chemin). Un `jmp ($zp)` dont les deux
octets de pointeur viennent de deux cellules PRG consécutives désigne un mot
de table de sauts ; avec `--second-pass`, les mots voisins de la table
(64 par côté) qui pointent sur de la PRG non exécutée deviennent des racines
forcées du second passage (bornées par le plafond de 256 graines, compté).
Rapport : `provenance: N jump-table words traced from PRG reads, N roots
seeded`. Fixture `fix_nes_prov.nes` (table `$8020,$8030,$8040`, seule la
première prise : 2 racines semées), test `nes_provenance`. Reste ◐ : pas de
suivi de constantes arithmétiques, pas de provenance par chemin ni de
propagation registre→registre au-delà de la lecture immédiate.

## 0.98.0

NES : dispatch par vues de banques (G2, partielle, UxROM). `--bank-dispatch`
(implique `--second-pass`) : dans la banque fixe, une suite d'au moins 3 mots
alignés dont l'octet haut tombe en `$80–$BF` est une table de dispatch ; chaque
cible distincte est entrée dans chaque vue de banque dont les octets s'y
décodent en code (6 instructions sans jam, pas une plage de 8 octets
identiques) ; les vues refusées sont comptées. Bornée par le plafond de 256
graines du second passage. Rapport : `bank dispatch: N tables, N seeds, N bank
views refused (not code)`. Fixture `fix_nes_dispatch.nes` (3 cibles × 4
banques : 7 graines, 5 vues refusées), test `nes_bank_dispatch`. Reste ◐ :
UxROM seulement, pas de tables hors banque fixe, pas de vue à bascule dynamique.

## 0.99.1

NES : D14 pinglé. Le 6502 n'a pas d'instruction HALT ; son équivalent est le
jam (famille KIL), qui verrouille le CPU. L'explorateur y clôt le chemin et le
compte (`faults`). Fixture `fix_nes_jam.nes` (`LDA #1 ; KIL`) : 2 pas, 1 faute,
test `nes_jam`. Avec la glissade de padding (0.89.0), la cellule D14 NES passe ✅.

## 0.120.0

NES : recherche de nouveauté, Go-Explore (J4, partielle). `--novelty STEPS`
(`--novelty-frames N`, `--novelty-archive N`, `--novelty-cells`) : une archive
d'instantanés compressés ; chaque essai repart d'une cellule choisie parmi huit
tirées au hasard (gain par essai, profondeur, racine carrée des tirages) et joue
des touches aléatoires (pas de directions opposées). Avec `--novelty-cells`, une
nouvelle empreinte d'écran grossière (tuiles de nametable ÷ 8 échantillonnées,
défilement grossier, nametable choisie : `dp_nesmach_screen_key`) ou de
nouveaux octets PRG exécutés archivent la cellule ; les vies sont détectées sans
connaissance du jeu (octet de RAM ≤ 9 qui ne baisse que de 1 à 200 images
d'écart) et les cellules archivées peu avant une mort sont condamnées. Les 64
cellules les plus récentes amorcent la file de fourches (dédup d'état exact).
Rapport : `novelty: depth N frames, N trials, …`. `--jobs 2` donne cette phase
à la secondaire. Test `nes_novelty`. Reste ◐ : le mode humain et la reprise
d'archive entre exécutions, la clé d'écran ne voit pas les sprites.

## 0.139.0 (NES)

Deux cartes de plus sur le pont mapper NES : Color Dreams (11) et GxROM (66),
un seul registre `$8000+` choisissant une banque PRG de 32 Kio et une banque CHR de
8 Kio (CHR-ROM exigée, PRG par 32 Kio). Les mappers restant refusés (MMC2/5/…)
gardent leur message explicite. Test `test_gxrom` dans `test_nes`.

## 0.148.0 (NES — S6)

Même détecteur sur l'explorateur 6502 : un `JSR` vers la PRG dont la première lecture de données
ROM égale un mot de page zéro (le pointeur posé par l'appelant) désigne un décodeur ; deux départs
à pas constant (2 à 16 octets, même bloc de 16 Kio, même fenêtre CPU) donnent une table de mots,
étendue dans les deux sens ; chaque autre entrée est rejouée depuis l'instantané d'avant l'appel avec
le mot de page zéro remplacé. Tables séparées octet bas / octet haut, indexées par `X` : non couvertes.
Test `nes` (`test_streams`). Observation : DuckTales — 4 décodeurs, 0 table au budget par défaut.
Rapport : ligne `stream replay (S6)`.

## 0.160.0 (archive RAM — événements SMC, NES)

Même compteur que la GB (0.159.0) sur la RAM interne NES (`$0000-$1FFF`, miroirs repliés) : une écriture dans
un octet déjà exécuté est un événement SMC, rapporté « self-modifying RAM code ». Reste à porter sur
MD, PCE, SMS/MSX. Test `nes` (`test_smc`).

## 0.183.0 — NES : source ROM dans l'archive `rtcode`

Le code exécuté en RAM ($0000–$07FF) porte désormais, dans l'archive `--rtcode` NES, l'index ROM de la dernière
lecture PRG ayant alimenté le store de son premier octet (`-1` sinon). Provenance approximative (même heuristique
que le rattachement des copies NES), pas une dépendance exacte.

## 0.186.2 — NES : résumé de l'archive rtcode dans le rapport

Même ligne que MD (`runtime code archive: …`). Pas de fixture NES de code généré encore.

## 0.205.0 : S6 NES (UxROM), tables de flux inter-banques (2026-11-04)

Le rejeu de décodeurs NES lit aussi, sur UxROM (mapper 2), les tables `(banque, ptr lo, ptr hi)`
au pas de 3 : deux départs observés avec leur banque physique localisent la table ; chaque entrée
est rejouée depuis l'instantané avec la banque sélectionnée (`dp_nesmach_enter`) et le mot de page
zéro réglé sur le pointeur. Fixture : `test_nes` (`test_streams_banked`, flux de la banque 0 jamais
appelé). MMC1 et PCE restent à faire. Observation de l'outil, pas une mesure matérielle.

## 0.207.0 : J1 NES, pool de checkpoints partagé (2026-11-04)

`--play-pool N` (NES, N ≤ 64, 0 par défaut) : les sessions jouées aléatoires gardent un checkpoint
toutes les 256 frames (remplacement aléatoire quand le pool est plein) et chaque session suivante
repart d'un checkpoint tiré au hasard au lieu de la mise sous tension, donc plus profond. Les
sessions TAS et la démo restent depuis la mise sous tension. Le rapport affiche « checkpoint
pool: K kept, S sessions started from one ». Fixture : `test_nes` (`test_play_pool`). Reste : PCE,
MD, GB/Z80, multi-thread. Observation de l'outil, pas une mesure matérielle.

## 0.211.0 : S6 NES, MMC1 (2026-11-04)

Le rejeu inter-banques NES (0.205.0, UxROM) couvre aussi MMC1 (mapper 1, fenêtre de 16 Kio à $8000,
mode de contrôle 3) : `dp_nesmach_enter` pose le registre PRG comme le port série le ferait
(bank ≤ 15) puis réapplique le mapping ; la taille de banque vient de la taille PRG. Fixture :
`test_nes` (`test_streams_mmc1`, banque posée par cinq écritures série, flux de la banque 0 jamais
appelé). MMC3 et autres mappers restent à faire. Observation de l'outil, pas une mesure matérielle.

## 0.212.0 : S6 NES, MMC3 (2026-11-04)

Le rejeu inter-banques NES couvre MMC3 (mapper 4, fenêtre R6/R7 de 8 Kio, mode PRG 0) :
`dp_nesmach_map_8k` pose R6 ou R7 selon la fenêtre de l'adresse lue, puis réapplique le mapping ;
l'unité de banque des tables est 8 Kio pour MMC3 (16 Kio pour UxROM/MMC1). Fixture : `test_nes`
(`test_streams_mmc3`, banque posée par écritures `$8000/$8001`). Reste : MMC5 et autres mappers,
mode PRG 1 de MMC3. Observation de l'outil, pas une mesure matérielle.

## 0.213.0 : S6 NES, MMC3 en mode PRG 1 (2026-11-04)

Le rejeu inter-banques MMC3 suit le mode PRG courant : en mode 1 la fenêtre commutable est
`$C000-$DFFF` (R6, `$8000` fixe) ; `dp_nesmach_mmc3_mode1` l'indique, `dp_nesmach_map_8k` conserve
le bit de mode et la plage des pointeurs de table suit la fenêtre. Fixture : `test_streams_mmc3_mode1`
(code dans les banques hautes fixes). Reste : MMC5 et autres mappers. Observation de l'outil.

## 0.214.0 : NES, mappers Camerica (71) et UN1ROM (94) (2026-11-04)

Deux cartes de type UxROM entrent dans le pont : mapper 71 (banque de 16 Kio écrite en `$C000+`,
dernière banque fixe en `$C000`) et mapper 94 (banque en bits 2-4 d'une écriture `$8000+`). Le rejeu
S6 inter-banques les couvre via `dp_nesmach_cross16` (UxROM, MMC1, 71, 94 partagent l'entrée
`dp_nesmach_enter`). Fixtures : `test_streams_uxlike(71/94)` dans `test_nes`. Mapper 180 (banque
commutable en `$C000`) reste à faire. Observation de l'outil, pas une mesure matérielle.

## 0.215.0 : NES, mapper 180, fenêtre de pointeurs générique (2026-11-04)

Mapper 180 (Crazy Climber : banque 0 fixe en `$8000`, 16 Kio commutables en `$C000`) rejoint le pont
et le rejeu S6 inter-banques. La plage des pointeurs de table n'est plus codée en dur :
`dp_nesmach_window` la donne par carte (`$8000-$BFFF`, `$C000-$DFFF` pour MMC3 en mode 1,
`$C000-$FFFF` pour le 180). Fixture : `test_streams_180`. Reste : MMC5 et autres mappers.
Observation de l'outil, pas une mesure matérielle.

## NES : reprise de l'arbre de choix avec `--resume` (F2) (0.220.0)

Avec `--tree FICHIER` et `--spool`/`--resume`, la reprise recharge l'arbre sauvegardé par le run
précédent quand un lot disque est en attente. Les états relus portent des identifiants de nœud :
sans rechargement, leurs parents pointaient dans le vide et la numérotation repartait de zéro.
Le test `nes` (`tests/test_nes.c`) vérifie que le nombre de nœuds ne diminue pas et que la racine
`reset` survit ; il échoue si le chargement est désactivé. NES seulement : MD et PCE restent à faire.

## NES : mapper MMC5 (sous-ensemble) (0.223.0)

Le pont NES prend en charge le mapper 5 : modes PRG 0 à 3 (`$5100`, registres `$5114`–`$5117`,
dernier banc sous `$E000` à la mise sous tension) et modes CHR 0 à 3 (`$5101`, `$5120`–`$5127`).
Les écritures `$5100`–`$5127` produisent des événements de banque comme celles de `$8000+` sur les
autres cartes. **Non pris en charge** : RAM mappée dans les fenêtres PRG (bit 7), ExRAM, multiplicateur
`$5205`/`$5206`, IRQ de scanline `$5203`/`$5204`, découpage d'écran, jeux CHR distincts fond/sprites.
Un jeu qui en dépend sera exploré avec ces fonctions inertes (observation de l'outil, pas du matériel).
Test `nes` : `test_mmc5`.

## NES : racines `--seed-vectors` en forcé (G1) (0.227.0)

Les racines NMI et IRQ/BRK semées par `--seed-vectors` étaient marquées *naturelles* alors que rien ne
les atteint depuis le reset ; elles sont maintenant forcées, comme sur PCE et MD (la norme G1 :
reset naturel, le reste forcé). Test `nes` : `test_seed_vectors` ; PCE et MD vérifient aussi
désormais le caractère forcé.

## NES : marquage ENTRY / IRQ par cellule (D1) (0.228.0)

`exec_kind` (un octet par cellule PRG, octet d'opcode) : `DP_NES_X_ENTRY` pour une arrivée non
séquentielle, `DP_NES_X_IRQ` pour le code exécuté entre l'entrée d'un vecteur NMI/IRQ et son `RTI`.
START reste `exec_hits > 0` (compteur sur l'octet d'opcode). Limite : une fourche reprise au milieu
d'un handler perd le marquage IRQ (l'état n'est pas dans l'instantané). Test `nes` :
`test_seed_vectors`.

## NES : sondes de manette, port 2 et combinaisons (D10) (0.230.0)

À chaque site d'écriture `$4016`, en plus des 8 boutons du port 1, on propose les 8 boutons du port 2
et un catalogue de 10 combinaisons à deux boutons sur le port 1 (A+B, Start+Select, chaque direction
avec A ou B). Un état identique à un état déjà vu (port non lu) est compté dans `refused`, comme
tout doublon évincé. Le catalogue de 128 combinaisons du z80 et le multitap restent à faire.

## NES : l'état « dans un handler » suit les fourches (D1) (0.237.0)

Chaque état en file porte `in_handler` (copié à la création de la fourche) ; le chemin repris
l'adopte. Une fourche prise dans un handler NMI/IRQ garde donc le marquage IRQ. L'enregistrement de
file grossit d'un octet : un lot disque écrit par une version antérieure n'est pas relisible. Test
`nes` (`test_seed_vectors`, contrôle négatif fait). PCE et MD gardent la limite.

## NES : une file pleine ne refuse plus de graine (G4) (0.239.0)

Les racines (entrées, vecteurs, second passage, dispatch de banque) passaient par `queue_push` et
étaient abandonnées (`seeds_refused_queue`) quand la file était pleine. Elles passent maintenant par
`seed_push` : file, sinon mise de côté (tampon, puis lot disque), comme les fourches. Le compteur ne
compte plus que les vrais refus. Test `nes` (`queue_cap = 1`, contrôle négatif fait). PCE et MD
gardent l'ancien comportement ; la cellule G4 reste ◐ (le second passage sur successeurs statiques).

Note G4 (0.239.0) : PCE et MD n'avaient pas ce défaut. Leurs racines passent par `push_live` /
`push`, qui agrandissent la file puis mettent de côté (tampon, lot disque) ; seuls la dédup et le
plafond de contexte écartent une graine. Il n'y a donc rien à porter.

## NES : `--pad-full`, les 256 masques du port 1 (D10) (0.243.0)

Option explicite : à chaque site d'écriture de `$4016`, tous les masques de boutons du port 1 qui
ne l'étaient pas déjà (singles, accords du catalogue) sont proposés, soit 256 fourches par site au
lieu de 19. Un site par visite, refus comptés ; coûteux, donc hors défaut. Test `nes_pad_full`
(512 fourches sur les 2 sites de la fixture). MD garde ses 14 sondes.

## 0.249.7 (NES, F1 : file croissante `--queue-max`)

La file d'états en attente du NES grandit comme celles de PCE et MD : `--queue N` fixe la capacité de départ,
`--queue-max N` le plafond de croissance (doublement jusqu'au plafond avant de mettre l'état en parc ou sur le
disque). Rapport : `queue grown N times`. Les deux options sont lues par `deepeel nes explore` (`--queue` était
annoncée dans l'aide sans être lue). Le pointeur de l'état en cours n'est plus utilisé après le premier fork, donc le
`realloc` de la file est sûr. Test `nes_queue_grow` (fixture `fix_nes_pad`, `--queue 1 --queue-max 64` : file
agrandie, rien en parc ; sans `--queue-max`, 42 états en parc). 157 tests passent (un ignoré).

## 0.249.8 (NES, O1 : `--summary` et `--heat`)

`deepeel nes explore` écrit comme MD un résumé JSON (`--summary FILE` : taille PRG, comptes par classe de la carte,
`known_pct`, compteurs de pas/chemins/forks/coupures/sections) et une carte de chaleur (`--heat FILE` : instructions
démarrées par zone de 256 octets de PRG, d'après `exec_hits`, y compris les forks). Le PNG passe déjà par `maprender`.
Test `nes_summary_heat`.

## 0.249.11 (NES, D4 : boucle CPU ROM→WRAM)

NES enregistre aussi les copies par boucle CPU vers la WRAM (`$0000-$07FF`) : un store juste après une lecture PRG
(même provenance que `ram_src`) fusionne les octets contigus d'un même pc en un enregistrement canal 4 (`chN src dst pc len`),
compteur « to WRAM » dans le rapport. Non enregistré en mode joué. Fixture `fix_nes_wramcopy`, test `nes_wram_copy`.
D4 NES reste ◐ : SRAM `$6000` et registres son non suivis.

## 0.249.12 (NES, D4 : boucle CPU ROM→SRAM et ROM→APU)

Même mécanisme que le canal 4 : un store en `$6000-$7FFF` (canal 5) ou `$4000-$4013` (canal 6) juste après une lecture PRG
fusionne en un enregistrement `len N` (canal 6 : la destination peut rester fixe, les octets sources sont contigus). Le
compteur « to SRAM/APU » apparaît dans le rapport. Fixtures `fix_nes_sramcopy`, `fix_nes_apucopy`, test `nes_sram_apu_copy`.
D4 NES reste ◐ : la chaîne ROM→WRAM→OAM n'est pas suivie.

## 0.249.13 (NES, D4 : chaîne ROM→WRAM→OAM)

Un OAM DMA depuis une page de RAM (`$00-$1F`) marque `copied` les cellules PRG dont les octets ont été copiés vers ces
octets de RAM par une boucle (provenance `ram_src`) ; compteur « ROM->WRAM->OAM » dans le rapport. Fixture
`fix_nes_oamchain`, test `nes_oam_chain`. Avec 0.249.11–12, D4 NES couvre toutes les destinations de la norme : cellule ✅.

## 0.249.15 (NES, S1 : tables de pointeurs hors NROM/UxROM)

Le scan de tables de pointeurs NES (mots 16 bits petit boutiste vers des débuts d'instruction exécutés) résolvait seulement
NROM et UxROM. CNROM (mapper 3) suit désormais NROM, et les autres cartes sauf AxROM (MMC1, MMC3…) résolvent
`$C000+` vers la dernière banque de 16 Kio et `$8000-$BFFF` vers la banque de la table elle-même. Le mapping réel dépend de la
carte et de ses registres : c'est une hypothèse, gardée honnête par l'exigence que la cible soit un début d'instruction
exécuté. Les frères de copie (S5) restent sur NROM/UxROM. Fixture `fix_nes_mmc1table`, test `nes_table_mmc1`. Non vérifié :
que le test échoue sans ce changement (la résolution renvoyait -1 pour ces cartes).

## 0.249.17 (NES, C1 : verdict `speculative`)

Après la fermeture statique, NES crée une section par plage d'octets atteinte **uniquement** par le flot statique (jamais
exécutée ni forcée) avec le verdict `speculative`, défini dans `docs/COUVERTURE.fr.md` C1. Une observation ne devient jamais
spéculative. Les sections existantes et leurs numéros sont inchangés (les nouvelles sont ajoutées à la suite). Test
`nes_speculative`. C1 NES reste ◐ : pas de liveness (`ctx_mask`, pages lues, `io_read_mask`).

## 0.249.24 (NES : liveness par section, C1)

Chaque section NES porte désormais `ram_pages` (masque des 8 pages de 256 octets de la RAM de travail lues par son code) et
`io_reads` (classes de registres lues : PPU `$2000-$3FFF`, pads `$4016/7`, autres `$4000-$5FFF`). Le rapport texte les
affiche (`ram-pages $XX io $X`). Les deux instances de `--jobs 2` fusionnent leurs masques. Test : `test_liveness`
(`nes`). Ce suivi n'alimente pas encore l'éviction par contexte (C2) : C1 NES reste ◐.

## 0.249.26 (NES : projection de contexte par pages lues, brique de C2)

`dp_nesmach_state_ctx_hash_ram(blob, pages)` ajoute au contexte grossier (registres, pc, mapper) seulement les pages de RAM
de 256 octets dont le bit est levé (test `nes` `test_ctx_projection`). Elle n'est **pas** branchée dans `--ctx-cap` : le test
`nes_ctx_cap` pose que ce mode exclut toute la RAM, et le brancher sur la liveness par instruction (0.249.24) le rendait plus
fin (plus d'éviction sur sa fixture). Le branchement sûr demande la liveness par section entière, calculée avant l'éviction
(les sections ne sont construites qu'à la fin du run) : C2 NES reste ◐.

## 0.249.32 (C2 NES : contexte projeté sur les pages lues, `--ctx-live`)

NES : `--ctx-live` (avec `--ctx-cap N`) ajoute au contexte grossier les pages de RAM (256 octets) qu'un code a lues
jusque-là dans le run (union cumulée, alimentée par le hook de lecture de la liveness 0.249.24). Deux états qui ne
diffèrent que par une page jamais lue restent donc dans le même contexte et sont plafonnés ; une page lue sépare les
contextes. Sur `fix_nes_ctx` (boucle `INC $10`), `--ctx-cap 3` ferme 10 états, `--ctx-cap 3 --ctx-live` aucun (la page 0
est lue), test `nes_ctx_live`. Hors option, comportement inchangé. C2 NES reste ◐ : la liveness utilisée est globale au
run, pas par section, et l'option est opt-in. Observation de l'outil, pas une mesure de matériel.

## 0.249.33 (C2 NES : liveness par fenêtre PRG de 16 Kio)

`--ctx-live` projette le contexte sur les pages de RAM lues par du code de la **même fenêtre PRG de 16 Kio** que
l'instruction courante (et non plus l'union de tout le run). Fixture `fix_nes_ctx2` : la boucle de la fenêtre `$8000` ne lit
jamais la RAM, un sous-programme de la fenêtre `$C000` incrémente `$10` ; la RAM diffère à chaque passe mais le contexte de
la boucle ne la voit pas, `--ctx-cap 3 --ctx-live` ferme 4 états (test `nes_ctx_live_window`). Une boucle qui lit elle-même
la page (`fix_nes_ctx`) n'est toujours pas plafonnée. C2 NES reste ◐ : granularité = fenêtre, pas section ; opt-in.

## 0.249.34 (D12 NES : adresse de table gardée)

NES : le rapport « indirect jumps » compte aussi les adresses de table distinctes par site (`jmp (abs)` : l'opérande
d'où la cible est lue), `N table addresses`, gardées pour S4/§5. Il n'y a pas de plafond à 8 cibles (jusqu'à 65 536 paires
site-cible, débordement compté) ; test `nes_indirect` mis à jour. La cellule D12 reste ◐ pour PCE/MD (même ajout à faire).

## 0.249.36 (D12 NES ✅)

D12 NES passe à ✅ : cibles observées sans plafond à 8 (jusqu'à 65 536 paires site-cible, débordement compté), adresse de
table gardée (0.249.34), cibles non exécutées semées par `--second-pass` (successeurs statiques, mots de table tracés par
provenance). PCE et MD restent ◐. Audit : 61 cellules ouvertes.

## J13 : NES Super Mario Bros. jusqu'à l'épuisement (0.249.37)

Observation de l'outil (machine concrète, RAM à zéro, ROM hors dépôt, sortie sur la partition Windows),
`--second-pass --max-total 400000000 --queue 200000` :
- PRG 32 Kio, 13 438 octets touchés (41,01 %), 6 259 308 pas, 3 673 chemins dont 3 634 forcés, 3 628 forks, 175 évincés ;
  coupes : boucle 3 610, fourche 284 261, globale 0 (le run s'arrête par épuisement de la file, pas par budget) ;
  41 fautes, 7 exécutions hors PRG, frontière 0 parqué / 0 perdu ;
  second passage : 6 racines semées, 0 refusée, 0 au-dessus du plafond ; 112 sections.
- Contraste avec la campagne courte de 0.187.6 (3 045 225 pas) : le run complet double les pas, sans saturation.
Ce n'est pas une mesure de matériel, et le 41 % reste ce que l'outil atteint sans manette réelle ni TAS.

## 0.249.81 — tables de pointeurs vers une autre banque (S1)

Un mot `$8000-$BFFF` d'une table lue en données peut viser une autre banque
commutable que celle de la table (le jeu sélectionne la banque cible avant le
saut indirect) : la résolution « banque propre » échoue alors alors même que
la cible est exécutée. Le scan accepte désormais cette résolution croisée sur
les cartes à fenêtre `$8000-$BFFF` commutable (UxROM et cartes « loose »,
MMC1/MMC3…) : la preuve reste le début d'instruction exécutée — dans une
banque commutable quelconque à l'offset visé — et le relâchement est compté
(`cross-bank words` dans le rapport). La classe reste une inférence (`table`).
Fixture `fix_nes_xbanktable.nes` (UxROM : table en banque 0, cibles exécutées
en banque 1), test `nes_table_xbank`.

Mesure sur DuckTales (Europe) (UNROM, 20 M pas, observations de l'outil) :
tables de pointeurs 18 → 26, octets classés `table` 90 → 129 (6 mots
cross-bank) ; les 39 octets gagnés sont reclassés depuis `data-read` et
`inf-data`, aucune autre classe ne régresse (`known_pct` identique).

## 0.249.83 — C2 : projection de contexte sur la liveness (mesure et retour arrière)

La projection de contexte de `--ctx-cap --ctx-live` est étendue : CPU, pc,
registres mapper et bord NMI, **pages de RAM et de PRG-RAM ($6000-$7FFF)
lues** par la fenêtre de code, et **état PPU + OAM, manette ou APU** quand la
fenêtre a été vue les lire (les classes de liveness C1). Les sondes de
manette (D10) ne sont jamais évincées par le contexte — ce sont des sondes
délibérées, comme les graines prioritaires GB.

**Résultat négatif mesuré et conservé** : rendre cette éviction *par défaut*
(à la GB) fait perdre 8 points de couverture sur DuckTales (Europe), 20 M pas
: 60,6 % → 52,4 % de octets connus, 623 états fermés, 1527 → 962 chemins. La
liveness par fenêtre de 16 Kio est plus grossière que les sections GB et
l'éviction à l'empilage tue des états qui divergent dans un état que la
fenêtre n'a pas encore lu. L'expérience est réverted ; la C2 par défaut sur
NES attendra des sections vivantes par course (comme GB), la projection reste
disponible en opt-in. Observations de l'outil, pas des mesures de matériel.

## 0.250.4 — fidélité NES : banc de comparaison Nestopia

`tools/nes_compare_reference.sh ROM film.bk2|fm2 trames` rejoue le même film
sur le cœur libretro Nestopia (`DP_NESTOPIA_SO`, construit hors dépôt) et sur
le runtime m0boy, diff des 2 Kio de RAM par trame (`DP_NES_DUMP=préfixe`
décharge les RAM pour l'analyse d'alignement par corrélation croisée, comme
le banc GG).

Premiers résultats (DuckTales Europe, TAS jvuln33v2, 600 trames) : les 4
premières trames sont identiques ; divergence à la trame 6 (`$0080`), pas
un décalage de trame (corrélation plate) — le compteur de trames du jeu
avance côté m0boy (4 contre 1). À démêler : timing exact de \$2002 (la
boucle d'attente vblank du boot), frontière de trame interne de Nestopia.
Le banc a déjà trouvé et corrigé un vrai bug du runtime :
`dp_nesmach_frame` n'initialisait jamais `steps`/`budget` — le hook de pas
voyait `0 >= 0` et arrêtait la machine à sa première instruction ; une
instance pilotée par `dp_nesmach_frame` n'exécutait rien (reparé :
`dp_nesmach_cut` public + budget initialisé). Le warm-up PPU (~29658
cycles, écritures \$2000/\$2001/\$2005/\$2006 ignorées) est côté m0boy ;
DuckTales n'écrit pas dans la fenêtre (ramdiff inchangé), conservé pour la
conformité NESdev. Observations de l'outil, pas des mesures de matériel.

## 0.250.4 — fidélité NES : banc de comparaison Nestopia

`tools/nes_compare_reference.sh ROM film.bk2|fm2 trames` rejoue le même film
sur le cœur libretro Nestopia (`DP_NESTOPIA_SO`, cloné et construit hors
dépôt) et sur le runtime m0boy, diff des 2 Kio de RAM par trame
(`DP_NES_DUMP=préfixe` décharge les RAM pour la corrélation croisée, comme
le banc GG).

Premiers résultats (DuckTales Europe, TAS jvuln33v2, 600 trames) : les 4
premières trames identiques ; divergence à la trame 6 (`$0080`), pas un
décalage de trame (corrélation plate) — le compteur de trames du jeu avance
côté m0boy (4 contre 1). À démêler : timing exact de \$2002 (la boucle
d'attente vblank du boot), frontière de trame interne de Nestopia.
Avancées de l'enquête : le boot identifié (la boucle classique des 4
vblanks en \$FEF3-\$FEF9, les deux machines l'exécutent — trames 1-5
identiques) ; l'échantillon au début du NMI (ligne 241) ne change pas la
forme (524 → 490 octets, corrélation toujours plate) ; la machine d'état
\$0080 avance d'un pas par trame côté m0boy (écritures tracées avec leurs
pc : le NMI de la trame 6 et la réponse de la boucle principale tombent
dans la même trame) ; le buffer OAM \$0200+ cesse d'être mis à jour côté
m0boy après la trame 5 quand la référence continue. L'instrument est désormais **value-exact** (0.250.9) : le hook `rd` du
runtime m0boy porte la valeur **rendue** (le macro `rd` du 6502 calcule
l'octet puis appelle le hook — post-lecture, `DpNesHooks.on_read` porte la
valeur), et le handler NMI de DuckTales est décodé : `$92` est le compteur
de trames (`INC \$92` à \$C0AC), `\$90` reçoit `\$FF` (\$C0B0), la lecture
`\$2002` à \$C02C n'utilise pas sa valeur (effacement du drapeau/du loffset).
Le 0x90 vu à la lecture = vblank + open-bus bas (le `\$90` écrit dans
\$2000 juste avant) — conforme. Comparaison faite côté Nestopia par ses sources : les écritures PPU
rafraîchissent le latch (`io.latch = data`) et la lecture renvoie
`latch & 0x1F` — après le `\$90` écrit dans `\$2000`, Nestopia lit aussi
`0x90` : l'open-bus est **écarté**. Le chronométrage du compteur `\$92`
(dump par trame, 60 trames) donne l'arme : la référence incrémente `\$92`
**chaque trame** (1,2,3,…24), m0boy **une trame sur deux** — le handler
NMI de m0boy **sort tôt en alternance** (les trames sans `INC \$92` n'ont
pas le `STX \$90` final non plus : `\$90=255` n'apparaît qu'aux trames
impaires). La suite a **résolu l'alternance et caractérisé l'écart** :

- l'alternance 1,1,2,2 du compteur était un **artefact du harnais** : deux
  hooks coupaient la course (NMI ligne 241 et fin de trame ligne 262) et
  les itérations alternaient entre les deux points de coupe ; le comptage
  direct des `INC $92` montre que le handler s'exécute **chaque trame** des
  deux côtés. Corrigé : une seule coupe par itération, au NMI ;
- au nouveau régime les compteurs avancent chaque trame avec un **décalage
  constant de +5** (le boot de Nestopia dépense ~5 trames de plus avant la
  première NMI du jeu — son warm-up PPU ; `DP_NES_SHIFT=5` aligne \$92) ;
- mais au niveau \$92 la RAM diffère encore largement (~520 octets) avec
  des **valeurs différentes**, pas décalées : un écart comportemental semé
  à l'init (une lecture sensible au timing qui a nourri RNG ou un choix de
  mode) — la chasse continue avec l'instrument value-exact (côté m0boy les
  lectures \$2002/\$4016/\$4015 de la trame 6 sont traçables ; côté
  Nestopia par patch local de son `NstPpu.cpp`).

Le banc a déjà trouvé un vrai bug du runtime : `dp_nesmach_frame`
n'initialisait jamais `steps`/`budget` — le hook de pas voyait `0 >= 0` et
arrêtait la machine à sa première instruction ; une instance pilotée par
`dp_nesmach_frame` n'exécutait rien. Corrigé (`dp_nesmach_cut` public +
budget initialisé). Le warm-up PPU (~29658 cycles, NESdev) a été essayé et
**reverté** : ramdiff Nestopia inchangé sur DuckTales (le jeu n'écrit pas
dans la fenêtre) et les fixtures synthétiques de test écrivent pendant la
fenêtre — résultat négatif au CATALOGUE. Observations de l'outil, pas des
mesures de matériel.

## 0.249.90 — frontière partagée (§6) : `--defer-tiers` (opt-in)

L'admission des continuations coupées passe par la politique partagée
`src/explore/frontier.c` (`dp_frontier_room`, raisons `DP_R_*`), comme sega
(0.249.89) : une coupe de budget de chemin (`step`) ou de rebouclage
(`loop`) garde son état et reprend avec un budget ×4, jusqu'à
`--defer-tiers N` (0 : coupes finales, défaut — mesuré **neutre** sur
DuckTales à 3 M pas : 16,96 % connus avec et sans, 2 reprises seulement) ;
la raison bruyante `fork-cap` est bornée à un quart de la zone d'attente,
les fourches héritent du palier de leur chemin parent, et les restes vont au
lot disque. Rapport : `frontier: deferred steps/loop; resumed; final;
dropped`. Test `nes_defer_tiers`.

## 0.297.0 — sonde de lecture manette NES

Correction de l'essai précédent : Super Mario Bros. lit la manette par `LDA $4016,X` (`BD 16 40`), pas `AD`. La sonde NES couvre maintenant `LDA $4016` et `LDA $4016,X` : 7 alternatives (A, B, Start, haut, bas, gauche, droite), le bouton restant tenu. Observation de l'outil, 10 M de pas : 49 sondes sur 7 sites (contre 42 sur 6) ; natural 4 713 -> 4 720 octets : gain négligeable, les sessions couvraient déjà ces entrées. Suite complète verte.

### Essai : manette et sonde de port pad dans le noyau PCE (retiré)

Essai : `set_input` PCE (masque noyau -> boutons PCE), 16 sessions de manette tenue et une sonde `LDA/LDX/LDY/BIT` absolu sur $1000-$13FF (9 alternatives). Raiden : 27 sondes sur 3 sites. Natural, observation de l'outil : 2 M de pas, 1 744 octets avec sessions contre 2 220 sans (les sessions prennent la moitié du budget) ; 8 M de pas, 2 220 avec et sans. Aucun gain : le natural du noyau PCE sature à 2 220 octets quel que soit le budget ou l'entrée, alors que l'ancien moteur en classe 5 661. L'écart n'est donc ni un manque d'entrées ni de budget ; piste restante, non testée : fourches d'IRQ/timer du noyau PCE (aucun hook), ou la progression du jeu au-delà de l'écran-titre. Code retiré.

## B11 — DMC NES (0.360.0)

Le DMA de l'échantillon DMC (`$4015` bit 4, `$4012`/`$4013` suivis par la machine NES, repli de `$FFFF` à `$8000`) est émis comme copie
matérielle (`on_copy`). `copy_bytes` ne compte plus que les octets nouvellement copiés. Test `core_nes_dmc_copy`
(`fix_nes_dmc.nes` : 17 octets). HDMA GB : justifié technique — le runtime GB est DMG (pas de HDMA, registre CGB) ; l'OAM DMA GB/NES passe
par la boucle CPU.

## 0.441.1 — films FM2 NES

- **Films FM2 (NES)** : `T` (Start) et `S` (Select) étaient inversés, et les directions de la manette 2 s'ajoutaient aux
  boutons de la manette 1. Aucun film FM2 ne lançait la partie.

## 0.441.2 — trame NES de vblank à vblank

La trame NES va désormais d'un vblank au suivant, comme dans FCEUX et NesHawk
(elle finissait à la ligne 261). La NMI servie en début de trame lit les
manettes de cette trame, quel que soit le temps mis par le jeu pour atteindre
`$4016`. Sur Super Mario Bros., la manette lue par le jeu pouvait être celle de
la trame courante ou de la suivante selon la durée du moteur sonore ; sur
400 trames observées, elle suit maintenant le film sans écart. Limite connue :
les films FM2 de ce jeu divergent encore pendant le niveau 1-1 (observation de
l'outil, cause non isolée, aucune référence FCEUX disponible localement).

`DEEPEEL_TAS_WRAM_BASE` déplace la fenêtre de 8 Kio écrite par
`DEEPEEL_TAS_WRAM` (`0` pour la RAM de la NES).

## 0.442.0 — part des films dans la campagne, démarrage de la NES

- `CAMP_FILM_PCT` (50) : les films n'occupent au plus que la moitié des workers
  tant que des explorations depuis les snapshots attendent. Sur une ROM aux
  nombreux films (Super Mario Bros., 98 films), ils prenaient tous les workers
  pendant plus de 10 minutes. Observation de l'outil, 10 minutes, 16 threads :
  couverture connue sans suspects 49,6 % à 100 %, 56,1 % à 75 %, 56,5 % à 50 %.
- NES : le premier vblank après la mise sous tension n'a pas lieu, comme dans
  FCEUX. Sur Super Mario Bros., le joueur prend la main à la trame attendue par
  le film FM2 (196 au lieu de 216) ; la divergence dans le niveau 1-1 demeure.

## Comparaison d'écran : surbalayage rogné (2026-12-03)

`dp_scr_compare` (`src/core/screencmp.c`) rogne maintenant symétriquement l'image la plus haute quand les deux
flux ont la même largeur et des hauteurs différentes (NES 256x240 du cœur contre 256x224 de BizHawk), au lieu
de tomber sur la grille grossière 16x12 qui désalignait les 8 lignes de surbalayage. Avant ce correctif, tous les
films NES divergeaient « dès la trame 1 » sur l'écran (65 à 93 % des pixels) ; après, les BizHawk 2.x concordent
à 0,00-0,03 %. Observation de l'outil, pas une mesure de matériel. Test : `screencmp` (cas surbalayage).

## Conformité du cœur (2026-12-27)

Corrections issues de la contre-vérification de l'audit ([nes-conformite.fr.md](../../audits/nes-conformite.fr.md)).
Dans le runtime m0boy : priorité des sprites, débordement, lecture de palette, BRK, opcodes non officiels,
unités de l'APU, bits hauts de `$4016`. Dans `src/cpu/m6502` : Z, branche non prise, B sur NMI/IRQ, coût de BRK.
Les couvertures et empreintes d'états NES d'avant cette date peuvent différer (le format de l'état APU change
aussi) ; aucun film NES n'a été rejoué.

## Conformité CPU NES et tests de fidélité (2026-12-29)

Dans le cadre de 6502-1c (partie NES), le runtime NES de m0boy reçoit : report d'un poll du drapeau I après
`CLI`/`SEI`/`PLP` (champ `irq_poll` ajouté dans le bourrage de `nes6502_t`), détournement d'une NMI pendant
`BRK`/`IRQ`, lectures factices des modes indexés (abs,X/Y en franchissement, `(zp),Y`, et magasins indexés),
double écriture des instructions lecture-modification-écriture sur le bus (sauf `$4014`), remise à zéro
d'`OAMADDR` dans `nes_ppu_reset`, et un modèle minimal des registres DMC et de leurs gets pendant un DMA OAM
(2 cycles volés par get ; le rendu audio DMC reste absent). Le générateur NES corrige aussi le calcul de la
table de recherche `nes_gen_lookup` (aucune entrée native n'était trouvée auparavant). Tests dans m0boy :
`nes_fidelity` (cas matériels + fixture), `nes_fidelity_boundaries`, `nes_diff_nrom`, `nes_diff_uxrom`,
`nes_reference_corpus` (nestest.nes par variable d'environnement, hors dépôt). Détails et commandes dans
[RECOMPILATION-6502.fr.md](../RECOMPILATION-6502.fr.md), Journal du 29 décembre 2026.

## 29 décembre 2026 — relecture de 6502-1c (NES) avant publication

Retirés ou corrigés : le modèle DMC partiel (le bit 4 de `$4015` restait à 1 des minutes), la sortie native
inconditionnelle après `CLI`, `SEI` et `PLP`, et le coût des lectures factices en RAM et ROM dans l'interpréteur.
`bench_nes` : natif 8,52 → 8,57 (+0,6 %), interprété 62,98 → 64,20 (+1,9 %). Onze tests deepeel et intégrés et
neuf tests m0boy passent, `nes_reference_corpus` ignoré (pas de corpus). Non fait : vol de cycles DMC, rejeu des
films TAS NES sur ce comportement, PCE et SNES de 6502-1c.

Essai sur jeux réels (29 décembre), m0boy `e32a0470` contre `8a5b326e`, mêmes appuis, natif et `--interp`, 600 et
3 000 trames : `run_hash` et image finale identiques dans les huit cas. Super Mario Bros. est en jeu au monde 1-1 ;
DuckTales reste à l'écran titre, son déroulement n'est donc pas couvert. Aucun film TAS.

## 2027-01-01 — runtime NES : PAL, couleur de fond, batterie PC (m0boy `b2fb1cfe`)

PAL reconnu (NES 2.0 octet 12, sinon iNES octet 9 quand l’en-tête est propre), suivi aussi par la trame du
portage ; couleur de fond prise à l’adresse `v` quand le rendu est coupé ; batterie sauvée par le programme PC ;
code recompilé à temporisation précise sur PC et bureau hors portage. m0boy 290 tests, deepeel 377. Sur les ROM
locales (3000 trames), seul DuckTales (Europe) change : sa cartouche est PAL et passe à 33 247,5 cycles par trame
(son et relevé différents, image finale identique).

## 2027-01-01 — natif temporaire NES : l'éclaireur garde la disposition de l'explorateur

L'éclaireur était compilé avec la structure machine réduite du jeu (ni PRG-RAM ni registres MMC3 selon le mapper), puis
chargeait les états de deepeel, écrits avec la structure complète : erreur de segmentation dans `nes_ppu_line` au premier
état repris (Super Mario Bros, observation sous gdb). Avec `--scout`, m0recomp émet désormais `NES_NO_PRG_RAM 0` et
`NES_MMC3_ABLE 1`.

## 2027-01-01 — générateur NES de m0boy : trainer, banques par écriture indexée, PRG-RAM

Trois défauts d'audit (26, 27, 32) confirmés puis corrigés dans `recompiler/src/system/nes` de m0boy, visibles dans les
projets générés. Le trainer de 512 octets est sauté (il n'est pas chargé en `$7000`). Une écriture indexée qui peut
changer de banque quitte désormais la région : UxROM depuis la fenêtre `$8000`, et `(zp),Y` sur UxROM, MMC1, MMC3 et
AxROM (le contrôle était sauté par un retour anticipé). La PRG-RAM d'une cartouche sans pile reste présente hors META et
Pokitto. Cas ajoutés à `tests/test_nes_e2e.py`, vus en échec avant correction (cartouches synthétiques ; aucune ROM
réelle essayée).

## 2027-01-01 — UxROM 32 Kio et nombres de banques impairs

Défaut d'audit 31, confirmé puis corrigé. Une UxROM de 32 Kio ignorait les écritures de banque (runtime m0boy, code
recompilé, pont deepeel qui la refusait), et une image de 48 Kio masquait le numéro avec `banques - 1`. Le numéro est
désormais replié sur les banques présentes et la cartouche de 32 Kio commute. Cas synthétiques dans `nes_fidelity`,
`test_nes_e2e.py` (interpréteur contre précis) et `test_nes` ; aucune ROM réelle essayée.

## 2027-01-02 — IRQ de trame et compteurs de longueur (audit 15 et 20)

L'APU de m0boy avance son séquenceur de trame à chaque ligne CPU : compteurs de longueur, `$4017` (4 ou 5 pas,
inhibition), IRQ de trame lue et acquittée par `$4015`. `irq_line` est un masque (cartouche, APU). Le mode précis
recompilé servait à tort une IRQ sans le délai d'une instruction après `CLI`/`PLP` : le dispatcheur interprète
désormais cette instruction. Conséquence visible : un programme qui fait `CLI` sans écrire `$4017` reçoit l'IRQ de
trame, comme sur la console. Dans deepeel, la position du séquenceur est exclue de l'empreinte d'état et une IRQ APU
masquée par I ne provoque pas de fourche.

## 2027-01-02 — compteur MMC3 et miroir du pont (audit 21 et 22)

Le pont deepeel n'évaluait le compteur MMC3 qu'au retour de `nes_frame`, ne le rechargeait pas à 0 et comptait sans
rendu. Le runtime offre désormais un crochet par ligne (`nes_trace.line`) et le pont compte une fois par ligne rendue.
MMC1 et MMC3 pilotent le miroir. Les campagnes sur des jeux MMC3 servent donc bien plus d'IRQ qu'avant : leurs
couvertures ne sont pas comparables aux précédentes.

## 2027-01-02 — canal DMC (audit 5)

Le runtime joue le DMC et lève son IRQ ; les octets sont lus à la fin de la ligne qui en a besoin (4 cycles volés),
ou tout de suite après l'écriture de `$4015` (sans vol). Le niveau est relevé une fois par ligne pour le son : les
écritures de `$4011` plus rapides qu'une par ligne (PCM) sont sous-échantillonnées. Somme écrêtée seulement aux
crêtes avec DMC fort.

## 2027-01-02 — MMC5 : IRQ de ligne, multiplieur, `$5105`

Le pont MMC5 répond maintenant aux lectures de `$5204` (en attente, en trame ; la lecture acquitte) et de
`$5205`/`$5206`, et lève l'IRQ à la ligne `$5203` (0 ne correspond jamais) ; la lecture du vecteur NMI remet le
détecteur à zéro. La détection est faite en fin de ligne (le matériel lève l'IRQ au point 4). `$5105` n'applique
que les dispositions à deux pages de la console (`$44`, `$50`, `$00`, `$55`) ; ExRAM et remplissage restent à
faire. Le cœur m0boy gagne une lecture de carte `$5000-$5FFF` (`nes_trace.cart_read`, build tracé). Les campagnes
sur des jeux MMC5 reçoivent désormais ces IRQ : leur couverture n'est pas comparable aux précédentes.
