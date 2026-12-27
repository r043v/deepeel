# Saturn — inventaire et timing des autres CPU et puces

Suite de `docs/platform/saturn/cpu/SH2.md`, avec la même méthode : conserver le modèle matériel
par défaut, croiser trois oracles (Saturnus/BizHawk, Ymir, Yabause) et ne
sélectionner un profil de compatibilité que par un choix de construction valué.
Les nombres sur ROM réelle restent des observations de l'outil, pas des mesures
du matériel.

## Inventaire et état

| puce | modèle actuel | timing | oracles | état |
|---|---|---|---|---|
| **SH-2 ×2** (28,63636 MHz) | interpréteur + cache + bus partagé | table instruction par instruction, 4 profils | les trois | **fait** (`docs/platform/saturn/cpu/SH2.md`, `test_sh2_timing`) |
| **68000 son** (MC68EC000, 11,2896 MHz) | cœur partagé (`m68k_interp.h`) sur bus Saturn | table du manuel MC68000 par opcode, budget converti par `420/394` millièmes | manuel (Saturnus et Yabause ne sont pas des références de cycles) | **fait** (`test_saturn_m68k_timing`) |
| **SCSP** (32 slots, 44,1 kHz) | registres, slots, timers A/B/C, interruptions | un échantillon toutes les **256** périodes 68k | Saturnus `scsp`, Ymir, Yabause | partiel : DSP interne SCSP non modélisé |
| **SCU DSP** (DSP 32 bits) | interpréteur complet : 256 mots, 4 banques, AC/P 48 bits, DMA | **1 instruction / 2 cycles maître**, branchement à slot | Saturnus `scu.inc`/`scu_dsp_*.cpp`, Yabause `scu.c` | **fait** (`test_saturn_scu_dsp`) |
| **VDP1** | parcours de liste au fil des cycles, échange à la ligne 9 | 16 cycles par fetch + coût par commande (12/ligne + 1/pixel, ±MSB, gouraud/CLUT) | Saturnus `vdp1.cpp`/`vdp1_common.h`, Ymir, Yabause | **fait** (coûts par commande exacts sur le rejeu) |
| **VDP2** | lignes issues de `TVMD.HRESO` | 1 708/1 820 cycles par ligne ; VBlank IN **424 060**, OUT **14 560** | Saturnus `vdp2.cpp`, Ymir, Yabause | aligné sur les IRQ mesurées |
| **SMPC** | commandes, INTBACK, SF, RTC | 92 cycles (RESENAB/RESDISA), 300 sinon, INTBACK `120 + 2×380` + ports | Saturnus `smpc.cpp` | partiel : automate complet non modélisé |
| **CD block** | commandes CR1..CR4, tampon 200 blocs, HIRQ | **64** cycles de dispatch, **190 909** cycles/secteur | Saturnus `cdb.cpp`, Ymir, Yabause | cadence et seeks fidèles ; chargeur en avance (voir `SYNC.fr.md`) |
| **SCU DMA / DMAC SH-2** | transferts minutés par unité | `dma_access_cost()` (source + destination) | les trois | partiel : priorités et vol de cycle non modélisés |
| **Bus / cache** | bus partagé, cache 4 voies 4 Kio | WRAM 7/4, ligne 7, on-chip +9 | Saturnus `ss.cpp`, Ymir | fait pour le SH-2 |

## Timing connu, par puce

### 68000 son

- horloge 11,2896 MHz dans les deux modes NTSC ; conversion depuis l'horloge
  maître en millionièmes (`sound_clock_ratio` vaut 420092 par défaut et
  394240 avec `smpc_dot352`) ;
- l'échantillon SCSP tombe toutes les 256 périodes 68k (`sample_acc`) ;
- les timers A/B/C comptent ces échantillons à travers leur prescaler
  `2^TACTL`, puis lèvent `SCIPD`/`MCIPD` (sources 6-8) ;
- l'interruption 5 est l'autre CPU.

**Timing par opcode.** Le cœur partagé (`targets/m68k/runtime`)
facture à chaque instruction la table du **manuel MC68000** (section 8,
`md_m68k_time.h`) : coût de base + temps de calcul d'adresse effective, puis ce
qui dépend des données (branche prise ou non, `DBcc`, `Scc`, décalage par
registre, nombre de registres de `MOVEM`, bits de `MULU/MULS`, étapes de
`DIVU/DIVS`). `tests/test_saturn_m68k_timing` épingle les valeurs de référence
de base, hors attentes du bus (`NOP` 4, `MOVEQ` 4, `MOVE.W Dn,Dn` 4, `ADDI.W #imm,Dn` 8, `BRA` 10, `BSR`
18, `RTS` 16, `JSR (An)` 16, `JSR abs.l` 20, `TRAP` 34, `MULU` 38 + données).

Pour les vecteurs 4, 10 et 11, le modèle ajoute aux 34 cycles du cœur
deux cycles par mot lu (`saturn_m68k_cpu.h`). L’opcode et les deux mots
du vecteur portent donc le total à 40 cycles. Le test vérifie aussi
le cadre de pile et le premier échantillon SCSP.

Les trois oracles ne donnent pas la même convention :

| oracle | modèle |
|---|---|
| **nous** | table du manuel (fetch et EA compris), défaut matériel |
| **Saturnus** | 0 cycle de base, 2 par accès 16 bits et 4 par accès 32 bits ; son `m68k.cpp` porte le TODO « Fix instruction timings (currently execute too fast) » et un `NOP` y coûte 0 |
| **Yabause** | C68K ne compte pas les cycles pour le 68000 son (le cœur Musashi embarqué a des `USE_CYCLES` par opcode mais n'est pas celui qui cadence la Saturn) |

Le choix par défaut reste donc la table matérielle : suivre Saturnus
reviendrait à adopter un modèle que l'oracle lui-même déclare faux. Aucun
profil de compatibilité 68k n'est ajouté tant que la synchronisation ne montre
pas un besoin mesuré ; le budget d'horloge global (conversion 420/394) et
l'échantillon SCSP toutes les 256 périodes, eux, sont exacts.

### SCSP

- 32 slots, pas de pitch `1024 + (SA & 3)<<8 | SA_low`, décalé par
  l'octave ; bouclage par LSA/LEA ;
- un échantillon par 256 cycles, donc 44 100 Hz à 11,2896 MHz ;
- DSP interne (réverbération/effets) absent : distinct du SCU DSP, à traiter à part.

### SCU DSP

Modèle porté de Saturnus (`scu.inc`, `scu_dsp_gen/mvi/dma/jmp/misc.cpp`), dans
`saturn_scudsp.c` ; le jeu NiGHTS démarre un programme à la trame 206 et le
termine par `END` au PC 33, sans modifier le marqueur de rejeu.

- **horloge** : une instruction tous les **2 cycles maître** (14,3 MHz), le
  compteur est plafonné à 64 cycles comme `DSP_UpdateTimingGran` ;
- **programme** : 256 mots de 32 bits ; ports `$180084` (programme) `$180088`
  (adresse données) `$18008C` (données), accessibles seulement à l'arrêt ;
- **état** : AC et P sur 48 bits, RX/RY, RAO/WAO, quatre compteurs circulaires
  de 6 bits, Z/S/C/V collants, END ; `$180080` lit PC + drapeaux + EX et efface
  V/END et l'interruption DSP ;
- **ALU** : AND, OR, XOR, ADD, SUB, AD2 (48 bits), SR, RR, SL, RL, RL8 ; les
  bus X/Y/D1 chargent/écrivent les banques, P = RX×RY ;
- **contrôle** : `MVI` (immédiat 25 bits, ou 19 bits + condition), `JMP`
  conditionnel, `LPS`/`BTM` (le corps est exécuté `LOP+1` fois), `END`/`ENDI` ;
  **tout branchement a un slot de retard** (l'instruction préchargée s'exécute
  avant la cible), comme dans Saturnus ;
- **DMA** : source/destination RAM de données ou bus externe (A/B/travail),
  pas de 2/4/… selon `add_mode`, `hold`, `format` (compteur lu dans la banque),
  synchronisation avec le timer 0 par `t0_until` comme l'oracle ;
- **interruption** : `ENDI` lève la source SCU 5 (`MCIPD`), une lecture de
  `$180080` la retire.

Reste à comparer, programme en main, les valeurs de `MD`/`MCIPD` avec Saturnus
sur une scène qui utilise le DSP ; Ymir n'a pas d'interpréteur SCU DSP consulté
ici. Le DSP interne du SCSP (réverbération) est distinct et toujours absent.

### VDP1

Le VDP1 **parcourt sa liste au fil des cycles**, comme Saturnus :

- à `PTMR` (bit 0) ou à l'échange de buffers (bit 1), le tracé démarre :
  `CurCommandAddr = 0`, retour invalide, crédit de **263** cycles ;
- chaque commande coûte **16 cycles de fetch**, puis le coût de son rastériseur :
  `12` par ligne (`4` si `PCD`), `1` par pixel pas-à-pas, `+5` si le mode lit le
  mot de destination (`MSBOn`, 8bpp/demi-transparence), `+4` pour la table
  gouraud et `+16` pour le chargement de CLUT. Les commandes de clip et de
  coordonnée locale coûtent 0 (hors fetch) ;
- le crédit est plafonné à 263 par avancée (comme `CycleCounter` de l'oracle),
  et `saturn_next_event` planifie une avancée toutes les 263 cycles ;
- `END` termine la liste et lève le Draw End (EDSR.CEF + SCU source 20) ; une
  commande invalide (`cmd ≥ 0xC`) arrête la liste **sans** interruption ;
  `ENDR` l'abandonne sans interruption.

Sur le rejeu NiGHTS, les coûts par commande reproduisent exactement l'oracle :
`15 580` et `3 648` pour les deux sprites, `0` pour les commandes de clip.

**Échange de buffers.** Saturnus applique son bloc `vbcdpending` sur le premier
front horizontal après la chute de `vb_status`, pas au saut de trame : l'échange
et le démarrage automatique tombent à **t ≈ 16 285** dans une trame 352 points,
une ligne après le VBlank OUT (14 560). Deepeel échange désormais à
`9 × ligne` (16 380) ; l'IRQ `src=20` sort donc à la phase **16 381-16 384**,
contre 16 225-16 297 pour la référence (~90 cycles d'écart, soit 0,02 % d'une
trame).

L'ancienne constante de 16 250 cycles masquait ce mécanisme : elle ajoutait un
délai au saut de trame au lieu de laisser la liste (vide à cet instant sur le
rejeu) se terminer à l'échange. Mesurer un instantané ne suffisait pas — la
VRAM change pendant le tracé, d'où le parcours paresseux.

### VDP2

- longueur de ligne = `TVMD.HRESO` : 1 708 cycles (427 points) en 320/352,
  1 820 (455) en 640/704 ;
- VBlank IN à la fin de la bordure basse + 1 ligne (ligne 233 ou 241) ;
- VBlank OUT à la ligne 8 (phase ~14 560) ;
- pas de modèle du latch externe ni du retard de l'écran.

### SMPC

- dispatch : 92 cycles pour RESENAB/RESDISA, 300 sinon ;
- INTBACK : `120 + 2×380` cycles plus les ports (ID + six octets + en-tête) ;
- SF reste occupé jusqu'à la phase **388 268** (mesure Saturnus), une nouvelle
  commande annule l'échéance ;
- service événementiel opt-in (`DEEPEEL_SAT_SMPCEVENT`) ; automate complet
  (STAT, RESET, heures) non modélisé.

### CD block

- dispatch de commande : **64** cycles ; HIRQ/CMOK publiés au fil de l'eau ;
- secteur : **190 909** cycles (horloge CD, 150 secteurs/s à double vitesse) ;
- seek : modèle matériel Sega (plafond 500 ms) par défaut, horloge Saturnus en
  compatibilité de relecture ;
- tampon 200 blocs, filtres/partitions chaînés, DAE/ADPCM non modélisés.

### DMA

- coût par unité = somme des accès source et destination
  (`dma_access_cost`) ; priorités, vol de cycle et burst du DMAC SH-2 non
  modélisés.

## Plan « pareil que le SH-2 », par ordre de valeur

1. **SCSP** : DSP interne (effets) et vérification des slots/timers
   échantillon par échantillon.
2. **SMPC** : automate complet (STAT, RESET, horloges) et service par défaut
   une fois mesuré.
3. **DMA/DMAC** : priorités et vol de cycle.
4. **SCU DSP** : comparer les résultats (`MD`, `MCIPD`) avec Saturnus sur un
   programme réel, et vérifier le débit du DMA pendant l'exécution.
5. **68000 son** : si un rejeu montre un besoin mesuré, ajouter un profil valué
   qui imite le modèle de Saturnus (0 cycle de base, 2/4 par accès) ; le
   modèle matériel par défaut reste la table du manuel.

Chaque étape suit la règle générale : un ancien patch (constante 16 250,
seuil SF, cadence CD) peut n'être qu'un bidouillage partiel du même problème ;
il est réexaminé avec les trois oracles avant d'être conservé ou remplacé.

## Règle générale

**Un patch ancien est possiblement faux.** Patcher un problème de fidélité réel
implique qu'un ancien patch n'était peut-être qu'un bidouillage partiel du même
problème, ou un effet de bord : avant de le conserver, de l'empiler ou de le
généraliser, le réexaminer avec les oracles et vérifier qu'il reproduit encore
ses mesures. Les marqueurs de rejeu sont la preuve, pas la mémoire du patch.
