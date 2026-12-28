# Sega Saturn dans deepeel

État au 2026-12-03. Les nombres ci-dessous sont des **observations de l'outil** (machine concrète, RAM à zéro),
pas des mesures de matériel.

Le [journal de synchronisation Saturn](SYNC.fr.md) suit le rejeu de
Clockwork Knight, les captures de référence et les vérifications en cours.

## Commande

```
deepeel saturn explore IMAGE [--bios FICHIER] [--unbounded] [--max-steps N]
deepeel regs saturn
```

`IMAGE` est une image de piste de données `MODE1/2352` (en-tête `SEGA SEGASATURN ` à l'octet 16) ou un binaire
plat (`--load`). Les pistes audio d'un `.cue` ne sont pas lues.

## Cœur

SH-2 du runtime m0boy (`targets/saturn/runtime`), noyau d'exploration générique (`dp_core_explore`) : les deux
côtés des conditionnels, copies ROM→WRAM, `exec_outside` / `exec_wram_rom`, SCU/DMA direct, interruptions
V-Blank, SMPC au niveau commande.

## BIOS : shunt (HLE)

Sans image BIOS, le démarrage initialise la zone de travail, les vecteurs et
les stubs à partir des descripteurs de profils
(`m0boy/targets/saturn/runtime/saturn_hle_*.c`). Les appels qui pointent vers
la ROM du BIOS sont résolus par les services HLE du runtime.

`--bios FICHIER` exécute le vrai BIOS (reset par ses vecteurs) ; c’est l’outil de relevé de l’état post-BIOS, pas le chemin normal (le chemin normal shunte le BIOS).

`--bios-handoff FICHIER` exécute le BIOS de 512 Kio en arrière-plan jusqu’au
premier PC de l’IP du disque, puis démarre la présentation ou la capture.
Les deux SH-2, les mémoires, le bloc CD et les échéances des périphériques
continuent dans le même état, avec l’horloge absolue du BIOS. Les appels
système continuent à utiliser le BIOS fourni. Le mode valide l’horloge pour
franchir l’écran de configuration. Au premier démarrage, le SMPC part de la
même date que le pilote Ymir local, le 31 décembre 1993 à 23 h 59 min 59 s.
Le chargement s’arrête avec une erreur si le point de passage de main est
inaccessible. Le HLE autonome conserve son profil fixe.

`--bios-hle jp-1.00` et `--bios-hle us-1.00a` démarrent directement à
l’IP à la trame zéro ; `--hle-boot full` ajoute les phases générées
(104 trames sombres, 456 trames d’intro, 128 trames d’écran de sécurité,
passation trame 688) avant le jeu, avec une chronologie recalée sur les
captures DSY réelles US 1.00a à RTC réglée. Le
pilote sonore généré effectue une synthèse HLE des séquences (8 voix,
8 tables d’onde générées ou données d’onde SCSPBIN mappées, banque/song/
priorité, pan, effet et mélangeur ; PEG/PLFO appliqués par approximation
HLE, table de banques générée à 4 pas et délai simple) sur les slots SCSP.
Le SCSP exécute aussi son moteur de slots (EG ADSR 10 bits, TL, KEY_ON/OFF,
LFO matériel ALFO/PLFO avec fréquences et sensibilités publiques, PCM 8/16
bits à boucles, bruit LFSR, FM par SOUS/MDXSL/MDYSL/MDL), son DSP 128 pas et
son mixer matériel (MIXS, EFREG/EFSDL/EFPAN, ring buffer RBP/RBL, conversion
linéaire/float 16 bits, interpolation linéaire PCM/FM). Les taux d’EG
(index 6 bits à pas fractionnaire) et le bruit restent des approximations HLE
déterministes, pas des tables matérielles mesurées.
Chaque
profil utilise les valeurs observées à la
passation du BIOS correspondant et complète la zone de travail à partir de
l’en-tête du disque. Le préambule Sega est ajusté si ses instructions sont
reconnues. Aucun fichier BIOS ni cache n’est nécessaire. Une révision
inconnue est signalée au lancement.

DSY3 confirme que la WRAM entière et les registres des deux SH-2 sont
identiques au même PC sur Saturn Bomberman et Clockwork Knight pour ces
deux profils. Les données vidéo, le son et les échéances des périphériques
gardent des différences avec la fin du démarrage complet. Les services
système du HLE sont partiels. Les autres révisions restent à caractériser.

`--bios-handoff FICHIER --boot-cache RÉPERTOIRE` réutilise un état complet au
même point de passage de main. À la première utilisation d’une combinaison,
le BIOS fourni initialise l’état et deepeel enregistre le résultat. Les
démarrages suivants restaurent directement cet état et gardent le BIOS
mappé pour ses services. La clé tient compte du BIOS, du disque et de sa
table des pistes, de l’exécutable et de l’état initial chargé depuis la
NVRAM. Une modification de la RTC, du SMEM ou des sauvegardes peut donc
nécessiter un nouveau démarrage BIOS. Une entrée illisible ou dont la somme
de contrôle diffère est reconstruite. Le cache dépend du binaire qui l’a
créé et peut être supprimé indépendamment du fichier NVRAM.

Le mode `play` conserve les quatre octets SMEM, le réglage de l’horloge RTC
et la RAM de sauvegarde interne dans
`${XDG_STATE_HOME:-$HOME/.local/state}/deepeel/saturn.nvram`. La RTC reprend
la date émulée de fin de session. `--nvram FICHIER` choisit un autre profil
ou active la persistance pour une capture sans TAS. Le profil est chargé
avant le premier pas CPU et le fichier est remplacé atomiquement en fin de
session réussie. Un verrou empêche deux sessions de modifier le même profil.
La RAM interne contient 32 Kio de données sur les adresses impaires de sa
fenêtre de 64 Kio, conformément au guide Sega *Saturn System Library User’s
Guide* pour la capacité interne. Les services BUP du HLE autonome restent
partiels.

`--cart-ram-4m` insère une cartouche de RAM de 4 Mio en mode `play` ou
`explore`. Elle répond avec l’identifiant `$5C` et expose la RAM de
`$02400000` à `$027FFFFF`. Un titre qui n’accepte que la carte de 1 Mio (ID `$5A`, ST-TECH-47) demande
`--cart-ram-1m`. Pour un jeu sur plusieurs disques, `saturn_host` prend les disques suivants par `--disc F` et `F9`
ouvre puis referme le couvercle. Exemple de lancement de R-Type Leo v30 avec le
profil HLE US et un CUE compatible avec le lecteur Saturn de deepeel.

```sh
deepeel saturn play "R-Type Leo.cue" --bios-hle us-1.00a --cart-ram-4m
```

Le titre de la fenêtre indique le numéro de trame à partir de 1. Pour
rapprocher un défaut graphique d’une capture DSY3, garder le même disque,
le même profil de démarrage et les mêmes entrées manette.

```sh
DEEPEEL_SAT_HANDOFF=natif.dsy3 deepeel saturn explore disque.cue \
  --bios-handoff bios.bin --dsy jeu.dsy3 --dsy-frames 1 --dsy-no-image
YMIR_HANDOFF_PC=06002e00 build/ymir_hwtrace bios.bin disque.mds 1000 /dev/null ymir.dsy3
deepeel desync natif.dsy3 ymir.dsy3 --ranges --show 4
```

Le profil de démarrage de Saturn Bomberman (US) atteint l’IP à la trame 648
avec le BIOS JP v1.00 et à la trame 618 avec le BIOS US v1.00a dans m0boy.
Pour chaque BIOS, le mode de passage de main et le démarrage classique
produisent le même état au PC `$06002E00`. Les seuls écarts sont dans
la file d’observation des IRQ, que la capture continue vide à chaque trame.
`desync` en indique les compteurs dans `satclock` ainsi que les octets
correspondants dans le bloc natif `satstate`.
Pour ces captures produites par le même binaire, la comparaison
`--ignore satclock:40-4f --ignore satstate:308-70f` écarte uniquement cette
file. Les offsets dans `satstate` dépendent de la disposition de la structure C.

En mode cache, sur Saturn Bomberman (US) et Clockwork Knight (US), pour les
deux révisions, `deepeel desync` compare l’état restauré avec celui du BIOS au passage de
main et sur les huit premières trames de jeu. Tous les domaines capturés
concordent, sans filtre.

Au même PC dans Saturn Bomberman, Ymir donne les mêmes WRAM et registres
du SH-2 maître pour les deux révisions testées. Dans Clockwork Knight,
les registres concordent et un octet diffère en WRAM à `$0600024A`
(`$20` dans m0boy, `$40` dans Ymir). La CRAM, les registres de l’esclave, le son, le VDP1 et
les journaux d’IRQ et du CD présentent des écarts. Les captures locales
Yabause et BizHawk restent échantillonnées à la trame. Elles permettent de
suivre le chargement de l’IP et les premières commandes du jeu.

### SMPC (HLE)

Une écriture octet dans COMREG (`$20100000+$1F`) traite la commande et
recopie son code dans OREG31 (`+$5F`). SF (`+$63`) reste actif pendant
un délai approximatif. À la fin de ce délai, SF est effacé et INTBACK lève
l’interruption « System Manager ». Les commandes comme RESENAB et RESDISA
se terminent sans cette interruption.
Avec ce modèle le BIOS réel sort de l'attente SMPC et atteint sa boucle d'attente logicielle en WRAM.

### Bloc CD (HLE, 2026-12-03)

`targets/saturn/runtime/saturn_cd.c` (partagé avec m0boy). Les registres `HIRQ` (`$25890008`, une écriture de 0
efface des bits), masque (`$2589000C`) et `CR1..CR4` (`$25890018..24`) répondent au niveau commande. L’écriture de
`CR4` mémorise les quatre mots. Le bloc publie la réponse puis relève CMOK
après 64 cycles maître, délai de communication approximatif. Sur le BIOS
US de Bomberman, Get Hardware Info donne maintenant des lectures de HIRQ
avec CMOK bas avant la réponse, comme dans la trace Ymir. Les recherches et
la disponibilité des secteurs utilisent leurs propres délais. Commandes modélisées :
Get Status (00), Get Hardware Info (01), Get TOC (02), Get Session Info (03), Initialize (04), End Data Transfer (06),
Play Disc (10), connexion/filtres (30, 40-46, sans effet : une seule partition), Reset Selector (48), Get Buffer
Size (50 : blocs libres, total, 24 sélecteurs), Get Sector Number (51), Calculate Actual Size (52), Get Actual Size (53),
Get Sector Info (54), Get Sector Data (61), Delete (62), Get then Delete (63). En mode adresse de trame, la fin de
Play Disc est le début plus un nombre de trames. Un Play commence par le statut
**BUSY** (`$0000`) pendant le démarrage du pickup, puis passe à **SEEK** (`$0400`) pendant le déplacement, puis
PLAY (`$0300`). Par défaut la durée suit le modèle matériel des specs Sega : temps d'accès moyen de 1/3 de course
(90 000 secteurs) **≤ 500 ms à double vitesse** (Overview Manual §3.6), course linéaire plafonnée à cette borne,
plancher d'une trame pour un déplacement nul. Un seek de 15 000 secteurs dure ainsi ~5 trames. Le mode
`DEEPEEL_SAT_CD_SEEK=saturnus` (sélectionné automatiquement au replay d'un film) reprend l'horloge réellement
exécutée par `cdb.cpp` de Saturnus 2.2.1, qui n'est pas une mesure du drive mais la chronologie contre laquelle le
TAS a été enregistré : `256000` horloges de `StartSeek`, `2` temps de secteur dans `SEEK_START`, puis encore `2`
temps de secteur (passage `SEEK` → `PLAY` et première lecture `PLAY`) avant la livraison du premier secteur. Le
terme de course `abs(delta) * (44100 * 256) / 300000 / 2` y est évalué en 32 bits non signé (le produit déborde
au-delà de ~190 secteurs et le binaire divise la valeur repliée) : le modèle de replay reproduit ce repli pour
retrouver les dates de livraison de la référence (voir `SYNC.fr.md`, reprise du 14 décembre).

À la fin d'un flux, le bloc reste **PLAY** tant que la fin n'est pas détectée au rapport périodique court
(`17712` horloges CD, ~44 927 cycles SH-2 après le dernier secteur livré), puis passe **BUSY** pendant deux
rapports périodiques (`187065` horloges CD chacun, ~474 495 cycles SH-2) avant de publier **PAUSE** et `PEND`
(plus `EFLS` pour une lecture de fichier). Ce détail change la branche du jeu qui interroge `Get Status` juste
après la lecture du dernier secteur. Les accès CPU à l'A-bus CS2 (registres et FIFO du bloc CD) paient leurs temps d'attente : 8 cycles par accès 16 bits, une lecture CPU étant fetchée comme un accès 32 bits (deux accès, 16 cycles). Les lectures SCSP (registres et RAM sonore) paient 24 cycles, leur coût A/B-bus ; l'écriture SCSP reste à zéro pour l'instant, faute d'un modèle qui ne fasse pas diverger le driver sonore du film. La sonde `DEEPEEL_SAT_CDRR=1` journalise chaque lecture de registre au format de `REF_CDRR`. Les commandes 61 et 63 lèvent DRDY et publient DTREQ.
End Data Transfer et Delete Sector Data lèvent EHST. Test : `test_saturn_cd`. Toute autre commande est comptée (`unhandled`, dernier code gardé) et rapportée par `deepeel saturn
explore` (« CD block: … »), jamais acceptée en silence. Les commandes de fichiers 70 à 75 utilisent les répertoires ISO 9660.
Les filtres réels, MPEG et le contenu du sous-code restent à modéliser.

Le tampon contient des adresses de trame (200 blocs), pas des données : un fork copie quelques centaines d'octets et
les octets sont lus dans l'image du disque (mappée en lecture seule) au transfert. Le port de données (`$25818000`
32 bits, `$25898000` 16 bits) se lit comme une FIFO, aussi bien par le CPU que par le SCU DMA (source fixe).
Les octets lus sont observés à une adresse de fenêtre (`0x70000000 + offset de données utiles`) : l'espace ROM de
l'explorateur est l'image de boot suivie des 16 premiers Mio de données utiles du disque (`DP_SATURN_DISC_WINDOW`), et
le code copié du disque puis exécuté en WRAM est rattaché à son secteur (`exec_wram_rom`). Fixture :
`fix_saturn_cd.iso` (tests `saturn_cd_commands`, `saturn_cd_exec_from_disc`). Observations de l'outil, pas des
mesures matérielles ; le format exact de plusieurs réponses (matériel 01, session 03) est une approximation à
confronter à un jeu réel.

#### Interruption du bloc CD (EXT0)

La ligne d'interruption du bloc CD est `HIRQ & masque != 0`. Sur front montant, le SCU lève l'interruption externe 0
(bit 16 de IST, niveau 7, vecteur `0x50`) ; IMS bit 15 masque les interruptions du bus A. L'acquittement du CPU efface
le bit 16 de IST. Le cœur et le shunt partagent ce code (`saturn_raise_ext0`, `saturn_cd.c`). Bomberman : sa
bibliothèque GFS (HWRAM `0x0605xxxx`..`0x0607xxxx`, gestionnaire watchdog `0x06025700`) émet 254 commandes ; après la
dernière utile (0x61, trame 566) elle efface DRDY elle-même, envoie 0x00 puis boucle sans relire le port de données.
Le jeu reste sur le logo SEGA : la cause n'est pas isolée (comparaison avec la trace Yabause sur 1 500 trames à faire).

## Registre matériel

`src/profiles/saturn.c`, adapté de la memory map de r043v
(`github.com/r043v/sega.saturn.memory.map`, révision `ff901a8`). Décalages d'octets explicites, indépendants
de l'ordre des champs de bits du compilateur (défini par l'implémentation, C11 §6.7.2.1).

## Limites connues (techniques ou à faire)

- HCNT et le bit HBLANK de TVSTAT suivent la position dans la ligne (427 points par ligne, mode 320).
- Pas encore modélisés : système de fichiers du bloc CD (70-75), filtres, VDP1/VDP2 au-delà des registres, SCU DMA indirect,
  registres internes SH-2 (watchdog, FRT, DMAC), SH-2 esclave, SCSP/68000.
- Sonic Jam (Rev A) : l'exploration borne sur la saturation de sites (288) après 7 020 pas ; le mode
  `--unbounded` ne termine pas dans un délai raisonnable (états de 12 Mio). Aucun chiffre de couverture n'est
  donc avancé ici.
- Test de parité memory map ↔ `src/profiles/saturn.c` (C3) : `saturn_memmap_parity`.

## Sonde d'événement TVSTAT (2026-12-03)

Technique 2 (sondes de registres événementiels) portée sur la Saturn : une instruction qui lit `TVSTAT`
(VDP2, `$5F80004`) fourche sur les statuts plausibles (inactif, VBlank, HBlank, les deux). Le cadencement
vidéo de la machine atteint le VBlank après environ 400 000 cycles, bien au-delà du plafond de boucle d'un
chemin : sans sonde, une boucle d'attente du VBlank ne sort jamais. Observation de l'outil sur Sonic Jam
(piste 1) : 31 240 pas, 167 sondes sur 1 site, 468 exécutions hors ROM (contre 7 776 pas et 52 avant) ;
le bloc CD ne reçoit toujours aucune commande, la suite du boot reste à localiser.

## Boot de Sonic Jam : attente du VBlank (2026-12-03)

Observations de l'outil (piste 1, machine HLE sans BIOS) :
- IP.BIN sauvegarde et restaure `SR` autour de ses mises à jour du masque SCU, puis attend qu'un compteur
  en HWRAM (`$060032AC`) change. Avec `SR=0xF0` au passage de relais, aucune interruption n'est jamais
  servie et la boucle ne sort pas : la machine HLE livre maintenant `SR=0` (le BIOS passe la main
  interruptions autorisées). Effet : couverture naturelle 312 → 522 octets, 6 forks d'IRQ, `COMREG` du
  SMPC touché. Le bloc CD ne reçoit encore aucune commande.
- Noyau : une boucle de temporisation de 10^5..10^6 itérations prenait un snapshot de 12 Mio par
  conditionnel (3 000 pas/s). Un conditionnel revisité plus de 8 fois dans un chemin ne fourche plus que
  sur les puissances de deux (compté dans `pruned-covered`), et la fenêtre du solveur n'est plus
  snapshotée au-delà de 16 visites. Même exploration de code, environ 300 fois plus vite.
- `cmd_saturn` : `visits_per_pc` à 4 000 000 (les attentes de boot comptent des centaines de milliers
  d'itérations).

## Vecteurs d'interruption et commandes de système de fichiers CD (2026-12-03)

- Le shunt BIOS positionne `VBR = $06000000` (la table de vecteurs que le BIOS laisse en HWRAM) et sème aussi
  `$06000800-$06000AFF` : les stubs d'interruption (`$840…`) et le répartiteur commun (`$8F0`), relevés par
  exécution du vrai BIOS. Sans eux, le VBlank sautait dans de la mémoire vide.
- Effet observé : Sonic Jam émet ses premières commandes CD, la couverture naturelle passe de 522 à
  ~2 700 octets de ROM. Observation de l'outil, pas une mesure matérielle.
- Le bloc CD répond aux commandes 70 à 75 (ISO9660 : répertoire courant, portée, informations de fichier,
  lecture de fichier, abandon). Les filtres restent non modélisés. Le run borné s'arrête encore sur un saut à
  `$00000000` (pointeur vers le code BIOS absent) : suite à traiter.

### Run Sonic Jam 250 M pas (2026-12-03)

Après `ESEL` à l'initialisation, la commande `60` et la coupe d'état exact en mode borné (`exact_bounded`,
activée pour le Saturn) : 32 380 commandes CD, 0 non gérée, 169 des 251 registres touchés (VDP1, VDP2, SCSP,
SMPC, CD), ROM naturelle 3 872 octets. Observations de l'outil, pas des mesures matérielles. Suite : modéliser
les attentes suivantes (HIRQ lu 1,5 M fois, TVSTAT 56 M fois), puis VDP1/VDP2.

Suite (même jour) : `SCDQ` est levé à chaque bord vidéo (le lecteur signale la mise à jour du sous-code Q), les
commandes de sélecteur (`30`, `40-48`, `60`) lèvent `ESEL`, `11/12` (pause/seek) et `52` (infos secteur) sont
gérées. La séquence observée de Sonic Jam atteint `51 52 44 72 71 72 73 06 … 48 … 11` puis recommence
(`04 00 75 04 60 …`) : la raison de ce redémarrage reste à trouver.

Run 250 M pas après ces ajouts : ROM naturelle 6 982 octets (3 872 avant), 179 registres sur 251 touchés,
26 forks d'IRQ, 13 commandes CD sur le chemin compté, 0 non gérée. Observations de l'outil, pas des mesures
matérielles.

## Memory map du propriétaire : correction à la source (2026-12-03)

`PARALLELIO` valait `0x2010007` (7 chiffres) ; corrigé en `0x20100075` (PDR1) dans
`sega.saturn.memory.map` (commit local `e4ae6de`, **non poussé**, à la demande du propriétaire seulement).
Preuve : toutes les autres adresses SMPC de la map ont 8 chiffres et ses voisines PDR1/PDR2/DDR1/DDR2 sont en
`0x75/0x77/0x79/0x7B`. `tests/saturn_memmap_parity.py` ne relève plus de défaut.

### Sonic Jam : chemin naturel sans sondes d'événement (2026-12-03)

Avec `--no-event-probes`, la séquence de commandes CD observée (30 M pas) est
`00 75 04 60 00 06 02 06 00 50 11 00 00 50 00 50 51 53 52 51 51 51 44 48 48 44 44 72 71 72 73 06 06 73 06 03 03 44 40 42 00 00 70 72 …`
puis le chemin retombe sur `04`. Aucune commande `74` : la demande `73` ne porte que sur l'id 0, et la suite
dépend d'un retour du bloc CD (format de `72`/`73`, tampon du répertoire) non encore identifié. Observation de
l'outil, pas une mesure matérielle.

## DMA SCU indirect (2026-12-03)

Le mode indirect est modélisé : le registre d'écriture du canal désigne une table en WRAM d'entrées de 12 octets
`{octets, destination, source | fin<<31}`, parcourue jusqu'au bit de fin (256 entrées au plus), chaque entrée
suivant le même chemin de copie (observateurs, enregistrements ROM→RAM) que le mode direct. Une table hors
WRAM ou un bus non modélisé reste compté dans `dma_unsupported` (source IRQ 12). **Test** `tests/test_saturn_scu_dma.c` (table de 2 entrées, fin respectée, vert) ; avant lui les
fixtures n'exerçaient pas le DMA SCU.

## Diviseur matériel SH-2 (DIVU) (2026-12-03)

`$FFFFFF00` : écrire DVDNT (`04`, 32/32) ou DVDNTL (`14`, 64/32) calcule immédiatement quotient (DVDNT/DVDNTL),
reste (DVDNTH) ; division par zéro ou dépassement : `DVCR.OVF` levé, quotient saturé (le reste dans ces cas est
une approximation, le dividende). Latence non modélisée, miroir `$20-3F` et interruption OVFIE non modélisés.
Test `tests/test_sh2_divu.c` (3 cas, vert). Les autres registres internes (FRT, WDT, DMAC, INTC) restent de la RAM brute.

## Timer libre FRT du SH-2 (2026-12-03)

`FRC` (`$FFFFFE12`) compte à horloge/8 (1 cycle par instruction, 2 avec délai) ; le dépassement lève `FTCSR.OVF`.
Non modélisés : sélection d'horloge de `TCR`, comparaisons de sortie (OCR), capture d'entrée, interruptions FRT.
Contrôlé par `tests/test_sh2_divu.c` (800 nops → FRC ≈ 100). WDT, DMAC, INTC : encore de la RAM brute.

## Masques d’interruption SCU et DMA VDP1

Les écritures dans IST conservent les interruptions internes au SH-2.
Pour les requêtes SCU en attente, elles traduisent les bits matériels de
fin de dessin VDP1 et d’interruption externe A-bus. L’interruption externe
du lecteur CD a le niveau 7. La fin de dessin déclenche les canaux DMA
armés sur le facteur 6. Ces comportements sont couverts par
`test_saturn_scu_dma`.

## End Data Transfer renvoie les mots lus (2026-12-03)

La commande `06` répondait toujours `CR2 = 0xffff` (« rien transféré »). Elle renvoie maintenant le nombre de
mots lus sur le port de données depuis le début du transfert (`CR1` bas = bits 23-16, `CR2` = bits 15-0),
`0xffffff` s'il n'y a eu aucune lecture. Effet observé : le chemin de Sonic Jam change (la séquence
`72 71 72 73` n'apparaît plus ; après `03 03 48 44 42 46` le jeu sonde `51`/`50`, nombre de secteurs et taille de
tampon) et la ROM naturelle atteint 8 212 octets en 30 M pas sans sondes d'événement (contre 6 982 sur le run de
250 M précédent : budgets différents, non comparables strictement). Toujours aucune commande `74` ni `10`.
Observation de l'outil, pas une mesure matérielle.

## Watchdog du SH-2 (WDT)

Mode minuteur d'intervalle de `WTCSR` (`$FFFFFE80`) / `WTCNT` (`$FFFFFE81`) : écritures mot à clé (`$A5xx` pour
`WTCSR`, `$5Axx` pour `WTCNT`), comptage tous les 2^k cycles (k = 1, 6, 7, 8, 9, 10, 12, 13 pour CKS 0–7), `OVF` à
l'overflow et demande d'interruption d'intervalle (niveau : `IPRA` bits 7–4, vecteur : `VCRWDT` bits 14–8). Cette
interruption est une source sur puce, hors masque SCU. Non modélisé : le mode « watchdog » (reset) et `RSTCSR`.
Modèle d'après le manuel SH7604, sans journal de référence : test `saturn_wdt`.

## DMAC du SH-2

Canaux 0 et 1 (`$FFFFFF80`/`$FFFFFF90` : SAR, DAR, TCR 24 bits, CHCR ; `DMAOR` en `$FFFFFFB0`). Un bloc part à
l'écriture de `CHCR` avec `DE=1` et `DMAOR.DME=1` (requête automatique) : unités de 1, 2, 4 ou 16 octets (`TS`),
source et destination fixes, incrémentées ou décrémentées (`SM`/`DM`). Le transfert est **minuté** (`cycle-steal`,
comme Saturnus) : une unité avance par `coût(source) + coût(destination)` cycles de bus, facturés par accès de
16 bits — 6 cycles pour lire la WRAM haute, 3 pour l'y écrire, 7 pour la WRAM basse, 8 pour le BIOS et la
sauvegarde, 10/6 pour lire/écrire la VDP1, 10/5 pour la VDP2, 13 pour la SCSP, 8/4 pour les registres SCU.
`saturn_dmac_advance` est appelé par `saturn_devices_tick` ; `TCR`, `SAR` et `DAR` suivent dans les registres,
`CHCR` reste `DE=1 TE=0` pendant le transfert, puis `TE` est posé et `IE` demande l'interruption du canal
(niveau `IPRA` 11–8, vecteur `VCRDMA0/1`). Le jeu NiGHTS attend réellement la fin d'un remplissage VRAM de
262 144 mots (`0604ca00 → 25e00000`, 11 cycles par mot, ~6,4 trames), ce qu'un transfert instantané sautait.
Non modélisé : requêtes externes, `DMAOR.NMIF/AE`, priorité entre canaux. Test `saturn_dmac` (coût unitaire,
copie partielle, `TE`, IRQ).

## Erreur d'adresse CPU sur accès de données non alignés (2026-12-05)

Une lecture ou écriture de données 16/32 bits non alignée ne halte plus le CPU : le bus effectue l'accès à
l'adresse alignée (bits bas ignorés) et le SH-2 prend une erreur d'adresse CPU à la frontière d'instruction,
avant toute interruption — vecteur 9 (`VBR + $24`), SR puis le PC de l'instruction fautive empilés, niveau 15 ;
le handler du jeu reprend ou répare. Retrouvé contre Saturnus en rejouant Clockwork Knight (le titre passe un
`mov.l` non aligné à `$0600ECFA`). Divergences des oracles : Ymir aligne l'accès sans lever d'exception (TODO
chez eux), Yabause fait l'accès brut octet par octet. Dans la boucle DMAC on-chip, le cas reste un halt
(`SATURN_ADDRESS_ERROR`, erreur d'adresse DMA, non modélisée). Voir la memory map `SH2.md`.

## HBlank-in et VCNT du VDP2 (2026-12-03)

Le VDP2 n'était modélisé que par ses bascules VBlank-in/out. Le modèle ajoute le HBlank-in : à chaque fin de ligne
visible (224 par trame ; la 224ᵉ coïncide avec le VBlank-in) la source SCU 2 est levée et le DMA SCU de facteur de
démarrage 2 est lancé. Le registre VCNT (VDP2 `+$0A`) suit le compteur de ligne (0 au début de la trame). Test :
`saturn_hblank` (224 HBlank-in par trame, VCNT = 3 trois lignes après le retour à zéro). Observation du modèle, pas
une mesure matérielle ; timers SCU : le timer 0 (source 3) se déclenche quand le compteur de ligne atteint T0C (`+$90`), le timer 1 (source 4) à chaque début de ligne si T1MD (`+$98`) bit 0, ou seulement sur la ligne du timer 0 avec le bit 8 ; la position en ligne T1S n’est pas modélisée (levée au début de ligne). Non modélisés : HCNT et le bit HBLANK de TVSTAT.

## SH-2 esclave

Modèle suivi sur le matériel (SMPC, FRT, zones MINIT/SINIT) et sur les démarrages de référence de Yabause et Ymir.

- **Contexte par SH-2 :** registres, bloc sur puce, interruptions sur puce en attente et phases des temporisateurs
  (`SaturnSh2Side`). Le contexte esclave est garé dans `state.slave` ; il est échangé avec les emplacements du maître
  le temps d'exécuter l'esclave (le code du bus adresse `state.cpu`).
- **SSHON / SSHOFF (SMPC 0x02 / 0x03) :** SSHON remet l'esclave à zéro (TIER = $81, vecteur FRT d'entrée de capture $64).
  Avec une image BIOS, l'esclave démarre sur ses vecteurs de reset. Le shunt BIOS
  lance la routine du jeu à SSHON si son adresse est installée en $06000250.
  Il fixe VBR à $06000400 et lit la pile en $060002AC, avec $06001000 par défaut.
  Quand l'entrée est encore celle de la boucle d'attente du BIOS, le shunt
  laisse l'esclave en veille et relit le pointeur au prochain SINIT.
- **MINIT / SINIT :** une écriture en $01000000–$017FFFFF (MINIT, octet : adresses impaires seulement) déclenche la
  capture d'entrée du FRT du maître ; en $01800000–$01FFFFFF (SINIT), celle de l'esclave : FTCSR.ICF, et l'interruption
  (source 16, niveau IPRB 11-8, vecteur VCRC haut) si TIER.ICIE.
- **Ordonnancement :** après chaque pas du maître, l'esclave exécute des instructions jusqu'à rattraper l'horloge du bus
  maître (`state.cycles`). Pendant qu'il tourne, les ticks de périphériques n'avancent que ses propres temporisateurs
  (FRT, WDT) : le temps n'est plus compté deux fois. Un esclave inactif voit ses temporisateurs avancer quand même.

Limites : le conflit d'accès au bus (arbitrage maître/esclave) n'est pas modélisé, ni les caches ; l'exploration deepeel
fork l'état complet (donc l'esclave suit le maître) mais ne choisit pas encore d'entrelacement différent ; les
interruptions SCU ne vont qu'au maître. Test : `saturn_slave`.

## Rendu VDP1/VDP2 (2026-12-03)

`saturn_render` (m0boy, `saturn_vdp.c`) dessine à la demande une trame depuis la VRAM, la CRAM et les registres, sans
modifier l'état émulé (pas d'effacement, pas d'échange de tampon, pas de bits de statut). Écrit d'après la carte des
registres (miroir de la doc Sega), sans reprise de code d'un autre émulateur.

- VDP2 : écran de fond (BKTA, par ligne si bit 15), NBG0-NBG3 en cellules (noms de motif 1 et 2 mots, caractères 1×1 et
  2×2, retournements, plans/pages, défilement entier et fractionnaire) et en bitmap, couleurs 16/256/2048/RGB555/RGB888,
  modes de CRAM (RAMCTL), décalage de CRAM (CRAOFA), priorités (PRINA/PRINB), transparence.
- Défilement par ligne (SCRCTL et table LSTA) sur NBG0/NBG1 : champs X, Y et zoom lus dans l'ordre, un groupe de
  `1 << LSS` lignes par entrée. Le X et le Y de l'entrée s'appliquent à toutes les lignes du groupe ; le zoom de
  l'entrée reste en vigueur sur ces lignes (il n'est pas remplacé par ZMXIN sur les lignes intérieures). Référence :
  `vdp2_render.cpp`, `CurXScrollIF`, `CurYScrollIF` et `CurXCoordInc` persistent jusqu'au groupe suivant. La variante
  entrelacée (`LSS` avec `CurLSA += champs << 1`) reste reportée.
- Défilement vertical par cellule (SCRCTL bit 0, table VCSTA `$9C`/`$9E`) sur NBG0/NBG1 : un long mot par cellule de
  8 points, ajouté au Y de la ligne en 11.8. Le rendu logiciel et le shader Vulkan lisent la même entrée pour une
  cellule ; le logo « Sonic Team » (bitmap RGB888 avec table de lignes et VCS) est alors identique à la référence
  2.2.1 au pixel près (capture Vulkan 320×224 comparée à la trame 1100, décalage vertical de 8 lignes de bord).
- VDP1 : liste de commandes (sprite normal, mis à l'échelle, distordu, polygone, polyligne, ligne, clipping système et
  utilisateur, coordonnées locales, saut/appel/retour), mesh, retournements, modes de couleur 0-5 ; sprite compose avec
  les NBG selon SPCTL (types 0-7, RGB) et PRISA-PRISD.
- Reporté : RBG0/RBG1, zoom RBG, défilement par cellule, fenêtres,
  calcul de couleur, ombres, mosaïque, entrelacé,
  modes 640/704 (dessinés à demi-largeur), tampon VDP1 8 bpp, codes de fin de texture.
- Le VDP1 décode séparément le format de texture et le calcul de couleur dans CMDPMOD. Les quadrilatères RGB
  appliquent le Gouraud simple via CMDGRDA, utilisé par l’animation du BIOS US. Les modes combinés et le Gouraud
  sur les lignes restent à implémenter.

La demande manuelle de bascule du VDP1 est mémorisée séparément de FBCR.
La bascule copie CEF vers BEF et efface CEF. La fin du dessin remet CEF à 1
et déclenche l’interruption correspondante.

Test : `test_saturn_vdp` (fond, cellules, retournement, palette, défilement, sprite et priorités).


## Comparaison du démarrage de Bomberman

Pour comparer les deux chemins m0boy, le premier accès matériel commun
de l'initialisation du jeu (lecture à `$0602F8E6`) donne un repère de trame.
Sur le disque US avec le BIOS japonais v1.00, il apparaît à la trame DSY3
648 quand le RTC est marqué réglé dès le reset pour l'essai. Il apparaît
à la trame 1 en HLE. Avec l’initialisation des vecteurs et du bloc CD,
`deepeel desync hle.dsy3 bios.dsy3 --offset-b 647` relève 2 169 octets
différents en HWRAM, 68 001 en VRAM VDP2 et 1 555 en CRAM dès la première
paire de trames. Le contenu vidéo hérité de l’écran de licence diffère
entre les deux chemins.

Le HLE franchit l’attente de l’esclave, initialise la bibliothèque de
sauvegarde, puis passe la première interruption DMA du SCU. Le bloc CD
reprend dans l’état pause et les 123 premières commandes CD comparées
concordent avec le démarrage BIOS. Les vecteurs du FRT et du watchdog
reprennent les valeurs installées par le BIOS japonais v1.00.

Les traces étendues des deux chemins concordent sur les 216 premières
commandes CD du jeu. Avant la correction de la DMA, les deux chemins
rejetaient un transfert CD de 17 octets vers `$06098E50`. Le DMA transmet
désormais les octets du dernier mot partiel. Le HLE atteint ensuite
1 384 commandes CD sans DMA rejetée lors de l’essai sur 100 trames.

Le démarrage sans entrées se compare dans `deepeel desync` avec le BIOS US
v1.00a. `deepeel saturn explore IMAGE --bios BIOS --dsy natif.dsy
--dsy-frames 650` produit la capture native. La cible CMake `lr_dsy` écrit
directement le DSY3 de Yabause avec `LR_SATURN=1`, la piste 1 en BIN/CUE et des
masques nuls. Le pilote `tools/ymir_hwtrace` accepte un fichier DSY en
cinquième argument, après la sortie de trace matérielle. Il lit le MDS et
capture HWRAM, LWRAM, VRAM VDP2 et CRAM par des lectures sans effet de bord.
Son horloge virtuelle part du 31 décembre 1993 à 23 h 59 min 59 s, comme
celle du runtime après un démarrage à froid.

`DEEPEEL_SAT_PCHIT=PC[,PC…]` compte les exécutions par trame du SH-2
maître ; `DEEPEEL_SAT_PCHIT_FETCH` fait de même depuis les fetches
d'instruction et voit donc les deux CPU. `DEEPEEL_SAT_PCHIT_FROM`/`_TO`
bornent la fenêtre imprimée (défaut 1280..1320).

Diagnostics vidéo du pilote (mode capture d'images, sans trace matérielle) :
`YMIR_VDP2LOG=1` imprime par trame `tvmd`, `bgon`, `chctla` et `bmpna` lus
au bus (`05f80000`/`05f80020`/`05f80028`/`05f80030`) ; `YMIR_CRAM_DUMP` et
`YMIR_VRAM_DUMP` écrivent les 4 Kio de CRAM et les 512 Kio de VRAM dans
`PREFIX%s%04u.bin` sur la plage `YMIR_CRAM_FROM`..`YMIR_CRAM_TO` (trames
absolues). Ces trois variables servent à distinguer un écart de registres,
de palette ou de contenu pendant une transition ; les fichiers restent hors
Git.

BizHawk Saturnus (Mednafen `ss`, cœur waterbox) exporte les mêmes domaines
que Yabause et Ymir : `cdlog` (registres HIRQ/CR et anneau des commandes CD),
`irqlog` (anneau des exceptions d'interruption du SH-2 maître : PC, vecteur,
niveau), `sh2` et `sh2s` (registres des deux SH-2, big endian) et `vdp2reg`
(512 octets). Les patchs sont `tools/bizhawk_ss_mednafen.patch` (sous-module
`waterbox/nyma/mednafen` de BizHawk, nouveau `src/ss/dp_trace.h`) et
`tools/bizhawk_ss_nyma.patch` (`waterbox/nyma/ss.cpp`, cinq `AddMemoryDomain`).
Après application : `make -f ss.mak install` dans `waterbox/nyma`, puis
`bizhawk_dsy sat DISQUE.cue masques.bin sortie.dsy N` (cue sur la piste 1
extraite en 2352 octets ; le `.mds` de 2448 octets n'est pas lu). Le domaine
`irqlog` journalise les interruptions du SH-2 maître et leur cycle dans
la trame. Les anciennes captures peuvent encore contenir des horloges à zéro.

Trois pièges de ce chemin de référence, chacun silencieux ou presque :

- **BIOS** : un disque région US demande le firmware `SAT:$U`, et
  `bizhawk_dsy` mappe `$J` comme `$U` sur la même variable
  `BIZHAWK_SAT_BIOS` (défaut : le BIOS JP v1.00 de m0boy). Sans
  `BIZHAWK_SAT_BIOS` pointé sur le BIOS US 1.00a, le cœur rejette le
  démarrage et BizHawk rapporte seulement « Core rejected the CDs! »
  (l'exception réelle est avalée par le `catch(...)` de `InitCd` dans
  `waterbox/nyma/NymaCore.cpp` — la remplacer temporairement par un
  `catch(std::exception&)` qui affiche `e.what()` puis reconstruire
  `make -f ss.mak install` révèle la cause). La watch hérite de la
  variable : la poser avant `deepeel desync run --watch`.
- **ss.wbx périmé** : `dp_bizhawk_prepare` décompresse
  `Assets/dll/ss.wbx.zst` vers `tools/bizhawk_dsy/bin/*/dll/ss.wbx`
  seulement si le fichier n'existe pas. Un vieux binaire non patché
  (ou antérieur à un changement du C#) y reste donc indéfiniment ;
  le supprimer avant une course qui suit une reconstruction du cœur.
- **InitCd (rejet CD)** : tout échec de démarrage avec disque — BIOS
  faux, disque illisible, tas waterbox saturé — sort par le même
  « Core rejected the CDs! ». Le cœur a alors lu le SGID du disque :
  ce n'est pas la cue qui est en cause. Recette complète de capture
  référence Clockwork Knight (TAS enregistré sur le `.bin` piste 1,
  2165/4236M/6397S) :

      BIZHAWK_SAT_BIOS="$HOME/dev/m0boy/roms/saturn/Sega Saturn BIOS v1.00a (1995)(Sega)(US)(M6).bin" \
      TMPDIR=/tmp/bhwatch \
        deepeel desync run --platform saturn --watch --rom DISQUE.cue \
        --movie FILM.bk2 --frames N   # N doit dépasser les 460 trames BIOS HLE

  La fenêtre de notre runtime reste ouverte pendant la course ; le côté
  référence vit quand la première tuile compare (`watch: tile sizes ours
  352x224, ref0 330x240`). Un `ref0 0x0` signifie que le côté BizHawk est
  mort : lire `TMPDIR/watch_saturn.log`.

Le cœur exporte aussi `scu` (registres en lecture CPU, port DSP exclu ; IMS
est en écriture seule, donc 0), `smpc` (IREG, OREG, SR, SF aux octets impairs ;
COMREG n'est pas conservé par ce cœur), `scsp` (registres, port MIDI 0x404
ignoré), `vdp1reg` (mots big endian aux offsets matériels), `sound` (RAM son 512 Kio),
`vdp1` (RAM VDP1) et, côté pilote, `image` (320×224 RGB888 rognée). Le pilote
écrit du DSY3 (`DEEPEEL_DSY_SNAP`, défaut 30) : 6 000 trames tiennent en
quelques centaines de Mo au lieu de plusieurs Go. Manquent côté BizHawk :
`irqlog68` (68000 son).

Pour extraire les deux manettes d’un BKM ou d’un BK2 Saturnus,
`tools/saturn_bkm.py FILM MASQUES` produit `MASQUES.p1` et `MASQUES.p2`.
Passer `MASQUES.p1` au pilote avec `BIZHAWK_SAT_MASK16=1` et
`BIZHAWK_MASKS_P2=MASQUES.p2`. Chaque masque contient les 13 boutons.
Le fichier `MASQUES.masks` est le format huit bits de l’ancien pilote
BizHawk. `--dsy-pad` attend des mots 16 bits au format natif m0boy.

Le rejeu natif avec `--tas FILM` lit les deux ports après résolution de
l’émulateur d’origine dans la base TASVideos. Pour un BK2 Saturnus à
manettes numériques, la connexion du second port vient de
`SyncSettings.json`, même si tous ses boutons restent relâchés. Une
commande système non prise en charge arrête le rejeu avec son numéro
de trame.

Les domaines DSY sont communs entre versions du cœur. Les points
d’instrumentation dépendent du code de BizHawk et de Saturnus. Les
patchs `bizhawk_ss_nyma.patch` et `bizhawk_ss_mednafen.patch` ciblent
l’arborescence Nyma récente. Le tag BizHawk 2.4.2 a son propre
`waterbox/ss` et expose ses domaines par `AddMemoryDomain`.

### Clockwork Knight

La piste 1 USA fournie correspond à la version 2165 de TASVideos.
Le film 4236M compte 50 667 trames et a été publié avec BizHawk 2.4.2.
Son BK2 indique le BIOS US/EU 1.00
(`faa8ea183a6d7bbe5d4e03bb1332519800d3fbc3`).
Les captures de diagnostic emploient le BIOS US 1.00a disponible pour
m0boy et pour le Saturnus récent. Le profil de replay m0boy reçoit l’heure
initiale et la langue du BK2 après résolution de BizHawk 2.4.2 par TASVideos.
Sans RTC valide, le BIOS local reste dans son interface de démarrage.

Le CUE à fichiers séparés fournit la table des pistes et la fin de session
à `$19BF8`. La piste de données sert à identifier la ROM auprès de TASVideos.
Les pistes audio sont décrites dans la table sans prise en charge de leur
lecture CDDA. Le bloc CD attend la lecture de l’identifiant du disque avant de
lever EFLS pour l’authentification. La première recherche de répertoire
met à jour le FAD même si le BIOS annule la lecture du répertoire. Les
19 premières commandes et leurs réponses concordent avec la capture de
diagnostic. L’écart suivant commence sur Play Disc (`$10`), pendant la
transition du lecteur de la recherche au début de la lecture.

Avec le BIOS réel, le SMPC réveille le SH-2 sur NMI lors de la fin de
`CKCHG352` ou `CKCHG320`. La durée de cette transition est approchée
et le changement de fréquence et les remises à zéro des périphériques
restent incomplets. Le HLE applique l’état de sortie de `SYS_CHGSYSCK`
et configure le SCU via `SYS_INITSCU`.

Pour comparer le passage de main au programme, lancer `saturn explore`
avec `--dsy` et définir `DEEPEEL_SAT_HANDOFF` sur le chemin d’un
second fichier DSY. Utiliser un chemin différent pour chaque exécution.
Ce fichier contient une capture alignée à l’entrée de l’IP, avant
l’exécution de sa première instruction. Le bloc `satstate` conserve
l’intégralité de l’état interne m0boy pour inspection avec la même
construction du cœur. Les domaines nommés se comparent avec
`deepeel desync inspect` et `deepeel desync timeline --frame 1`.

Sur Clockwork Knight, l’entrée `$06002E00` concorde pour les registres
architecturaux des deux SH-2 et la RAM de travail basse. L’état vidéo,
sonore, SCU et CD, la phase vidéo et une partie de la RAM de travail
haute divergent encore. La synchronisation intégrale du film reste à
vérifier avec le BIOS et la révision BizHawk de publication.

La CRAM native au passage de main US v1.00a concorde avec Ymir sur les
4 Kio après correction des écritures miroir en mode RGB555 à 1024 couleurs.
Avant correction, 1 646 octets divergeaient dans la seconde banque.
Clockwork Knight active aussi les décalages de couleurs du VDP2 pendant
ses fondus. Le rendu logiciel et Vulkan appliquent les valeurs signées et
les bornent par canal. Le rapport DSY indique notamment les différences
sur RAMCTL, CLOFEN, CLOFSL et les composantes des deux banques de décalage.
Cette correction du périphérique ne fournit pas la palette laissée par
l’animation du BIOS au HLE.

Les films 3743M, 3978M et 4236M ont les mêmes entrées jusqu’à la trame 1200.
À cette trame, le VDP2 de la référence Saturnus avec BIOS US 1.00a est
désactivé, alors que le HLE sans compensation affiche le titre. Dans ces
captures, le premier échantillon de BizHawk exécutant le programme chargé
est la trame 461, contre la trame 1 du HLE. Pour ce disque et ces trois
films, le HLE annonce donc 460 trames sautées. Les entrées commencent à
la trame 461 du film en exploration et en capture DSY. Les fichiers BK2
restent intacts. Cette mesure est un alignement du passage de main avec
le BIOS US 1.00a local. Les films ont été enregistrés avec le BIOS US 1.00
et leurs versions BizHawk respectives. Après compensation, les trois
rejeux HLE affichent le menu Start / Option à leur trame 1200. Le bloc
`vdp2reg` concorde avec la trame 1660 de la capture de référence. La CRAM
et l’image brute diffèrent encore.

Le titre active NBG2 en caractères de 16×16, 256 couleurs et noms de
motifs sur deux mots. Le numéro de palette occupe les bits 6 à 4 du
premier mot. Le correctif logiciel et Vulkan restaure la palette du
modèle sur la capture HLE de la trame 1200, comparée au titre de la
référence à sa trame 1500. Le registre matériel VDP1 laisse un mot réservé
après ENDR. EDSR, LOPR, COPR et MODR sont aux offsets `$10`, `$12`,
`$14` et `$16`. Les anciens exports BizHawk plaçaient ces quatre
registres deux octets trop tôt.

Les corrections de comportement des périphériques Saturn vivent dans
`m0boy/targets/saturn/runtime`, y compris quand une capture de TAS a servi
au diagnostic. Les patchs BizHawk de deepeel ajoutent les domaines de capture.
Une adaptation de comportement propre au rejeu doit être liée au film et à
la version de l’émulateur résolus par TASVideos.
Le pilote `bizhawk_dsy sat` lance Saturnus. Pour Bomberman 2615M, la
publication TASVideos indique BizHawk 1.6.1. Une capture Saturnus récente
sert donc à comparer le comportement du noyau, tandis que la validation
du rejeu d’origine exige la version publiée et le disque correspondant.

Appliquer aussi `tools/bizhawk_waterbox_bulk.patch` à la racine du checkout
BizHawk. La lecture des domaines en mémoire directe dont les mots sont
permutés, notamment les deux RAM de travail Saturn, entre une fois dans
Waterbox par domaine et restitue les octets dans le même ordre logique.
Sur 120 trames sans entrées de Saturn Bomberman avec le BIOS US, la capture
DSY3 restait identique octet pour octet. La durée observée est passée
d’environ 103 s (timestamps du journal et du fichier) à 4,34 s
(`perf stat`, démarrage compris).

Ajouter `--dsy-window` à la commande native affiche les trames de la capture
DSY3 dans la fenêtre SDL2. La fenêtre ralentit la capture pour laisser le
temps de suivre l'animation. Échap arrête la capture et conserve les trames
déjà enregistrées.

La première divergence brute avec chaque oracle est à la trame 5. La HWRAM
native a déjà reçu 3 425 octets qui diffèrent. Avec `--offset-b 1` (oracle
en seconde position), tous les domaines communs concordent pendant 36
trames avec chaque oracle, contre 20 avant la correction du SH‑2.
`BT` et `BF` sans slot de délai coûtent trois cycles quand ils sont pris,
un sinon. Cela corrige la boucle `DT` / `BF` à `$00001D3C` dans le BIOS US.
La première divergence alignée concerne toujours 72 octets de HWRAM, à
partir de `$06000227` (native 37, référence 38). Elle inclut le marqueur
`2RDY` à `$06000240`, écrit par le BIOS au PC `$0600118C`.
Dans les traces de bus, le BIOS interroge le SMPC au PC `$0600115C` à la
trame 36 dans le runtime, 38 dans Ymir et 39 dans Yabause. La panne de
synchronisation restante se situe dans cette phase de démarrage.
[Manuel SH‑2 Renesas](https://www.renesas.com/en/document/mas/sh-1sh-2sh-dsp-software-manual?r=1054696#page=153).

Le SMPC rapporte maintenant RESD actif et STE inactif à froid dans INTBACK
OREG0. RESENAB et RESDISA modifient RESD. Cette correction fait passer le BIOS
natif par le PC `$0602BD0A`, également observé chez Ymir. À la trame 650
sans entrées, la capture native affiche le menu de langue du BIOS US.
Une séquence de touches synthétique permet aussi d’atteindre son écran de
réglage de l’heure.
SETTIME mémorise les sept champs RTC et active STE. INTBACK restitue
la date avec le jour de semaine et le mois dans le même octet. L’horloge
avance avec les cycles émulés, sur la base de la cadence NTSC approximative
du runtime. Le bouton RESET physique reste à modéliser.
[Manuel SMPC Sega](https://antime.kapsi.fi/sega/files/ST-169-R1-072694.pdf#page=56).

Le catalogue TASVideos identifie la publication 2615M, en 36 832 trames sous
BizHawk 1.6.1. `deepeel tasdb fetch 1555` extrait son fichier BKM, identique
octet pour octet au film local. Les auteurs indiquent un BIOS japonais
v1.00 pour la soumission 4326S, même si le disque est américain. Avec ce
BIOS et sans entrées, la capture native et Ymir concordent aussi pendant
36 trames avec `--offset-b 1`. À la paire suivante, 71 octets de HWRAM
diffèrent.
[Discussion de la soumission](https://tasvideos.org/Forum/Topics/15420).

La résolution par empreinte de `tasdb emu` échoue avec le MDF
local et avec la piste 1 extraite. Les captures ci-dessus utilisent des
entrées nulles. Le film reste à valider avec le disque et la référence de sa
publication.

## Écriture de MINIT / SINIT (2026-12-03)

Le maître de Saturn Bomberman réveille la file de travaux de son esclave par
une écriture à `$21000000` (`$01000000` physique). Le noyau routait cette
écriture vers le FRT du maître, et celle à `$01800000` vers celui de
l'esclave : l'esclave attendait indéfiniment `FTCSR.ICF` (`$06028550`), le
maître tournait sur le sémaphore 2 que l'esclave tenait (`TAS.B` à
`$06000B02`) et le démarrage HLE restait noir. Les adresses sont corrigées :
`$01000000` atteint l'esclave, `$01800000` le maître. La trame 400 du HLE
affiche le logo SEGA.

Trace de la divergence BIOS natif / Yabause (`deepeel desync hw --offset-b 1`,
45 trames) : les accès concordent jusqu'à la lecture de TVSTAT
(`$05F80004`, PC `$06001132`) ; natif trame 36, Yabause 39, Ymir 38.
Les premiers accès du BIOS (trame 4 natif, 6 Yabause) sont déjà décalés d'une
trame : l'écart de phase se forme dans le BIOS, qui s'exécute depuis la ROM à
un coût d'une instruction par cycle sans état d'attente, alors que les deux
oracles comptent des accès de bus (ROM, WRAM, registres) plus lents (Ymir :
ROM/LWRAM 2 cycles, SMPC 4, VDP2 20, CD block 40). Ce modèle d'accès n'est pas
encore dans le noyau.

### Bomberman HLE après le logo (2026-12-03)

`deepeel desync hw` (rapports `drift` et `stall`) montre que le blocage n'en est
pas un : la boucle `$06051D3A` est une routine de lecture d'un registre du
bloc CD avec compteurs de bits (diagnostic) ; Yabause y reste aussi de la
trame 704 à 900. Le maître exécute une attente sur le FRT (`$06013E2A`) et
écrit des commandes VDP1 à chaque trame ; l'esclave tourne sur sa file
(`$06028550`). L'image alterne : logo SEGA à la trame 400, noir à 700, logo
à 1200, noir à 1500 (périodicité d'environ 300 trames). Le jeu est donc
vivant mais boucle sur le logo sans émettre de commande CD ; la condition
de sortie reste à identifier (observation de l'outil, pas une mesure
matérielle).

Suite (Yabause sur 2400 trames, `yb2400.hw`) : la boucle `$06051D3A` est le
cœur de la routine `$06051E6C` (réinitialisation par registres du bloc CD :
écritures de 9 et 8 dans le registre 4, puis sondage du bit `$80` du
registre 6, au plus `$752F` tours). Yabause lit `0xFF` aux miroirs
`$25895xxx` et épuise ce délai de la trame 704 à 923, puis émet des
commandes CD (123 733 écritures de CR1 sur 2400 trames). Le noyau lit 0 :
le sondage sort aussitôt. Les 16 dernières commandes CD du noyau (trame 337)
sont identiques, dans le même ordre, à celles de Yabause juste avant la trame
926 ; Yabause enchaîne ensuite `$4401`, `$4200`, `$4603`, le noyau n'émet
plus rien. Le point à élucider est donc la branche suivante de la machine
d'états du jeu après ce sondage, et non le sondage lui-même.

Essai du flux de secteurs au rythme du lecteur (2026-12-03, non retenu) : le
bloc CD range jusqu'à 200 secteurs d'un coup à chaque lecture ; Yabause fait
passer l'état à PLAY (`$03`) pendant la lecture. En limitant le flux à 2
secteurs par trame, Bomberman HLE émet 5 769 écritures de CR1 au lieu de
2 952 et continue jusqu'à la trame 363 (contre 337) avec les commandes
`$44/$42/$46` de Yabause, sans aller plus loin. Les tests `saturn_cd` et
`saturn_cd_exec_from_disc` (la fixture exécute des octets du disque avant
leur arrivée) supposent le flux instantané : le changement est retiré tant que
ces fixtures n'attendent pas le drapeau de fin de lecture.

Cause du blocage de Bomberman HLE (2026-12-03) : la commande CD `$01` (Get Hardware
Info) renvoyait CR2=`$0002`, CR4=`$0600` ; Yabause renvoie CR2=`$0201`, CR4=`$0400`.
Le jeu enchaîne abort/end transfer/get status/get copy error/reset selector/set
sector length, vérifie cette réponse, et recommence la séquence en cas d'écart (une
commande `$00` par trame). Avec les valeurs de Yabause il passe à `$02` (TOC), `$03`,
`$04`, `$10`, `$30`. Méthode : comparer, commande par commande, les réponses CR1-CR4
des deux traces (la divergence se lisait dans la première commande dont la réponse
diffère). `desync hw` ne l'avait pas remontée parce que les deux traces ne sont
pas alignées en trames après le démarrage : piste d'amélioration, aligner les
commandes CD par séquence.

Bomberman HLE, comparaison des commandes du jeu avec Yabause (2026-12-03) : filtrées sur le
PC de la bibliothèque CD du jeu (`$0606C544`), les 19 premières commandes (hors `$00` et
répétitions) sont identiques dans les deux traces ; les deux boucles ensuite sur le même
cycle `$30 $10 $51 $52 $53 $61 $06 $62 $50 $51 $48 $44 $42 $46 $48 $51 $50 $48`. Les ensembles
de codes de commande sont les mêmes (18 codes). Écarts restants : (1) le noyau livre le
premier secteur d'un Play tout de suite (Yabause : aucun, le jeu sonde `$51` plusieurs
fois) ; (2) à la fin d'un cycle le HIRQ du noyau porte CSCT (bit 2) là où Yabause porte DRDY
(bit 1) ; (3) la FAD du statut est à `$0CF2` côté noyau à la trame 363 contre `$A7` côté
Yabause au même point du cycle : le jeu consomme les secteurs bien plus vite et le noyau
n'émet plus de `$44` après le dernier `$48`. Méthode : filtrer par PC d'appelant pour ne pas
mélanger le BIOS réel (PC `$42xx`) et le jeu. Le BIOS réel et le HLE exécutent des codes
différents avant la bibliothèque du jeu : la trame d'une trace Yabause n'est pas celle du
noyau.

## Services de sauvegarde (BUP) en HLE (2026-12-04)

Sans image BIOS, le HLE répond aux appels BUP du jeu à des adresses de remplacement (`BUP_Init` en `$0007D600`,
table de fonctions en `$0007D700`). Services pris en charge sur une mémoire interne formatée et vide : `Format`,
`Stat`, `SelPart` (toujours la partition unique), `Dir` (0 fichier), `Read`/`Delete`/`Verify` (introuvable, code 5 ;
mémoire non formatée : code 2). `Write` n'est pas pris en charge : l'appel s'arrête sur un fetch non mappé, ce qui
signale le premier jeu qui écrit une sauvegarde. La sauvegarde interne est formatée par défaut
(`SATURN_BACKUP_FORMAT=0` la laisse vierge). Observation de l'outil : Saturn Bomberman (US) atteint ainsi son
menu principal (Traditional / QuickLink / NetLink Zone) sans ROM BIOS ; sans le formatage, il appelait `Dir`
puis s'arrêtait sur l'écran de promotion NetLink.

### Chemin pixel (2026-12-04)

La fenêtre SDL (`SDL_PIXELFORMAT_ARGB8888`) et l'export `--ppm` (rouge = `px >> 16`) lisent le même tampon de
`saturn_render` : aucun échange rouge/bleu entre eux, vérifié par lecture du code. Le menu de Saturn Bomberman
rendu par ce tampon a la sphère bleue et l'éclat orange attendus. Une comparaison pixel à pixel avec Yabause
reste impossible tant que les deux n'affichent pas la même scène à la même trame (Yabause est encore dans
l'animation d'ouverture après 2 800 trames, là où ce noyau affiche le menu).

### Couleurs : première comparaison à Yabause (2026-12-04)

Scène commune : l'écran-titre de Saturn Bomberman (Yabause l'atteint vers la trame 7 500 après l'intro vidéo ;
ce noyau, qui saute l'intro en HLE, vers 80 millions de pas). Moyennes RGB par zone (320x224, Yabause trames
8000/8500 stables) :

| zone | Yabause | noyau |
| --- | --- | --- |
| ciel | 89, 56, 97 | 99, 71, 127 |
| logo | 146, 97, 73 | 152, 124, 85 |
| ville | 94, 48, 52 | 115, 72, 59 |
| bas | 114, 70, 48 | 127, 79, 41 |

Les teintes concordent (pas d'échange rouge/bleu) mais le noyau est plus clair, surtout en vert et en bleu.
Les deux images ne sont pas à la même phase d'animation : la mesure n'est donc qu'indicative.

Hypothèse écartée : le calcul de couleur du sprite (`CCCTL` = `$0040`, `SPCTL` = `$3004`, `CCRSA` = `$0500`) n'est pas
rendu par `saturn_vdp.c`, mais un mélange par ratio avec la couche du dessous, essayé puis retiré, ne change pas l'image
(aucun pixel du sprite n'a son MSB à 1). Écart localisé : le contour du logo est noir chez Yabause `(0, 0, 0)` et vert
foncé chez ce noyau `(0, 57, 0)`, avec le même dessin. Ce n'est pas l'écran de fond (mot `$0000` à `$7FFFE`). Le pixel vert vient de NBG0 (aucun sprite VDP1 dessus), entrée de CRAM 4 = `$80E0` (stable de 62 à 100 millions de pas :
ce n'est pas un fondu). Chez Yabause un élément noir recouvre ce contour ; candidats non testés : un sprite VDP1 dont
le pixel vaut 0 mais est opaque (`SPD`), que le tampon de sprite (0 = rien de dessiné) confond avec « transparent »,
ou l'ombre de sprite (`SDCTL` = `$0101` : ombre activée sur NBG0).
Vérification de la première piste : le tampon VDP1 est vide à cet instant (le rendu redessine la liste de commandes à chaque
trame) et la liste contient un polygone `colr=0` (`pmod=$00E0`). Un code de sprite 0 en mode palette est cependant transparent sur
le matériel, donc ce polygone ne peut pas cacher le contour : la première piste est écartée. Reste l'ombre de sprite.
Mesure suivante : NBG0 est ici un **bitmap 256 couleurs** (`CHCTLA` bits 6-4 = 1, bitmap), et les pixels du contour valent
bien le code 4 avec une palette 0 et `CRAOFA` 0 : l'index lu est correct, ce n'est ni un décalage de palette ni un sprite. Le
contenu de la CRAM[4..6] (`$80E0`, `$BCE0`, `$DCE0`, une rampe vert-bleu) est celui que le jeu a écrit. Reste à comparer le
contenu de la CRAM de Yabause à la même trame (le noir viendrait d'une écriture CRAM que nous n'exécutons pas, ou d'un écran
de fond différent), ce qui demande un dump de CRAM côté Yabause.
Réserve : les deux images n'étant pas à la même phase, l'écart de contour peut n'être qu'une différence d'animation de palette
(la rampe CRAM[4..6] est typique d'un effet de brillance) et non un défaut de rendu. À trancher en alignant les phases (même
trame d'animation) avant de modifier `saturn_vdp.c`. `BUP_Write` demande le format réel des chaînes de blocs de fichiers, absent
de la memory map : à documenter d'abord depuis un comportement observé (Yabause `bios.c`), puis à implémenter.

Outil ajouté : `lr_dsy` avec `LR_DUMP_ID=N LR_DUMP_FILE=f` saute la sortie DSY, exécute toutes les trames et écrit le bloc mémoire
libretro `N` à la fin. L'oracle Yabause local (`deepeel-data/oracles/yabause-lr`) expose maintenant `Vdp2Ram` (id 4) et `Vdp2ColorRam`
(id 5). **Piège** : Yabause doit être lancé depuis un dossier contenant `saturn_bios.bin` ; sans lui, le jeu se charge (en-tête dans la
HWRAM) mais l'affichage reste éteint, VRAM et CRAM nulles. Les blocs de Yabause sont en ordre d'octets de l'hôte (mots permutés).

Mesure à la trame 8000 du titre de Bomberman (Yabause, CRAM permutée) contre ce noyau à 80 millions de pas : 416 entrées de CRAM non
nulles contre 758, une seule identique ; la CRAM du noyau est une rampe régulière (`$8000, $BC00, $DC00, $FC00, $80E0…`) sur
`$000-$2FF`, la CRAM de Yabause la vraie palette du titre (`$9466` à l'index 4) avec des entrées jusqu'à `$32F`. Les deux images
sont pourtant presque identiques à l'écran. Charger la VRAM de Yabause dans notre rendu (`SATURN_LOAD_VRAM`/`SATURN_LOAD_CRAM`, avec
nos registres) donne une image brouillée dans les deux ordres d'octets : les deux exécutions n'ont pas la même disposition mémoire
à cet instant, donc la VRAM ne se compare pas octet à octet sans aligner aussi les registres VDP2 (non exposés par l'oracle).
Piste suivante (faite, voir ci-dessous) : les registres VDP2 de Yabause.

**Résultat (2026-12-04) : les deux exécutions ne sont pas dans le même écran du jeu.** Les registres VDP2 de Yabause, rejoués depuis
sa trace matérielle (`YB_HWTRACE`, les écritures de registres jusqu'à la trame 8000), donnent `TVMD` `$8000` (320x224), `BGON` `$000F`,
`CHCTLA` `$0010` (NBG0 en cellules 256 couleurs) ; le noyau, à 80 millions de pas, `TVMD` `$80D2` (640x480 entrelacé), `BGON`
`$0101`, `CHCTLA` `$001E` (NBG0 bitmap). Les écritures de `TVMD` de Yabause viennent de `$06001412`, `$06010212`, `$06010D3E`,
`$06010D9E`, `$06002318` puis `$0609B742` et jamais de `$80D2` ; celles du noyau viennent toutes de `$06062BEA`, une routine générique
qui copie une table de registres VDP2 de `$0608E6F0` : le jeu y a placé la configuration haute résolution. Le noyau ne passe donc
pas par les mêmes écritures d'initialisation que Yabause : l'écran que l'on compare est le splash en haute résolution
(`SPLASH2.GIF`, chaînes `NETLOGO`/`SATLOGO` présentes dans le jeu), pas l'écran-titre de Yabause. Le contour vert n'est donc pas
comparable tel quel à Yabause : il faut d'abord faire suivre au noyau le même chemin (la condition qui choisit la configuration
haute résolution avant `$06062BEA` est la cause à trouver ; elle est probablement liée à l'état laissé par le BIOS HLE).
Outils : `SATURN_DUMP_WRAM`/`SATURN_DUMP_VRAM` (images brutes), l'oracle expose `Vdp2Regs` (id 6) et `Vdp1Ram` (id 7) ;
les registres de l'id 6 de Yabause sont incohérents (copie interne), la trace `YB_HWTRACE` est la référence fiable. `SATURN_VDP2_REGS=1` affiche les registres VDP2, le mot de l'écran de
fond et les premières entrées de CRAM de l'hôte ; `SATURN_CRAM=1` liste la CRAM non nulle.

## Alignement de Bomberman HLE sur BizHawk (2026-12-05)

Dans les captures de diagnostic sans entrées côté m0boy, la première séquence
de commandes CD du jeu commence à la trame 1 du HLE et à la trame 495 de
BizHawk. Le démarrage HLE charge directement le programme du disque. Le
décalage de départ évolue ensuite avec le rythme du lecteur et du jeu.

```sh
deepeel desync log natif.dsy3 bh_tas.dsy3 --live-b --from-b 495 --prefix --frame-alignment \
  --ignore-word 4 --ignore-word 5 --ignore-word 6 --ignore-word 7
```

La commande compare les quatre mots de chaque requête CD depuis le début
du jeu. Retirer les `--ignore-word` compare aussi les réponses. Le contexte
affiche les mots des réponses dans les deux cas.

Le délai HLE des recherches dépend de la distance et du sens du déplacement.
Le lecteur attend aussi de finir les lectures privées des répertoires avant
de relever EFLS. Les rapports périodiques suivent le lecteur et remplacent
seulement une réponse déjà lue jusqu’à CR4. Get File Info renvoie le numéro
de fichier XA, ou zéro en l’absence de champ XA.

Le préfixe commun passe de 378 à 3 758 commandes. À l’index 378,
le jeu demande maintenant un secteur à la fois sur les deux émulateurs
au premier transfert de fichier (`0x63`). À l’index 1 162, il programme
le même numéro de fichier dans le filtre CD (`0x42`).

Le premier écart de requête restant est `5200 0000 0100` à l’index 3 758.
Le jeu demande dix secteurs côté HLE (trame 829) et cinq dans BizHawk
(trame 1408). Le débit observé en amont oscille autour de cinq secteurs
toutes les deux trames. La demande de cinq se reproduit dans une capture
BizHawk sans entrées (trame 1594). Après la suppression du lot précédent,
le premier sondage 0x51 donne déjà cinq secteurs côté HLE, contre deux
côté BizHawk. Le jeu effectue encore des sondages dans les deux cas,
et retrouve respectivement dix et cinq secteurs avant le transfert suivant.

En ancrant la comparaison avant Play Disc, à la trame 775 du HLE et 1354
dans la capture BizHawk, `--report-word 7` relève deux écarts parmi les
251 commandes alignées. Play Disc renvoie immédiatement le FAD demandé
`$342f` dans le HLE, alors que BizHawk répond encore avec l’ancienne
position `$139c`. Le FAD renvoyé concorde ensuite jusqu’à la suppression
des cinq secteurs du premier lot. À cette suppression, la réponse a déjà
trois secteurs d’avance dans le HLE (`$3470` contre `$346d`).
`--skip-op 51` reproduit le même alignement sur la capture de diagnostic
BizHawk qui journalise aussi Get Sector Number. La correction du décompte
à la fin d’une recherche conserve ce résultat. Lors d’un essai, facturer
huit cycles par mot lu sur le bus CD a retardé la demande HLE de cinq
trames, en conservant le même écart de nombre de secteurs.

Pour examiner les sondages sans reconstruire les journaux texte, lancer
m0boy et le pilote BizHawk patché avec `DEEPEEL_SAT_CDLOG_SECTOR_COUNT=1`.
Cette option ajoute `0x51` au domaine `cdlog`. Sur les captures sans entrées,
`desync log A.dsy3 B.dsy3 --from-a 823 --from-b 1590 --only-op 51
--only-op 52 --only-op 62 --list 27` montre le dernier transfert ouvert
sur le même FAD (`$346b`) et les sondages avant sa suppression.
Le HLE compte dix secteurs à la fin de ce transfert et BizHawk sept.
Une trace locale du HLE montre que le DMA lit les 10 240 octets en un seul
burst à la trame DSY 825, puis que le logiciel attend jusqu’à la trame 827
pour terminer le transfert (`0x06`). BizHawk l’ouvre à la trame 1592
et le termine à la trame 1593. Le domaine `irqlog` montre un Draw End
VDP1 (`$4d`) à la trame BizHawk 1593, alors que le HLE n’en reçoit pas
à la trame correspondante 826. Reporter l’échange de framebuffer au
premier HBlank suivant VBlank-out a déplacé l’écart de requête à
l’index 3 743. L’essai a été retiré et le rôle du Draw End reste à établir.

`DEEPEEL_SAT_WATCHW=060bb920:40` suit les écritures sur la même plage physique
que `BIZHAWK_SAT_WATCH_WRITE=060bb920:40`. La trace m0boy inclut le SH‑2
et son horloge maître absolue. La trace BizHawk donne l’horloge de bus dans
la trame. `DEEPEEL_SAT_WATCH_FROM=1588` et
`BIZHAWK_SAT_WATCH_FROM=1588` limitent chacun la sortie aux trames à
partir de 1588 dans leur propre rejeu, numérotées à partir de zéro.
Cela évite de saturer le journal avec les accès antérieurs. Avec un point de surveillance
sur `$0600603c`, BizHawk montre la
remise à zéro du drapeau de dessin vers 14 800 cycles dans la trame et son
passage à 1 vers 78 000 cycles pendant cette séquence. La liste VDP1
contient alors un sprite déformé couvrant 320 × 160 pixels sur les deux
captures. Un délai de dessin fixe de 62 600 cycles combiné au HBlank
suivant déclenche toujours le premier écart de requête à l’index 3 743.

Sur les captures sans entrées, la surveillance de CR1 (`05890018:2`)
mesure environ 902 000 cycles entre `0x61` et `0x06` chez m0boy,
contre 448 000 chez BizHawk. Après `0x62`, le lot suivant est demandé
environ 897 000 cycles plus tard chez m0boy et 445 000 chez BizHawk.
Dans cette fenêtre, la demande m0boy passe à 10 secteurs et celle de
BizHawk reste à 5. Les deux intervalles couvrent environ deux trames
chez m0boy et une chez BizHawk.

Le code du jeu demande l’échange manuel dans FBCR à `$0609dc22`.
Le thread vidéo remet ensuite le drapeau `$0600603c` à zéro et attend
qu’il soit réarmé par Draw End. Au VBlank-out, m0boy a déjà traité
l’échange quand le jeu écrit FBCR. Une simulation qui attend le HBlank
permet au dessin de se terminer pendant cette trame, mais décale la phase
du CD et avance le premier écart de requête à l’index 3 743.
Dans la capture BizHawk sans entrées, le nouveau journal horodaté
situe Draw End environ 64 260 cycles après VBlank-out aux trames
1592–1594. Les deux IRQ du SMPC arrivent environ 7 700 et 350 700
cycles après VBlank-out. Reproduire ces délais avec l’échange au
HBlank a conservé l’écart à l’index 3 743.


## Alignement de Clockwork Knight HLE sur Saturnus (2026-12-05)

Le replay HLE du film ezgames69v3 (Clockwork Knight US, BizHawk 2.4.2) est
comparé à une capture Saturnus du même film dont les masques sont décalés de
240 trames (le démarrage BIOS réel dure ~695 trames, le HLE en saute 460) :
`saturnus-shift-4400.dsy`, aligné avec `desync --offset-b 695 --baseline
--search 64`.

- **Frontière de trame** : mednafen termine sa trame hôte quand VCounter
  atteint le début du blanking haut moins une ligne (ligne 254 de 263 en
  NTSC, `vdp2.cpp VTimings`) ; le replay m0boy s’arrêtait à la ligne 263.
  Le travail que le jeu fait sur VBlank-out (lignes 254–263) passait donc
  à la trame suivante dans la capture BizHawk : avance fantôme d’une trame
  du travail VBlank du noyau. `DEEPEEL_SAT_CAPTURE_LINE=N` (replay) arrête
  chaque trame à la ligne N et aligne le point de capture ; sans cet
  environnement, le point physique (263) reste le comportement.
- **Bit 7 de CR1 (is_cdrom)** : corrigé côté fidélité (m0boy).  Voir la
  memory map (`cdblock.h`).  Avant, le HLE répondait `0100` là où Saturnus
  répond `0180` à chaque statut du jeu (Clockwork Knight démarre avec la
  tête parquée à FAD 645 dans la piste de données, le HLE à 150).
- **Fourche restante** : écrans identiques au pixel près jusqu’à la
  capture 227 (A) / 921 (B).  À 228/922 la cinématique de la chambre
  commence chez B ; A reste noir ~260 trames de plus puis rattrape à
  ~500 — mais les journaux CD (`desync log --ignore-word 4..7`) montrent
  775 commandes strictement identiques réparties sur 414 trames côté HLE
  contre 215 côté Saturnus : le jeu côté HLE consomme les mêmes secteurs
  deux fois plus lentement en trames.  Les boucles chaudes du maître HLE
  dans cette fenêtre sont 060346D0–06034A40 (pilote CD du jeu) et
  06075B80–06075BD0 ; le signal attendu par secteur reste à identifier
  (classe Draw End / échange framebuffer de Bomberman).
- **Méthode** : le patch oracle BizHawk (`tools/bizhawk_ss_mednafen.patch`,
  `tools/bizhawk_ss_nyma.patch`, `tools/yabause_dsy.patch`) ne contient
  que de l’instrumentation (domaines DSY, journal CD, journal d’IRQ,
  anneaux d’écriture) — aucune modification de timing : les écarts se
  corrigent dans le noyau, jamais dans l’oracle.
- **Vitesse de lecture configurable** (m0boy `DEEPEEL_SAT_CD_SPEED`, 1 =
  lecteur réel) : à x2 la fenêtre de 775 commandes se comprime de 414 à
  276 trames ; à x4 la chambre apparaît dès la capture 213 contre 229
  chez Saturnus — Saturnus livre bien son flux plus vite que le pacing
  moyen de 150 secteurs/s.  Mais la forme de la fourche ne suit pas :
  chez Saturnus la chambre se découpe d’un bloc (0 → 38 691 pixels non
  noirs en une trame, B923, offset 694 → capture 229) puis se complète
  lentement ; côté HLE, à x2 comme à x4, elle se dessine
  progressivement sur ~200 trames (courbe 12 k → 41 k pixels identique,
  seule l’origine avance).  Le jeu décode donc la chambre pendant
  l’écran noir puis la bascule par un échange de framebuffer que le HLE
  ne restitue pas : la vraie correction est la classe « Draw End /
  échange FB » de Bomberman, pas la vitesse du lecteur.
- **Fenêtre VDP1 et échange de framebuffer** (m0boy, 2026-12-05) : la
  correction était là.  (1) La fenêtre des registres VDP1 est les 32
  premiers octets de la fenêtre framebuffer ($05C80000-$1F), pas une
  zone séparée — le noyau la répondait à une adresse distincte et le jeu
  n'écrivait donc aucun registre (aucune trace d'écriture en 260 trames,
  TVMR/FBCR à zéro là où Saturnus porte TVMR=0x0003, FBCR=0x0002).
  (2) Le VDP1 a deux framebuffers de 256 Ko ; l'affichage montre celui
  où le VDP1 ne dessine pas, l'échange se fait au VBlank (FCM effacé =
  automatique, FCM posé = manuel avec FCT) et PTMR bit 1 relance le
  dessin dans le tampon devenu côté dessin ; EWRR/EWDR effacent ce
  tampon quand TVMR.VBE est posé.  (3) Le BIOS réel laisse après son
  init TVMR=0x0003, FBCR=0x0002 (FCM, pas d'échange automatique),
  PTMR=0x0002, EWRR=0x58E0, EDSR=0x0001 (Saturnus, Clockwork Knight US
  à son démarrage) — le HLE BIOS m0boy applique ces valeurs ; sans FCM
  les tampons s'échangeraient à chaque VBlank et les écritures directes
  du jeu alterneraient entre les deux moitiés.  Résultat : la chambre de
  l'intro se publie maintenant d'un bloc côté HLE (0 → ~36 000 pixels
  en une trame à ~434 contre 229 côté Saturnus) au lieu du remplissage
  progressif sur ~200 trames ; l'écart restant est la consommation CD
  deux fois plus lente (fenêtre de 775 commandes), signal par secteur
  toujours à identifier.


## Comparaison native / Yabause de la cinématique de Bomberman (2026-12-04)

Mesures de l'outil (Bomberman Saturn, sans film d'entrées, `desync` sur `cdlog` et `image`), pas des mesures matérielles.

- **Décalage de départ** : le premier journal CD de Yabause est à la trame 441 (vrai BIOS : lecture du disque trames 441–595, attente
  du logo jusqu'à la trame 699) ; la première commande du jeu (`75` puis `04`) est à la trame 699 de Yabause et à la trame 1 du
  noyau, dont le BIOS HLE saute tout le démarrage. Ce n'est pas un défaut du noyau : à partir de là, 378 commandes identiques
  durent 242 trames (noyau) et 245 (Yabause).
- **Débit du lecteur** : le noyau livre un secteur toutes les 1/150 s de temps émulé (`SECTOR_CYCLES` = 180 523 cycles maître,
  lecteur 2x), y compris pendant un transfert hôte (les secteurs s'ajoutent en queue du tampon). Avant ce réglage la cinématique
  natif avançait 1,24 fois plus vite que Yabause ; le décalage d'images dérive maintenant de 656 à 610 trames sur 1000 trames.
  `DEEPEEL_SAT_CDTRACE=1` trace tampon, adresse de trame et transfert à chaque tick.
- **Accord** : trois blocs de commandes communs (378, 2375 et 222) ; l'écart moyen d'image entre trames appariées est de 2 à 3
  sur 255 de la trame native 700 à 4000. Les écarts de 12–15 relevés à quelques trames sont la même scène à quelques trames près.
- **Divergence connue** : à la trame native 655 le jeu attend 3 trames entre deux scrutations du tampon, 2 chez Yabause. C'est le
  rythme d'exécution du code du jeu (précision en cycles du SH-2), pas le bloc CD. Reste à traiter.
- Titre, attract et premier niveau : constatés dans la fenêtre par le propriétaire, pas de contrôle automatique. Le film d'entrées
  (`--tas`) n'est pas rejoué dans cette comparaison.

## Jouer sur PC

```sh
deepeel saturn play /chemin/vers/le/disque.mdf
```

Le mode jeu ouvre une fenêtre Vulkan et utilise la première manette reconnue
par SDL2 sur le port 1. Le rendu logiciel est disponible avec
`DEEPEEL_SATURN_VIDEO=software`. La croix et le stick gauche dirigent le jeu.
Start lance la partie. Au clavier, utiliser les flèches, Entrée (Start),
Z/X/C (A/B/C), A/S/D (X/Y/Z) et Q/W (L/R). Échap ferme la fenêtre.

Le son sort par SDL2 en stéréo à 44,1 kHz. Le mixage direct PCM du SCSP utilise
l'adressage, le pas et les boucles des voix déjà suivis par le core m0boy
(`353da53` ou plus récent).
Enveloppes, FM, DSP et pistes CD audio sont émulés (23 décembre 2026) :

- **Durées d'enveloppe** : table « AEG transition time » de Sega (attaque et décroissance de 96 dB, du taux 2
  au taux 63). Les anciennes durées étaient environ 20 fois trop courtes : les bruitages de NiGHTS claquaient.
- **LPSLNK** (bit 14 du registre `+0xA`) : l'attaque dure jusqu'au début de la boucle.
- **Fin d'un son non bouclé** : KYONB est effacé. C'est déduit de la mesure, pas écrit dans le manuel : sur
  9 000 trames de NiGHTS, 544 voix finies étaient sinon relancées par le KYONEX d'une autre voix.
- **Horloge** : un jeu en 352 points tourne à 28,6 MHz après `SYS_CHGSYSCK` (CKCHG352). Le BIOS HLE envoyait la
  commande suivante avant la fin de CKCHG, qui était perdue : son et CD allaient 6,6 % trop vite par rapport à
  l'image. Mesure après correctif : 737 échantillons par trame, comme avec le vrai BIOS (736).
- Non comparé à l'enregistrement d'un oracle audio. `saturn_host --wav FICHIER` enregistre le son à cet effet.

L'option `--mute` coupe la sortie audio. Le mode `explore` conserve ses
entrées reproductibles et fonctionne sans périphérique.

`DEEPEEL_SAT_RECORD=fichier` en mode jeu écrit le masque natif de chaque
trame (deux octets little-endian) dans `fichier`. Le fichier se rejoue
trame par trame sans périphérique :

```sh
DEEPEEL_SAT_RECORD=/tmp/session.pad deepeel saturn play disque.cue --bios-hle us-1.00a
deepeel saturn explore disque.cue --dsy-pad /tmp/session.pad --dsy /dev/null \
  --dsy-no-image --dsy-frames 1200 --nvram ~/.local/state/deepeel/saturn.nvram
```

Le rejeu repart du même état de sauvegarde que la session ; copier le fichier
NVRAM avant celle-ci si la configuration doit rester identique. Le mode jeu
n'a pas de sauvegarde d'état en mémoire : la reproductibilité passe par ce
fichier de pad et par la sauvegarde interne de la suite.

## Rendu sur PC

Avec `--dsy-window`, la fenêtre et le domaine DSY `image` partagent le rendu
de la trame. La capture conserve son recadrage RGB888 de 320 × 224 pixels.

Sur PC, Vulkan est essayé lors du premier rendu. Le VDP1 rasterise sa liste
de commandes en logiciel par défaut. Le VDP2 compose les fonds, résout les
palettes et intègre le framebuffer VDP1 sur GPU. Dans la fenêtre de jeu,
`DEEPEEL_SATURN_VDP1_VULKAN=1` active la rasterisation VDP1 expérimentale
sur GPU. Chaque commande de lancement traite la liste avec la VRAM en vigueur
et écrit dans le tampon de dessin GPU. Le VDP2 lit directement le tampon GPU
affiché. Un accès du SH-2 ou du DMA au framebuffer, une sauvegarde d’état ou
une capture des tampons synchronise les pixels nécessaires côté hôte.
Le moteur compare les mémoires vidéo au miroir précédent et envoie les pages
modifiées par groupes de pages contiguës. Sur un GPU intégré, si Vulkan
fournit une allocation locale et cohérente visible du CPU, les pages sont
écrites directement dans cette allocation et la capture peut la lire sans
copie intermédiaire. Les autres appareils utilisent un tampon de transfert.

Les codes de fin de texture sont traités dans les deux moteurs de rendu.
Quand le bit ECD de `CMDPMOD` vaut zéro, le VDP1 masque le premier code et
arrête la ligne au second. À la trame 1660 du film 4236M de Clockwork Knight,
la comparaison DSY3 associe les contours blancs du titre à ces codes dans
les textures VDP1. Le correctif modifie l’image sans changer la VRAM VDP1,
les registres VDP2 ni la CRAM du HLE à la trame comparée.

Pour un quadrilatère déformé dont les deux bords progressent dans le même
sens vertical, le shader VDP1 cherche par dichotomie la première travée
qui peut couvrir la ligne de sortie et s’arrête quand les deux bords
l’ont dépassée. Sur les longues travées obliques, il cherche aussi le
premier pixel potentiellement visible si les codes de fin de texture
sont désactivés. Avec ces codes actifs, le shader parcourt les texels qui
précèdent la zone visible pour détecter une fin de travée. Le test Vulkan
compare le résultat au rendu logiciel dans les deux modes.

Avec `--dsy-window` seul, l’image composée est présentée directement dans une
swapchain Vulkan. La présentation de l’image composée ne relit pas les pixels
côté CPU. La décoration native affiche les trames émulées par seconde et
le rapport au temps réel NTSC (59,82 trames/s), par exemple `72.0 fps  1.20x`
avec `DEEPEEL_NO_PACE=1`. Dans ce mode, Vulkan choisit une présentation
immédiate ou de type mailbox si le pilote la propose.
Pour le domaine DSY `image`, Vulkan recadre et convertit la trame
en RGB888 sur GPU. Seuls les 215 040 octets de ce domaine sont relus.
`--dsy-ppm` récupère l’image entière à sa résolution native. Pendant
l’affichage direct, le CPU peut avancer l’émulation de la trame suivante
pendant que le GPU dessine.

Associer `--dsy-no-image` à `--dsy` pour enregistrer les autres domaines
DSY sans relire les pixels, y compris avec la fenêtre Vulkan ouverte. Le
backend garde la couche VDP1 et l’image composée en mémoire GPU et réutilise
chacune tant que ses entrées restent identiques. Les compteurs de balayage
et TVSTAT restent visibles dans les domaines DSY. Ils ne déclenchent plus
de recomposition Vulkan. Tant que l’image est identique et que la fenêtre
ne demande pas de rafraîchissement, le backend laisse la dernière image
affichée et évite une nouvelle soumission à la swapchain. Les captures
réutilisent les pixels déjà relus.
Si l’affichage est désactivé, la fenêtre efface directement l’image de la
swapchain.

La boucle de rejeu CLI exécute les instructions SH-2 par trame. Elle évite
le suivi de provenance ROM propre à l’exploration et regroupe les compteurs
de bilan en fin de trame. Les sondes demandées restent actives.
Sur 240 trames de Bomberman avec le Radeon Rembrandt, fenêtre Vulkan
et temporisation désactivée, ce chemin a réduit le temps d’émulation
de 25,35 à 21,46 ms par trame lors d’un essai avant/après.

`DEEPEEL_SATURN_TIMING=1` affiche le temps moyen d’émulation et le temps
moyen consacré au rendu, à la présentation ou à la capture demandée. Sur
240 trames de Bomberman sur le Radeon Rembrandt, fenêtre Vulkan seule et
sans temporisation logicielle, la mesure donne 27,2 ms d’émulation et
0,17 ms de sortie par trame. Cette dernière mesure couvre le temps passé
côté hôte, y compris une attente GPU éventuelle.

Dans Clockwork Knight, avec les deux VDP sous Vulkan, `DEEPEEL_NO_PACE=1`
et sans capture, le passage des maisons qui tombent est descendu à 0,6×.
Sur 150 sondages espacés de 13 ms, le thread principal attendait une
synchronisation DRM 87 fois et le thread d’émulation Saturn attendait un
futex 93 fois. Le relevé date d’avant l’optimisation des longues travées
obliques. Il ne distingue pas le rendu Vulkan de la présentation. Le
gain de cadence sur ce passage reste à mesurer.

En fenêtre Vulkan directe, le titre publie le numéro de trame au plus dix
fois par seconde pendant le jeu pour limiter le coût de la décoration
de la fenêtre.

Le VDP1 place les sprites redimensionnés selon leur ancre verticale
haute, centrale ou basse, dans le rendu logiciel comme dans Vulkan.
Dans Clockwork Knight, l’ancre basse erronée pouvait placer le personnage
une hauteur de sprite trop bas et le faire apparaître enfoncé dans les
cubes à lettres. La correction a été vérifiée en jeu avec Vulkan. Le
test de parité contrôle les bornes Y des trois ancrages.

Dans une capture sans image de 240 trames, la suppression des lectures
WRAM redondantes de l’observateur de bus fait passer le temps d’émulation
de 27,7 à 25,3 ms par trame sur la même machine. Les domaines DSY conservés
sont identiques octet pour octet.

`DEEPEEL_SATURN_FB_PROBE=1` compte les lectures SH-2, les écritures SH-2 et
les écritures de valeurs non nulles dans la fenêtre du framebuffer VDP1
(`$05C80000–$05CBFFFF`). Sur les 7 200 premières trames de Saturn Bomberman
en HLE, sans entrée, les 131 072 écritures portaient toutes la valeur zéro
et aucune lecture SH-2 n’a été observée. Le runtime actuel ne prend pas
cette plage comme source de DMA SCU, donc cette sonde ne permet pas de tirer
de conclusion sur les lectures DMA du matériel. Le framebuffer rasterisé
de Vulkan reste distinct de la fenêtre mémoire visible par la machine.
Un rejeu avec des pressions START/A a également donné zéro lecture SH-2
sur les 6 700 trames atteintes. Ce rejeu s’est interrompu avant les 10 000
trames demandées.

Sur le Radeon intégré Rembrandt, les 1 000 premières trames de Bomberman
en HLE donnent une capture DSY identique au rendu logiciel. Le test de
parité synthétique passe sur ce Radeon et sur llvmpipe.

Utiliser `DEEPEEL_SATURN_VIDEO=software` pour sélectionner le rendu logiciel.
Le rendu logiciel sert aussi de repli quand Vulkan ou la double précision
dans les shaders est indisponible. `-DBUILD_SATURN_VULKAN=OFF` exclut ce backend
de la construction. Avec le SDK Vulkan et `glslangValidator`, le test
`saturn_vulkan` compare le rendu des deux VDP au logiciel et vérifie aussi
des pixels du framebuffer brut du VDP1.

`DEEPEEL_SAT_SNAPSHOT=2800,3400,3600` rend et écrit seulement ces trames
(`snap2800.ppm`, … dans `DEEPEEL_SAT_SNAPSHOT_DIR`), sans écrivain DSY : utile
pour suivre une séquence longue sans payer la capture complète. Le rendu choisi
est celui du backend vidéo courant (Vulkan ou `DEEPEEL_SATURN_VIDEO=software`).

`DEEPEEL_SAT_RAMDUMP=ADDR:HEXLEN:FRAME[:PATH]` écrit une plage du bus physique
tel que le voit le jeu à une trame donnée (par exemple le code SH-2 chargé en
WRAM haute), sans capture DSY. Combiné à `DEEPEEL_SAT_WATCHW`, il sert à lire la
fonction qui a fait un accès matériel repéré.

`DEEPEEL_SAT_TVMD=1` journalise chaque changement du bit d'affichage (TVMD
bit 15) avec la trame, et `DEEPEEL_SAT_PCSAMPLE=1` échantillonne, à chaque fin
de trame, le PC/PR/GBR du maître (ou du contexte esclave courant) et le PC de
l'autre SH-2 : de quoi distinguer une image noire normale d'un jeu qui tourne
sans rallumer l'affichage.

`DEEPEEL_SAT_FORCE_DISPLAY=FRAME` force le bit d'affichage de TVMD à une trame
donnée, sans toucher au reste de l'état : il montre ce que le jeu afficherait
si l'écran était rallumé, et distingue « le jeu n'a pas fini son image » d'un
simple appel d'activation manquant. `DEEPEEL_SAT_DMALOG=1` journalise chaque
transfert DMA SH-2 démarré (canal, SAR/DAR/TCR/CHCR, trame, PC appelant) : les
jeux Saturn chargent leurs tables de registres VDP2 et leur VRAM par DMA, donc
une étape absente s'y voit.

`DEEPEEL_SAT_DSY_VDP1_FB=1` ajoute deux domaines à la capture Saturn.
`vdp1display` contient les octets du tampon affiché par le VDP2 et
`vdp1draw` ceux du tampon de dessin. Les noms suivent le rôle des
tampons lorsqu'ils s'échangent. Comparer ces domaines avec `vdp1`,
`vdp1reg`, `vdp2reg` et l'image pour localiser une disparition des
sprites. Chaque domaine supplémentaire contient 256 Kio avant
compression.

## Recompilation SH‑2 guidée par la couverture

`--sh2-coverage` exporte les mots d'instruction lus par les deux SH‑2.
L'exploration inclut les chemins forcés parcourus par deepeel. Une capture DSY
ou une session `play` peut aussi alimenter le profil. Le profil inclut les
slots de délai et le code exécuté en WRAM, même lorsque ce code vient du CD
ou a été réécrit. Garder les profils d'un vrai jeu hors des dépôts.

```sh
deepeel saturn explore jeu.iso --max-total 1000000 --sh2-coverage /tmp/jeu.sh2
m0recomp --system saturn --target desktop --coverage /tmp/jeu.sh2 -o /tmp/jeu-saturn jeu.iso
cmake -G Ninja -S /tmp/jeu-saturn -B /tmp/jeu-saturn/build -DCMAKE_BUILD_TYPE=Release
cmake --build /tmp/jeu-saturn/build
SATURN_NATIVE_STATS=1 /tmp/jeu-saturn/build/saturn_host jeu.iso --steps 1000000
```

Répéter `--coverage` pour réunir plusieurs parcours. m0recomp spécialise en
C les instructions séquentielles couvertes. Le runtime garde la lecture réelle
du mot SH‑2 et sélectionne sa traduction par valeur. Les sauts, les exceptions
et les mots séquentiels absents du profil passent par le chemin habituel.
`saturn_host --interp` force ce chemin pour les comparaisons.

La cible PC produit le lecteur de m0boy (rendu Vulkan, son, manette) avec les traductions générées. Il ne
dépend pas des sources de deepeel.

```sh
m0recomp --system saturn --target pc --coverage /tmp/jeu.sh2 -o /tmp/jeu-pc jeu.iso
cmake -G Ninja -S /tmp/jeu-pc -B /tmp/jeu-pc/build
cmake --build /tmp/jeu-pc/build
/tmp/jeu-pc/build/saturn_host jeu.iso
```

En mode `deepeel saturn play`, un thread exécute les deux SH‑2 et transmet l'audio à SDL.
Le thread principal traite les entrées, la fenêtre et la soumission Vulkan.
Le moteur conserve l'ordre des accès au bus des deux SH‑2. Régler
`DEEPEEL_SATURN_SINGLE_THREAD=1` pour faire tourner l'émulation sur le thread
principal. Pour activer les traductions dans une compilation directe de
deepeel, utiliser `-DSATURN_NATIVE_HEADER=/tmp/jeu-pc/runtime/saturn_native_ops.inc`.
`DEEPEEL_SATURN_INTERP=1` force l'interpréteur SH‑2 et
`DEEPEEL_SATURN_NATIVE_STATS=1` affiche le nombre de mots exécutés en natif.
Le choix du moteur SH‑2 est indépendant de `DEEPEEL_SATURN_VIDEO`.

### Vitesse du projet généré (LTO, PBO, ticks différés)

Mesures de l'outil sur Bomberman (60 M d'instructions SH‑2, machine concrète, pas du matériel) :
17 M instr/s avant, 25 M avec les ticks de périphériques différés, 35 M avec LTO, 63 M avec LTO + PBO.

- **Ticks différés exacts** (runtime m0boy) : le maître accumule les cycles dus (`owed`) et ne réveille les périphériques
  qu'à l'instruction qui franchit la prochaine échéance (`deadline` : ligne vidéo, FRT, WDT, CD, 68000 son, RTC, sprite,
  SMPC). Tout accès hors RAM de travail synchronise d'abord. Le chemin exact reste pour l'esclave, `observe` et `probe`.
  Vérifié : même état final (registres, horloge, hash mémoire) que le chemin tick par instruction à 0,7 M, 3 M et 20 M pas.
- **LTO** : `SATURN_LTO=ON` par défaut (`-flto -fno-semantic-interposition -fno-plt`), appliqué au runtime et, pour la
  cible PC, au front Vulkan.
- **PBO** en deux passes : `-DSATURN_PBO=GENERATE`, jouer (le profil va dans `SATURN_PBO_DIR`), puis `-DSATURN_PBO=USE`
  (`-fprofile-use -fprofile-partial-training`, le code jamais exécuté reste optimisé en taille).
- **Cible PC** : présentation directe Vulkan (`dp_saturn_window_start`), comme l'interpréteur, sans tampon CPU intermédiaire.

`DEEPEEL_SAT_BUPLOG=1` journalise chaque appel rendu par l'HLE de sauvegarde
interne (fonction, `r4..r7`, pile) et les premiers octets comparés par
`BUP_Stat`. `DEEPEEL_SAT_BUPTRACE=1` journalise chaque accès du bus à la
sauvegarde interne `$00180000..$0018FFFF` (lecture/écriture, largeur, trame,
PC). Les deux servent à expliquer pourquoi un jeu ne retrouve pas ses fichiers.

`DEEPEEL_SAT_POKE=ADRESSE_HEX:OCTET_HEX:TRAME` écrit un octet sur le bus à la
trame donnée (une fois), pour vérifier l'effet d'une variable du jeu sans
recompiler : par exemple `DEEPEEL_SAT_POKE=002ff636:0:1290` lève le drapeau
qui masque la liste des journaux de NiGHTS.

## Cadence vidéo dynamique (2026-12-14)

Le runtime utilisait une seule longueur de ligne, `1716` cycles, et donc une trame de `263 × 1716 = 451 308`
cycles quel que soit le mode d'affichage. Le compteur H du VDP2 est pourtant divisé en points de quatre cycles :
**427 points** par ligne en mode 320/352 points et **455 points** en mode 640/704 (`HTimings` de la référence
Saturnus, `vdp2.cpp`), sur **263 lignes**. Une trame vaut donc `427 × 4 × 263 = 449 204` cycles en 320/352 et
`455 × 4 × 263 = 478 660` en 640/704.

`saturn_line_cycles()` et `saturn_frame_cycles()` (`saturn_devices.c`) lisent désormais `TVMD.HRESO` bit 0 à chaque
échéance. Tous les usages de l'ancienne constante suivent : bords HBlank/VBlank/actif et fin de trame, VCNT et HCNT
(`HCNT = position / 4`, HBLANK après 320 ou 352 points visibles), seconde RTC, conversion des 4 MHz du SMPC,
livraison des secteurs CD (`trame × 2/5 / vitesse`), bornes de seek et d'arrêt mémoire du SH-2.

Validation sur le TAS NiGHTS 3810M (rejeu `deepeel` et harnais de référence Saturnus/BizHawk 2.2.1, mêmes entrées) :
la référence passe `HRESO` de 0 à 1 à la trame **494** et sa durée de trame mesurée passe de `449 204` à `478 660`
cycles ; `deepeel` fait la même bascule à la trame **493** avec les mêmes durées. L'ancienne valeur était donc
0,47 % trop longue en 320/352 et **5,7 % trop courte** en 640/704 (`478 660 − 451 308 = 27 352`), un écart de
cadence qui s'accumulait sur toute la phase 640 du film.

Tests : `saturn_hblank` vérifie la ligne de 1820 cycles, HCNT à 330 points et HBLANK après 352 points en 640 ;
`saturn_vdp`, `saturn_pad`, `saturn_scu_dma` et `saturn_cd` dérivent leurs durées des nouvelles fonctions au lieu
des constantes `1716`/`451308`. Ce sont des observations de l'outil sur le film, pas des mesures matérielles.

## Sondes CD, DMA, DSP et esclave SH-2 (2026-12-14)

Pour localiser les écarts de chronologie d'un film, le runtime expose quatre journaux hors défaut :
`DEEPEEL_SAT_SECDELIV=1` (chaque secteur livré au tampon hôte, trame et FAD), `DEEPEEL_SAT_DMADBG=1` (canal,
source, destination, octets et PC de chaque DMA SCU), `DEEPEEL_SAT_SCUDBG=1` (chaque démarrage du DSP SCU) et
`DEEPEEL_SAT_SLAVEDBG=1` (entrée choisie à l'allumage de l'esclave, puis nombre d'instructions esclave par
trame). Le rejeu NiGHTS 3810M montre un esclave à 239 330 instructions par trame après `SSHON`, sans coût de bus
pour le maître : voir `SYNC.fr.md`.

## Bus SH-2 partagé et cache (2026-12-14)

Le bus SH-2 et le cache SH7604 sont maintenant modélisés par défaut dans `sh2.c`, sur le modèle de Saturnus
(`ss.cpp` `BusRW`, `sh7095.inc` `MemReadRT`/`MemWriteRT`) :

- horloge de bus globale `bus_until` : une lecture work RAM non cachée occupe 7 cycles, une écriture 4 cycles
  arrondis à la frontière de quatre ; le maître et l'esclave se sérialisent donc sur le même bus ;
- échéance `ma_until` par CPU : une lecture de données ne bloque pas l'instruction courante, mais le prochain
  fetch attend la fin du transfert (même si sa ligne est en cache) ;
- cache unifié par CPU : 4 voies × 64 ensembles × lignes de 16 octets (4 Kio), tags seulement — la work RAM
  reste la source des données ; remplacement LRU à six bits identique à `sh7095.inc` ; un remplissage de ligne coûte
  7 cycles, un hit de données rien, un fetch manqué paie ses 7 cycles immédiatement comme
  `timestamp = SH7095_mem_timestamp` ; les accès B-bus facturés occupent la même horloge (`bus_occupy`) ;
  les registres on-chip `$FFFFFE00-$FFFFFEFF` paient leur coût (`OnChipRegRead` : 11-12 cycles pour `$FE00-$FE1F`,
  soit +9 chez nous car la base d'instruction en porte déjà deux ; 3 pour `$FE60-$FE9F`/`$FEE0-$FEFF`, 1 ailleurs,
  +1 pour `$FFFFFF00-$FFFFFFFF`) — une boucle d'attente FRT de l'esclave tourne ainsi 29 916 fois par trame contre
  29 780 dans Saturnus ;
- activation par `CCR.CE` (`$FFFFFE92` bit 0) ; une demande de purge (bit 4) vide les tags et s'auto-efface ;
- une écriture CPU met à jour sa propre ligne et invalide la ligne correspondante dans le cache de l'autre CPU ;
  les écritures DMA SCU et DMAC invalident les deux caches.

`DEEPEEL_SAT_BUS_CACHE=0` restaure l'ancien accès libre pour les fixtures ciblées. Le test `saturn_bus` couvre
les coûts hit/miss, l'écriture traversante sérialisée et le remplissage après invalidation DMA. Sur le rejeu
NiGHTS 3810M, le tick utile passe de la trame 902 à la **trame 908** ; la référence (`REF_TICKW`, mesure corrigée)
est à la **trame 912**. La rafale de copie est aux trames 907-908 contre 910-912, et les chargements passent de
678/692 à 686/700 (référence 692/706). L'ordre relatif est identique (copie avant tick), l'écart restant est un
avance de quatre trames.

**Écart connu (14 déc.).** Le modèle ne distingue pas encore la WRAM basse de la WRAM haute. Dans `ss.cpp`
(`BusRW`), la WRAM basse coûte **7 cycles par transfert de 16 bits** (un accès 32 bits est découpé en deux, soit
14 cycles) en lecture comme en écriture ; la WRAM haute coûte 7 en lecture et 4 arrondis en écriture. De plus
`MemWriteRT`/`write_finish_timestamp` font que l'écriture occupe le bus et bloque le fetch suivant via `MA_until`,
alors que le modèle actuel d'écriture ne facture que l'attente d'arbitrage et ne met pas `MA_until` à jour. La
boucle `$0604AA10` (écriture longue en LWRAM à `$002FC000`, 3 136 tours) coûte ainsi 14 cycles/tour dans la
référence contre 6 chez nous, et le travail entre deux commandes SMPC observé aux trames 668/670 passe de
79 833 à 29 657 cycles. Le détail et l'effet sur la synchro sont dans `SYNC.fr.md`.
Observations de l'outil sur le film, pas des mesures matérielles.

## Cache SH7604 en accès direct (15 décembre 2026)

Le cache SH7604 (4 voies × 64 sets × 16 octets) est adressable directement par
les fenêtres du SH-2 : `$60000000` (région 3) pour les tags/LRU, `$80000000`
et `$C0000000` (régions 4 et 6) pour les données, `$40000000` et `$A0000000`
(régions 2 et 5) pour la purge associative. Les accès directs ne passent pas
par le bus externe ; le bit de validité des tags est dans le bit 31 de
`Tag` (1 = invalide) et l'adresse de tag est `A & (0x7FFFF << 10)`. Une
écriture de tag utilise `A & 4` pour la validité et `V >> 4` pour le LRU. Sur
petit-boutiste, l'index dans `Data[4][16]` subit
`((idx & ~(sizeof(T)-1)) ^ (4-sizeof(T)))`, ce qui revient à stocker les
octets dans l'ordre grand-boutiste du bus.

NiGHTS utilise `$C0000000` comme mémoire de travail sur l'esclave
(`$0600F2F0`, pile `$C00007E8`) ; sans ces fenêtres le compteur de boucle
devient négatif, l'esclave ne rend jamais la main et le maître attend le FRT
`ICF`/`SINIT` jusqu'au timeout. Modèle m0boy : `SaturnCacheSet.data[4][16]`,
remplissage/lecture/écriture traversante des lignes, accès directs et purge
dans `sh2.c` ; les tags gardent l'adresse avec le bit 0 comme validité.


## Fin d'un DMA du SCU : les instructions suivantes passent d'abord (2026-12-24)

Un DMA du SCU occupe le bus des milliers de cycles (1 536 octets vers la mémoire son : environ 10 000 dans notre modèle). Le
SH-2 continue depuis son cache tant qu'il n'a pas besoin du bus : les instructions qui suivent le lancement sont finies bien
avant l'interruption de fin. m0boy fait le transfert d'un coup et prenait cette interruption une instruction après
l'écriture de lancement. Un programme qui arme là son drapeau « transfert en cours » effaçait donc le « terminé » du
gestionnaire et attendait sans fin (Sweeper Squad, `$06028CF0`). Corrigé dans m0boy `d91129e` ; test `saturn_dma_end`. Le
délai retenu, une instruction de plus, est le minimum qui rétablit l'ordre : ce n'est pas une mesure faite sur console.

## HLE comparé au vrai BIOS sur 12 autres disques (2026-12-24)

3 600 trames par disque et par mode : aucune lecture du BIOS sans réponse, aucun blocage après la correction ci-dessus. Les
deux `bestentry` prenaient peu d'interruptions dans les deux modes (3 751 avec le BIOS) ; ils en prennent maintenant 16 352
avec le BIOS et 17 985 en HLE. Film NiGHTS natif en HLE, 69 110 trames : identique avant et après. Liste et réserves :
`targets/saturn/LIVRAISON.fr.md` de m0boy.
