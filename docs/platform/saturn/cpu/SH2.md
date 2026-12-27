# SH-2 (SH7604) — référence instruction par instruction

Document de travail pour la fidélité du timing SH-2 de la Saturn et pour la
génération du désassemblage (`deepeel dasm` / `deepeel saturn dis`) et de la
table native de `m0recomp`. Le noyau d'exécution est
`m0boy/targets/saturn/runtime/sh2.c` ; le décodeur de flux est
`src/mach/sh2_isa.c` (deepeel).

## Sources et conventions

Quatre sources sont croisées :

| source | modèle de cycles | rôle |
|---|---|---|
| **Manuel** SH-1/SH-2 (REJ09B0171-0500O) | états CPU par instruction, hors attentes mémoire | référence normative |
| **Saturnus** (BizHawk, `sh7095.inc`) | 1 état par instruction + cycles de bus (`mem_timestamp`) | oracle du film TAS 3810M |
| **Ymir** (`libs/ymir-core/.../sh2.cpp`) | coût par opération + `AccessCycles` | second oracle indépendant |
| **Yabause** (`yabause/src/sh2int.c`) | `sh->cycles += N` par fonction d'opcode | troisième oracle, table explicite |

Conventions de lecture :

- les nombres des colonnes **Ymir** et **Yabause** sont des **états CPU de base**
  (hors accès mémoire externes), sauf mention `+ accès` ;
- **Saturnus** ne distingue pas les opérations : il facture **1 état** puis les
  cycles de bus de chaque accès (7 pour une lecture WRAM, 4 pour une écriture,
  etc.) ;
- **notre core** (`sh2.c`) facture 1 état + les mêmes cycles de bus, plus les
  surcoûts d'opération ajoutés le 14/12 (`MUL.L`, `DMULS.L`/`DMULU.L`,
  `TAS.B`, branches conditionnelles différées) ;
- la colonne « encodage » donne `valeur / masque` : un mot `w` appartient à la
  famille si `(w & masque) == valeur` ; `×N` est le nombre d'encodages couverts,
  les trois lignes d'une même opération couvrent des sélecteurs différents
  (`LDC`/`LDS`/`STC`/`STS` : SR/GBR/VBR ou MACH/MACL/PR).

## Validité du jeu d'opcodes

Le tableau de décodage de Saturnus (`sh7095_idecodetab.inc`) et notre
`saturn_decode()` sont d'accord sur l'ensemble complet :

| mesure | valeur |
|---|---:|
| encodages 16 bits | 65 536 |
| opcodes valides | **53 752** |
| opcodes invalides (`SIGILL`) | 11 784 |
| opérations distinctes | 125 |

`tests/test_sh2_decode.c` vérifie ce total et les créneaux de délai ;
`tests/test_sh2_isa.c` vérifie le flux (branchements, tables, appels).

## Cycles par instruction

Cette table est **générée** depuis le décodage de Saturnus (`valeur / masque`
exacts) et les trois modèles de cycles. `accès` = un accès mémoire facturé au
bus (voir la table suivante). Les opérations absentes du tableau (pseudo-opcodes
`ILLEGAL`, `SLOT_ILLEGAL`, `PSEUDO_*`) ne sont pas des instructions.

| op (Saturnus) | forme | encodage `valeur / masque` | Saturnus | Ymir | Yabause | notre core |
|---|---|---|---:|---:|---:|---:|
| `ADD_IMM_REG` | `ADD #%d,R%u` | `7000` / `F000` ×4096 | 1 + bus | 1 | 1 | 1 |
| `BRA` | `BRA 0x%08x` | `A000` / `F000` ×4096 | 1 + bus | 2 (+ slot) | 2 | 3 (2 + slot) |
| `BSR` | `BSR 0x%08x` | `B000` / `F000` ×4096 | 1 + bus | 2 (+ slot) | 2 | 3 (2 + slot) |
| `MOV_IMM_REG` | `MOV #%d,R%u` | `E000` / `F000` ×4096 | 1 + bus | 1 | 1 | 1 |
| `MOV_L_PCREL_REG` | `MOV.L @(0x%03x,PC),R%u` | `D000` / `F000` ×4096 | 1 + bus | 1 | 1 | 1 |
| `MOV_L_REGINDIRDISP_REG` | `MOV.L @(%u,R%u),R%u` | `5000` / `F000` ×4096 | 1 + bus | 1 | 1 | 1 |
| `MOV_L_REG_REGINDIRDISP` | `MOV.L R%u,@(%u,R%u)` | `1000` / `F000` ×4096 | 1 + bus | 1 | 1 | 1 |
| `MOV_W_PCREL_REG` | `MOV.W @(0x%03x,PC),R%u` | `9000` / `F000` ×4096 | 1 + bus | 1 | 1 | 1 |
| `ADDC_REG_REG` | `ADDC R%u,R%u` | `300E` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `ADDV_REG_REG` | `ADDV R%u,R%u` | `300F` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `ADD_REG_REG` | `ADD R%u,R%u` | `300C` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `AND_B_IMM_IDXGBRINDIR` | `AND.B #%u,@(R0,GBR)` | `CD00` / `FF00` ×256 | 1 + bus | 1 | 1 | 1 |
| `AND_IMM_REG0` | `AND #%u,R0` | `C900` / `FF00` ×256 | 1 + bus | 1 | 1 | 1 |
| `AND_REG_REG` | `AND R%u,R%u` | `2009` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `BF` | `BF 0x%08x` | `8B00` / `FF00` ×256 | 1 + bus | 3 pris / 1 | 4 pris / 1 | 3 pris / 1 |
| `BF_S` | `BF/S 0x%08x` | `8F00` / `FF00` ×256 | 1 + bus | 2 / 1 (+ slot) | 3 pris / 1 | 3 pris / 2 |
| `BT` | `BT 0x%08x` | `8900` / `FF00` ×256 | 1 + bus | 3 pris / 1 | 4 pris / 1 | 3 pris / 1 |
| `BT_S` | `BT/S 0x%08x` | `8D00` / `FF00` ×256 | 1 + bus | 2 / 1 (+ slot) | 3 pris / 1 | 3 pris / 2 |
| `CMP_EQ_IMM_REG0` | `CMP/EQ #%d,R0` | `8800` / `FF00` ×256 | 1 + bus | 1 | 1 | 1 |
| `CMP_EQ_REG_REG` | `CMP/EQ R%u,R%u` | `3000` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `CMP_GE_REG_REG` | `CMP/GE R%u,R%u` | `3003` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `CMP_GT_REG_REG` | `CMP/GT R%u,R%u` | `3007` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `CMP_HI_REG_REG` | `CMP/HI R%u,R%u` | `3006` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `CMP_HS_REG_REG` | `CMP/HS R%u,R%u` | `3002` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `CMP_STR_REG_REG` | `CMP/STR R%u,R%u` | `200C` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `DIV0S_REG_REG` | `DIV0S R%u,R%u` | `2007` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `DIV1_REG_REG` | `DIV1 R%u,R%u` | `3004` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `DMULS_L_REG_REG` | `DMULS.L R%u,R%u` | `300D` / `F00F` ×256 | 1 + bus | 2 | 2 | 2 |
| `DMULU_L_REG_REG` | `DMULU.L R%u,R%u` | `3005` / `F00F` ×256 | 1 + bus | 2 | 2 | 2 |
| `EXTS_B_REG_REG` | `EXTS.B R%u,R%u` | `600E` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `EXTS_W_REG_REG` | `EXTS.W R%u,R%u` | `600F` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `EXTU_B_REG_REG` | `EXTU.B R%u,R%u` | `600C` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `EXTU_W_REG_REG` | `EXTU.W R%u,R%u` | `600D` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `MAC_L` | `MAC.L @R%u+,@R%u+` | `000F` / `F00F` ×256 | 1 + bus | 1 + 2 accès | 3 | 1 + 2 bus |
| `MAC_W` | `MAC.W @R%u+,@R%u+` | `400F` / `F00F` ×256 | 1 + bus | 1 + 2 accès | 3 | 1 + 2 bus |
| `MOVA_PCREL_REG0` | `MOVA @(%u,PC),R0` | `C700` / `FF00` ×256 | 1 + bus | 1 | 1 | 1 |
| `MOV_B_GBRINDIRDISP_REG0` | `MOV.B @(%u,GBR),R0` | `C400` / `FF00` ×256 | 1 + bus | 1 | 1 | 1 |
| `MOV_B_IDXREGINDIR_REG` | `MOV.B @(R0,R%u),R%u` | `000C` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `MOV_B_REG0_GBRINDIRDISP` | `MOV.B R0,@(%u,GBR)` | `C000` / `FF00` ×256 | 1 + bus | 1 | 1 | 1 |
| `MOV_B_REG0_REGINDIRDISP` | `MOV.B R0,@(%u,R%u)` | `8000` / `FF00` ×256 | 1 + bus | 1 | 1 | 1 |
| `MOV_B_REGINDIRDISP_REG0` | `MOV.B @(%u,R%u),R0` | `8400` / `FF00` ×256 | 1 + bus | 1 | 1 | 1 |
| `MOV_B_REGINDIRPI_REG` | `MOV.B @R%u+,R%u` | `6004` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `MOV_B_REGINDIR_REG` | `MOV.B @R%u,R%u` | `6000` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `MOV_B_REG_IDXREGINDIR` | `MOV.B R%u,@(R0,R%u)` | `0004` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `MOV_B_REG_REGINDIR` | `MOV.B R%u,@R%u` | `2000` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `MOV_B_REG_REGINDIRPD` | `MOV.B R%u,@-R%u` | `2004` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `MOV_L_GBRINDIRDISP_REG0` | `MOV.L @(%u,GBR),R0` | `C600` / `FF00` ×256 | 1 + bus | 1 | 1 | 1 |
| `MOV_L_IDXREGINDIR_REG` | `MOV.L @(R0,R%u),R%u` | `000E` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `MOV_L_REG0_GBRINDIRDISP` | `MOV.L R0,@(%u,GBR)` | `C200` / `FF00` ×256 | 1 + bus | 1 | 1 | 1 |
| `MOV_L_REGINDIRPI_REG` | `MOV.L @R%u+,R%u` | `6006` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `MOV_L_REGINDIR_REG` | `MOV.L @R%u,R%u` | `6002` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `MOV_L_REG_IDXREGINDIR` | `MOV.L R%u,@(R0,R%u)` | `0006` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `MOV_L_REG_REGINDIR` | `MOV.L R%u,@R%u` | `2002` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `MOV_L_REG_REGINDIRPD` | `MOV.L R%u,@-R%u` | `2006` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `MOV_REG_REG` | `MOV R%u,R%u` | `6003` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `MOV_W_GBRINDIRDISP_REG0` | `MOV.W @(%u,GBR),R0` | `C500` / `FF00` ×256 | 1 + bus | 1 | 1 | 1 |
| `MOV_W_IDXREGINDIR_REG` | `MOV.W @(R0,R%u),R%u` | `000D` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `MOV_W_REG0_GBRINDIRDISP` | `MOV.W R0,@(%u,GBR)` | `C100` / `FF00` ×256 | 1 + bus | 1 | 1 | 1 |
| `MOV_W_REG0_REGINDIRDISP` | `MOV.W R0,@(%u,R%u)` | `8100` / `FF00` ×256 | 1 + bus | 1 | 1 | 1 |
| `MOV_W_REGINDIRDISP_REG0` | `MOV.W @(%u,R%u),R0` | `8500` / `FF00` ×256 | 1 + bus | 1 | 1 | 1 |
| `MOV_W_REGINDIRPI_REG` | `MOV.W @R%u+,R%u` | `6005` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `MOV_W_REGINDIR_REG` | `MOV.W @R%u,R%u` | `6001` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `MOV_W_REG_IDXREGINDIR` | `MOV.W R%u,@(R0,R%u)` | `0005` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `MOV_W_REG_REGINDIR` | `MOV.W R%u,@R%u` | `2001` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `MOV_W_REG_REGINDIRPD` | `MOV.W R%u,@-R%u` | `2005` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `MULS_W_REG_REG` | `MULS.W R%u,R%u` | `200F` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `MULU_W_REG_REG` | `MULU.W R%u,R%u` | `200E` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `MUL_L_REG_REG` | `MUL.L R%u,R%u` | `0007` / `F00F` ×256 | 1 + bus | 3 | 2 | 3 |
| `NEGC_REG_REG` | `NEGC R%u,R%u` | `600A` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `NEG_REG_REG` | `NEG R%u,R%u` | `600B` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `NOT_REG_REG` | `NOT R%u,R%u` | `6007` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `OR_B_IMM_IDXGBRINDIR` | `OR.B #%u,@(R0,GBR)` | `CF00` / `FF00` ×256 | 1 + bus | 1 | 1 | 1 |
| `OR_IMM_REG0` | `OR #%u,R0` | `CB00` / `FF00` ×256 | 1 + bus | 1 | 1 | 1 |
| `OR_REG_REG` | `OR R%u,R%u` | `200B` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `SUBC_REG_REG` | `SUBC R%u,R%u` | `300A` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `SUBV_REG_REG` | `SUBV R%u,R%u` | `300B` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `SUB_REG_REG` | `SUB R%u,R%u` | `3008` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `SWAP_B_REG_REG` | `SWAP.B R%u,R%u` | `6008` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `SWAP_W_REG_REG` | `SWAP.W R%u,R%u` | `6009` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `TRAPA` | `TRAPA #%u` | `C300` / `FF00` ×256 | 1 + bus | 5 + 3 accès | 8 | 5 + 3 bus |
| `TST_B_IMM_IDXGBRINDIR` | `TST.B #%u,@(R0,GBR)` | `CC00` / `FF00` ×256 | 1 + bus | 1 | 1 | 1 |
| `TST_IMM_REG0` | `TST #%u,R0` | `C800` / `FF00` ×256 | 1 + bus | 1 | 1 | 1 |
| `TST_REG_REG` | `TST R%u,R%u` | `2008` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `XOR_B_IMM_IDXGBRINDIR` | `XOR.B #%u,@(R0,GBR)` | `CE00` / `FF00` ×256 | 1 + bus | 1 | 1 | 1 |
| `XOR_IMM_REG0` | `XOR #%u,R0` | `CA00` / `FF00` ×256 | 1 + bus | 1 | 1 | 1 |
| `XOR_REG_REG` | `XOR R%u,R%u` | `200A` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `XTRCT_REG_REG` | `XTRCT R%u,R%u` | `200D` / `F00F` ×256 | 1 + bus | 1 | 1 | 1 |
| `LDC` | `LDC R%u, %s` | `400E` / `F0FF` ×16<br>`401E` / `F0FF` ×16<br>`402E` / `F0FF` ×16 | 1 + bus | 1 | 1 | 1 |
| `LDC_L` | `LDC.L @R%u+, %s` | `4007` / `F0FF` ×16<br>`4017` / `F0FF` ×16<br>`4027` / `F0FF` ×16 | 1 + bus | 1 | 1 | 1 |
| `LDS` | `LDS R%u, %s` | `400A` / `F0FF` ×16<br>`401A` / `F0FF` ×16<br>`402A` / `F0FF` ×16 | 1 + bus | 1 | 1 | 1 |
| `LDS_L` | `LDS.L @R%u+, %s` | `4006` / `F0FF` ×16<br>`4016` / `F0FF` ×16<br>`4026` / `F0FF` ×16 | 1 + bus | 1 | 1 | 1 |
| `STC` | `STS %s, R%u` | `0002` / `F0FF` ×16<br>`0012` / `F0FF` ×16<br>`0022` / `F0FF` ×16 | 1 + bus | 1 | 1 | 1 |
| `STC_L` | `STC.L %s, @-R%u` | `4003` / `F0FF` ×16<br>`4013` / `F0FF` ×16<br>`4023` / `F0FF` ×16 | 1 + bus | 1 | 1 | 1 |
| `STS` | `STS %s, R%u` | `000A` / `F0FF` ×16<br>`001A` / `F0FF` ×16<br>`002A` / `F0FF` ×16 | 1 + bus | 1 | 1 | 1 |
| `STS_L` | `STS.L %s, @-R%u` | `4002` / `F0FF` ×16<br>`4012` / `F0FF` ×16<br>`4022` / `F0FF` ×16 | 1 + bus | 1 | 1 | 1 |
| `SHLL_REG` | `SHAL R%u` | `4000` / `F0FF` ×16<br>`4020` / `F0FF` ×16 | 1 + bus | 1 | 1 | 1 |
| `BRAF_REG` | `BRAF R%u` | `0023` / `F0FF` ×16 | 1 + bus | 2 (+ slot) | 2 | 3 (2 + slot) |
| `BSRF_REG` | `BSRF R%u` | `0003` / `F0FF` ×16 | 1 + bus | 2 (+ slot) | 2 | 3 (2 + slot) |
| `CMP_PL_REG` | `CMP/PL R%u` | `4015` / `F0FF` ×16 | 1 + bus | 1 | 1 | 1 |
| `CMP_PZ_REG` | `CMP/PZ R%u` | `4011` / `F0FF` ×16 | 1 + bus | 1 | 1 | 1 |
| `DT` | `DT R%u` | `4010` / `F0FF` ×16 | 1 + bus | 1 | 1 | 1 |
| `JMP_REGINDIR` | `JMP @R%u` | `402B` / `F0FF` ×16 | 1 + bus | 2 (+ slot) | 2 | 3 (2 + slot) |
| `JSR_REGINDIR` | `JSR @R%u` | `400B` / `F0FF` ×16 | 1 + bus | 2 (+ slot) | 2 | 3 (2 + slot) |
| `MOVT_REG` | `MOVT R%u` | `0029` / `F0FF` ×16 | 1 + bus | 1 | 1 | 1 |
| `ROTCL_REG` | `ROTCL R%u` | `4024` / `F0FF` ×16 | 1 + bus | 1 | 1 | 1 |
| `ROTCR_REG` | `ROTCR R%u` | `4025` / `F0FF` ×16 | 1 + bus | 1 | 1 | 1 |
| `ROTL_REG` | `ROTL R%u` | `4004` / `F0FF` ×16 | 1 + bus | 1 | 1 | 1 |
| `ROTR_REG` | `ROTR R%u` | `4005` / `F0FF` ×16 | 1 + bus | 1 | 1 | 1 |
| `SHAR_REG` | `SHAR R%u` | `4021` / `F0FF` ×16 | 1 + bus | 1 | 1 | 1 |
| `SHLL16_REG` | `SHLL16 R%u` | `4028` / `F0FF` ×16 | 1 + bus | 1 | 1 | 1 |
| `SHLL2_REG` | `SHLL2 R%u` | `4008` / `F0FF` ×16 | 1 + bus | 1 | 1 | 1 |
| `SHLL8_REG` | `SHLL8 R%u` | `4018` / `F0FF` ×16 | 1 + bus | 1 | 1 | 1 |
| `SHLR16_REG` | `SHLR16 R%u` | `4029` / `F0FF` ×16 | 1 + bus | 1 | 1 | 1 |
| `SHLR2_REG` | `SHLR2 R%u` | `4009` / `F0FF` ×16 | 1 + bus | 1 | 1 | 1 |
| `SHLR8_REG` | `SHLR8 R%u` | `4019` / `F0FF` ×16 | 1 + bus | 1 | 1 | 1 |
| `SHLR_REG` | `SHLR R%u` | `4001` / `F0FF` ×16 | 1 + bus | 1 | 1 | 1 |
| `TAS_B_REGINDIR` | `TAS.B @R%u` | `401B` / `F0FF` ×16 | 1 + bus | 4 + accès | 4 | 4 + bus |
| `CLRMAC` | `CLRMAC` | `0028` / `FFFF` ×1 | 1 + bus | 1 | 1 | 1 |
| `CLRT` | `CLRT` | `0008` / `FFFF` ×1 | 1 + bus | 1 | 1 | 1 |
| `DIV0U` | `DIV0U` | `0019` / `FFFF` ×1 | 1 + bus | 1 | 1 | 1 |
| `NOP` | `NOP` | `0009` / `FFFF` ×1 | 1 + bus | 1 | 1 | 1 |
| `RTE` | `RTE` | `002B` / `FFFF` ×1 | 1 + bus | 2 + 2 accès | 4 | 3 (2 + slot) + 2 bus |
| `RTS` | `RTS` | `000B` / `FFFF` ×1 | 1 + bus | 2 (+ slot) | 2 | 3 (2 + slot) |
| `SETT` | `SETT` | `0018` / `FFFF` ×1 | 1 + bus | 1 | 1 | 1 |
| `SLEEP` | `SLEEP` | `001B` / `FFFF` ×1 | 1 + bus | 3 | 3 | attente jusqu'à l'événement |

## Cycles de bus et d'attente (notre core)

| accès | coût | source |
|---|---:|---|
| lecture WRAM (non cachée) | 7 | Saturnus `BusRW` |
| écriture WRAM | 4 (arrondi à 4) | Saturnus `BusRW` |
| remplissage de ligne de cache 16 o | 7 | SH7604, cache 4 voies |
| accès on-chip SH7604 (`$FE00-$FE1F`) | +9 | calibration boucle FRT (29 916 vs 29 780) |
| lecture VRAM VDP1/VDP2 | en mode compatibilité TAS : +28/+40 | `m0boy-saturnus-tas-compat.patch` |
| écriture VRAM VDP1/VDP2 | en mode compatibilité TAS : +6/+2 | idem |
| DMA | coût par unité selon source/destination | `dma_access_cost()` |

En mode matériel (défaut), le bus est partagé entre les deux SH-2 et le cache
est actif ; `DEEPEEL_SAT_BUS_CACHE=0` restaure l'ancien modèle pour les fixtures
ciblées.

### Couche de compatibilité de relecture (valuée, jamais par défaut)

Le core garde **les timings SH-2 réels** ; la compatibilité est un choix de
construction qui remplace les coûts par opération par ceux de l'émulateur qui a
enregistré le film :

| `-DDP_SAT_COMPAT=` | profil compilé | effet |
|---|---|---|
| `none` (défaut) | `SAT_COMPAT_PROFILE=0` | timings matériels du tableau ci-dessus |
| `saturnus` | `1` | 1 état de base + bus et pipeline du multiplieur ; patch VRAM 28/40 et 6/2 |
| `ymir` | `2` | `MUL.L` 3, `DMULS/DMULU` 2, `TAS.B` 4 + accès, branches 3/2 |
| `yabause` | `3` | `MUL.L` 2, `DMULS/DMULU` 2, `TAS.B` 4, `TRAPA` 8, `RTE` 4, branches 4/2 |

`DP_SATURNUS_TAS_COMPAT=ON` reste accepté comme alias de `saturnus`. Le profil
est passé au runtime par `SAT_COMPAT_PROFILE` (définition de compilation) et
n'est jamais choisi à l'exécution. `m0recomp` et les builds autonomes restent en
profil 0 sauf demande explicite.

## Variations à modéliser (et état)

| variation | oracle | état |
|---|---|---|
| branche conditionnelle prise | BT/BF : 3 (Ymir), 4 (Yabause) ; BT/S/BF/S : 2 (Ymir) + slot | notre core : 3/1 pour BT/BF, 3/2 pour BT/S/BF/S (slot inclus) |
| créneau de délai | toutes les branches différées exécutent le slot dans le même pas | oui, et un slot non-séquentiel lève `SLOT_ILLEGAL` |
| `MUL.L`, `DMULS.L`, `DMULU.L` | 2 (Yabause) à 3 (Ymir) | attente du multiplieur simulée (Saturnus) : 3 pour un `MUL.L` isolé, plus s’il est encore occupé |
| `MAC.W`/`MAC.L` | 3 (Yabause), 1 + 2 accès (Ymir), 2 + 2 accès (Saturnus) | 2 + 2 accès |
| `TAS.B` | 4 (Yabause), 4 + accès (Ymir) | 4 + accès |
| `TRAPA` | 8 (Yabause), 5 + 3 accès (Ymir) | **5 + 3 accès** (empilements + lecture du vecteur) |
| `RTE` | 4 (Yabause), 2 + 2 accès (Ymir) | **3 + 2 accès** (2 + slot + accès, aligné sur Ymir) |
| `SLEEP` | 3 | attente jusqu'à l'événement (NMI, IRQ, horloge SMPC) |
| lecture d'un registre on-chip | 1 + attente | +9 |
| interruption | 5 états + vecteur | `saturn_ici`/`saturn_irq` |
| erreur d'adresse | vecteur 9 | oui (`bus_misaligned`) |

Arbitrages retenus (et vérifiés par `tests/test_sh2_timing.c`) :

1. `TRAPA` : base **5 états** (Ymir) plus les trois accès ; Yabause facture 8
   tout compris et ne facture pas les accès, ce que le profil 3 reproduit par
   un surcoût de 7.
2. `MUL.L` : **3 états** isolé (le manuel donne 2-4). Le profil matériel n’a plus de coût fixe : il tient
   l’occupation du multiplieur, comme Saturnus ; le profil Yabause
   applique 2. Avec le cache actif, les profils 0 et 1 partagent le même pipeline.
   Pour trois `MUL.L` à partir de `0x06004000`, le premier coûte 3 états, le deuxième
   2 (bit 1 du PC à 1, sans attente MA), le troisième 6 (attente du multiplieur).
3. `RTE` : **2 états + slot + 2 accès** ; Ymir facture 2 + 2 accès et exécute
   le slot comme une instruction séparée, donc le total est identique.
4. `MAC.W/L` : **2 états + 2 accès** (Saturnus ; Ymir : 1 + 2 accès) ; Yabause facture 3 sans
   accès, écart de convention assumé (son profil facture 3 états et les accès
   du core, il n'est donc pas identique au bus près).

`tests/test_sh2_timing.c` vérifie ces valeurs pour les quatre profils
(`SAT_COMPAT_PROFILE=0..3`) et le pas réel de `MUL.L` par rapport à `NOP`.

## Ce que le core doit produire pour les outils

### `deepeel` — désassemblage

État actuel : `dp_isa_sh2()` expose le flux (branchements, tables, appels) et
`dp_saturn_write_sh2()` écrit la couverture commune v1 (`@PC`, seize octets en deux `~`),
mais il n'y a pas encore de rendu texte SH-2 (`deepeel saturn dis` /
`deepeel dasm`). La table d'encodage ci-dessus est la source unique à brancher :

- l'entrée `deepeel saturn dis IMAGE ADRESSE [N]` désassemblera la fenêtre ROM
  construite par `dp_saturn_rom_build()` (image de boot + première fenêtre CD) ;
- `deepeel dasm` réutilisera la même table pour le listing complet ;
- un opcode inconnu doit s'afficher `dc.w $xxxx`, jamais une instruction
  inventée.

### `m0recomp` — table native

État actuel : m0recomp lit déjà la couverture v1 et génère
`saturn_native_ops.inc` ; chaque mot observé devient
`SATURN_NATIVE_OP(0xXXXX)`, qui sélectionne la fonction `sequential()` compilée
pour cet opcode (computed goto ou `switch`). Ce qui manque pour une vraie
recompilation SH-2 :

- la sémantique par opération n'est pas encore traduite en IR : la table native
  ne fait que spécialiser le dispatch de l'interpréteur ;
- la même table de cycles doit accompagner chaque entrée native, sinon la
  version « native » change le timing du film ;
- le désassembleur SH-2 doit produire les mêmes `valeur / masque` que
  `deepeel`, pour que les deux outils nomment les mêmes mots.

## Suite : les autres CPU et puces

`docs/platform/saturn/cpu/SATURN-CHIPS.md` applique la même méthode au 68000 son, au SCSP, au
SCU DSP (aujourd'hui **non modélisé**), au VDP1/VDP2, au SMPC, au bloc CD et au
DMA, avec l'inventaire des oracles et l'ordre de travail.

## Règle générale : un vieux patch peut être un bidouillage partiel

**Patcher un problème de fidélité réel implique peut-être que d'anciens patches
appliqués n'étaient qu'un bidouillage partiel du même problème, ou un effet de
bord.** Un vieux patch est donc **possiblement faux** et doit être réexaminé
avec les trois oracles avant d'être conservé, empilé ou généralisé.

Application immédiate à ce document :

- le tick utile documenté à **909** ne se reproduit plus sur l'arbre actuel :
  la même sonde `DEEPEEL_SAT_WATCHW=060d2880:4` donne **897**
  (`clock=415161143` contre `420666399` documenté). Un patch intermédiaire
  (cadence CD, phase SF, VBlank, bus/cache) a donc déplacé la chronologie sans
  que le marqueur soit revalidé ; il faut le traiter comme suspect, pas comme
  acquis ;
- toute correction de timing SH-2 doit être mesurée **avant/après** sur les
  mêmes sondes, et le tableau ci-dessus doit rester la référence du « pourquoi »
  de chaque cycle ajouté.

## Reproduction

```sh
# validité et flux
ctest --test-dir build-nolto -R sh2 --output-on-failure

# marqueur de synchronisation (tick utile)
cd output/nights
DEEPEEL_TASDB=$PWD/../../build/tasdb DEEPEEL_TAS_EMU="BizHawk 2.2.1" \
DEEPEEL_SAT_WATCHW=060d2880:4 ../../build-nolto/deepeel saturn explore \
  "Nights into Dreams... (USA) (with 3D Control Pad) (RE).cue" \
  --bios "../../../m0boy/roms/saturn/Sega Saturn BIOS v1.00a (1995)(Sega)(US)(M6).bin" \
  --tas ../../build/tasdb/movies/2080/3810M/*.bk2 \
  --dsy /dev/null --dsy-frames 950 --dsy-no-image
```

Les nombres sur ROM réelle restent des **observations de l'outil** (machine
concrète, RAM à zéro, registres événementiels statiques), pas des mesures du
matériel.
