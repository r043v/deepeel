> Audit par DeepSeek (27/12/2026), **pas encore contre-vérifié** : revérifier avant de corriger.

# Audit de fidélité — Cortex-M0+ META et Pokitto

Date : 27 décembre 2026. Périmètre lu : `./m0boy` (surtout `targets/m0plus/runtime/`,
`targets/m0plus/gm0/`, `targets/consoles/meta/`, `targets/consoles/pokitto/`,
`targets/common/platform/`, `tests/`) et `./memscan` (`src/mach/m0plus_*.c`,
`src/mach/arm_*.c`, `src/profiles/m0plus.c`, `src/platform/`, `tests/`).
Aucun code modifié, aucun jeu ni BIOS exécuté, aucune fenêtre ouverte.

## 1. Méthode et références

Références matérielles téléchargées dans `./refs/m0plus/` :

- **ARM DDI 0419C**, *ARMv6-M Architecture Reference Manual* (septembre 2010),
  `refs/m0plus/armv6m_arm.pdf` / `armv6m_arm.txt`. C'est la référence d'architecture
  des instructions, exceptions, SysTick et NVIC du Cortex-M0+. Point important
  vérifié dans ce document (A4.1.2) : **CBZ/CBNZ ne font pas partie d'ARMv6-M**
  (encodages 0xB1xx/0xB9xx UNDEFINED) ; `m0_cpu.c` les exécute pourtant et
  `gm0.c` les traite en NOP — les deux devraient déclencher un HardFault.
- **NXP UM10732**, *LPC11U6x/E6x User Manual*, rev. 1.1 (4 mars 2014),
  `refs/m0plus/lpc11u6x_um.pdf` / `lpc11u6x_um.txt`. Référence de la carte Pokitto
  (LPC11U68).
- **Microchip DS40001882L**, *SAM D21/DA1 Family Data Sheet*,
  `refs/m0plus/samd21_full.pdf` / `samd21_full.txt`. Référence de la Gamebuino META
  (SAMD21G18A, Cortex-M0+ r0p1).
- **Pokitto Magazine Vol. 1** (juillet 2019), p. 29, schéma des boutons (boutons
  reliés au rail 3V3, niveau haut à l'appui) — consulté via recherche web
  (`pokitto.com/p2/wp-content/uploads/Pokitto-Magazine_Vol1_HR_WEB_REVISED.pdf`),
  non téléchargé dans `refs/`. Recoupe `pokitto_buttons.c` (pull-down, actif haut)
  et le modèle gm0, et contredit le commentaire « active-low » de deepeel.

Documents internes consultés (utiles pour comprendre l'intention du code, pas
considérés comme référence matérielle) : `m0boy/docs/META_STATUS_2026-09-30.md`,
`m0boy/docs/THUMB_REGISTER_IR.fr.md`, `m0boy/docs/GUIDE.fr.md`,
`memscan/docs/platform/m0plus/COUVERTURE.fr.md`,
`memscan/docs/platform/m0plus/RECOMPILATION.fr.md`. Aucun document ARM/SAMD21/LPC
n'était présent dans le dossier avant ces téléchargements.

Convention des statuts : **conforme** (comportement identique à la référence pour
le cas considéré), **partiel** (sous-ensemble utile mais champs ou cas manquants),
**divergent** (comportement contraire ou faux), **absent** (non implémenté),
**non vérifiable** (pas de référence ou pas de preuve). Les impacts « jeu » sont
donnés pour les firmwares META/Pokitto réels (jeux Game Boy recompilés, firmwares
`m0recomp --system meta|pokitto`, firmwares libres type PokittoLib) ; un impact
élevé signifie qu'un firmware ordinaire peut produire un mauvais résultat.

Deux implémentations distinctes du M0+ coexistent dans le dépôt :

1. **Cœur commun** `m0boy/targets/m0plus/runtime/m0_cpu.c` + `m0_machine.c`, utilisé
   par la bibliothèque `m0boy_m0plus_runtime`, par les firmwares recompilés META
   (`samd21.c`), par les hôtes `m0_pc.c`/`m0_native_host.c` et par **deepeel**
   (`memscan/src/mach/m0plus_machine.c` appelle `m0_cpu_execute`).
2. **Cœur de gm0** `m0boy/targets/m0plus/gm0/gm0.c` (interpréteur distinct, utilisé
   par les projets PC Pokitto et le firmware embarqué AKA), avec ses propres
   périphériques META et Pokitto.

Les deux implémentations sont auditées séparément.

## 2. Cœur ARMv6-M — état architectural et registres

| Élément | Référence | Code | Statut | Test existant | Impact | Correction proposée |
|---|---|---|---|---|---|---|
| Registres R0–R12, SP (R13), LR (R14), PC | ARM DDI 0419C A2.3, B1.4.1 | `m0_cpu.h:23` (`uint32_t r[16]`) ; `gm0.c:113` (`regs[16]`) | conforme | `test_m0plus_cpu.c` (arithmétique, branche, pile) | nul | — |
| APSR N,Z,C,V | A2.3.2 | `m0_cpu.h:25` ; `m0_cpu.c:43-50` ; `gm0.c:115-116` | conforme (Q non implémenté ; Q n'est pas utilisé par ces firmwares) | `test_m0plus_cpu.c` partiel | faible | ajouter Q si un firmware l'utilise (S) |
| IPSR / numéro d'exception courant | B1.4.2, B1-212 | `m0_cpu.h:26` (`exception`) ; `gm0.c:171` (`excNum`/`excDepth`) | partiel : gm0 renvoie 0 pour IPSR en cible Pokitto (`gm0.c:4873`) | aucun | moyen (MRS IPSR dans un handler Pokitto) | utiliser `exc_active()` pour les deux cibles (S), test MRS IPSR dans un handler |
| EPSR.T | B1.4.2, A2.3.1 | absent ; bit T forcé à 1 à l'empilement (`m0_cpu.c:118`, `gm0.c:3445`) | partiel : T=0 au retour d'exception -> `fault` dans m0_cpu (`m0_cpu.c:70`), ignoré dans gm0 | aucun | faible | état T explicite (M) |
| MSP (SP_main) | B1.4.1 | `r[13]` unique (`m0_cpu.h:23`) | partiel : un seul pointeur de pile | `test_m0plus_cpu.c` (SVC/POP pc) | faible sur ces firmwares (pas de PSP) | ajouter PSP/contrôle (M) |
| PSP (SP_process) | B1.4.1, table B4-1 | absent ; MRS/MSR sysm=9 écrivent/relisent MSP (`m0_cpu.c:333,342` ; `gm0.c:4877,4883`) | divergent (alias de MSP) | aucun | faible (OS seulement ; firmware bare-metal utilise MSP) | PSP séparé + EXC_RETURN 0xFFFFFFFD (M) |
| PRIMASK | B1.4.3, B4.2 | `m0_cpu.h:25` ; CPS `m0_cpu.c:297-298` ; MSR sysm=16 `m0_cpu.c:341` ; `gm0.c:4831-4835` | conforme | `test_m0plus_cpu.c` partiel | nul | — |
| CONTROL (nPRIV, SPSEL) | B1.4.4, B4.2.2-3 | absent ; MRS renvoie 0, MSR ignoré (`m0_cpu.c:328-343`, `gm0.c:4871-4886`) | absent | aucun | faible (Thread privilégié MSP uniquement) | ajouter les 2 bits (M) |
| SP masqué à 4 octets au reset | B1.5.5 (reset : `SP_main = vecteur[0] & 0xFFFFFFFC`) | `m0_cpu.c:132` charge le mot brut sans masquage ; `gm0.c:2917` (Pokitto) idem ; `gm0.c:7255` (embarqué) charge brut | divergent (vecteur non aligné) ; sans effet si le vecteur est aligné | `test_m0plus_cpu.c` (SP aligné) | faible | `r[13] = rd(...) & ~3u` (S), test vecteur à bits bas non nuls |
| LR/APSR au reset | B1.5.5 : valeurs inconnues | `memset` à 0 (`m0_cpu.c:129`), gm0 0/0xffffffff | conforme au sens « valeur arbitraire permise » | — | nul | — |
| Lecture de PC = instruction + 4 | A2.3.1, A6.7.x | `m0_cpu.c:42` (`pc+4`), `gm0.c:4607` (`regs[15]=pc+4` pendant l'instruction) | conforme | `test_m0plus_cpu.c` | nul | — |
| Alignement obligatoire des accès (LDR/STR/LDRH/STRH/LDM/STM/PUSH/POP) | A3.2, A3.2.1 : ARMv6-M génère toujours une HardFault sur accès non aligné | `m0_machine.c:92-104` lit/écrit octets par octets sans test d'alignement ; `m0_cpu.c:226-254` ; `gm0.c:4144-4159` (ld_t/st_t sans contrôle) | divergent | aucun | faible en code C compilé (GCC aligne), moyen pour code assembleur/paquet | vérifier l'alignement dans le bus et déclencher HardFault (S/M) |

## 3. Cœur ARMv6-M — instructions, famille par famille

Référence principale : ARM DDI 0419C chapitre A5 (encodages), A6.7 (sémantique),
A3.2.1 (alignement). Le cœur `m0_cpu.c` est celui utilisé par le runtime et
deepeel ; `gm0.c` est audité dans la section 3.3.

### 3.1 Tableau des familles 16 bits dans `m0_cpu.c`

| Famille d'instructions | Référence | Code (`m0_cpu.c`) | Statut | Test existant | Impact | Correction / test |
|---|---|---|---|---|---|---|
| LSL/LSR/ASR immédiat (T1) | A6.7.35, A6.7.37, A6.7.8 | lignes 152-165 | conforme | `test_m0plus_cpu.c` partiel (pas les 3 décalages) | nul | tests de bord (montant 0 -> LSR/ASR #32, C conservé pour LSL #0) |
| ADD/SUB registre (T1) | A6.7.3, A6.7.66 | lignes 166-168 | conforme | `test_m0plus_cpu.c` | nul | test C/V sur débordement |
| MOV/CMP/ADD/SUB immédiat 8 bits | A6.7.39, A6.7.17, A6.7.2, A6.7.65 | lignes 169-176 | conforme | `test_m0plus_cpu.c` | nul | test C/V |
| Data processing registre (AND,EOR,LSL,LSR,ASR,ADC,SBC,ROR,TST,RSB,CMP,CMN,ORR,MUL,BIC,MVN) | table A5-3, A6.7 | lignes 177-208 | conforme (revu cas par cas : C de LSL/LSR/ASR/ROR, V de ADC/SBC, RSBS = 0-Rm, MUL N/Z seuls, TST/CMP/CMN sans writeback) | `test_m0plus_cpu.c` partiel ; `test_register_ir_native.py` compare C/Thumb pour 32 états mais pas ce cœur | nul | tests exhaustifs de flags |
| Instructions registres hauts ADD/CMP/MOV | A5.2.3, A6.7.3/18/40 | lignes 209-223 | conforme ; ADD/MOV vers PC utilisent `branch_local` (branche simple, bit0 ignoré) ce qui correspond à `ALUWritePC = BranchWritePC` en ARMv6-M (A2.3.1) | aucun | nul | test MOV PC/ADD PC, CMP hi |
| BX / BLX registre | A6.7.15, A6.7.14 | lignes 220-222 ; `branch()` 75-81 | conforme pour cible Thumb et EXC_RETURN F1/F9 ; divergent pour cible non-Thumb : mise en `fault` immédiate au lieu de HardFault à l'instruction suivante (A2.3.1) et 0xFFFFFFFD refusé (PSP absent) | `test_m0plus_cpu.c` (POP pc + EXC_RETURN) ; pas de BX/EXC_RETURN F9 | faible | gérer 0xFFFFFFFD et EPSR.T (M) |
| LDR littéral (T1) | A6.7.27 | lignes 224-225 | conforme (`Align(pc+4,4)+imm8*4`) | aucun | nul | test littéral sur PC non aligné 4 |
| Load/store registre offset (STR,STRH,STRB,LDRSB,LDR,LDRH,LDRB,LDRSH) | A5.2.4 table A5-5, A6.7.28/30/32/33/34/60/62/64 | lignes 226-238 | conforme pour adresses alignées ; divergent sur accès non aligné (pas de HardFault) | aucun | faible/moyen | contrôle alignement (M) |
| LDR/STR immédiat mot/octet, LDRH/STRH immédiat, SP-relative | A6.7.26, A6.7.29, A6.7.31, A6.7.59, A6.7.61, A6.7.63 | lignes 239-254 | conforme (échelles recalculées : imm5×4, imm5×1, imm5×2, imm8×4) | aucun | nul | tests de bornes d'offset |
| ADR / ADD Rd,SP,#imm | A6.7.6, A6.7.4 | lignes 255-256 | conforme (`Align(pc+4,4)`, SP) | aucun | nul | test ADR avec PC=4k+2 |
| ADD/SUB SP immédiat | A6.7.4/5, A6.7.67 | lignes 257-259 | conforme | aucun | nul | test |
| PUSH / POP | A6.7.50, A6.7.49 | lignes 260-275 | conforme (ordre croissant, SP ajusté, PC -> branche, EXC_RETURN dépilé avec le nouveau SP) | `test_m0plus_cpu.c` (POP {r4,pc} retour d'exception) | nul | tests liste vide/LR/PC seuls |
| **CBZ / CBNZ (0xB1xx/0xB9xx)** | **A4.1.2 : non supportés en ARMv6-M** ; A5.2.5 table A5-6 : « Other encodings in this space are UNDEFINED » | lignes 276-278 : branchement implémenté | **divergent** : ces encodages sont UNDEFINED (HardFault attendu) sur Cortex-M0+ ; `m0_cpu` les exécute comme CBZ/CBNZ ARMv7-M. (GCC `-mcpu=cortex-m0plus` ne les émet pas ; impact limité aux encodages bruts/fixtures) | aucun | faible | retirer le décodage ou le remplacer par un HardFault (S), test UDF/CBZ en encodage brut |
| SXTH/SXTB/UXTH/UXTB | A6.7.69, A6.7.70, A6.7.73, A6.7.74 | lignes 279-287 | conforme (op 00/01/10/11) | aucun | nul | test valeurs négatives |
| REV/REV16/REVSH | A6.7.51-53 | lignes 288-296 | conforme ; op=10 non alloué -> `fault` (HardFault attendu) | aucun | nul | test REVSH signe |
| CPSIE/CPSID i | B4.2.1 | lignes 297-298 | conforme (B662/B672) | aucun | nul | test CPSID/CPSIE + IRQ |
| STMIA / LDMIA | A6.7.58, A6.7.25 | lignes 299-304 | conforme (writeback STM toujours ; LDM sans writeback si base dans la liste ; valeur UNKNOWN de STM avec base dans la liste remplacée par la valeur réelle, ce qui est permis) | aucun | nul | test LDM base dans liste |
| SVC | A6.7.68, B1.5.6, B1.5.13/table B1-6 | lignes 310-311 ; `m0_cpu_exception` 106-125 | partiel : empile le bon PC (pc+2), vecteur 11, LR F9/F1, 16 cycles ; mais ne vérifie ni PRIMASK/priorité (escalade HardFault si priorité SVC ≤ priorité d'exécution, table B1-6) ni SHPR2 | `test_m0plus_cpu.c` (SVC simple) | faible | vérifier PRIMASK/priorité et SHPR2 (S/M) |
| B<cond> | A6.7.10 (B) | lignes 305-309 | conforme (codes 0-13, offset signé ×2, pc+4) | `test_m0plus_cpu.c` (BNE) | nul | test des 14 conditions |
| UDF (0xDE00-0xDEFF) | A6.7.72 | tombe dans le `else` ligne 346-347 -> `fault` | conforme (devrait être HardFault ; m0_cpu ne prend pas le vecteur HardFault, voir §4) | aucun | faible | gérer HardFault (M) |
| B inconditionnel | A6.7.10 | lignes 318-320 | conforme | `test_m0plus_cpu.c` | nul | — |
| BKPT (0xBE00) | A6.7.12 : HardFault (ou arrêt debug) | ligne 344 : traité comme NOP | **divergent** | aucun | faible (sauf code de test) | lever HardFault (S), test BKPT |
| Hints 0xBFxx | A5.2.5 table A5-7 : opB (bits3:0) ≠ 0 -> UNDEFINED ; NOP/YIELD/WFE/WFI/SEV attendus avec opB=0 ; opA non alloué = NOP ; WFI/WFE peuvent être NOP (B1.5.17) | ligne 344 : tout 0xBFxx est NOP, y compris IT/encodages UNDEFINED | divergent (les encodages indéfinis ne fautent pas) | aucun | faible | décoder opB != 0 -> HardFault, opA valides (S), tests |
| LDRH/STRH immédiat (op 0x8000) | A6.7.31, A6.7.63 | lignes 245-249 | conforme | aucun | nul | — |
| ADD/SUB SP, LDR/STR SP-relatif | A6.7.67, A6.7.26, A6.7.59 | lignes 250-259 | conforme | aucun | nul | — |

### 3.2 Instructions 32 bits dans `m0_cpu.c`

| Élément | Référence | Code | Statut | Impact | Correction / test |
|---|---|---|---|---|---|
| BL immédiat (T1) | A6.7.13 | `m0_cpu.c:321-325` | conforme (S/I1/I2/imm10/imm11, LR=(pc+4)\|1, offset signé 25 bits) | nul | test BL avant/arrière |
| MRS | B4.2.2, table B4-1 | `m0_cpu.c:328-336` | partiel : APSR/IAPSR/EAPSR/XPSR (sysm 0-3), IPSR/EPSR/IEPSR (5-7), MSP (8), PRIMASK (16) corrects ; **PSP (9) renvoie MSP**, CONTROL (20) renvoie 0, Q (bit27) non lu | faible (PSP/OS) | PSP/contrôle + test MRS de chaque sysm (S/M) |
| MSR | B4.2.3 | `m0_cpu.c:337-341` | partiel : flags (0-3), MSP (8), PRIMASK (16) ; **PSP (9) écrase MSP**, CONTROL (20) ignoré ; bits réservés non filtrés | faible | PSP distinct, CONTROL, test (S/M) |
| DSB / DMB / ISB | A6.7.21-22, A6.7.24, table A5-11 (11110 00111011 10xx 0xxx) | `m0_cpu.c:326-343` : tout 32-bit non BL/MRS/MSR est NOP après `pc += 4` | partiel : les barrières se comportent comme NOP (acceptable sur cœur mono-maître déterministe) mais **aucun décodage** : un UDF.W ou un encodage 32 bits indéfini (table A5-9/A5-10) est aussi accepté comme NOP | faible sauf code fautif | décoder précisément DSB/DMB/ISB et faire fauter le reste (S), tests UDF.W et op1=x1/10 0 |
| UDF.W (F7F0 A000...) | table A5-10 (op1=1111111, op2=010) | non décodé -> NOP | divergent | faible | HardFault (S) |

Remarque importante : `m0_cpu.c` n'implémente **aucune entrée dans le vecteur
HardFault** quand `m->fault = 1` (instruction réservée, accès bus invalide, BX
non-Thumb, etc.). Le runtime `samd21_frame` arrête la boucle si `cpu->fault` et
deepeel coupe l'exécution (`m0_run` renvoie 0) ; sur matériel ARMv6-M le CPU prend
le vecteur 3 avec escalation/lockup (B1.5.13-15). Impact moyen pour les firmwares
qui ont un handler HardFault (META : `default_handler` journalise et redémarre ;
Pokitto : écran rouge) ; faible pour les jeux sans faute.

### 3.3 Cœur de gm0 (`m0boy/targets/m0plus/gm0/gm0.c`)

Le cœur gm0 est un second interpréteur ARMv6-M, avec une table de saut par octet
haut (`gm0.c:4668` et suivants). Constats vérifiés :

| Élément | Référence | Code (`gm0.c`) | Statut | Impact | Correction / test |
|---|---|---|---|---|---|
| Décalages, ADD/SUB, MOV/CMP/ADD/SUB imm, ALU registre | A5.2.1-A5.2.2 | `gm0.c:4671-4740` | conforme sur relecture (LSL/LSR/ASR imm, ADC/SBC, ROR, RSBS, MUL N/Z seuls) | nul | tests de flags |
| ADD/CMP/MOV hauts, BX/BLX | A5.2.3 | `gm0.c:4741-4757` | partiel/divergent : BX/BLX vers adresse paire est accepté (`BRANCH` masque bit0 sans vérifier EPSR.T, contrairement à `BXWritePC` A2.3.1) ; BLX LR correct `(pc+2)\|1` | faible | vérifier bit0 -> HardFault (S) |
| CBZ / CBNZ (0xB1xx/0xB9xx) | **A4.1.2 : non supportés en ARMv6-M** ; table A5-6 : encodage UNDEFINED (HardFault attendu) | `gm0.c:4892` `default: break` pour 0xB1/0xB9 | divergent **pour la même raison que `m0_cpu.c`** : NOP au lieu de HardFault ; ce n'est pas une instruction manquante du jeu d'instructions ARMv6-M (à ne pas « ajouter » comme CBZ) | faible (GCC cortex-m0plus ne l'émet pas) | faire fauter 0xB1/0xB3/0xB7-0xB9/0xBB (S), test |
| Load/store et littéraux | A6.7 | `gm0.c:4756-4793` | conforme pour accès alignés ; pas de faute d'alignement (A3.2) | faible | contrôle alignement (M) |
| PUSH/POP/LDM/STM | A6.7.25/49/50/58 | `gm0.c:4794-4812`, `4466-4508` | conforme (ordre, writeback LDM conditionnel, STM base UNKNOWN permis) | nul | tests |
| CPS | B4.2.1 | `gm0.c:4828-4833` | conforme | nul | test |
| REV/REV16/REVSH | A6.7.51-53 | `gm0.c:4834-4842` | partiel : op=10 non alloué est NOP (`default: break`) au lieu de HardFault | faible | fauter (S), test |
| BKPT (0xBE) et Hints (0xBF) | A6.7.12, A5.2.5 | `gm0.c:4826` : `case 0xbe ... 0xbf: break` | divergent (BKPT et IT/indéfinis NOP) | faible | décoder (S) |
| UDF (0xDE) et SVC (0xDF) | A6.7.72 (UDF), A6.7.68 (SVC) | `gm0.c:4853` : `case 0xde ... 0xdf: break; /* UDF, SVC : sans effet */` | **divergent** : SVC n'appelle jamais le vecteur 11 (SVCall), UDF ne faute pas | moyen (firmware utilisant SVC ; sur m0boy META/Pokitto les firmwares C bare-metal n'en utilisent pas, mais un firmware mbed/RTOS ou un test) | appeler `nvic_enter(11)` sur SVC, HardFault sur UDF (S/M), tests |
| BL immédiat | A6.7.13 | `gm0.c:4857-4866` | conforme | nul | test |
| MRS / MSR | B4.2.2-3 | `gm0.c:4871-4886` | partiel : IPSR=0 en cible Pokitto (`line 4873`), PSP=alias MSP, CONTROL=0 ; MRS XPSR flags+IPSR correct pour META | moyen pour MRS IPSR Pokitto | utiliser `exc_active()` pour les deux, PSP (S/M) |
| DSB/DMB/ISB et UDF.W / encodages 32 bits indéfinis | table A5-9/A5-10 | `gm0.c:4869-4891` : seuls BL, MRS, MSR sont décodés ; `regs[15]=pc+6` pour tout le reste | divergent (32 bits non ARMv6-M consommé comme NOP ; 0xE8-EF/0xF8-FF aussi NOP) | faible | décoder, HardFault sinon (S) |
| Adresses non exécutables / PC fou | B1.5.13 (HardFault) | `gm0.c:4495-4510` : reset silencieux sur META, et sur Pokitto reset vecteur ; pas de HardFault | divergent (fidélité des fautes) | faible/moyen | prendre vecteur 3 (M) |
| Exception return | B1.5.8 | `gm0.c:4490`, `4492`, `3495-3520` : tout PC >= 0xFFFFFFF2 déclenche `nvic_return` sans vérifier le code EXC_RETURN, l'état Handler ni le PSP ; F1/F9/FD indiscernés | divergent | faible sauf F5/D ou exécution en Thread | valider code et mode, PSP (M), tests |
| Retour d'exception POP {pc} et timing | B1.5.8 | `gm0.c:4800-4808` : POP pc passe par `BRANCH`, puis `exc_return`; `advance(10)` | partiel : latence codée en dur (10 ticks) approximative | faible | timing mesuré (M) |

Le tableau « existant » pour gm0 : aucun test unitaire du cœur gm0 n'est présent
dans `m0boy/tests/` (seuls `test_m0plus_cpu.c` et `test_m0plus_e2e.py` testent le
runtime commun ; `test_pokitto_target.py` vérifie la génération/compilation, pas le
CPU). Le test `m0_board_test` de `test_m0plus_e2e.py` compare natif/interprète sur
une petite fixture qui n'utilise pas CBZ/CBNZ/SVC.

## 4. Exceptions, NVIC et SysTick

### 4.1 Modèle commun `m0_machine.c` (runtime META/Pokitto et deepeel)

| Élément | Référence | Code (`m0boy/targets/m0plus/runtime/m0_machine.c`) | Statut | Impact | Correction / test |
|---|---|---|---|---|---|
| Trame d'exception (8 mots, alignement 8, bit9 xPSR) | B1.5.6-7 | `m0_cpu.c:106-125` | conforme (r0-r3, r12, lr, return PC, xPSR T=1 + IPSR courant + bit9 si alignement ; SP = (SP-32)&~7 par construction) | nul | test SP non aligné 8 (couvert partiellement `test_m0plus_cpu.c`) |
| LR EXC_RETURN F9/F1 | B1.5.6 | `m0_cpu.c:121` | conforme (F9 depuis Thread, F1 depuis Handler) | nul | test IRQ imbriquée |
| Retour d'exception | B1.5.8 | `m0_cpu.c:55-72` | partiel : accepte F1/F9, restaure flags/IPSR/T, dépile bit9 ; refuse FFFFFFFD (PSP) et ne vérifie pas la cohérence Handler/Thread ni l'alignement du PC | faible | ajouter FFFFFFFD/PSP et contrôles (M) |
| Sélection d'exception / priorités | B1.5.4 : 2 bits de priorité, plus petit numéro gagne à égalité | `m0_machine.c:147-173` | partiel/divergent : priorités stockées sur 8 bits au lieu de 2 (`& 0xC0` non appliqué), SVC priorité (SHPR2) absente, et à égalité SysTick (15) est choisi avant PendSV (14) (`l.153-159`) alors que le plus petit numéro (14) doit gagner | faible/moyen | masquer priorités à 2 bits, ordre par numéro, SHPR2 (S/M), tests d'égalité |
| NVIC ISER/ICER/ISPR/ICPR | B3.2 | `m0_machine.c:33-37,61-66` | conforme (W1S/W1C, lecture enable/pending) ; pas de comptage de priorités implémenté | nul | tests |
| SHPR3 (PendSV/SysTick) | B3.2.10 | `m0_machine.c:42-43,70-73` | partiel/divergent : écriture 32 bits correcte, mais **écriture d'octet ignorée dans le calcul du décalage** : `value` est déjà décalé de `shift`, puis `value >> 16`/`>>24` écrase les deux priorités avec 0 (`l.70-72` n'utilise pas `mask`) | faible/moyen | appliquer `mask` par octet (S), test écriture octet SHPR3 |
| SHPR2 (SVCall) | B3.2.9 | absent (lecture 0, écriture ignorée) | absent | faible | ajouter + vérifier priorité SVC (S) |
| IPR0-IPR7 | B3.2.8 | `m0_machine.c:44-50,74-79` | partiel : lit/écrit 8 bits par IRQ sans masquer bits[5:0] (RAZ/WI sur ARMv6-M) | faible | masquer `& 0xC0` (S), test |
| SysTick CSR/RVR/CVR | B3.2.1-3, B3.4 | `m0_machine.c:14-32,56-58,85-101` | conforme pour ENABLE/TICKINT/CLKSOURCE, COUNTFLAG (W1C/lecture efface), rechargement LOAD+1, écriture CVR remet à 0 ; CLKSOURCE=0 (horloge externe) non modélisé | faible | test charge/rechargement/COUNTFLAG (partiellement dans `test_m0plus_cpu.c`) |
| ICSR | B3.2.4 | `m0_machine.c:38-39,63-68` | partiel : PENDSTSET/CLR et PENDSVSET/CLR (bits 26-28), VECTACTIVE/ISRPREEMPT absents ; bit25 PENDSTCLR écrit ignoré (normal) ; VECTPENDING/VECTACTIVE absents | faible | compléter VECTACTIVE/VECTPENDING (S) |
| VTOR | B3.2.5 | `m0_machine.c:40,69` | conforme (`& ~0x7F`, alignement 128 octets) | nul | test |
| AIRCR | B3.2.6 | lecture constante `0xFA050000` (`m0_machine.c:41`), écritures ignorées | partiel : pas de SYSRESETREQ ni PRIGROUP (PRIGROUP inutile en v6-M) | faible | SYSRESETREQ (S) |
| CPUID | B3.2.7 | absent de `m0_machine.c` (0 en lecture ; gm0 renvoie 0x410CC601) | absent/divergent | faible | renvoyer 0x410CC601 (S) |
| Entrée d'exception 16 cycles | Cortex-M0+ TRM (d'après mes connaissances, non vérifié dans DDI0419) | `m0_cpu.c:124` ajoute 16 cycles | conforme à l'ordre de grandeur documenté ; retour d'exception sans cycles ajoutés | faible | cycle exact retour (M) |
| APSR après exception | B1.5.6 (`ExceptionTaken` : APSR = UNKNOWN) | `m0_cpu.c:106-125` ne modifie pas N/Z/C/V à l'entrée | choix déterministe (flags conservés au lieu d'inconnus) ; sans impact si le handler respecte l'AAPCS | nul/faible | noter ou remettre les flags à 0 à l'entrée (S) |

### 4.2 NVIC/SysTick de gm0 (`gm0.c:3390-3570`)

| Élément | Référence | Code (`gm0.c`) | Statut | Impact | Correction / test |
|---|---|---|---|---|---|
| Trame d'exception, LR F1/F9, alignement | B1.5.6-7 | `gm0.c:3440-3462` | conforme (pile croissante en adressage inverse via `pushStack`, 8 mots, bit9, IPSR, 14 cycles « latence entrée 15 ») | nul | test |
| Priorités 2 bits et préemption stricte | B1.5.4 | `gm0.c:3415-3424`, `3483-3491` | conforme (2 bits `>>6`, préemption si priorité strictement plus haute ; égalité : SysTick testé avant IRQ, donc SysTick gagne à égalité, conforme au plus petit numéro 15 < 16+n) | nul | test d'égalité |
| PendSV | B3.2.10 | absent : SHPR3 seul `shprSysTick` (bits31:24), ICSR ignore bits27/28, aucune exception 14 | absent | faible pour jeux, moyen pour RTOS/firmware utilisant PendSV | ajouter PendSV (M) |
| SVC | A6.7.68 | non déclenché (voir §3.3) | divergent | moyen | appeler `nvic_enter(11)` (S) |
| HardFault | B1.5.13 | jamais pris par les fautes ; `exc_priority(3)=-1` existe mais seul `pk_reg_write` flash Pokitto appelle `nvic_enter(3)` (`gm0.c:2558`) | partiel | faible/moyen | prendre vecteur 3 sur faute (M) |
| **SysTick META : CSR et RVR** | B3.2.1-2 | `gm0.c:3523-3558` : `scs_read` renvoie **0x7 constant** pour CSR et `emuTicksPerMs-1` pour RVR ; `scs_write` n'a **aucun cas 0xE000E010 ni 0xE000E014** | **divergent** : écritures CSR/RVR ignorées (impossible de désactiver SysTick ou changer la période ; la lecture RVR n'est pas celle écrite) | moyen (firmware changeant la période SysTick ; m0boy réécrit RVR lors des changements d'horloge META) | stocker CSR/RVR comme Pokitto (S), tests |
| SysTick META : comptage/VAL | B3.2.3 | `gm0.c:3529-3530`, `4250-4254` : période fixe `emuTicksPerMs=48000`, VAL calculé par modulo | partiel : ne tient pas compte de la fréquence CPU 70 MHz ni du RVR écrit ; COUNTFLAG posé au wrap | moyen | lier au RVR et à l'horloge CPU (M) |
| SysTick Pokitto | B3.2.1-3 | `gm0.c:2320-2331`, `2579-2585` | partiel : CSR/RVR/CVR stockés, comptage correct au cycle près ; **écriture CVR charge RVR au lieu de 0** (`gm0.c:2584`), lecture CSR ne renvoie pas COUNTFLAG (stocké dans `pk_systickCSR` et lu tel quel, donc oui bit16 est dans CSR et effacé par `pk_systick_pend` seulement lorsque TICKINT est actif) ; écriture CVR efface bit16 | faible | mettre CVR à 0 à l'écriture (S), test |
| NVIC Pokitto | B3.2 | `gm0.c:3546-3570`, `2717` | conforme (ISER/ICER/ISPR/ICPR, IPR 2 bits, ICSR, SHPR3) ; pas de PSP | faible | tests |

## 5. Cartes et mémoire émulées

### 5.1 Cartes et espace mémoire

| Élément | Référence | Code | Statut | Test existant | Impact | Correction / test |
|---|---|---|---|---|---|---|
| META SAMD21G18A : flash 256 Kio à `0x00000000`, application à `0x4000`, SRAM 32 Kio à `0x20000000` | DS40001882L §10.2 table 10-1 ; `boards/gamebuino_meta.json` (`maximum_ram_size: 32768`, `offset_address: 0x4000`) | `m0_machine.h:11` `M0_MACHINE_RAM_BYTES = 40960` ; `m0_machine.c:6-13` (base flash/RAM) ; `m0_pc.c` base `0x4000` | **divergent** : la RAM modèle fait 40 Kio (0x20000000–0x20009FFF) au lieu de 32 Kio (0x20000000–0x20007FFF) ; deepeel expose `ram_size=40960` ; flash max `0x40000` à partir de `0x4000` déborde de 16 Kio la flash de 256 Kio | `test_m0plus_cpu.c` (256 octets) ; `test_m0plus_e2e.py` | moyen (buffer hors RAM accepté silencieusement ; analyse de couverture/état sur 8 Kio fictifs) | fixer la taille par cible (32768 sur META/Pokitto) et faire faulter au-delà (S/M), test d'accès `0x20008000` |
| Pokitto LPC11U68 : flash 256 Kio à `0x00000000`, SRAM principale 32 Kio à `0x10000000`, SRAM1 2 Kio à `0x20000000`, USB SRAM 2 Kio à `0x20004000`, EEPROM 4 Kio | UM10732 §1.2, §2.3.3, table 5 (p. 9-10) ; `lpc11u6x.h` | `m0_machine.h:11` (40 Kio partagés) ; `m0plus_machine.c:16` (`M0_SRAM=0xA000`), `246-252` (2×0x800), `661-667` (poke) ; `gm0.c:96-100` (`SRAM_SIZE 0xa000` avec commentaire assumé) | partiel/divergent : SRAM0 40 Kio au lieu de 32 Kio ; SRAM1/USB SRAM 2 Kio chacune correctes ; gm0 documente l'extension volontaire pour SdFat (`0x20008860`) | `gm0.c` pas de test dédié ; `test_m0plus_e2e.py` fixture | faible/moyen (mêmes raisons ; gm0 choix assumé pour jeux lib) | limiter SRAM0 à 32 Kio (ou option explicite `--extended-sram`), faulter au-delà (S/M) |
| Région `0x30000000` (LPC) | UM10732 §2, mémoire : le ROM bootloader est à `0x1FFF0000` ; l'API ROM du LPC11U68 est à `0x1FFF1FF8` (UM10732 §26 / `IAP_LOCATION`) | deepeel : `m0plus_machine.c:254-258, 290-294` mappe 16 mots à `0x30000000` ; gm0 : `gm0.c:2208-2224` place une table de pointeurs à `0x30000000` et intercepte `0x1FFF1FFx` | non vérifiable / probablement divergent : la datasheet LPC11U68 ne documente pas de ROM à `0x30000000` (d'après mes connaissances, non vérifié dans un autre document ; UM10732 cite le bootloader à `0x1FFF0000` et l'API à `0x1FFF1FF8`) ; deepeel ne mappe pas `0x1FFF0000` | aucun | faible/moyen (accès API ROM/table) | vérifier la carte mémoire réelle LPC11U68 et mapper `0x1FFF0000` (M) |
| Décalage VTOR / vecteurs | B1.5.5, B3.2.5 | `m0_machine.c:40,69` ; `m0_pc.c`/`samd21_init` base `0x4000` ; `gm0.c:2918` Pokitto VTOR=0 | conforme (META image à 0x4000, Pokitto à 0) | `test_m0plus_e2e.py` | nul | — |

### 5.2 Périphériques META — modèle `m0boy/targets/m0plus/runtime/samd21.c`

Ce modèle sert au runtime META (`m0_pc`, `m0_firmware_pc`, `m0_board_test`) et,
via `m0_machine`, à deepeel pour la carte META. La surface exposée est large
(profil `reg_known` lignes 533-548) mais plusieurs blocs sont simplifiés.

| Périphérique / registre | Référence DS40001882L | Code `samd21.c` | Statut | Impact | Correction / test |
|---|---|---|---|---|---|
| SYSCTRL PCLKSR (`0x0C`) | §17.8.4 : bit1 XOSC32KRDY, bit4 DFLLRDY, bit6 DFLLLCKF, bit7 DFLLLCKC, **bit15 DPLLLCKR, bit16 DPLLLCKF** | `l.420` renvoie `0xd2 \| (dpll_on ? 3<<9 : 0)` | **divergent** : `3<<9` allume BOD33RDY/BOD33DET (bits 9-10), pas DPLLLCKR/F (bits 15-16) ; les bits DFLL/XOSC32K sont bons | faible/moyen (firmware qui sonde PCLKSR au lieu de DPLLSTATUS) | remplacer par `(3u<<15)` (S), test lecture PCLKSR avec PLL active |
| SYSCTRL DPLLCTRLA/RATIO/STATUS | §17.8.17-20 : CTRLA 0x44, RATIO 0x48, CTRLB 0x4C, STATUS 0x50 (LOCK bit0, CLKRDY bit1, ENABLE bit2) | `l.421` STATUS renvoie 3 si `dpll_on` ; `l.466-467` écrit ENABLE (bit1) et LDR (12 bits) | partiel : STATUS n'allume pas ENABLE (bit2) ; DPLLCTRLB (REFCLK, diviseur) ignoré ; référence supposée toujours 1 MHz ; verrouillage instantané | faible (firmware m0boy ne lit que LOCK/CLKRDY) | renvoyer 7 et modéliser REFCLK/GCLK5 (M), tests |
| GCLK GENCTRL (0x40000C04) | §15.8.4 : **ID bits[3:0]**, GENEN bit16, SRC bits[12:8] (FDPLL96M=8, DFLL48M=7), IDC bit17, DIVSEL bit20 | `l.469-473` : `id = (v >> 8) & 15` (lit le champ SRC !), vérifie `(w & (1<<6))` et `((w>>16)&0x1f)==8` | **divergent** : `gclk6_pll` ne peut jamais être vrai pour une écriture normale (ex. GCLK6 sur FDPLL96M = `0x30806` -> `id` vaut 8, pas 6, bits 20:16 valent 3, pas 8). Le GENDIV et CLKCTRL ne sont pas suivis | moyen (SPI écran 36/48 MHz sur FDPLL cadencé 48 MHz dans le modèle ; écarts audio/trame) ; touche aussi gm0.c (voir §5.3) | `id = v & 0xF`, `GENEN = bit16`, `SRC = (w>>8)&0x1F == 8` (S), test GCLK6=0x30706/0x30806 |
| NVMCTRL | §22 : CTRLB 0x04, PARAM 0x08, INTFLAG 0x14, ADDR 0x1C | `l.434-440` lecture PARAM/INTFLAG, STATUS/READY ; aucune écriture (CTRLB, ADDR, commandes) dans `periph_write` | partiel : CTRLB relu 0 (RWS/MANW ignorés), ADDR non stocké, pas de programmation/effacement | faible (le modèle n'a pas d'états d'attente) | stocker CTRLB/ADDR au moins (S) |
| PM (`0x40000400`) | §14 : APBAMASK, APBCMASK, AHBMASK, CPUSEL, APBxSEL | non décodé (retombe sur `default` de `periph_read`/`periph_write`) | absent | faible (firmware écrit seulement ; lecture 0) | ajouter stockage minimal (S) |
| PORT A/B, IOBUS | §23 : DIR/OUT/IN/CTRL/PINCFG/PMUX ; IN selon direction et niveau | `l.344-364` DIR/OUT/IN ; IN = `(out & dir) \| ~dir` ; CTRL/WRCONFIG/PMUX/PINCFG ignorés | partiel : les entrées non pilotées lisent toujours 1 (pull-up implicite), la config de pull/PMUX n'existe pas ; les écritures de config sont ignorées | faible sur META (boutons en SPI) | modèle de PINCFG/pull (M) |
| DMAC | §20 : BASEADDR, WRBADDR, CHID, CHCTRLA/B, CHINTENSET/FLAG, SWTRIG, triggers TC4/TC5/SERCOM4 TX/RX | `l.124-236, 370-413` | partiel mais bon : canaux, descripteurs, chaînage, suspend/resume, beats SPI cadencés, fast-path pixels ; les copies mémoire→mémoire non-SPI sont instantanées (`dma_copy_now`) et le déclencheur RX SD n'a pas de périphérique | faible/moyen | cadencement des copies mémoire (M) |
| SERCOM4 SPI | §27 : CTRLA/B, BAUD, INTFLAG DRE/TXC/RXC, DATA, mode maître 8 bits | `l.80-122, 446-455` ; horloge `sercom4_hz` (avec bug GCLK6 ci-dessus), délai par octet en cycles CPU 48 MHz | partiel : mode 0 uniquement, 8 bits seulement, DIPO/DOPO/CPHA ignorés, FORMAT/CHSIZE ignorés, TX vide/tampon RX 2 octets, **la carte SD n'est pas modélisée** (commentaire `l.107`, `samd21_sd` n'est jamais appelé) | moyen/haut pour les firmwares META streamés depuis la carte SD : hors `gm0`, `m0_pc`/deepeel lisent une carte absente ; faible pour le reste | modèle SD SPI (CMD0/8/17/18/24/12) ou au minimum brancher `sd_read` (M/L), test lecture secteur |
| SERCOM5 | §28 | `l.451` : INTFLAG=7, DATA=0x80 | absent (stub) | faible (non utilisé par m0boy) | laisser ou marquer non supporté |
| TC4/TC5 | §29 : CTRLA prescaler bits10:8, mode bits4:2, CC0, INTENSET/FLAG, OVF/MC0 | `l.248-258, 484-511` | partiel : seul le mode comptage avec période `presc*(CC0+1)` est modélisé (suffit à TC4/TC5 MFRQ audio m0boy) ; capture, autres waveforms, COUNT32 réels ignorés (`top` est uint16_t) | faible | documenter / étendre si firmware lib utilise autres modes (M) |
| DAC | §30 : CTRLA, CTRLB, DATA 10 bits, STATUS | `l.512-527` écrit DATA et journalise des niveaux horodatés ; STATUS non lu (0 = pas occupé) ; CTRLA/B ignorés | partiel (suffisant pour l'audio DAC m0boy) | faible | stocker CTRLA/B et DATA relu (S) |
| ADC | §31 : CTRLA/B, RESULT, INTFLAG | `l.456-457` RESULT renvoie 1|PRNG<<16 (déterminisme), autres registres stockés/ignorés | partiel | faible | — |
| ST7735 | ST7735 datasheet (non téléchargée ; référence indirecte : `meta_lcd_pack.h` cite §9.7.19-20) ; MADCTL, COLMOD, CASET/RASET, RAMWR | `l.34-74, 259-283` | conforme sur les commandes utilisées (12/16/18 bpp, BGR, fenêtres, RAMWR), pas de reset/sleep/gamma ; chemin `spi_fast_pixels` vérifié (src/dst end-addresses, dernier beat laissé à `dma_beat`) | faible | tests de trames 12/18 bpp (partiel dans `targets/meta/tests`) |
| Horloge CPU META (48/70 MHz) et trame | DS40001882L §11.1 (48 MHz max ; 70 MHz hors spec mais utilisé par `meta_clock.cpp`) | `samd21.c:12` `FRAME_CYCLES=803649` commenté « 48 MHz / 59.7275 Hz » ; `SAMD21_CPU_HZ=48000000` | partiel : le modèle ne suit pas un changement d'horloge CPU à 70 MHz (SysTick RVR écrit 70000 ne correspond plus à la trame en cycles, ni au délai SPI en cycles relatifs) ; le SPI suit grossièrement via `sercom4_hz` mais le bug GCLK6 l'empêche | moyen pour firmwares overclockés (défaut `META_OVERCLOCK=1` des projets META Game Boy) | modéliser l'horloge CPU (rame et délais) ou diviser les cycles par le rapport (M/L) |

### 5.3 Périphériques META — modèle `gm0.c`

gm0 est nettement plus complet sur DMAC/SPI/SD/ST7735 que `samd21.c`, mais
partage certains défauts et en a d'autres :

| Élément | Référence | Code `gm0.c` | Statut | Impact | Correction / test |
|---|---|---|---|---|---|
| GCLK GENCTRL / GCLK6 | DS40001882L §15.8.4 | `gm0.c:4073-4077` : même calcul erroné que `samd21.c` (`id = (v>>8)&0xf`, `(w & (1<<6))`, `(w>>16)&0x1f == 8`) | **divergent** (identique §5.2) | moyen (SPI 36/48 MHz, relance DMA écran) | corriger les champs (S), test |
| SYSCTRL PCLKSR DPLL | §17.8.4 | `gm0.c:3677` : `0b11010010 \| dpllOn ? (1<<9)\|(1<<10) : 0` | **divergent** : mêmes bits 9/10 au lieu de 15/16 | faible/moyen | `(3u<<15)` (S) |
| SysTick META (CSR/RVR) | B3.2.1-3 | `gm0.c:3523-3558` | **divergent** : écritures CSR/RVR ignorées, valeurs lues constantes ; horloge CPU fixe 48 MHz (pas de 70 MHz) | moyen | stocker CSR/RVR et suivre l'horloge (S/M) |
| DMAC, SERCOM4, ST7735, SD | DS40001882L §20,27 ; spec SD | `gm0.c:2880-3370, 3950-4250` | conforme pour les usages m0boy (canaux, chaînage, suspend/resume, SPI cadencé en tiers de cycle, RX SD plein-duplex, ST7735 12/16/18 bpp, SD CMD0/8/13/16/17/18/24/55/58/59) ; commandes ST7735 reset/sleep ignorées ; `emuTicksPerUs=48` fixe | faible | tests de régression déjà nombreux dans gm0 (hors `m0boy/tests`) |
| NVMCTRL | §22 | `gm0.c:3684-3687, 3817-3837` | partiel/volontaire : lecture CTRLB/ADDR, écriture flash = ET bit à bit, commande ER efface 256 o ; programme/verrou non modélisés ; en wasm écritures flash ignorées | faible | documenter ; tester ER/WP |
| ADC/TC/DAC/Port/SysCtrl | §23,29-31 | `gm0.c:3690-3730` | partiel : voir tableau §5.4 pour ce qui est commun ; ADC PRNG déterministe ou `ADC_FIXED`, TC4/TC5 MFRQ/OVF/MC0, DAC DATA. | faible | — |

### 5.4 Périphériques Pokitto — modèle deepeel `memscan/src/mach/m0plus_machine.c`

Le modèle Pokitto de deepeel est beaucoup plus sommaire que celui de gm0 : la
plupart des blocs sont de simples tableaux `uint32_t` lus/écrits sans effet de
bord, alors que la documentation `memscan/docs/platform/m0plus/COUVERTURE.fr.md`
parle de « registres et carte mémoire du LPC11U68 dont ses firmwares ont besoin ».

| Périphérique / registre | Référence UM10732 | Code `m0plus_machine.c` | Statut | Impact | Correction / test |
|---|---|---|---|---|---|
| GPIO broches boutons (polarité et pull) | §7.4/7.5, table 97 ; §8.5 IOCON MODE (reset pull-up, mode 1 = pull-down) ; schéma Pokitto Magazine p.29 et `pokitto_buttons.c:11` : 3V3, pull-down, 1 = appuyé | `l.112-133` commente « active-low » et renvoie `!pressed` ; `l.161-166` lit `pk_gpio_pin` | **divergent** : au repos (mask=0) le niveau lu vaut 1 => tous les boutons paraissent appuyés ; appuyé => 0 ; le pull-down configuré par le firmware n'est pas modélisé | **élevé pour deepeel** (exploration Pokitto avec entrées ; fausse branches de lecture boutons/menus) | renvoyer `pressed ? 1 : 0` pour ces broches (et suivre IOCON.MODE : 1=pull-down -> 0 au repos), test GPIO_PIN(1) repos/appui (S) |
| GPIO banque octet/mot, port 2 | §7.5.1 table 92 (B0–B87 : port0 0x00–0x17, port1 0x20–0x3F, port2 0x40–0x57) ; §7.5.2 table 93 (W0–W87) | `l.105-110` `pk_pin_index` masque `& 0x3f` pour les offsets octet et mot | **divergent** : les accès port 2 (B 0x40–0x57, W64–W87) sont repliés sur le port 0 (alias) en lecture ET en écriture | moyen (firmware utilisant `GPIO_B(2,n)`/W pour le port 2 ; les drivers m0boy actuels utilisent la banque principale) | indexer `port*32+pin` sans `&0x3f` et valider les trous réservés (S), test port 2 |
| GPIO MPIN lecture | §7.5.6 table 97 : lecture = état de broche AND NOT MASK (bits masqués à 0) | `l.163-165` : `(pout & pmask) \| ~pmask` | **divergent** : les bits non masqués lisent 1 et les bits masqués lisent pout, l'inverse de la spec | moyen (lecture MPIN par firmware/lib) | `pin_state & ~pmask` (S), test MPIN avec masque |
| GPIO SET/CLR/TOGGLE lecture | §7.5.7-9 : lecture = bits de sortie (out) | `l.169-182` renvoie 0 hors ISEL/IENR/IENF/IST | partiel/absent | faible | renvoyer `pout` pour SET/CLR/TOGGLE (S) |
| GPIO écritures banque principale (DIR/MASK/PIN/MPIN/SET/CLR/TOGGLE) | §7.5.3-9 | `l.204-223` | conforme (recouvrement par lanes, MPIN respecte MASK) sauf lecture | faible | tests |
| SYSCON PLL et horloge | §4.4.3 table 24 : SYSPLLCTRL MSEL bits4:0, PSEL bits6:5 (0x23 = 48 MHz) ; SYSPLLSTAT bit0 = lock ; PDRUNCFG bits SYSPLL/SYSOSC ; MAINCLKSEL | `l.317-359` stockage générique `syscon[256]` ; `pk_get32` renvoie la valeur stockée ; aucune logique de lock ni de PLL | **divergent** : SYSPLLSTAT reste 0 (jamais verrouillé) → `pokitto_clock_boot`/`m0_clock_set` restent à 12 MHz IRC (RVR=12000 au lieu de 48000/72000) ; aucune fréquence CPU suivie ; PDRUNCFG/PRESETCTRL sans effet | **moyen/élevé pour deepeel** : la base de temps SysTick/audio/carte du firmware est décalée d'un facteur 4 par rapport aux cycles ; interruption SysTick 4× trop fréquente ; branches temporelles faussées | modéliser SYSPLLSTAT (lock dès PLL alimentée/configurée), PDRUNCFG/MAINCLKSEL et la fréquence CPU, ou au minimum forcer SYSPLLSTAT=1 après écriture (S/M), test boot firmware + RVR |
| IOCON | §8 : FUNC, MODE, HYS, ADMODE ; Table 82 | `l.317-359` stockage brut 88 mots | partiel/absent (pas de mode pull) | faible/moyen | suivre MODE par broche (S), utilisé par GPIO |
| CT32B0/CT32B1 | §20.6 tables 313-321 : IR W1C, TCR enable/reset bits0/1, TC, PC, PR, MCR (MRxI bits 3x, MRxR 3x+1, MRxS 3x+2), MR0–MR3 | `l.364-383` : seul compteur TC + delta, compare **MR0 seulement** (`ct[t][6]`), remise à zéro forcée modulo MR0+1, test `MCR & 1` (MR0I) seulement, `tick` sans prescaler PR, IRQ posée sur le bit `16+t` (16/17) | **divergent** : prédiviseur PR ignoré ; MCR MR0R/MRxS ignorés ; MR1/MR2/MR3 ignorés ; **l'audio Pokitto utilise MR1 + MCR bits3/4 (`pokitto_audio.c:133-138`)** donc ne déclenche jamais ; numéro d'IRQ faux (16/17 au lieu de 18/19, cf. table 6) ; le firmware active NVIC bit18, donc l'IRQ CT32B0 n'est **jamais** délivrée | **élevé pour deepeel** (couverture des handlers audio/IRQ Pokitto, timers) | porter le modèle CT32B de gm0 (`gm0.c:2340-2395`) : PR, MCR 4 matchs avec I/R/S, IRQ `18+num`, IR W1C (M), tests MR0/MR1/PR/IRQ |
| Table et numéros d'IRQ Pokitto | UM10732 table 6 : PIN_INT0–7=0–7, GINT0/1=8/9, I2C1=10, USART1_4=11, USART2_3=12, SCT0_1=13, SSP1=14, I2C0=15, CT16B0/1=16/17, CT32B0=18, CT32B1=19, SSP0=20, USART0=21, USB=22/23, ADC_A=24, RTC=25, BOD_WDT=26… | `profiles/m0plus.c:263-266` : `{15 SysTick},{14 PendSV},{16 CT32B0},{17 CT32B1},{3 USART0},{8 SSP0},{9 SSP1}` ; `pk_tick` ligne 377 | **divergent** : CT32B0/1 inversés avec CT16B0/1, USART0=3 au lieu de 21, SSP0=8 au lieu de 20, SSP1=9 au lieu de 14 ; RTC absent | moyen (registre de plateforme, aide à l'exploration ; cohérent avec le bug `pk_tick`) | corriger la table et `pk_tick` (S), test `regs pokitto` |
| SysTick / NVIC communs | B3.2 | via `m0_machine.c` | conforme/partiel selon §4.1 ; `m0plus_machine.c:632-634` `m0_frame = cycles / 800000` fixe 48 MHz/59.7275 Hz | moyen pour deepeel (fréquence de trame) | utiliser la fréquence configurée (S/M) |
| SSP0/SSP1 (carte SD Pokitto) | §24 : CR0, CR1, DR, SR (TNF bit1, RNE bit2, BSY bit4), CPSR, IMSC/RIS/MIS/ICR | `l.317-359` stockage `spi[2][10]` ; SR lu = valeur stockée (0) ; aucune FIFO ni transfert | **divergent** : `m0_sd_xfer` (`pokitto_sd.c:47-52`) attend `SR.TNF` puis `SR.RNE` ; SR reste 0 => boucle infinie si le firmware touche la carte SD | moyen/haut pour deepeel sur firmware avec SD (sinon firmware peut ne pas appeler SD) | implémenter FIFO/DR/SR ou porter le modèle gm0 (`pk_spi_*`) (M), test `m0_sd_xfer` |
| USART0 | §31 : RBR/THR/DLL, IER, IIR/FCR, LCR, LSR, ICR | stockage 19 mots (`l.319-330`) | absent (pas de TX/RX/statut) | faible (non utilisé par m0boy) | optionnel (S/M) |
| ADC | §35 : CR, CR1, DR0–7, STAT, INTEN, DAT8/9 | `l.322-327, 336-359` : DAT8/9 renvoient 0x800 (centre fixe), CR écrit 0, autres stockés | partiel : pas de conversion ni drapeau, stick droit fixe | faible | horloge/statut si utilisé (M) |
| RTC | §21 : CTRL, MATCH, COUNT, WAKE, 1 Hz/1 kHz | stockage 4 mots ; COUNT ne s'incrémente pas | absent/partiel | faible | compteur 1 Hz si firmware l'utilise (S/M) |
| SCT0/SCT1 | §22 : CONFIG, CTRL, COUNT, MATCH, EV | stockage 2×64 mots (`l.328-329`) ; bases `0x5000C000`/`0x5000E000` conformes table 266 | stockage seul (pas de compteur/événement) | faible (m0boy ne l'utilise pas) | laisser ; noter |
| Ecran/audio Pokitto dans deepeel | GPIO bit-bang ST7775, DAC R2R | `m0_render` renvoie 0 si Pokitto (`l.707`) ; aucun modèle LCD/audio | absent (limite connue pour la couverture : `m0_render` non utilisé en exploration ? à vérifier dans le noyau) | faible pour la couverture, moyen si capture d'écran/desync | modèle LCD GPIO + audio si besoin (L) |

### 5.5 Périphériques Pokitto — modèle `gm0.c`

| Élément | Référence UM10732 | Code `gm0.c` | Statut | Impact | Correction / test |
|---|---|---|---|---|---|
| GPIO octet/mot/principale, MASK, MPIN, SET/CLR/TOGGLE | §7.5.1–7.5.9 | `gm0.c:2126-2185, 2475-2510, 2645-2710` | conforme sur relecture (B/W par port*32+pin, PIN lit `pk_pin`, MPIN lit `pk_pin & ~mask`, écriture MPIN respecte MASK, SET/CLR/TOGGLE) ; pour SET/CLR/TOGGLE, la lecture renvoie `pk_pin` (mélange pin/sortie pour entrées) au lieu des bits de sortie | faible | lecture SET/CLR/TOGGLE = `pk_pout` (S) |
| Boutons GPIO | §8.5 + `pokitto_buttons.c` | `gm0.c:2186-2202, 2801-2808` : `pk_btn_gpio` met `pk_pin` à 1 si appuyé | conforme (actif haut, pull-down implicite non modélisé mais état au repos 0) ; commentaire ligne 1641-1646 « actifs bas » obsolète | nul | corriger le commentaire (S) |
| SYSCON horloge | §4.4.3 | `gm0.c:2104-2114` `pk_core_hz` = 12 MHz si `MAINCLKSEL != 3`, sinon 12 MHz × (MSEL+1) ; reset `pk_syscon[3]=1` (lock) | conforme pour 48/72 MHz (MSEL 3/5) ; PDRUNCFG non modélisé (PLL considérée alimentée), SYSPLLSTAT forcé 1, SYSAHBCLKDIV non suivi | faible | — |
| CT32B0/1 | §20.6 tables 313-321 | `gm0.c:2336-2395` : prescaler PR, 4 matchs MR0–3, MCR I/R/S, IR W1C, IRQ 18/19 | conforme (vérifié sur les bits MCR : mri=1<<(3m), mrr=1<<(3m+1), mrs=1<<(3m+2) ; `oldTC<mr && TC>=mr` ; le commentaire audio CT32B0 MR1/MCR bits3/4 est bien géré) | faible | cas TC>MR au démarrage / wrap 32 bits (S) |
| SysTick Pokitto | B3.2 | `gm0.c:2320-2334, 2579-2585` | partiel : écriture CVR charge RVR au lieu de 0 ; compteur/pending corrects | faible | mettre CVR à 0 (S), test |
| SSP0/SSP1 + carte SD | §24, protocole SD | `gm0.c:1713-1770, 1788-1970` | conforme sur les commandes SD utilisées (CMD0 répond 0x01, CMD8, CMD17/18/24, CRC16) ; FIFO LIFO 8 octets, trames 8/16 bits ; pas de timeouts/erreurs CRC complètes | faible | tests de carte (déjà couverts par sessions m0boy) |
| LCD ST7775 GPIO, audio R2R/HLE, ADC, RTC, USART, EEPROM, API ROM | ST7775 (non téléchargée) ; §35,21,31, §26 IAP | `gm0.c:1973-2050, 2055-2110, 2160-2280` | partiel/volontaire : LCD commandes 0x03/20/21/22/36-39, R2R + HLE loader stock, ADC DAT1 PRNG/DAT8-9 stick, RTC `time()`, USART0 écho stdout si LCR=3, EEPROM 4 Kio persistée, IAP 50/51/52/57/58/61/62 et division API ROM 42 ticks | faible | — |
| IRQ Pokitto (niveaux) | table 6 | `gm0.c:3441-3442, 3511-3514` : IRQ CT32B0 18, CT32B1 19, broches 0–7 ; `pk_tick` pose bit 18+num | conforme | nul | — |

### 5.6 Pilotes bare-metal `targets/consoles/meta` et `pokitto`

Vérification ciblée des pilotes qui écrivent ces périphériques (pas exhaustif) :

- **meta_startup.c** : séquence `SystemInit` DFLL48M/XOSC32K conforme à la note
  d'application SAMD21 (références datasheet §15/§17) ; attente `PCLKSR` /
  `GCLK->STATUS` ; `NVMCTRL_CTRLB.RWS=1` ; vecteurs 45 entrées (16 vecteurs cœur
  + 28 IRQ + 1 mot réservé) conformes à la table 11-3 de DS40001882L
  (`meta_startup.c:144-166`) : PM=0, SYSCTRL=1, WDT=2, RTC=3, EIC=4,
  NVMCTRL=5, DMAC=6, USB=7, EVSYS=8, SERCOM0..3=9..12, **SERCOM4=13**,
  SERCOM5=14, TCC0..2=15..17, TC3=18, **TC4=19**, TC5..7=20..22,
  ADC/AC/DAC/PTC=23..26, I2S=27 — l'indexation de `meta_vectors` est donc
  juste. En revanche, le registre de plateforme de deepeel
  (`memscan/src/profiles/m0plus.c:263-265`) annonce `SERCOM4` avec le slot 12
  au lieu de 13 (et mélange numéros d'exception 14/15 pour PendSV/SysTick et
  numéros d'IRQ pour DMAC/TC4/TC5) ; erreur de registre à corriger (S), sans
  effet sur l'exécution car le noyau seede directement les 47 vecteurs
  (`m0plus_machine.c:447-462`).
- **meta_spi.c** : BAUD = `ceil((sercom_hz + 2hz - 1)/(2hz)) - 1`, conforme
  SERCOM SPI `f_SCK = f_GCLK / (2*(BAUD+1))` ; attentes TXC/RXC, purge FIFO,
  ordre des boutons documenté (mesure matérielle). RAS.
- **meta_lcd.cpp / meta_audio.cpp / meta_dma.cpp** : séquences ST7735, TC4
  (CC0 = 2176, mode COUNT16 MFRQ, prescaler 1), DMAC sans descripteurs liés
  (contournement erratum 1.7.2), conformes aux usages documentés ; la lecture
  de `DAC->STATUS` / `TC4->STATUS` est cohérente avec les modèles (0).
- **pokitto_clock.c** : `SYSPLLCTRL = (mhz/12 - 1) | (1<<5)` : vérifié contre
  UM10732 table 24/exemple 12 MHz→48 MHz = MSEL=3, PSEL=1 (0x23) ; 72 MHz =
  MSEL=5, PSEL=1 (0x25) hors spec 50 MHz mais documenté dans le commentaire.
  `systick_for` RVR = mhz*1000 - 1 conforme. `us_mul = (1<<18)/mhz` :
  multiplication approchée, erreur < 0,03 % documentée. RAS.
- **pokitto_buttons.c** : `IOCON_MODE_PULLDOWN = 1<<3` conforme UM10732
  (§8.5 : MODE=1 pull-down), lecture `GPIO_PIN(1)` bit=1 appuyé conforme à
  cette configuration ; RAS. (C'est ce qui rend le modèle deepeel §5.4
  clairement faux.)
- **pokitto_lcd.c / pokitto_display.c** : MPIN avec MASK=~DATA_MASK conforme
  UM10732 §7.5.6 (bits à 0 dans MASK sont affectés par MPIN) ;
  RAS sur la partie registre.
- **pokitto_audio.c** : CT32B0 MR1 = fréquence d'échantillonnage, MCR=3<<3
  (MR1I+MR1R) conforme table 320 ; IRQ CT32B0 = 18 conforme table 6 ;
  NVIC_IPR écrit 8 bits mais seuls les 2 bits hauts comptent (masque 0xC0
  matériel), sans effet ici (priorité 0). RAS.
- **pokitto_sd.c** : SSP0 CR0=0x07|(SCR<<8) (8 bits, SPI), CR1=2 (master+enable),
  CPSR pair, taux = clock/(CPSR*(SCR+1)) conforme §24. RAS ; côté modèle
  deepeel, SR n'est pas modélisé (voir §5.4).

## 6. Tests existants et tests manquants

Tests existants (relevé, non exécutés ici) :

- `m0boy/tests/test_m0plus_cpu.c` (CTest `m0plus_cpu_core`) : bus, ADD/SUB,
  branche BNE, B boucle, SVC + handler qui modifie le cadre empilé, SysTick
  NOP/STR/BX LR, POP {r4,pc} retour d'exception, lecture SysTick VAL après
  cycles de bloc. **Ne couvre pas** : BKPT, hints/IT, encodages UNDEFINED
  (dont 0xB1xx/0xB9xx/CBZ-CBNZ qui ne sont pas des instructions ARMv6-M),
  MRS/MSR, instructions 32 bits autres que BL, flags exhaustifs, priorités
  NVIC, écriture octet SHPR3, RAM > 32 Kio, périphériques.
- `m0boy/tests/test_m0plus_e2e.py` (CTest `m0plus_native_end_to_end`) : génère
  une fixture de 40 demi-mots pour META et Pokitto, compare natif/interprète
  sur `m0_native_pc`/`m0_headless`/`m0_board_test` ; teste aussi la couverture
  v1 et `m0_firmware_pc`. Fixture trop petite pour la plupart des divergences.
- `m0boy/tests/test_register_ir_native.py` : compare génération Thumb/C sous
  Unicorn (oracle externe) pour le runtime `targets/meta` (Game Boy), pas le
  cœur M0+ lui-même.
- `memscan/tests/vectrex_m0plus.py` (CTest `vectrex_m0plus_explore`) : couvre
  une fixture META de 9 instructions, un vecteur IRQ 40 forcé ; vérifie le
  format de couverture. **Ne vérifie aucun périphérique** ni le modèle Pokitto.
- `memscan/tests/bench_platforms.py` : fixture Thumb-1 en boucle pour
  performance, pas de sémantique.
- `m0boy/tests/test_pokitto_target.py` : fichiers de projet, harnais hôte,
  compilation firmware, checksum vecteur ; pas de sémantique périphérique.
- `gm0.c` : aucun test unitaire dans `m0boy/tests/` (les tests de gm0 sont
  hors dépôt ou absents ; `test_m0plus_e2e.py` exerce seulement la fixture
  dans `m0_board_test`).

Tests à ajouter (proposés) :

1. **CPU sémantique commun** : un test paramétré `m0_cpu_execute` pour chaque
   famille (toutes les conditions B, encodages UNDEFINED 0xB1xx/0xB9xx (CBZ/
   CBNZ ARMv7-M, non supportés en ARMv6-M) et BKPT/Hints/IT -> HardFault,
   UDF/UDF.W -> HardFault, MRS/MSR chaque SYSm y compris PSP/CONTROL,
   EXC_RETURN F1/F9/FD, alignement interdit, priorité 2 bits/SHPR2/SHPR3 octet).
2. **NVIC/SysTick** : test d'écriture octet SHPR3, égalité de priorité
   PendSV/SysTick, SVC sous PRIMASK, IRQ imbriquée, reset SP non aligné.
3. **gm0** : test `gm0` en mode interprète sur un firmware contenant un
   encodage UNDEFINED 0xB1xx/0xB9xx, SVC, BKPT, UDF, MRS IPSR (Pokitto et
   META) ; test SysTick META (écriture RVR/CSR, période) ; test GCLK6 FDPLL
   (sercom4_hz = 70/96 MHz).
4. **deepeel META** : test lecture PCLKSR PLL (bits 15/16), GCLK6 -> fréquence
   SPI, SD absente vs présente, RAM 32 Kio -> faute au-delà.
5. **deepeel Pokitto** : test boutons (repos = 0 / appui = 1), MPIN (masque),
   port 2 B/W, CT32B MR1/MCR/PR + IRQ 18, numéros d'IRQ `regs pokitto`,
   SYSPLLSTAT lock, SSP0 `SR.TNF/RNE` et transfert DR.
6. **Mémoire** : test que `M0_MACHINE_RAM_BYTES` par cible rejette
   `0x20008000` (META) / `0x10008000` (Pokitto).

## 7. Écarts classés par impact

### Impact élevé

1. **deepeel Pokitto : boutons inversés et pull-down ignoré**
   (`m0plus_machine.c:112-133`) : au repos tous les boutons lisent 1 (appuyés),
   un appui lit 0. Correction S ; test GPIO_PIN(1).
2. **deepeel Pokitto : CT32B0/1 incomplets et numéros d'IRQ faux**
   (`m0plus_machine.c:364-383`, `profiles/m0plus.c:263-266`) : MR1/MCR/PR
   ignorés, IRQ CT32B0 posée sur 16 au lieu de 18 -> handler audio jamais
   atteint, IRQ activée par le firmware jamais délivrée. Correction M (porter
   le modèle gm0) ; test MR1/IRQ18.
3. **deepeel Pokitto : SYSCON/PLL non modélisé** (`m0plus_machine.c:317-330`) :
   SYSPLLSTAT reste 0, horloge 12 MHz au lieu de 48/72 -> SysTick 4× trop
   fréquent par rapport aux cycles, audio/SD/planificateur décalés.
   Correction M ; test boot clock + RVR + fréquence.
4. **deepeel Pokitto : SSP0/1 sans FIFO ni SR** (`m0plus_machine.c:317-359`) :
   `SR.TNF/RNE` restent 0 ; tout firmware appelant `m0_sd_xfer` boucle à
   l'infini. Correction M ; test `m0_sd_xfer`.

### Impact moyen

5. **gm0 : SVC et UDF sans effet** (`gm0.c:4853`) ; goroutine de firmware
   utilisant SVC ne prend pas le vecteur 11. Correction S/M.
6. **gm0 META : écritures SysTick CSR/RVR ignorées** (`gm0.c:3523-3558`),
   période fixe 1 ms à 48 MHz, horloge CPU 70 MHz non modélisée. Correction S/M.
7. **META et Pokitto : RAM émulée 40 Kio au lieu de 32 Kio**
   (`m0_machine.h:11`, `gm0.c:96-100`, `m0plus_machine.c:16`) ; dépasse la
   mémoire physique (accepté volontairement dans gm0 pour SdFat). Correction
   S/M (limiter ou option explicite).
8. **SAMD21 (`samd21.c` et `gm0.c`) : suivi GCLK6 GENCTRL faux**
   (`samd21.c:469-473`, `gm0.c:4073-4077`) -> SPI écran FDPLL toujours calculé
   à 48 MHz. Correction S ; test GENCTRL=0x30806.
9. **SAMD21 (`samd21.c` et `gm0.c`) : bits PCLKSR DPLL faux (9/10 au lieu de
   15/16)** (`samd21.c:420`, `gm0.c:3677`). Correction S ; test PCLKSR.
10. **`samd21.c` : carte SD absente** (`samd21.c:107` commentaire ;
    `samd21_sd` jamais utilisé) -> hôtes META (`m0_pc`) et deepeel ne peuvent
    pas lire la carte pour les jeux streamés. Correction M/L.
11. **Exception/SVC/NVIC** : SVC ne vérifie pas PRIMASK/priorité (escalade
    HardFault absente, B1.5.13/table B1-6), SHPR2 absent (`m0_cpu.c:310-311`, `m0_machine.c`),
    priorité stockée sur 8 bits au lieu de 2 (`m0_machine.c:70-79`), SHPR3
    écriture par octet écrase les deux priorités (`m0_machine.c:70-72`),
    `fault=1` n'entre pas dans le vecteur HardFault (`m0_cpu.c`, `samd21.c`,
    deepeel). Corrections S/M ; tests.
12. **Accès non alignés acceptés** (ARMv6-M A3.2 : HardFault systématique) dans
    `m0_machine.c:92-104`, `m0_cpu.c`, `gm0.c` ; impact faible sur code C
    compilé, moyen sur assembleur/structures compactées. Correction M.
13. **gm0 : MRS IPSR renvoie 0 sur Pokitto** (`gm0.c:4873`) ; **PSP/CONTROL
    absents** dans les deux cœurs (`m0_cpu.c:333,342`, `gm0.c:4877,4883`) ;
    EXC_RETURN 0xFFFFFFFD refusé/indiscriminé. Correction S/M ; tests.
14. **deepeel Pokitto : MPIN lecture inversée** (`m0plus_machine.c:163-165`)
    et **port 2 B/W alias port 0** (`l.105-110`) ; **SSP0/1 SR=0** (blocage
    éventuel de `m0_sd_xfer`), USART/ADC/RTC/SCT stockage seul. Correction M.

### Impact faible

15. `m0_cpu.c` et gm0 : BKPT traité en NOP au lieu de HardFault
    (`m0_cpu.c:344`, `gm0.c:4826`) ; encodages hints 0xBFxx avec opB≠0 (IT)
    acceptés comme NOP ; UDF.W / encodages 32 bits indéfinis consommés comme
    NOP (`m0_cpu.c:326-343`, `gm0.c:4869-4891`). Cas particulier des
    encodages 0xB1xx/0xB9xx (CBZ/CBNZ, **non supportés en ARMv6-M**, A4.1.2,
    table A5-6) : `m0_cpu.c:276-278` les exécute comme des branchements
    ARMv7-M tandis que `gm0.c:4892` les traite en NOP ; les deux devraient
    déclencher un HardFault. Correction S.
16. `m0_cpu.c` / `gm0.c` : reset SP non masqué à 4 octets (`m0_cpu.c:132`,
    `gm0.c:2917,7255`) ; Q bit absent ; MRS/MSR valeurs réservées ;
    DSB/DMB/ISB non décodés (comportement NOP acceptable, décodage non strict).
17. `m0_cpu.c` : m0_cpu_reset/exception ne produisent pas de cycle de retour
    exact ; `m0_machine.c` CPUID absente (0 au lieu de 0x410CC601), AIRCR sans
    SYSRESETREQ, ICSR sans VECTACTIVE/VECTPENDING, IPR non masqué 2 bits.
18. `gm0.c` : SysTick Pokitto écrit CVR=RVR au lieu de 0 ; lecture
    SET/CLR/TOGGLE renvoie `pk_pin` ; commentaire boutons Pokitto obsolète ;
    PendSV absent.
19. deepeel : `m0plus_isa.c` `m0_length` toujours 2 (incohérent avec les
    instructions 32 bits), `cond_flag` toujours 0, désassembleur `.hword`
    seulement, UDF/hints non marqués illégaux ; `m0_frame` fixe 800000 cycles.
20. deepeel : MPIN lecture, ports 2, SET/CLR/TOGGLE lecture 0, RTC/USART/ADC/SCT
    stockage seul, pas de modèle écran/audio Pokitto ; `profiles/m0plus.c:265`
    annonce SERCOM4 au slot 12 au lieu de 13 (DS40001882L table 11-3) ;
    `profiles/m0plus.c` décale GCLK_STATUS/CLKCTRL/GENCTRL à 0x04/0x08/0x0C au
    lieu de 0x01/0x02/0x04 et nomme DPLLCTRLB l'adresse de DPLLCTRLA (0x44) ;
    `reg_known` marque GCLK writes r=0x04 (correct offset) mais periph_read
    GCLK absent (STATUS lu 0, acceptable car non occupé).

## 8. Ce qui n'a pas été couvert

- **Aucune exécution** de test, de firmware ni de jeu ; les statuts reposent sur
  la lecture du code et des documents, pas sur une mesure.
- **Documents non téléchargés** : fiche ST7735 (commandes 12/18 bits validées
  seulement par recoupement entre `meta_lcd_pack.h`, `gm0.c` et `samd21.c`),
  fiche ST7775 du Pokitto, manuel Cortex-M0+ Technical Reference Manual (DDI
  0484) pour les cycles exacts ; les timings d'exception (15/16 cycles, retour
  10 cycles) sont donc partiellement « d'après mes connaissances, non vérifié ».
- **SAMD21** : les blocs non utilisés par m0boy ne sont pas audités en détail
  (USB, SERCOM en UART/I2C, TCC, PM complet, NVMCTRL commandes, EIC, RTC, AC,
  PTC, I2S, WDT, MTB). La table 11-3 des lignes d'IRQ SAMD21 a été vérifiée
  pour DMAC/SERCOM4/TC4/TC5 (voir §5.6) ; les autres lignes n'ont pas été
  revues une à une.
- **LPC11U68** : USB, I2C, SCT, USART1–4, CT16B0/1, DMA, WDT, CRC/EEPROM ne
  sont pas audités ; les modes des SSP (SPI frames >16 bits, timeouts) et de
  l'ADC (séquences, seuils) ne le sont pas.
- **Pilotes et frontends** : `meta_usb.c`, `meta_usb_msc.c`, `meta_fat.c`,
  `m0_fat.c`, `m0_sd.c`, `m0_state.cpp`, `m0_menu.cpp`, les couches vidéo
  Vulkan/SDL, la conversion audio et les hôtes `m0_pc.c`/`m0_native_host.c`
  (sauf leurs liens avec le cœur) n'ont pas été audités ligne à ligne.
- **Recompilateur / couche `--meta-thumb` / `test_register_ir`** : hors périmètre
  demandé (`targets/`, runtime, périphériques) ; seul le cœur d'exécution a été
  relu.
- **gm0** : les parties ZIP/FAT, SD card complète, ESPBoy/AKA, audio HLE,
  filtres vidéo, sauvegardes wasm et l'interface SDL n'ont pas été auditées ;
  le détail des chemins DMA/SPI a été relu partiellement.
- **Couverture deepeel** : le noyau d'exploration (`src/explore/core.c`),
  `desync`, le format de couverture et `src/platform/*` hors `profiles/m0plus.c`
  n'ont pas été audités ; je n'ai pas vérifié si `m0_render` est utilisé par
  l'exploration ou seulement par une capture.
- **Chiffres de performance/cycles** : non mesurés ; aucun chiffre de rapport
  interne (12,11 instructions/…, etc.) n'est repris comme mesure.

## Annexe A — Couverture des registres déclarés dans les profils deepeel

Le profil META (`memscan/src/profiles/m0plus.c`) déclare 97 entrées ; le profil
Pokitto en déclare 133 (7 IRQ). Les tableaux ci-dessous reprennent chaque bloc
déclaré et son état réel dans `m0plus_machine.c` + `samd21.c`/`m0_machine.c` ;
un registre non cité dans la colonne « implémentation » est stocké ou renvoyé 0
sans effet de bord.

### A.1 META (`profiles/m0plus.c:27-110`)

| Bloc (entrées) | Registres déclarés | Implémentation réelle | Statut |
|---|---|---|---|
| SYSCTRL (5) | INTENCLR, INTFLAG, DPLLCTRLB, DPLLRATIO, DPLLSTATUS | le profil nomme 0x44 « DPLLCTRLB » ; DS40001882L §17.8 donne DPLLCTRLA=0x44, DPLLRATIO=0x48, DPLLCTRLB=0x4C, DPLLSTATUS=0x50 (le runtime `samd21.c` traite bien 0x44 comme CTRLA/ENABLE) ; PCLKSR/DPLLSTATUS lus (`samd21.c:418-421`) ; DPLLCTRLA/RATIO écrits ; les autres stockés/0 ; **INTENCLR/INTFLAG ne gèrent pas les IRQ SYSCTRL** ; bits PCLKSR DPLL faux (§5.2) | partiel/divergent |
| GCLK (4) | CTRL, STATUS, CLKCTRL, GENCTRL | le profil place STATUS/CLKCTRL/GENCTRL à 0x04/0x08/0x0C alors que DS40001882L §15.8 donne CTRL=0x00 (8 bits), STATUS=0x01 (8 bits), CLKCTRL=0x02 (16 bits), GENCTRL=0x04 (32 bits), GENDIV=0x08 ; côté exécution `samd21.c` traite bien 0x04 mais le décode mal (§5.2) ; STATUS lit 0 ; CTRL/CLKCTRL ignorés | divergent (GENCTRL + offsets du profil) |
| NVMCTRL (5) | CTRLB, PARAM, STATUS, ADDR, LOCK | PARAM=3«16 \| taille/64, STATUS=1 (READY) ; ADDR/LOCK/CTRLB non écrits, relus 0 | partiel |
| PORT A (14) + PORT B (14) | DIR/CLR/SET/TGL, OUT/CLR/SET/TGL, IN, CTRL, WRCONFIG, PMUX0/1, PINCFG0 | DIR/OUT/IN modélisés (`samd21.c:341-364`) ; CTRL/WRCONFIG/PMUX/PINCFG ignorés ; PMUX/PINCFG lus 0 | partiel |
| DMAC (12) | CTRL, CRCSTATUS, SWTRIGCTRL, INTPEND, BUSYCH, BASEADDR, WRBADDR, CHID, CHCTRLA, CHCTRLB, CHINTENSET, CHINTFLAG | canaux/descripteurs/INTSTATUS/INTPEND/CHID/BASE/WRB/CHINT modélisés (`samd21.c:124-236,370-413`) ; CTRL/CRCSTATUS/SWTRIGCTRL lus 0 et écrits ignorés ; BUSYCH dérivé de dma_on | partiel |
| SERCOM4 (6) | CTRLA, CTRLB, BAUD, INTFLAG, STATUS, DATA | SPI maître 8 bits mode 0, INTFLAG calculé, DATA/BAUD, DRE/TXC/RXC ; STATUS lit 0 ; pas de SD ; GCLK6 faux | partiel/divergent |
| SERCOM5 (5) | CTRLA, CTRLB, INTFLAG, DATA | stubs (INTFLAG=7, DATA=0x80) | absent |
| TC4/TC5 (12) | CTRLA, CTRLBCLR, INTEN, INTFLAG, STATUS, COUNT | seul comptage MFRQ avec CC0 (`samd21.c:246-258,484-511`) ; STATUS/COUNT lus 0 ; CTRLBCLR ignoré | partiel |
| ADC (2) | CTRLA, RESULT | RESULT=1 \| PRNG«16 | partiel |
| DAC (4) | CTRLA, STATUS, DATA, DATABUF | DATA journalisé, STATUS lit 0 | partiel |
| SysTick (4) | CSR, RVR, CVR, CALIB | `m0_machine.c` : CSR/RVR/CVR modélisés, CALIB lit 0 | conforme/partiel |
| NVIC/SCB (10) | ISER, ICER, ISPR, ICPR, IPR0, CPUID, ICSR, VTOR, AIRCR, SHPR3 | ISER/ICER/ISPR/ICPR/IPR/SHPR3/VTOR/ICSR partiels (`m0_machine.c`) ; CPUID lit 0 ; AIRCR constant ; SHPR2 absent | partiel |
| IOBUS_PORT (1) | PORT alias 0x60000000 | `samd21.c:644-650` vers `port_read` | conforme |

### A.2 Pokitto (`profiles/m0plus.c:119-245`)

| Bloc (entrées) | Registres déclarés | Implémentation réelle | Statut |
|---|---|---|---|
| USART0 (11) | RBR/THR/DLL, IER/DLM, IIR/FCR, LCR, MCR, LSR, MSR, SCR, ACR, ICR, FDR | stockage 19 mots, aucune FIFO/statut/IRQ | absent |
| CT32B0/1 (20) | IR, TCR, TC, PR, PC, MCR, MR0–3 | `pk_tick` : compteur TC sans PR, MR0 seul, MCR bit0 seul, reset forcé, IRQ bit 16/17 au lieu de 18/19 | divergent |
| ADC (14) | CR, CR1, DR0–7, STAT, INTEN, DAT8, DAT9 | stockage ; DAT8/9=0x800 ; pas de conversion | partiel |
| RTC (4) | CTRL, MATCH, COUNT, WAKE | stockage ; COUNT figé | absent |
| SSP0/1 (20) | CR0, CR1, DR, SR, CPSR, IMSC, RIS, MIS, ICR, DMACR | stockage seul, SR=0, DR sans transfert | divergent |
| IOCON (21) | PIO0_0..0_9, PIO1_0..1_10 (21 déclarés) | stockage brut ; modes/pull non appliqués | partiel |
| SYSCON (12) | SYSMEMREMAP, PRESETCTRL, SYSPLLCTRL, SYSPLLSTAT, SYSPLLCLKSEL/UEN, MAINCLKSEL/UEN, SYSAHBCLKDIV, SYSAHBCLKCTRL, PINTSEL0_3 | stockage ; **pas de SYSPLLSTAT** ni de fréquence ; PINTSEL non utilisé pour GPIO IRQ | divergent (PLL) |
| SCT0/1 (2 bases) | CONFIG, CTRL (base 0x5000C000/E000) | stockage 2×64 mots | stockage seul |
| GPIO (18) | PIN_BYTE0, PIN_WORD0, DIR0–2, MASK0–2, PIN0–2, SET0, CLR0, TOGGLE0, ISEL, IENR, IENF, IST | banque principale OK (sauf lecture SET/CLR/TOGGLE=0) ; byte/word limités au port 0/1 (alias port2) ; MPIN lecture inversée ; boutons inversés | divergent/partiel |
| SysTick/NVIC (12) | SYST_CSR/RVR/CVR, ISER/ICER/ISPR/ICPR, CPUID, ICSR, VTOR, AIRCR, SHPR3 | via `m0_machine.c` | partiel |


