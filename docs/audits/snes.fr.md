> Audit par DeepSeek (27/12/2026), **pas encore contre-vérifié** : revérifier avant de corriger.

# Audit de fidélité — Super Nintendo (5A22, PPU1/PPU2, APU, cartouches)

Audit statique du cœur SNES de `./m0boy` (`targets/snes/runtime`, `targets/snes/video`,
`targets/snes/host`, `targets/snes/platform`, `recompiler/src/system/snes`,
`player/machines/snes.c`) et de `./memscan` (`src/mach/snes_machine.c`,
`src/platform/snes`, `src/profiles/snes.c`). Aucun code n'a été modifié, aucun jeu ni BIOS
n'a été exécuté, aucune fenêtre n'a été ouverte, aucun code d'émulateur tiers n'a été copié.
Le rapport a été rédigé au fur et à mesure dans `./rapports/snes.md`.

Date de l'audit : 27/12/2026.

## 1. Périmètre, méthode et références

### 1.1 Documents de référence utilisés

Les notes internes (`m0boy/docs/SNES.fr.md`, `m0boy/docs/SNES_STATUS_2026-10-31.md`,
`m0boy/docs/platform/snes/*.md`, `memscan/docs/platform/snes/*.md`) décrivent le cœur et ses
mesures ; elles ne sont **pas** une référence matérielle et sont citées comme notes de projet.

Les documents techniques publics téléchargés dans `./refs/snes/` (User-Agent générique
`Mozilla/5.0 (X11; Linux x86_64) audit-doc-fetch/1.0`) sont :

| Fichier `refs/snes/` | Sujets utilisés |
|---|---|
| `fullsnes.htm` / `fullsnes.txt` | Nocash « Fullsnes » : carte mémoire, 65C816 (registres, drapeaux, modes d'adressage, cycles), PPU (INIDISP, BGMODE, scroll, OAM/OBJ, CGRAM, math couleur, fenêtres, timers/STAT77/STAT78, mode 7), DMA/HDMA (patterns, table repeat/indirect, timings), APU (carte SPC700, opcodes, timers, DSP BRR/pitch/enveloppe/écho/bruit/PMON/gaussien), cartouches (LoROM/HiROM/ExHiROM, SRAM, en-têtes), coprocesseurs (DSP-1/2/3/4, GSU/SuperFX, SA-1, S-DD1, SPC7110+RTC-4513, OBC1, Cx4, ST010/ST011) |
| `w65c816.pdf` / `w65c816.txt` | WDC W65C816S Datasheet, 13 mars 2024 : §2.8–2.24 (E, IRQ/NMI, vecteurs), §3.5 (adressage), Tableaux 5-7 (cycles et notes 1–17), §7.9 (sauts indirects), §7.10–7.11 (modes, interruptions), §7.22 (BRK), notes de bas de page (BRK bit 4, RMW +2/+3) |
| `w_PPU_registers.txt`, `w_Backgrounds.txt`, `w_Priority.txt`, `w_Color_math.txt`, `w_Windows.txt`, `w_Mode_7.txt`, `w_Direct_color.txt`, `w_Offset-per-tile.txt`, `w_Sprites.txt`, `w_OAM_layout.txt`, `w_Palettes.txt`, `w_Reading_and_writing_PPU_memory.txt` | Wiki SNESdev : registres PPU, modes 0–7, priorités, math couleur, fenêtres, mode 7/EXTBG, direct color, offset-per-tile, OBJ/OAM, accès VRAM/CGRAM/OAM |
| `w_DMA_registers.txt`, `w_HDMA.txt`, `w_HDMA_examples.txt` | Wiki SNESdev : MDMAEN/HDMAEN, DMAP/BBAD/A1T/DAS/A2A/NLTR, patterns 0–7, table HDMA direct/indirect/répétition, timings |
| `w_Controller_reading.txt`, `w_Gamepad.txt`, `w_Standard_controller.txt` | Wiki SNESdev : lecture série $4016/$4017, auto-joypad, signature 0000 et 1s au-delà de 16 bits |
| `w_SPC-700_instruction_set.txt`, `w_SPC700.txt`, `w_S-DSP.txt`, `w_S-DSP_registers.txt`, `w_BRR_samples.txt`, `w_DSP_envelopes.txt`, `w_Booting_the_SPC700.txt` | Wiki SNESdev : SPC700 (opcodes, cycles, TSET1/TCLR1, ports), S-DSP (BRR, enveloppes, PMON, écho, bruit, gaussien), amorçage IPL |
| `w_LoROM.txt`, `w_HiROM.txt`, `w_ExHiROM.txt`, `w_ROM_header.txt`, `w_Memory_map.txt`, `w_Save_file_formats.txt` | Wiki SNESdev : cartographie LoROM/HiROM/ExHiROM, en-tête, format `.srm` |

Quand un point n'est couvert par aucun document consulté, la mention
« **non vérifié** » ou « d'après mes connaissances, non vérifié » est utilisée.

### 1.2 Avertissement de méthode

Chaque numéro de bit et chaque largeur ont été recalculés à partir des macros et des
masques, pas seulement des commentaires. Trois vérifications faites en cours d'audit ont
écarté des faux positifs initiaux :

- le **signe des positions X des sprites** : le bit haut de OAM est bien un **−256**
  (`w_Sprites.txt` : « The high bit acts as a -256 »), et le code fait `o[0] - 256`
  (`snes_ppu.c:664`) ; l'erreur candidate « +256 » a été écartée ;
- le **format du direct color** : `w_Direct_color.txt` donne `RRRr0 GGGg0 BBb00` avec la
  palette `bgr` ; `snes_ppu.c:755-760` applique exactement `(index & 7) << 2 | (palette & 1) << 1`,
  etc. ; conforme ;
- le **contrôleur standard** : `w_Gamepad.txt` indique une signature **0000** dans $4218/$4219
  et des **1** au-delà de 16 lectures série ; le code produit bien 0000 dans le rapport et 1
  après 16 bits (`snes.c:337-359`) ; conforme.

En revanche, plusieurs écarts ont été confirmés par recalcul des bits/masques et par le code
appelant : largeur LoROM sur 7 bits au lieu de 6, fenêtre du DSP-1 en HiROM, valeur de reset
de WRIO, formule de luminosité, demi-teinte sur backdrop en mode couleur fixe, drapeau V du
SBC décimal 8 bits, etc. (détail ci-dessous).

### 1.3 Synthèse

Le cœur est un **interpréteur 65C816 + recompilateur C**, un **PPU rendu ligne par ligne**
(avec un shader Vulkan pixel-équivalent au rendu logiciel), un **SPC700 interprété + S-DSP
cycle par cycle sur 32 horloges**, et un ensemble étendu de coprocesseurs (DSP-1/2/3/4,
SuperFX, SA-1, S-DD1, SPC7110/RTC, OBC1, Cx4, ST010/ST011). Les tests unitaires et
d'intégration sont nombreux et de bonne facture (recompilation des 256 opcodes sous 8
contextes, comparaison natif/interprétrice, tests synthétiques PPU/DMA/APU/coprocesseurs).

| Poste | État général |
|---|---|
| 65C816 modes/drapeaux | globalement conforme (émulation/natif, M/X/E, pile, largeurs) |
| 65C816 instructions | conforme pour l'essentiel ; écarts ciblés : V du SBC décimal 8 bits, repli de page de `JML [abs]` non modélisé, overflow 24 bits de `long,X` 8 bits |
| Temps mémoire 6/8/12 | conforme sur les grandes classes (WRAM/ROM lent 8, I/O 6, $4000-$41FF 12, FastROM 6 si MEMSEL) ; refresh DRAM 40 clocks/utile ; plages d'approximation DMA/HDMA et IRQ H documentées |
| Interruptions | vecteurs et trames de pile conformes (émulation/natif, BRK/COP/NMI/IRQ) ; IRQ niveau, TIMEUP effacé à la lecture ; quelques approximations de frontière (GSU/SA-1, H/V) |
| PPU registres | large couverture ; écarts : WRIO non initialisé à $FF (donc $2137/$213F), luminosité N/15 au lieu de (N+1)/16, demi-teinte refusée sur backdrop en couleur fixe, reset incomplet, OAMADD non rechargé en sortie de forced blank ligne 225 |
| PPU modes 0–7 | conformes sur le rendu ligne : priorités, direct color, option par tuile, mode 7/EXTBG, EXTBG, hi-res 5/6 ; limites assumées : sortie 256 (paire hi-res moyennée), une seule trame d'entrelacement, pas de changement de registre en cours de ligne, MPY figé en mode 7 |
| Fenêtres, mosaïque, math couleur | fenêtres/logique conformes ; mosaïque ligne conforme (ancrage vertical à vérifier) ; math couleur juste au bit près sauf règle demi-teinte/backdrop héritée de Snes9x |
| DMA / HDMA | patterns et registres conformes ; timing global exact par trame mais report/alignement approximatif ; source DMA peut lire la MMIO (non filtré) ; 43xC-E/F non conformes |
| Registres CPU (mult/div, IRQ H/V, auto-joypad) | multiplication/division valeurs conformes, délai de calcul absent ; timers H/V conformes aux tests, frontières approximatives ; auto-joypad disponible ~3 lignes trop tôt et valeurs lues pendant le busy non corrompues |
| SPC700 | 256 opcodes, cycles, drapeaux, DIV dépassement, timers, ports et IPL conformes ; écart d'hôte : écritures SPC $F4-$F7 non répercutées en A-RAM dans le harnais (contrairement à fullsnes et au chemin matériel de deepeel) |
| S-DSP | très bon suivi du graphe 32 clocks (BRR, filtres, gaussien, ADSR/GAIN, écho/FIR/EDL, bruit, PMON) ; tests synthétiques seulement ; DELai KON modélisé ; ENDX reset incertain |
| Mappers | **écart majeur LoROM >2 Mio** (masque `& 0x3F` au lieu de `& 0x7F`), ExHiROM banques $80-$BF mal orientées, SRAM LoROM fantôme en $00-$3F:$6000-$7FFF, tailles 64/128 Kio absentes ; FastROM OK |
| Coprocesseurs | tous « présents » avec de vrais interpréteurs ; limites : DSP-1 fenêtre HiROM incomplète, GSU (VCR, miroir $3300, latch), SA-1 (timers H/V et contention DMA absents), SPC7110 ($50 séquentiel au lieu d'adressable, statut), tests synthétiques sans ROM réelle |
| Sauvegardes | états de sauvegarde complets (`snes_state_io`, deepeel) mais **aucune sauvegarde batterie .srm sur disque**, ni pour le harnais, ni pour la fenêtre PC, ni pour le player ; horloges RTC à date fixe sans horloge murale |

---

## 2. 65C816 (5A22)

Références : `w65c816.txt` §2–3, Tableaux 5-7 (p. 35–43), §7.9–7.22 ; `fullsnes.txt`
« CPU 65C816 » et « SNES CPU I/O Map ». Code : `m0boy/targets/snes/runtime/snes_cpu.c`,
`m0boy/targets/snes/runtime/snes_gen.h`, `m0boy/recompiler/src/system/snes/emitter.cpp`.

### 2.1 Modes, registres, drapeaux

| Élément | Référence | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| Reset 65C816 (E=1, M=X=1, S=$01FF, D=0, PBR=DBR=0, vecteur $00FFFC) | `w65c816.txt` §7.10, vecteurs Table 5-1 ; `fullsnes.txt` lignes 7400–7425 | `snes.c:1072-1150` | conforme | `frame_step_test`, `warm_reset_test` | nul | — |
| Émulation vs natif : M/X forcés à 1 en émulation (REP/SEP/PLP/RTI), XCE fixe M/X/S/X/Y | `w65c816.txt` §7.8.3, §7.10 | `snes_cpu.c:1327-1337`, `1353-1354`, `1402-1404` | conforme | `interrupt_test` (deux modes), `cpu_index_test` | nul | — |
| Pile page $01 en émulation, 16 bits en natif, S non bancable | `w65c816.txt` §3.2 | `snes_cpu.c:535-540` | conforme | `interrupt_test` | nul | — |
| X/Y hauts mis à zéro quand X=1 (TAX/TAY, PLP, RTI, SEP, XCE) | `w65c816.txt` §7.10, table p. 24 | `snes_cpu.c:546-549`, `1331`, `1354` | conforme | `cpu_index_test` | nul | — |
| Zéro-page indexée : repli dans la page quand E=1 et DL=0 | `w65c816.txt` table p. 24 (« Indexed page zero always page 0 (E=1) ») ; `fullsnes.txt` 30119–30123 | `snes_cpu.c:497-498` | conforme | `cpu_index_test`, `cpu_flow_test` | nul | — |
| `JMP (abs)` pointeur banc 0 + repli de page $xxFF ; `JMP [abs]` banc 0 ; `JMP (abs,X)` banc programme | `w65c816.txt` §7.9, §3.5.5 ; `fullsnes.txt` 30523–30528 | `snes_cpu.c:1361-1376` ; `emitter.cpp:1163-1179` | partiel (voir 2.3 pour le repli de `JMP [abs]`) | `cpu_indirect_bank_test` | faible | voir 2.3 |
| `WAI` / `STP` | `w65c816.txt` §7.6, table opcodes ; `fullsnes.txt` 30302 | `snes_cpu.c:1458-1465`, `761-792` | conforme (STP ne se réveille qu'au reset ; WAI reprend après la pile d'interruption) | `cpu_flow_test` | faible | — |

### 2.2 Instructions par famille

Toutes les 256 valeurs sont décodées (aucun opcode non documenté sur 65C816 ; WDM `$42`
est un NOP de 2 octets).

| Famille | Référence | Code | Statut | Test existant | Impact | Correction / test à écrire |
|---|---|---|---|---|---|---|
| Chargements/stockages A/X/Y (8/16 bits, immédiat, DP, abs, long, indexés, indirects) | `w65c816.txt` Tableaux 5-7 ; `fullsnes.txt` 30335–30520 | `snes_cpu.c:940-1186` ; `snes_gen.h` | conforme | `snes_recompilation_total` (256 opcodes × 8 contextes) | nul | — |
| Transferts TAX/TAY/TXA/TYA/TSX/TXS/TCD/TDC/TCS/TSC/TXY/TYX/XBA | idem | `snes_cpu.c:1303-1318` | conforme (largeur A pour TAX/TAY, largeur X/Y pour TXA/TYA, S non affecté par X en émulation) | `cpu_index_test` | nul | — |
| ALU binaire ADC/AND/CMP/EOR/ORA/SBC, 8/16 bits, tous modes | idem | `snes_cpu.c:941-1103` | conforme (C/V/N/Z, retenues par largeur) | `snes_recompilation_total`, diagnostics CPUADC/CPUMOV/CPUMSC (hors dépôt) | nul | — |
| Décimal ADC 8/16 bits | `w65c816.txt` note 5 + table p. 24 (« N,V,Z valides en décimal ») ; `w65c816.txt` p. 51 | `snes_cpu.c:551-604` | conforme (V = overflow binaire, N/Z du résultat BCD, C chaînée) | aucun test dédié | faible | ajouter un test BCD 8/16 (ADC) |
| **Décimal SBC 8 bits : drapeau V** | `w65c816.txt` table p. 24 : V valide en décimal ; `w65c816.txt` §7.12/§7.22 | `snes_cpu.c:568-577` (`p_ &= ~(Z|N|C)` sans toucher V) ; macro identique `snes_gen.h:214-228` | **divergent** : V n'est ni calculé ni effacé pour SBC 8 bits en décimal ; SBC16 le calcule (`snes_cpu.c:623-625`) | aucun | faible à moyen (code BCD 8 bits, jeux de gestion/RPG ; V rarement testé mais incohérent entre 8 et 16 bits) | corriger `SBC8` et `SNES_SBC8` : calculer V depuis la différence binaire `a - m - !C` comme SBC16/ADC8 ; tester SBC BCD `M=1,D=1` (ex. $00-$01, $80-$01, $99-$99) en interpréteur et natif ; ajouter au générateur de test recomp |
| Comparaisons CMP/CPX/CPY | idem | `snes_cpu.c:627-630`, `1081-1103`, `1168-1173` | conforme | `snes_recompilation_total` | nul | — |
| INC/DEC A/X/Y/mémoire, ASL/LSR/ROL/ROR mémoire et A | idem | `snes_cpu.c:1187-1302` | conforme (RMW 16 bits +2 cycles, ordre d'écriture octet haut puis bas en natif) | `direct_page_cycles_test`, `snes_recompilation_total` | nul | — |
| BIT (immédiat : N/V inchangés ; mémoire : N/V des bits 15/14 ou 7/6) | `w65c816.txt` note 2 | `snes_cpu.c:632-637`, `1179-1186` | conforme | `snes_recompilation_total` | nul | — |
| TSB/TRB | `w65c816.txt` tableaux 5-7 | `snes_cpu.c:1262-1282` | conforme | `snes_recompilation_total` | nul | — |
| Branches conditionnelles + BRL | `w65c816.txt` Tableaux 5-7 notes 5–6 | `snes_cpu.c:1412-1443` | conforme (+1 pris, +1 en émulation si changement de page) | `snes_recompilation_total` | nul | — |
| JSR/JSL/RTS/RTL/RTI/BRK/COP | `w65c816.txt` §7.11, §7.22, tableaux 5-7 | `snes_cpu.c:659-680`, `1379-1411` | conforme (ordre des accès, PBR poussé en natif, B=1 pour BRK/COP/PHP en émulation, B=0 pour IRQ/NMI, D effacé, I mis) | `interrupt_test`, `cpu_flow_test` | nul | — |
| PEA/PEI/PER, PHx/PLx, PHP/PLP | idem | `snes_cpu.c:1340-1359` | conforme (PEI +1 si DL≠0, PER relatif à PC+3) | `snes_recompilation_total` | nul | — |
| MVN/MVP (blocs, reprise par interruption) | `w65c816.txt` §3.5.9, `fullsnes.txt` 30547 | `snes_cpu.c:1444-1456` | conforme sur la sémantique ; DBR = banque destination, X/Y incrémentés selon X flag, PC reste sur l'opcode jusqu'à C=-1, 7 cycles/octet | `snes_recompilation_total` (reprise testée) | faible | vérifier le coût des octets de fetch en ROM lente avec un test de cycles par bloc |
| NOP/WDM/REP/SEP/CLC/SEC/CLI/SEI/CLV/CLD/SED/XCE | `w65c816.txt` | `snes_cpu.c:1319-1339` | conforme | `snes_recompilation_total` | nul | — |

### 2.3 Cas limites d'adressage et de mode

| Point | Référence | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| **`long,X` / `long,Y` : enroulement 24 bits** | `w65c816.txt` §3.5 : l'espace de données est continu sur 16 Mio ; une adresse effective de 24 bits s'enroule modulo 16 Mio | `snes_cpu.c:519-520` : `A_LONGX(i) = OP24(i) + index` **sans `& 0xFFFFFF`** ; utilisé par les formes 8 bits `rd/wr` (`967-988`, `1085-1090`), alors que `RD24/WR24` masquent bien | **divergent** (cas $FF:FFFF + X ≥ 1 : l'adresse dépasse $FFFFFF et le bus voit une banque $100 ou plus → open bus) ; l'émetteur calcule `ea()` de la même famille | aucun (non testé) | faible (bord de ROM de 16 Mio uniquement ; les ROMs SNES ≤ 8 Mio n'atteignent pas $FFFFFF sauf banques miroirs $FF) | masquer `A_LONGX`/`A_LONGY` à 24 bits (`& 0xFFFFFFu`) et aligner l'émetteur ; test unitaire `LDA $FFFFFF,X` avec X=1 et banque 0 écrit |
| **`JML [abs]` ($DC) : pointeur à cheval sur une page** | `fullsnes.txt` 30535–30537 : « For JMP [nnnn] the operand word cannot cross page boundarie […]» | `snes_cpu.c:1371-1376` lit `ptr_`, `ptr_+1`, `ptr_+2` sans repli de page ; `emitter.cpp:1180-1185` idem | **partiel / divergent** selon fullsnes (le repli de page n'est implémenté que pour `JMP (abs)` $6C) | `cpu_indirect_bank_test` ne teste que des pointeurs alignés | faible (pointeur en fin de page rare ; mais référence explicite) | implémenter le repli de page du mot pointé (à confirmer sur WDC/bsnes pour les 3 octets) ; test `JML [$03FF]` avec octets $03FF/$0300/$0301 positionnés différemment |
| Accès mot 16 bits à cheval sur une banque | `w65c816.txt` §3.5 : accès 16 bits d'adresses absolues/longues continus ; `snes_cpu.c` distingue `WRAP16` (DP, pile, pointeurs DP) et `RD24/WR24` (absolu, long, indexé) | `snes_cpu.c:466-477` | conforme (repli 16 bits pour DP/pile/pointeurs, continuité de banque pour absolu/long) | `snes_recompilation_total`, `cpu_flow_test` | nul | — |
| Direct page indexé en émulation DL=0 | voir 2.1 | `snes_cpu.c:497-498` | conforme | `cpu_index_test` | nul | — |
| `(dp,X)`, `(dp),Y`, `[dp]`, `[dp],Y`, `(d,s),Y` : pointeur toujours en banque 0, cible via DBR (ou 24 bits) | `w65c816.txt` §3.5.10–3.5.16, §3.5.24 | `snes_cpu.c:503-524` | conforme | `snes_recompilation_total` | nul | — |
| Modes d'adressage illégaux / sauts hors banque | WDC §3.4 : PC ne change jamais de banque sauf RTI/RTL/JML/JSL/JMP long, wrap de PC à $FFFF dans la banque | `snes_cpu.c:468`, `1377-1407` | conforme | `cpu_flow_test` | nul | — |

### 2.4 Temps mémoire 6/8/12 et rafraîchissement

| Élément | Référence | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| Vitesse des accès : 6 clocks maîtres (3,58 MHz) pour I/O et WS2 FastROM quand MEMSEL ($420D bit0) ; 8 clocks (2,68 MHz) pour WRAM, miroirs, ROM lente/basse, $6000-$7FFF ; 12 clocks (1,78 MHz) pour $4000-$41FF | `fullsnes.txt` 30161–30174 et 27552–27567 | `snes.h:493-513` (`snes_speed_extra`), `snes.c:476` (MEMSEL) | conforme sur les plages ; `$C0-$FF` traité comme FastROM conditionné à MEMSEL, `$80-$BF:$8000+` idem | `speed_test`, `direct_page_cycles_test`, `dma_frame_carry_test` | nul | — |
| Pénalités de cycle par instruction (largeur 16 bits, DL≠0, franchissement de page, index 16 bits toujours +1 en lecture, RMW 16 bits +2, branches +1 + page en émulation) | `w65c816.txt` Tableaux 5-7 notes 1–6 ; `fullsnes.txt` 30176–30230 | `snes_cpu.c:495-527`, `881-905`, `692-703` | conforme ; vérifié sur exemples (LDA abs 4/5, LDA dp,X 4/5/6, ASL abs 6/8, branches, JSR 6, JSL 8, RTL 6, RTI 6/7, BRK 7/8) | `snes_recompilation_total`, `direct_page_cycles_test`, `speed_test` | nul | — |
| Budget de cycles par trame : 59 562 cycles NTSC (262 × 1364/6), 70 928 PAL (312 × 1364/6) | `fullsnes.txt` 27674+, calcul maître 21,477272 MHz / 6 | `snes.h:39-40`, `snes.c:128-199`, `run_frame` | conforme à l'arrondi près (`snes_line_master` utilise 1364 ÷ 6, la ligne 240 courte vaut 1360 en trame impaire) | `timing_test`, `frame_step_test`, `speed_test` | faible | — |
| Rafraîchissement WRAM : 40 clocks maîtres par ligne (~H=538), non interrompu | `fullsnes.txt` 27559–27561, 27695 | `snes.h:501-513`, `snes.c:190-200`, `1254-1259`, `1563-1582` | conforme en position/coût (modèle bsnes, géré en fin d'instruction ou au chunk de bus virtuel) | `timing_test`, `speed_test` | faible | — |
| DMA/HDMA volent leur temps de bus au CPU | `fullsnes.txt` 27559–27561 ; voir §4 | `snes.h:492-497`, `snes_ppu.c:264-339`, `351-359`, `571-621` | partiel (voir §4) | `timing_test`, `dma_frame_carry_test`, `dma_audio_clock_test` | moyen | voir §4 |

### 2.5 Interruptions

| Élément | Référence | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| Vecteurs natifs $FFE4/6/E/A/EE et émulation $FFF4/8/FA/FE/$FFFC | `w65c816.txt` Table 5-1 ; `w_CPU_vectors.txt` | `snes_cpu.c:831`, `866`, `1408-1411` ; `snes.c:1149` | conforme | `interrupt_test` (deux modes), `frame_step_test` | nul | — |
| Séquence IRQ/NMI : PBR (natif), PCH, PCL, P ; B=0 (émulation P bit5=1 bit4=0), I←1, D←0, K=0 | `w65c816.txt` §2.18–2.19, §7.11 | `snes_cpu.c:659-669` ; `snes.c:1155-1183` | conforme | `interrupt_test` | nul | — |
| BRK/COP : PC+2 poussé, B=1 en émulation, vecteurs dédiés | `w65c816.txt` §7.22, Table 5-1 | `snes_cpu.c:672-680`, `1408-1411` | conforme | `interrupt_test` | nul | — |
| NMI : front/verrou, enable $4200 bit7, lecture $4210 acquitte le drapeau VBlank sans consommer le NMI en attente | `fullsnes.txt` 1860–1895, 3670–3690 ; `w65c816.txt` §2.21 | `snes.c:362-368`, `481-510`, `1387-1418`, `1530-1547` ; `snes_cpu.c:809-841` | conforme sur le principe ; NMI armé à la ligne VBlank (225/240) avec un léger décalage ; `nmi_write_delay`/`nmi_arm_master` modélisent l'échantillonnage bsnes | `frame_step_test`, `rdnmi_crossing_test`, `s9x_interrupt_dispatch_test` | faible | — |
| IRQ niveau H/V : ligne maintenue tant que TIMEUP non lu ou timers actifs ; D retrouvé après RTI | `fullsnes.txt` 1725–1795, 27585–27720 | `snes.c:369-381`, `477-510`, `1187-1216`, `1424-1425`, `1550-1594` ; `snes_cpu.c:843-872` | conforme au niveau ; H-IRQ sous dot 256 coupe la partie visible, au-delà frontière après HDMA (approximation documentée) ; V-IRQ déclenchée au début de ligne (H≈0 au lieu de H=2,5 environ) | `irq_test`, `timing_test` | faible à moyen | tester les coordonnées exactes de l'IRQ V et H autour de HTIME=339 et du dot 256 |
| Réveil WAI par IRQ/NMI et prise de l'interruption | `w65c816.txt` §2.24 | `snes_cpu.c:761-792`, `809-871` | conforme | `cpu_flow_test` | faible | — |
| Lignes IRQ externes GSU (STOP) et SA-1 | `fullsnes.txt` 8980–9060 (SA-1), 9978 (STOP IRQ) | `snes_fx.c:279-287`, `snes_sa1.c:205-215`, `snes.c:379`, `508`, `1424` | partiel : le GSU pose `fx_irq` sans mettre à jour `cpu.irq_line` immédiatement (prise à la frontière de ligne suivante au plus tard) ; SA-1 met la ligne à jour via `sa1_message_to_cpu` | `fx_test`, `sa1_test` | faible | mettre `machine.cpu.irq_line = machine.timeup || machine.fx_irq || machine.sa1_cpu_irq ;` dans `fx_ins_stop` ; test d'IRQ GSU en cours de ligne |
| Interruption pendant MVN/MVP | `w65c816.txt` §3.5.9 ; `fullsnes.txt` 30547 | `snes_cpu.c:1444-1456` | conforme (reprise sur l'opcode, compteur et index conservés, DBR = banque destination) | `snes_recompilation_total` (reprise) | faible | — |

### 2.6 Recompilateur 65C816

Références : `m0boy/docs/platform/snes/RECOMPILATION.fr.md` (contrat), `snes_gen.h`,
`emitter.cpp`. Le recompilateur pose le contexte `(K, DBR, D, M/X/E)` et partage les
mêmes macros d'arithmétique que l'interpréteur (`snes_gen.h:199-252`).

| Élément | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|
| 256 opcodes × 8 contextes, état/drapeaux/cycles/MDR identiques interpréteur | `emitter.cpp`, `snes_gen.h`, `snes_cpu.c:1542-1705` | conforme au contrat interne | `tests/test_snes_recomp.py` (`snes_recompilation_total`) | nul | les divergences de sémantique 65C816 ci-dessus (SBC8 BCD, long,X, JML [abs]) sont héritées par l'émetteur via les mêmes macros/générateurs |
| Régions sorties aux frontières d'évènements (refresh DRAM, HDMA, fin de trame, I/O) | `snes_cpu.c:1610-1631` | conforme | `snes_native_end_to_end`, boucle HDMA | faible | — |
| Mode portage (`--snes-port`), appels directs, attentes | `docs/platform/snes/RECOMPILATION.fr.md`, `test_snes_port.py` | conforme sur fixture | `snes_port_end_to_end` | faible | — |
| Contexte et couverture : contexte relu à chaque instruction, clé 35–58 bits | `emitter.cpp`, `memscan/src/mach/snes_machine.c:863` | conforme | `snes_recompilation_total`, `snes_machine_dsy4` | nul | — |

---

## 3. PPU1 / PPU2

Références : `fullsnes.txt` chapitres « SNES PPU Control », « BG », « OAM », « CGRAM »,
« Color Math », « Window », « Timers and Status » ; pages SNESdev `w_PPU_registers.txt`,
`w_Backgrounds.txt`, `w_Priority.txt`, `w_Color_math.txt`, `w_Windows.txt`, `w_Mode_7.txt`,
`w_Direct_color.txt`, `w_Offset-per-tile.txt`, `w_Sprites.txt`,
`w_Reading_and_writing_PPU_memory.txt`. Code : `snes_ppu.c`, `snes.c` (frame loop,
compteurs, IRQ), `video/snes_ppu.comp` (shader), `video/snes_capture.c`.

Le PPU est rendu **ligne par ligne** : les registres sont échantillonnés au début de chaque
ligne (`snes_ppu.c:1-10`, `1126-1135`) ; une écriture en cours de ligne n'atteint que la
ligne suivante. C'est une limite structurelle explicite, qui n'est pas comptée comme écart
caché : elle est listée en impact moyen pour les effets raster qui ne passent pas par HDMA.

### 3.1 Registres PPU ($2100–$213F)

| Registre(s) | Référence | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| `$2100 INIDISP` : bit7 forced blank (écran noir), bits3-0 luminosité | `fullsnes.txt` 1041–1052 ; `w_PPU_registers.txt` §1.1 | `snes_ppu.c:1129-1133`, `1095-1123`, `1194-1199` | **partiel/divergent** : forced blank OK ; formule de luminosité `i*255*N/(31*15)` (≈ N/15) alors que la référence donne pour N=1..15 `(N+1)/16` (N=0 noir) ; le test `window_math_test` (lignes ~390) verrouille la formule N/15 | `window_math_test` (verrouille la mauvaise rampe) | faible à moyen (les fondus 15→0 sont décalés d'un cran, surtout N=1 : 6,7 % au lieu de 12,5 %) | remplacer la table par `N==0 ? 0 : (i*(N+1)+?)/16` (arrondi à définir sur la référence 5 bits → 8 bits) dans `intensity_table` et dans `snes_ppu.comp` (`argb`, lignes ~52 et ~380) ; test des 16 niveaux, étendre `snes_vulkan_test` |
| `$2101 OBSEL` tailles/tables OBJ, gap | `fullsnes.txt` 1338–1355 | `snes_ppu.c:651-652`, `681-682` | conforme (8 combinaisons de tailles, gap 4K/8K) | `object_test`, `object_limits_test` | nul | — |
| `$2102/$2103 OAMADD` adresse mot 9 bits + rotation de priorité | `fullsnes.txt` 533–545 | `snes_ppu.c:52-59`, `654` | conforme (N = bits 7-1 de $2102, adresse = reload×2, bit0 forcé à 0) | `object_test` | nul | — |
| `$2104 OAMDATA` écriture par mots (latch even/odd) et table haute | `fullsnes.txt` 552–566 ; `w_Reading_and_writing_PPU_memory.txt` | `snes_ppu.c:103-116` | conforme | `object_test` | nul | — |
| Rechargement OAMADD au VBlank si non forced blank ; aussi en quittant forced blank pendant la 1re ligne du VBlank | `fullsnes.txt` 541–545 ; `w_Reading_and_writing_PPU_memory.txt` 184–191 | `snes_ppu.c:61-63` ; pas de cas dans `$2100` (`97-168`) | **partiel** : rechargement au VBlank OK si non forced blank ; pas de rechargement quand on efface le forced blank sur la ligne 225/240 | aucun | faible | dans l'écriture de `$2100`, si forced blank passe de 1 à 0 et qu'on est sur la première ligne du VBlank, appeler `oam_reload()` ; test dédié |
| `$2105 BGMODE` modes 0–7, priorités, tailles 8/16 | `fullsnes.txt` 1094–1125 ; `w_Backgrounds.txt` | `snes_ppu.c:729-747`, `794`, `1139-1157` | conforme (tables de bpp et de priorités vérifiées contre `w_Priority.txt`) | `modes_test`, `window_math_test` | nul | — |
| `$2106 MOSAIC` taille 1–16, enables par couche | `fullsnes.txt` 1123–1137 | `snes_ppu.c:788`, `798-803`, `1150-1154` | conforme sur l'ancre gauche/haut de l'écran visible ; **non vérifié** : l'ancre verticale est calée sur la ligne écran `y` (PPU y+1) au lieu de la ligne 0 masquée ; micro-décalage possible d'une ligne selon la référence | `window_math_test` (mosaïque 16×16 horizontale) | faible | comparer à une référence sur la première ligne visible ; test mosaïque verticale avec scroll non nul |
| `$2107–$210A BGnSC` base map, miroirs H/V/4 écrans | `fullsnes.txt` 1139–1160 | `snes_ppu.c:764-771` | conforme | `modes_test`, `window_math_test` | nul | — |
| `$210B/$210C BG12NBA/BG34NBA` bases CHR (4K mots) | `fullsnes.txt` 1161–1172 | `snes_ppu.c:789` | conforme | `modes_test` | nul | — |
| `$210D–$2114 BGnHOFS/VOFS` (write-twice, latch partagé `BG_old`) + M7HOFS/VOFS | `fullsnes.txt` 1168–1196, 1290–1325 | `snes_ppu.c:117-131` | conforme pour les écritures consécutives normales (le cas entrelacé de deux registres avec latch partagé diffère du détail interne, impact faible) | `scroll_up` dans les tests | faible | test d'écritures entrelacées de deux registres de scroll |
| `$2115 VMAIN` incréments 1/32/128/128 et translations 8/9/10 bits | `fullsnes.txt` 573–611 | `snes_ppu.c:34-47` | conforme (formules recalculées : rotation des 8/9/10 bits inférieurs, incrément conditionné au bit7) | aucun test dédié au bit de translation | faible | ajouter test des 4 translations×4 pas |
| `$2116/$2117 VMADD` (mot, miroir bit15 non connecté), prefetch | `fullsnes.txt` 613–625 | `snes_ppu.c:48-50`, `138-139` | conforme | `video_test` (lecture VRAM) | nul | — |
| `$2118/$2119 VMDATA` écriture octet bas/haut, incrément selon bit7 | `fullsnes.txt` 627–637 | `snes_ppu.c:140-148` | conforme | `video_test` | nul | — |
| `$211A M7SEL` flip H/V, screen over 0–3 | `fullsnes.txt` 1198–1210 | `snes_ppu.c:893`, `902`, `914`, `919-926` | conforme (wrap / transparent / tuile 0) | `modes_test` | nul | — |
| `$211B–$2120 M7A–M7Y` write-twice partagé `M7_old`, M7X/Y 13 bits signés | `fullsnes.txt` 1218–1250, 1318–1326 | `snes_ppu.c:132-137`, `891-899` | conforme | `modes_test` | nul | — |
| `$2121 CGADD` (reset du flip-flop 1re/2e lecture) | `fullsnes.txt` 674–680 | `snes_ppu.c:149` (n'efface pas `counter_toggle`, qui est propre à OPHCT/OPVCT) | partiel : CGADD ne réinitialise pas l'alternance CGDATA/CGDATAREAD dans le code — mais le code utilise `cgaddr & 1` comme alternance, donc CGADD pair remet bien l'alternance à « low » ; **conforme** après vérification | `video_test` | nul | — |
| `$2122 CGDATA` write-twice, bit15 ignoré | `fullsnes.txt` 680–686 | `snes_ppu.c:155-166` | conforme | `window_math_test` | nul | — |
| `$2123–$212B` fenêtres W12SEL/W34SEL/WOBJSEL, WH0–WH3, WBGLOG/WOBJLOG | `fullsnes.txt` 1570–1608 ; `w_Windows.txt` | `snes_ppu.c:940-954` | conforme (bornes incluses, en1/en2/inversions, OR/AND/XOR/XNOR) | `window_math_test` | nul | — |
| `$212C/$212D TM/TS` enable principal/sous-écran | `fullsnes.txt` 1015–1075 | `snes_ppu.c:995`, `1003-1011` | conforme | `window_math_test`, `modes_test` | nul | — |
| `$212E/$212F TMW/TSW` masquage de couche dans la fenêtre | `fullsnes.txt` 1608–1622 | `snes_ppu.c:995`, `1005`, `1012` | conforme (masque uniquement si la couche est activée) | `window_math_test` | nul | — |
| `$2130 CGWSEL` clip noir (2 bits), prévention math (2 bits), addend sous-écran/fixe, direct color | `fullsnes.txt` 1640–1649 | `snes_ppu.c:792`, `1163-1166`, `1187-1192` | conforme pour clip/prévention/direct color ; le calcul de `m` clampe le canal à 0 avant l'opération (bon), la demi-teinte est refusée sur pixel clipé (voir `$2131`) | `window_math_test`, `modes_test` | faible | — |
| `$2131 CGADSUB` add/sub, half, enable par couche, OBJ palettes 4–7 seulement | `fullsnes.txt` 1651–1688 ; `w_Color_math.txt` | `snes_ppu.c:1037-1083`, `1086-1093`, `1050-1054` | **partiel/divergent** : la demi-teinte est refusée à la fois si `clipped` (conforme), si le sous-écran est backdrop (`from_sub` : conforme, « transparent subscreen pixels ») **et** si l'écran principal est backdrop en mode couleur fixe (`full_backdrop` inclut `~from_sub & layer==5`) — ce dernier cas vient d'un quirk Snes9x et contredit `fullsnes.txt` 1661–1664 (« 2130.1 uses the fixed color as non-transparent one, which allows division ») | `window_math_test` attend le comportement Snes9x (« backdrop + half still adds the full fixed color ») | moyen (fonds en couleur fixe + demi-teinte, utilisés pour assombrir/éclaircir l'écran) | séparer le comportement Snes9x (profil `s9x_idle_skip`) du cœur matériel : en mode matériel, autoriser la demi-teinte sur backdrop principal quand `from_sub=0` ; corriger aussi `snes_ppu.comp` ; modifier le test et ajouter un cas N=half avec CGWSEL=$00, CGADSUB=$60 |
| `$2132 COLDATA` couleur fixe BGR | `fullsnes.txt` 1673–1689 | `snes_ppu.c:150-154` | conforme | `window_math_test` | nul | — |
| `$2133 SETINI` pseudo-hires bit3, overscan bit2, OBJ interlace bit1, mode entrelacé bit0 | `fullsnes.txt` 1060–1090 | `snes_ppu.c:1140-1141`, `1155` ; `snes.c:1373-1376`, `1385`, `1426` | partiel : pseudo-hires approx (moyenne main/sous), overscan n'affiche que 224 lignes (8–231) au lieu de 239, interlace une seule trame et un seul champ d'OBJ, latch du bit0 à la ligne 128 | `modes_test` (mode 5), `video_test` | moyen pour les jeux hi-res/entrelacés (texte 512 flou, une trame sur deux) | documenté ; pour aller plus loin : sortie 512, seconde trame, 239 lignes ; test hi-res 512 et entrelacement deux trames |
| `$2134–$2136 MPYL/M/H` produit signé M7A × dernier M7B | `fullsnes.txt` 1288–1306 | `snes_ppu.c:199-206` | conforme hors mode 7 actif ; **partiel** pendant le dessin en mode 7 (deux produits par pixel selon la doc, non modélisé) | `modes_test` (valeur hors dessin) | faible | si un jeu lit MPY en plein mode 7, implémenter la séquence par pixel ; sinon documenter |
| `$2137 SLHV` latch logiciel | `fullsnes.txt` 1733–1760 | `snes_ppu.c:172-175` | **partiel** : conditionné à WRIO bit7, or WRIO n'est jamais initialisé à $FF (voir `$4201`) → lecture de $2137 sans écriture préalable de $4201 ne verrouille rien ; valeurs OPHCT/OPVCT restent à 0 | aucun test de latch $2137 | moyen (synchronisation raster, lightgun/mouse, certains jeux lisent $2137 tôt) | initialiser `machine.wrio = 0xFF` dans `snes_reset` (reset matériel $4201=$FF) et tester $2137 puis $213C/$213D/$213F sans écrire $4201 |
| `$2138 RDOAM` lecture octet, adresse incrémentée | `fullsnes.txt` 552–566 | `snes_ppu.c:176-181` | conforme | `object_test` | nul | — |
| `$2139/$213A RDVRAM` prefetch avant incrément | `fullsnes.txt` 635–670 | `snes_ppu.c:182-191` | conforme | `video_test` | nul | — |
| `$213B RDCGRAM` lecture 2 octets, bit15 = open bus PPU2 | `fullsnes.txt` 680–686 ; `w_Reading_and_writing_PPU_memory.txt` 45 | `snes_ppu.c:192-198` | conforme après recalcul (le bit7 du 2e octet vient du dernier octet lu sur PPU2, c'est-à-dire le low byte qui vient d'être lu, comme bsnes) | aucun test de lecture CGRAM | faible | ajouter un test de relecture CGRAM |
| `$213C/$213D OPHCT/OPVCT` lecture low puis bit8, alternance indépendante, reset par $213F | `fullsnes.txt` 1743–1757, 1785–1792 | `snes_ppu.c:207-214`, `229` | conforme (bit8 sur bit0, 7 bits hauts = open bus PPU2) | aucun test direct | faible | test de lecture low/high et de l'alternance |
| `$213E STAT77` débordements OBJ, PPU1 version 1 | `fullsnes.txt` 1768–1786 | `snes_ppu.c:215-220`, flags `652-690` | conforme (range sur 33e sprite, time sur 35e sliver ; drapeaux effacés en fin de VBlank sauf forced blank, `snes_ppu.c:65-67`) | `object_limits_test` | nul | — |
| `$213F STAT78` champ, latch flag, PAL, version PPU2 | `fullsnes.txt` 1782–1794 | `snes_ppu.c:221-231` | partiel : bit6 dépend du reset WRIO (ci-dessus) ; bit5 open bus conservé, version 3, bit4 PAL, bit7 champ ; lecture reset les flip-flops OPHCT/OPVCT | `video_test` (PAL non testé) | faible | avec reset WRIO=$FF, ajouter test bit6 après latch et lecture PAL/NTSC |

### 3.2 Modes 0–7 et composition

| Élément | Référence | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| Modes 0–6 : bpp par couche, tuiles 8/16, maps 1/2/4 écrans, flips H/V, palettes | `w_Backgrounds.txt`, `fullsnes.txt` 1094–1160 | `snes_ppu.c:729-880` | conforme sur les formules (palette mode 0 par BG, base CHR, tuile +16 vertical, miroirs de map) | `modes_test`, `window_math_test` | nul | — |
| Mode 1 BG3 priorité (BGMODE bit3) | `w_Priority.txt` | `snes_ppu.c:794` | conforme (niveau 12 au-dessus des sprites S3 à 11) | aucun test dédié | faible | test mode 1 BG3 haute priorité devant OBJ |
| Modes 2/4/6 offset-per-tile | `w_Offset-per-tile.txt` ; `fullsnes.txt` 1406–1414 | `snes_ppu.c:791-821` | conforme sur la logique (colonne 0 non décalée, bits 13/14 par couche, bit15 direction en mode 4, décalage vertical remplace VOFS, horizontal garde les 3 bits bas) ; mode 6 traité comme 2/4 alors que BG2 n'existe pas ; **non vérifié** pour le pas de 16 pixels en BG3 16×16 | `modes_test` (mode 2) | faible | tests mode 4 (H et V) et mode 6, BG3 16×16 |
| Direct color (BG1 modes 3/4/7) | `w_Direct_color.txt` ; `fullsnes.txt` 1513–1539 | `snes_ppu.c:753-760`, `792`, `876`, `932` | conforme (formule recalculée, index 0 transparent, palette en LSB, pas de BG2 EXTBG direct) | `modes_test` | nul | — |
| Mode 7 : formule matrice/centre/scroll 13 bits, troncature 1/4 pixel, flip, screen over, EXTBG | `fullsnes.txt` 1245–1308 ; `w_Mode_7.txt` | `snes_ppu.c:891-934` | conforme sur la formule recalculée (produits A*H, B*V, B*Y masqués à ~63, A*X non masqué, +centre×256) ; EXTBG bit7 sépare les couches, alternance de priorités via `bg_level[3]` | `modes_test` (identité) | faible | test de rotation/scale non triviale contre calcul de référence |
| Priorités mode par mode (tableau S3…4L) | `w_Priority.txt`, `fullsnes.txt` 1025–1080 | `snes_ppu.c:737-747` | conforme (les 4 classes reconstructibles depuis le tableau du wiki) | `object_test` | nul | — |
| OBJ : 128 sprites, 32/ligne, 34 slivers, ordre inverse pour les slivers, X=-256 compté, priorité rotation, tailles OBSEL, flips, Y-flip par moitié, palettes 16 couleurs, obliquité couleurs 4–7 | `w_Sprites.txt` ; `fullsnes.txt` 1357–1391 | `snes_ppu.c:625-726` | conforme (vérifié bit à bit, y compris X=-256 et les deux compteurs) | `object_test`, `object_limits_test` | nul | — |
| OBJ entrelacés (SETINI bit1), hauteurs ÷2 | `fullsnes.txt` 1080–1087 | `snes_ppu.c:653-678` | partiel (une seule trame, pas de seconde moitié de ligne) | aucun | faible | test interlace OBJ |
| Sous-écran et composition main/sub, priorité par pixel | `fullsnes.txt` 1624–1638 ; `w_Color_math.txt` | `snes_ppu.c:991-1020` | conforme (backdrop = couleur 0 du CGRAM pour main et sub en l'absence de couche ; sous-écran hors couleur fixe) | `window_math_test`, `modes_test` | nul | — |
| Hi-res modes 5/6 et pseudo-hires | `w_Backgrounds.txt` 184–202 | `snes_ppu.c:1139-1141`, `1180-1199` | partiel assumé : source 512 calculée (décalage d'un demi-point, `first` 0/1), sortie **moyennée sur 256** ; pseudo-hires approxime par moyenne main/sous | `modes_test` (paire mode 5) | moyen pour jeux hi-res (texte 512 illisible/flou) mais conforme à la limite documentée | sortie 512 réelle si l'hôte le permet ; test de largeur 512 |
| Entrelacement | `w_Backgrounds.txt` 204–224 | `snes.c:122-139`, `1373-1376` ; `snes_ppu.c:1155` | partiel : ligne 240 courte et ligne impaire supplémentaire en 60 Hz modélisées (`video_lines`), mais une seule trame d'image rendue, pas de seconde trame demi-ligne | aucun test dédié | faible à moyen | test de trame paire/impaire (263/262 lignes, bit7 STAT78) |
| Overscan (SETINI bit2) | `fullsnes.txt` 27588, `snes.c:1385`, `1426-1435` | `snes.c:1385`, `1426` | partiel : VBlank à 240 et lignes 8–231 rendues, mais seules 224 lignes sorties (bas 232–239 perdu) | aucun | faible | sortir les 239 lignes ou documenter la perte |
| Changements de registres PPU en cours de ligne | `fullsnes.txt` 27700+ | `snes_ppu.c:1-10` | absent par conception (rendu ligne) | aucun | moyen (effets raster hors HDMA) | documenté ; implémenter un rendu par dot si nécessaire (effort L) |
| Accès VRAM/CGRAM/OAM hors VBlank/forced blank | `w_Reading_and_writing_PPU_memory.txt` | `snes_ppu.c:97-233` | absent : toujours acceptés à l'adresse normale (pas de corruption d'adresse pendant le rendu) | aucun | faible | documenté ; au minimum refuser/altérer en rendering pour les jeux qui en dépendent |

### 3.3 Compteurs, IRQ et timing vidéo

| Élément | Référence | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| Compteur H 0–339, V 0–261/311, latch $2137 / front $4201.7 / lightgun | `fullsnes.txt` 1733–1760, 27674–27700 | `snes.c:143-165`, `457-460` ; `snes_ppu.c:71-95` | conforme sur le calcul du dot (correction des points longs >1292/>1310) ; latch lié au reset WRIO (voir ci-dessus) | aucun test direct des compteurs | faible | test de latch $2137 à positions connues (dot ~100, ~300) |
| Ligne 225/240 début VBlank, NMI, flags STAT77 effacés | `fullsnes.txt` 27674–27700 | `snes.c:1330`, `1385-1418` ; `snes_ppu.c:65-67` | conforme | `frame_step_test`, `timing_test` | nul | — |
| HBlank : flag $4212 bit6, frontière à 1096 (bsnes) / 1024 (snes9x) | `fullsnes.txt` 1890–1896, 27695 | `snes.c:112-120`, `264-300` | conforme pour le cœur (HBlank à 1096) et profil snes9x à 1024 | `timing_test` | faible | — |
| IRQ H/V et TIMEUP | voir 2.5 | `snes.c:1187-1276`, `1424-1594` | conforme sur tests, frontières approximatives documentées | `irq_test`, `timing_test` | faible à moyen | tests aux bornes |
| Boucle de trame : positions des évènements (refresh, HDMA, ligne, HBlank) | `fullsnes.txt` 27674–27700 | `snes.c:1279-1656` | conforme à la granularité de cycle CPU ; ordre VBlank→VISIBLE→refresh→HCompare→HBlank respecté | `frame_step_test`, `timing_test`, `snes_native_end_to_end` | faible | — |

### 3.4 Rendu logiciel, capture et shader Vulkan

Références : `m0boy/docs/platform/snes/VULKAN.fr.md`, `snes_capture.c`, `snes_ppu.comp`,
`snes_vulkan_test.c`.

| Élément | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|
| Capture par ligne des 64 octets de registres PPU, 8 scrolls, 12 octets mode 7, HOVS/VOFS, couleur fixe, flag snes9x, blocs VRAM/CGRAM/OAM modifiés, table haute OAM | `snes_capture.c:22-41` | conforme à l'interface ; les indicateurs de débordement restent calculés côté CPU par `snes_render_line(y,NULL)` (`snes.c:1430-1434`, `snes_ppu.c:1134-1137`) | `snes_vulkan_test` (8 trames aléatoires, pixel à pixel vs logiciel) ; `snes_video_bench` | faible | — |
| Shader `snes_ppu.comp` : recopie du rendu logiciel (modes, priorités, sprites/limites, fenêtres, math, mode 7, hires, luminosité, snes9x) | `snes_ppu.comp:1-401` | **conforme au rendu logiciel** par le test pixel à pixel ; hérite donc de tous les écarts du logiciel (luminosité N/15, demi-teinte backdrop/direct color) | `snes_vulkan` (sauté si pas de Vulkan : `SKIP_RETURN_CODE 77`) | faible en soi, moyen pour les écarts hérités | corriger les deux à la fois et faire tourner le test sur un backend logiciel/lavapipe en CI |
| Différences flag `s9x` dans le shader | `snes_ppu.comp:267-271` | conforme au logiciel | `snes_vulkan_test` alterne `s9x_idle_skip` | nul | — |

---

## 4. DMA et HDMA

Références : `fullsnes.txt` « SNES DMA and HDMA » (690–960), « SNES Memory Work RAM »,
« SNES Timing » ; `w_DMA_registers.txt`, `w_HDMA.txt`, `w_HDMA_examples.txt`.

### 4.1 DMA général

| Élément | Référence | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| `$420B MDMAEN` déclenche la/les chaînes dans l'ordre 0→7 ; masque effacé à la fin | `w_DMA_registers.txt` MDMAEN | `snes_ppu.c:275-328`, `341-348` ; `snes.c:455` | conforme | `dma_audio_clock_test`, `video_test` (DMA OAM) | nul | — |
| `$43x0 DMAP` direction, pas A (inc/dec/fixe), mode 0–7 ; bits 5,6 réservés | `w_DMA_registers.txt` DMAP, patterns | `snes_ppu.c:296-326`, `237-241` | conforme (patterns recalculés : 0→+0,1→+0+1,2→+0+0,3→+0+0+1+1,4→+0+1+2+3,5→+0+1+0+1,6→+0+0,7→+0+0+1+1) | `video_test`, `dma_audio_clock_test` | nul | — |
| `$43x1 BBAD`, `$43x2-4 A1T` (banque fixe, incrément 16 bits avec repli), `$43x5-6 DAS` compteur (0 = 65536, remis à 0) | `w_DMA_registers.txt` | `snes_ppu.c:282-326` | conforme | `dma_audio_clock_test`, `dma_frame_carry_test` | nul | — |
| `$43xB/$43xF` octet inutilisé partagé (miroir), `$43xC-E` open bus | `fullsnes.txt` 855–878 ; `w_DMA_registers.txt` UNUSEDn | `snes.c:316`, `428` (tableau de 16 octets distincts) | **divergent** mineur : $43xF n'est pas le miroir de $43xB, $43xC-E stockent/relisent des octets au lieu d'open bus | aucun | faible (RAM rapide de jeux, peu utilisée) | aliaser F sur B dans `io_read`/`io_write`, laisser C-E en open bus ; test lecture après écriture de B puis F |
| Accès DMA A-bus interdit sur $2100-$21FF, $4000-$41FF, $4200-$421F, $4300-$437F | `w_DMA_registers.txt` A1Tn | `snes_ppu.c:298-305` (lecture directe via `snes_bus_read`) ; le HDMA filtre (`hdma_addr_valid` `468-474`) | **divergent** : le DMA général ne filtre pas les sources A-bus MMIO (peut lire $4210/$2137/$2140 et déclencher des effets de bord) | aucun | faible à moyen (DMA mal configuré ou astuce de jeu) | réutiliser `hdma_dma_read`/`hdma_addr_valid` pour le DMA général hors profil snes9x ; test DMA source $4210 → open bus sans clear NMI |
| DMA B→A (`DMAP` bit7) lit les registres B ($2138, $2139, $2140…) | `w_DMA_registers.txt` | `snes_ppu.c:300-305` | conforme | aucun test dédié | faible | test DMA B→A depuis CGRAM/OAM vers WRAM |
| Timing DMA : 18 clocks de démarrage + 8 par chaîne + 8 par octet (clocks maîtres), payé en cycles CPU (÷6), reste reporté ; total sur trame exact | `fullsnes.txt` 957 ; `snes.fr.md` (notes projet) ; modèle bsnes | `snes.h:492-500` ; `snes_ppu.c:264-338` ; `snes_cpu.c:351-413` | partiel : constantes et total par trame conformes au modèle bsnes, mais « la tranche d'atterrissage d'un DMA lancé en plein milieu est approximative » (documenté) et le prefetch opcode au $420B est reconstitué (`snes_cpu.c:351-413`) | `timing_test`, `dma_frame_carry_test`, `snes_native_end_to_end` | moyen (jeux sensibles au budget VBlank) | valider contre une trace cycle par cycle de référence (bsnes) ; test de DMA au milieu de ligne |
| Profil snes9x (`mdma_bulk`, B→A gratuit, pas de prefetch, etc.) | `memscan/docs/platform/snes/SNES9X-143.fr.md` | `snes_ppu.c:251-339` ; `memscan/src/mach/snes_machine.c:820-827` | isolé correctement derrière `mdma_bulk`/`s9x_idle_skip` | `s9x_dma_master_clock_test` | nul pour le cœur matériel | — |

### 4.2 HDMA

| Élément | Référence | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| `$420C HDMAEN`, un transfert par ligne pendant le HBlank, actif aussi en forced blank | `fullsnes.txt` 755–760 ; `w_HDMA.txt` | `snes.c:456`, `1372` ; `snes_ppu.c:369-448`, `559-621` | conforme (déclenchement ligne 0 / H=1104 ; lignes < vblank_line ; pas en VBlank) | `hdma_test`, `window_math_test` | nul | — |
| Table directe : `[count][N octets]`, indirecte : `[count][ptr 16 bits]` ; `count=0` fin, `01-80` transfert 1 ligne puis pause, `81-FF` répétition N=count&7F lignes avec N unités dans la table | `w_HDMA.txt` 508–539 ; `w_HDMA_examples.txt` « Repeating HDMA entries » | `snes_ppu.c:385-446` (s9x) et `479-557` (bsnes) | conforme après recalcul : en répétition, le pointeur avance bien d'une unité par ligne (la table contient une valeur par ligne), et en indirect le pointeur de données avance de même | `hdma_test` (table repeat 3 lignes + une ligne simple), `window_math_test` | nul | — |
| Pointeur indirect : DAS = pointeur, incrément permanent, banque DASB | `fullsnes.txt` 888–905 ; `w_HDMA.txt` | `snes_ppu.c:395-412`, `431-442`, `489-502`, `531-541` | conforme | `hdma_test` (direct) ; pas de test indirect | faible | ajouter test HDMA indirect avec banque et pointeur non aligné |
| Timing HDMA : 8 clocks de base par ligne, 8 par chaîne active, 8 par octet, 16 pour un pointeur indirect (32 dans le profil snes9x) | `fullsnes.txt` 786–787 ; `snes.fr.md` notes projet ; bsnes | `snes_ppu.c:372-376`, `409`, `425`, `509-518`, `520-557`, `573-621` | partiel : la structure de coût correspond au modèle bsnes (alignement/trail en `snes_hdma_bus_op`, init à H=12, transferts à H=1104) ; les cas de réactivation en cours de trame et le cas 2 de fullsnes (420C déjà non nul) ne sont pas modélisés | `hdma_test`, `timing_test`, `snes_native_end_to_end` | faible à moyen | test de réactivation HDMA en cours de trame (cas Super Ghouls 'n Ghosts) |
| HDMA vers WRAM / VRAM / CGRAM via B-bus, port B=xx+X selon pattern | `w_HDMA_examples.txt` | `snes_ppu.c:423-444`, `526-548` | conforme | `hdma_test` (CGRAM) | nul | — |
| Profil snes9x : cadence des timers WIP, catch-up APU différé pendant DMA bulk | `memscan/docs/platform/snes/SNES9X-143.fr.md` | `snes_ppu.c:350-448`, `snes.c:1334-1342` | isolé derrière `s9x_idle_skip` | `s9x_interrupt_dispatch_test`, `snes` films | nul cœur | — |

---

## 5. Registres CPU ($4000–$421F) et boîtier I/O

Références : `fullsnes.txt` « CPU On-Chip I/O Ports » (lignes 135–198, 3526–3790),
« SNES Maths Multiply/Divide », « SNES Controllers » ; `w_Multiplication.txt`,
`w_Division.txt`, `w_Controller_reading.txt`, `w_Gamepad.txt`. Code : `snes.c:302-524`,
`1030-1070`, `1387-1423`, `snes_ppu.c:341-348`, `snes_cpu.c:476-988`.

### 5.1 Table des registres

| Registre | Référence | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| `$4016 JOYWR/JOYA` lecture série, strobe bit0, 16 bits B…R puis 1 au-delà, bits hauts open bus | `fullsnes.txt` 3736–3756 ; `w_Controller_reading.txt` ; `w_Gamepad.txt` | `snes.c:337-347`, `446-454` ; `1030-1033` | conforme pour un contrôleur standard ; bit1 (JOY3/multitap) non modélisé, lisible comme open bus | `joypad_test` | faible (pas de multitap) | si multitap souhaité, entrées $4016/$4017 bits 0-1 et $4017 bit1 |
| `$4017 JOYB` seconde manette, bits 2-4 lus à 1, port absent → 0 | idem | `snes.c:348-360`, `447-453` | conforme | `joypad2_test` | nul | — |
| `$4200 NMITIMEN` NMI enable, IRQ H/V enable, auto-joy enable | `fullsnes.txt` 3640–3680 | `snes.c:481-510` | conforme ; activation NMI dans VBlank déclenche immédiatement hors profil snes9x (fenêtre 15 lignes seulement en snes9x) | `frame_step_test`, `irq_test` | faible | — |
| `$4201 WRIO` port programmable, front descendant bit7 = latch compteurs ; **reset $FF** | `fullsnes.txt` 146, 1747–1755, 3769–3785 | `snes.c:457-460` ; `snes_reset` `1072-1150` (n'écrit jamais `wrio`) ; `snes.h:368` | **divergent** : `wrio` vaut 0 au reset, pas $FF ; conséquences : `$2137` ne verrouille pas les compteurs tant que le jeu n'a pas écrit `$4201` bit7=1, et `$213F` bit6 lit 1 en permanence (`snes_ppu.c:225`) | aucun test ne couvre le reset de WRIO | moyen (jeux lisant $2137/$213F sans initialiser $4201, synchronisation raster/lightgun) | écrire `machine.wrio = 0xFF;` dans `snes_reset` ; test $2137→$213F bit6 et OPHCT/OPVCT non nuls après reset |
| `$4202/$4203 WRMPYA/B` multiplication 8×8 non signée → RDMPY $4216/7, RDDIV = multiplicateur | `fullsnes.txt` 3510–3528 | `snes.c:461-466` | conforme (valeurs) ; délai de 8 clocks non modélisé | `muldiv_test` | faible | si besoin de timing, ajouter un compteur de disponibilité ; test lecture immédiate vs après 8 clocks |
| `$4204–$4206 WRDIVL/H/B` division 16/8 non signée → quotient RDDIV, reste RDMPY ; diviseur 0 → $FFFF / dividende | `fullsnes.txt` 3530–3545 | `snes.c:467-475` | conforme (valeurs, division par 0) ; délai de 16 clocks non modélisé | `muldiv_test` | faible | idem test de disponibilité différée |
| `$4207–$420A HTIMEL/H, VTIMEL/H` compteurs 9 bits (bit8 seul pris sur les octets hauts) | `fullsnes.txt` 3547–3570 | `snes.c:477-480` | conforme ; reset $1FF ; test du maintien du bit8 sur écriture basse seule | `irq_test` | nul | — |
| `$420B MDMAEN` | voir §4 | `snes.c:455` | conforme | `video_test`, `dma_*` | nul | — |
| `$420C HDMAEN` | voir §4 | `snes.c:456` | conforme | `hdma_test` | nul | — |
| `$420D MEMSEL` bit0 FastROM | `fullsnes.txt` 446–450 ; 30161–30174 | `snes.c:476` ; `snes.h:501-505` | conforme | `speed_test` | nul | — |
| `$4210 RDNMI` bit7 drapeau VBlank (lu=acquitté), bits 6-4 open bus, version basse = $02 | `fullsnes.txt` 1800–1865 | `snes.c:238-257`, `362-368` | conforme ; l'échantillonnage au cycle de données est géré (`snes_read_rdnmi_timed`) | `rdnmi_crossing_test` | nul | — |
| `$4211 TIMEUP` bit7, lu=efface le drapeau et la ligne IRQ (hors GSU/SA-1) ; bits bas open bus | `fullsnes.txt` 1865–1880 | `snes.c:369-381` | conforme | `irq_test` | nul | — |
| `$4212 HVBJOY` bit7 VBlank, bit6 HBlank, bit0 busy auto-joypad | `fullsnes.txt` 1882–1900 | `snes.c:274-300`, `383-400` | conforme pour les bits 7/6 ; bit0 approximé à 3 lignes fixes ; bits 5-1 = open bus (`mdr & 0x3e`) | `frame_step_test`, `timing_test` | faible | position exacte du début de l'auto-lecture (H=32,5..95,5 ligne 225, durée 4224 clocks) |
| `$4213 RDIO` entrée du port WRIO | `fullsnes.txt` 3769–3785 | `snes.c:361` | conforme au modèle (retourne la dernière écriture WRIO, sans pins externes) | aucun | faible | — |
| `$4214–$4217 RDDIV/RDMPY` | `fullsnes.txt` 169–170 ; 3526–3545 | `snes.c:401-404` | conforme | `muldiv_test` | nul | — |
| `$4218–$421F JOY1-4` auto-lecture | `fullsnes.txt` 3682–3730 ; `w_Controller_reading.txt` | `snes.c:414-419`, `1387-1402` | **partiel** : les valeurs sont publiées dès le début du VBlank (ligne 225) alors que l'auto-lecture dure ~4224 clocks (≈3,1 lignes) et que les lectures pendant busy doivent être incorrectes ; la busy retombe à la ligne 228 (`snes.c:1422`) ; pas de corruption/abandon si $4016 bit0=1 en cours de lecture | `frame_step_test`, `joypad_test` | faible à moyen (jeu lisant $4218 sans attendre la fin du busy, ou pendant la fenêtre busy) | publier `joy_auto` à la fin du busy (ligne ~228) et modèle simple de valeurs sales pendant busy ; test lecture à la ligne 225 vs 229 |
| `$2180–$2183 WMADDL/H/B, WMDATA` port WRAM 128 Kio, $2183 bit0 seul | `fullsnes.txt` 471–501 | `snes.c:405-413`, `511-521` | conforme (incrément modulo 128 Kio, miroir bas) | `video_test` (DMA vers $2180) | nul | ajouter test direct du port $2180 lecture/écriture |
| Open bus général des ports non implémentés | `fullsnes.txt` 132–198 | `snes.c:420`, `522` | conforme (dernier `mdr` CPU) ; `$4000-$41FF` hors $4016/17 en 12 clocks | `speed_test`, `sinks_test` | faible | — |
| `$4000–$41FF` vitesse 12 clocks | `fullsnes.txt` 30164 | `snes.h:505-508` | conforme | `speed_test` | nul | — |

### 5.2 Auto-joypad en détail

| Élément | Référence | Code | Statut | Test | Impact | Correction |
|---|---|---|---|---|---|---|
| Lecture série déclenchée au VBlank si $4200 bit0=1 et $4016 bit0=0, durée ~4224 clocks, busy $4212 bit0 pendant ce temps | `fullsnes.txt` 3716–3728 ; `w_Controller_reading.txt` | `snes.c:1387-1402`, `1422` | partiel (voir ci-dessus) | `frame_step_test` (vérifie `joy_auto` en fin de trame seulement) | faible à moyen | tests aux lignes 225, 227, 228 |
| Bit0 de $4016 à 1 bloque l'auto-lecture | `w_Controller_reading.txt` note 1 | `snes.c:1392` | conforme | aucun | faible | test |
| Pas de multitap, souris, Super Scope, Justifier | `docs/SNES.fr.md` | `snes.c:418-419` | absent (assumé) | absent | faible selon les jeux | documenté |

---

## 6. APU : SPC700 et S-DSP

Références : `fullsnes.txt` « SNES APU » (2090–3480) ; `w_SPC-700_instruction_set.txt`,
`w_SPC700.txt`, `w_S-DSP_registers.txt`, `w_S-DSP.txt`, `w_BRR_samples.txt`,
`w_DSP_envelopes.txt`, `w_Booting_the_SPC700.txt`. Code : `snes_smp.c`, `snes_dsp.c`,
`snes_dsp_gauss.inc`, `snes.h` (structures `snes_smp_t`, `snes_dsp_t`).

### 6.1 SPC700

| Élément | Référence | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| Registres A/X/Y/SP/PSW, P=0 page $00, P=1 page $01, pile $0100+SP, 256 opcodes | `fullsnes.txt` 2130–2240, 2450–2520 ; `w_SPC-700_instruction_set.txt` | `snes_smp.c:345-727` | conforme sur les familles vérifiées (chargements/stockages, ALU 8 bits, 16 bits, shifts, branchements, appels, bits, DAA/DAS, TSET/TCLR1, MUL, DIV) | `spc_core_test`, `apu_test` | nul | — |
| Table de cycles des 256 opcodes (+2 par branche prise, MOVW dp,YA = 5 hors snes9x) | `fullsnes.txt` 2340–2540 ; `w_SPC-700_instruction_set.txt` | `snes_smp.c:315-329` | conforme sur les opcodes échantillonnés (DIV 12, MUL 9, CALL/PCALL/TCALL 8, RET 5, RETI 6, BRA 4, MOVW 5, stores RMW, BBS 5/7, CBNE 5/7, DBNZ 4/6) ; la matrice complète n'a pas été comparée à une machine (limite avouée par la doc projet) | `spc_core_test` | faible | comparaison exhaustive de la table avec `w_SPC-700_instruction_set.txt` |
| ALU 16 bits ADDW/SUBW/CMPW/INCW/DECW, H = retenue bit 11→12, V signé | `fullsnes.txt` 2478–2490 | `snes_smp.c:506-540` | conforme | aucun dédié | faible | tests de drapeaux V/H/C/N/Z 16 bits |
| MUL/DIV, y compris quotient hors plage (H/V) et DIV par 0 | `fullsnes.txt` 2500–2503 ; `w_SPC700.txt` | `snes_smp.c:549-566` | conforme sur la formule documentée (MUL : N/Z sur Y ; DIV : H,V,A,Y) ; **non vérifié** pour X=0 | aucun | faible | tests DIV X=0, Y≥2X, H/V |
| DAA/DAS | `fullsnes.txt` 2502–2503 | `snes_smp.c:568-577` | conforme à l'algorithme BCD de la doc | aucun | faible | tests DAA/DAS avec C/H |
| TSET1/TCLR1 : N/Z par comparaison A−[abs] avant modification | `fullsnes.txt` 2505–2509 ; `w_SPC-700_instruction_set.txt` 145 | `snes_smp.c:658-665` | conforme | aucun | faible | test |
| Bits SET1/CLR1/OR1/AND1/EOR1/MOV1/NOT1/13 bits | `fullsnes.txt` 2484–2495 | `snes_smp.c:646-684` | conforme | aucun | faible | test |
| SLEEP/STOP : blocage jusqu'au reset | `fullsnes.txt` 2550–2556 (« hang the CPU forever ») | `snes_smp.c:687-688`, `1001` | conforme (timers et DSP continuent) | `apu_test`? non | faible | test horloge timers pendant SLEEP |
| `$00F1 CONTROL` bits d'arrêt/marche timers, reset des latches d'entrée $F4-5/$F6-7, ROM IPL visible bit7 | `fullsnes.txt` 2560–2600 | `snes_smp.c:146-168` | conforme ; reset à $80 dans `snes_reset` (`snes.c:1136`) au lieu de $B0 indiqué par fullsnes (bit4/5 latches) — différence sans effet tant que le jeu arme IPL/ports | `spc_core_test`, `apu_test` | faible | initialiser `control = 0xB0` si l'on veut coller au reset, vérifier les jeux qui lisent $F1 |
| `$00F2/$00F3 DSPADDR/DSPDATA` (bits7 miroirs en lecture, écritures ignorées si bit7=1) | `fullsnes.txt` 2150–2160 ; `w_S-DSP_registers.txt` 540–555 | `snes_smp.c:78-113`, `184-195` ; `snes_dsp.c:465-475` | conforme (miroir 80-FF lecture, écriture ignorée bit7) | `apu_test` | nul | — |
| `$00F4–$00F7 CPUIO` : lecture = latches d'entrée du S-CPU, écriture = ports de sortie ; écritures « also passed to RAM » | `fullsnes.txt` 2105, 2607–2622 | `snes_smp.c:170-204` ; `snes.h:178-183` ; `memscan/src/mach/snes_machine.c:827` | **divergent dans le harnais m0boy** : `spc_ports_in_ram` reste 0 (memset dans `snes_init`) donc une écriture SPC en $F4-$F7 ne met pas à jour A-RAM[$F4-$F7] ; le chemin matériel de deepeel met `spc_ports_in_ram = !s9x_poweron` (=1) et le fait, lui ; le profil snes9x a sa propre convention (écritures S-CPU mirrorées en RAM, sorties SPC non) ; `apu_test:728` vérifie le comportement du harnais | `apu_test` (verrouille le comportement actuel) | faible à moyen (cohérence hôte/deepeel, écho/BRR si un jeu pointe sur $F4-$F7 ; sinon peu visible) | initialiser `machine.spc_ports_in_ram = 1` dans le harnais/cœur matériel et mettre à jour `apu_test` ; séparer explicitement le profil snes9x |
| `$00FA–$00FC TnDIV` cibles 8 bits, 0=256 ; `$00FD–$00FF TnOUT` compteurs 4 bits effacés à la lecture | `fullsnes.txt` 2135–2148, 2624–2645 | `snes_smp.c:99-113`, `205-206`, `848-879` | conforme (timers 8 kHz / 64 kHz, remise à zéro sur front montant du bit de marche) | `apu_test` | nul | — |
| `$00F0 TEST` registre de test (attente, write enable, crash, waitstates) | `fullsnes.txt` 2560–2575 | `snes_smp.c:114-123`, `170-211` | absent (lu comme RAM, écrit en RAM) | aucun | faible (jeux ne l'utilisent pas ; le défaut $0A n'est pas respecté) | lire 0x0A si non écrit ; bloquer si bit « crash » |
| Amorce IPL 64 octets (émulation C de la ROM de boot), attente $AA/$BB, protocole $CC, compteur port 0 | `fullsnes.txt` 2730–2780 ; `w_Booting_the_SPC700.txt` | `snes_smp.c:49-55`, `893-997` | conforme (mêmes opcodes/cycles que la ROM réelle, test complet d'upload et de saut) | `apu_test`, `spc_ipl_store_test`, `spc_ipl_compat_cycles_test` | nul | — |
| Synchronisation S-CPU/SPC : modèle de dette exact (bsnes) hors snes9x, rendu à l'instruction et reprise (longjmp) sur accès aux ports | notes projet ; bsnes v085 | `snes_smp.c:57-75`, `1161-1243` | conforme au modèle bsnes visé ; **non vérifié** contre un cycle réel machine | `apu_test`, `dsp1`? non | faible | — |
| Horloge SPC : 1 024 000 Hz nominal (24,576 MHz / 24) ; dérivée du maître (÷20,97) dans le code | `fullsnes.txt` 27592+ ; doc projet | `snes_smp.c:1139-1146`, `1165-1175` | conforme en fréquence moyenne ; le jitter relatif maître/APU (deux quartz) n'est pas modélisé | `dma_audio_clock_test` | faible | — |

### 6.2 S-DSP

| Élément | Référence | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| Graphe 32 clocks T0–T31 : accès registres/ARAM par voice, publication ENVX/OUTX/ENDX décalée | `fullsnes.txt` 3430–3475 ; `w_S-DSP.txt` | `snes_dsp.c:332-446` | conforme à la partition publiée (voices n>0 à 3n−2, voice 0 à 22, écho 23–31, KON/KOFF polling tous les 2 samples) | `apu_test` (niveau haut) | faible | test cycle par cycle d'un sample complet avec accès observés |
| Décodage BRR : shift 0–12 et 13–15 (équivalent shift 12 + signe), 4 filtres exacts, clamp 16 bits, groupes de 4 | `fullsnes.txt` 2785–2870 ; `w_BRR_samples.txt` | `snes_dsp.c:102-120` | conforme (formules recalculées, décalage 13–15 = −0x800/0 pour un nibble signé) | `apu_test` | faible | test des 4 filtres et des shifts 12–15 |
| Bouclage/fin de bloc : code 1 End+Mute (release + level=0), code 3 End+Loop, ENDX positionné au début du bloc suivant | `fullsnes.txt` 2800–2830, 3186–3192 | `snes_dsp.c:218-221`, `246-253`, `261-262` | conforme ; ENDX effacé sur KON au bon moment | `apu_test` | faible | test ENDX code 1 vs 3 |
| Interpolation gaussienne 4 points, table 512 entrées, saturation uniquement à la dernière somme, bit0 sortie=0 | `fullsnes.txt` 2927–2985 | `snes_dsp.c:122-133` ; `snes_dsp_gauss.inc` | conforme (table recopiée des constantes publiées, SAR 11 sur échantillons doublés = SAR 10 puis /2) | `apu_test` | faible | test d'un échantillon interpolé calculé à la main |
| Pitch counter 14 bits, incrément par sample, plafond 0x7FFF, lecture des 4 derniers échantillons | `fullsnes.txt` 2860–2925 | `snes_dsp.c:181-209`, `243-257` | conforme | `apu_test` | faible | — |
| PMON : `pitch + (OUTX>>5)*pitch>>10`, voice 0 non modulée, source n−1 | `w_S-DSP_registers.txt` 921–960 ; `fullsnes.txt` 2890–2910 | `snes_dsp.c:195`, `409` (`& 0xFE`) | conforme à la formule du wiki (OUTX 16 bits doublé ±0x8000 ⇒ facteur 0..~2) | `apu_test`? pas de PMON explicite | faible | test PMON voix 1 pilotée par voix 0 |
| Enveloppes : ADSR (attack +0x20 ou +0x400 si rate 31 ; decay/sustain `-((level-1)>>8)-1`), GAIN direct/custom 4 modes, Release −8, phases, clip 0..0x7FF | `fullsnes.txt` 3013–3120 ; `w_DSP_envelopes.txt` | `snes_dsp.c:135-171`, `38-57` | conforme (tables de périodes 1/3/5×2^n, 31 = chaque sample, 0 = jamais, rates 1–30, clip, transition decay→sustain, bent increase +0x20 puis +8) | `apu_test` (gain direct), pas de test ADSR/GAIN custom | faible | tests des 4 modes GAIN et ADSR |
| KON/KOFF : polling 1 sample sur 2, délai de 5 samples avant lecture du BRR, KOFF/FLG.7 coupent, adresse DIR/loop | `fullsnes.txt` 3150–3190, 3260–3275 | `snes_dsp.c:173-180`, `197-209`, `222-228`, `417-430` | conforme | `apu_test` | faible | test du délai de 5 samples et du polling |
| FLG : noise clock 0–4, ECEN bit5 coupe écritures écho, mute bit6, soft reset bit7 (keyoff + env=0) pollé chaque sample | `fullsnes.txt` 3170–3200 | `snes_dsp.c:218-221`, `293-299`, `309-316`, `478-486` | conforme | `apu_test` (ECEN, mute via ring) | faible | test soft reset en cours de note |
| Écho : lecture SRAM 16 bits stéréo >>1, FIR 8 prises ordre FIR0=ancien…FIR7=dernier, saturation dernière somme, EFB, sortie EVOL, écriture tampon avec EDL/ESA/retard 32 cycles, wrap EDL=0 (4 octets) | `fullsnes.txt` 3300–3425 ; `w_S-DSP_registers.txt` | `snes_dsp.c:267-307`, `386-433` | conforme sur les formules et l'ordre ; `echo_size = (EDL&15)*0x800` avec EDL=0 effectivement 4 octets ; `esa` pris au clock 30 pour l'écriture suivante et `echo_address` au 23 | `apu_test` (écriture tampon et arrêt ECEN) | faible | test FIR sur plusieurs prises et wrap EDL |
| Bruit : LFSR 15 bits, feedback bit0 XOR bit1, fréquence FLG bits4-0, sortie doublée signée, NON par voix, non filtré par gaussien, BRR continue en parallèle | `fullsnes.txt` 3203–3250 | `snes_dsp.c:213`, `318-325` | conforme (formule LFSR identique, init 0x4000) | `apu_test` (deux signes) | faible | test séquence LFSR exacte |
| Sortie : mixage voix `output*VOL>>7` saturé 16 bits, MVOLL/R, mix écho EON, volume maître, ring stéréo | `fullsnes.txt` 3120–3170 | `snes_dsp.c:232-237`, `282-291`, `309-316` | conforme sur les formules | `apu_test` | faible | test de saturation mix |
| Taux d'échantillonnage 32 000 Hz : un échantillon stéréo tous les 32 cycles SPC (1 024 000/32) | `fullsnes.txt` 2890–2900 | `snes_smp.c:885-891`, `1109-1110` ; `snes_dsp.c:459-461` | conforme | `apu_test`, `dma_audio_clock_test` | nul | — |
| Reset DSP : FLG interne E0, registres buffer à zéro (la référence dit « garbage »), ENDX | `fullsnes.txt` 2190–2200, 3180–3200 | `snes_dsp.c:478-495` | partiel : FLG=E0 correct ; registres buffer mis à 0 (acceptable déterministe) ; ENDX remis à 0 alors que la même référence se contredit entre « ENDX=FFh » (2195) et « all bits cleared » (3186) — non vérifiable | aucun | faible | laisser 0 et documenter, ou vérifier sur puce |
| Ring 8192 entrées (4096 échantillons = 128 ms) drainé chaque trame par hôte/PC/player | `docs/SNES.fr.md` | `snes.h:170-181`, `snes_host.c:170-190`, `snes_pc.c:148-158` | conforme aux usages ; si l'hôte n'« draine pas pendant plus de 128 ms, écrase sans le signaler […]» (7280–8000), « LoROM/HiROM
Mapping » (8480–8560), « SNES Cart SA-1 » (8561–9300), « GSU » (9370–10450), « Cx4 »
(10450–10700), « DSP-n/ST010 » (10698–11150), « DSP-1 » (11150–11300), « S-DD1 »
(12970–13160), « SPC7110 » (13160–13700), « OBC1 » (12907–12960), « S-RTC » (13806–13880),
« RTC-4513 » (13241–13490). Code : `snes.c:85-95`, `526-665`, `677-765`, `921-1014`,
`snes_header.h`, `snes_dsp1.c`, `snes_fx.c`, `snes_sa1.c`, `snes_sdd1.c`,
`snes_spc7110.c`, `snes_obc1.c`, `snes_rtc.c`, `snes_cx4.c`, `snes_upd.c`.

### 7.1 Brochages mémoire et en-tête

| Élément | Référence | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| **LoROM : adresse ROM = (banque & $7F) × $8000 + (offset & $7FFF)** ; banques $40-$7D et $C0-$FF portent la ROM étendue (jusqu'à 4 Mio), $80-$BF miroir de $00-$3F, demi-basse $0000-$7FFF des banques $40-$7D/$C0-$FF miroir de la demi-haute de la même banque | `w_LoROM.txt` (« until 4 MiB », connexions A16→A15… A22→A21, A23 non connecté) ; `fullsnes.txt` 8487–8514 | `snes.c:88-95` : `(bank & 0x3F) * 0x8000 + (off & 0x7FFF)` ; même formule `645-648`, `snes_rom_index` : `((at & 0x3f0000) >> 1) | (at & 0x7fff)` ; `snes_cpu.c:1590-1606` (`rom_at`), `emitter.cpp:354-370` | **divergent, impact élevé** : le masque 6 bits replie les banques $40-$7D sur $00-$3D et $C0-$FF sur $80-$BF ; toute LoROM de plus de 2 Mio (Super Metroid 3 Mio, Donkey Kong Country 4 Mio, etc.) lit la première moitié au lieu de la ROM étendue ; en dessous de 2 Mio, $40-$7D:$8000+ renvoient à tort le début de la ROM au lieu de l'open bus ; les banques $70-$7D hautes (au-dessus d'une SRAM de 32 Kio) sont aussi fausses | aucun test LoROM >2 Mio (les ROMs locales hors dépôt sont Dr. Mario/Bucket et Yoshi/Star Ocean qui empruntent des chemins spéciaux) | **élevé** (ROMs LoROM >2 Mio et accès $40-$7D) | remplacer `& 0x3F` par `& 0x7F` dans `rom_offset` (`snes.c:94`), le chemin rapide `snes_rom_index` (`snes.c:647`), `rom_at` (`snes_cpu.c:1604`), `rom_offset` de l'émetteur (`emitter.cpp:369`) ; attention : les banques $40-$7D:$0000-$7FFF doivent aussi suivre la même formule (le `& 0x7FFF` le fait naturellement) ; ajouter un test synthétique 4 Mio LoROM : écritures distinctes dans les banques $00,$40,$7D,$C0 et lecture par `snes_peek`/`snes_bus_read`/natifs (vérifier aussi les miroirs $80-$BF) |
| **ExHiROM : banques $80-$FF = 4 premiers Mio (miroir de $C0-$FF), banques $00-$7D = 4 Mio suivants (banques $40-$7D et $00-$3F)** | `w_ExHiROM.txt` (« Banks $80-$FF point to the first 4 MiB … banks $00-$7D can […]») ; `fullsnes.txt` 7890–7928 | `snes.c:90-92` : `bank >= 0xC0 ? (bank-0xC0)*0x10000 + off : 0x400000 + (bank&0x3F)*0x10000 + off` ; `emitter.cpp:364-365` ; `snes_cpu.c:1598-1600` | **divergent** : les banques $80-$BF sont envoyées dans la moitié lente ($400000+) alors qu'elles sont le miroir rapide des banques $C0-$FF (4 premiers Mio) ; le mapping des banques $40-$7D et $00-$3F est correct | aucun test ExHiROM réel ; `header_test` teste la détection | moyen (Tales of Phantasia, Dai Kaijuu Monogatari II ; accès par $80-$BF) | conditionner sur `bank >= 0x80` (et non `>= 0xC0`) : `(bank & 0x3F)*0x10000 + off` pour $80-$FF, `0x400000 + (bank & 0x3F)*0x10000 + off` pour $00-$7D ; aligner émetteur et `rom_at` ; test synthétique 8 Mio avec valeurs distinctes dans les deux moitiés |
| HiROM : `(bank & $3F) × $10000 + offset`, $40-$7D miroir de $C0-$FF, $00-$3F/$80-$BF:$8000+ miroir haut | `w_HiROM.txt` ; `fullsnes.txt` 388–396, 8540–8560 | `snes.c:93`, `636` (modulo taille ROM), `834-837` | conforme | `header_test`, Illusion of Gaia | nul | — |
| En-tête : recherche $7FC0 (LoROM), $FFC0 (HiROM), $40FFC0 (ExHiROM, mode 5), champs $15/$16/$18/$19 | `w_ROM_header.txt` ; `fullsnes.txt` 7340–7545 | `snes_header.h:11-130`, `snes.c:936-940`, `973-999`, `snes_host.c:150-168`, `generator.cpp:99-125` | conforme sur les modes ; `cartridge.cpp:12-75` ne détecte pas ExHiROM (titre/mapper affichés HiROM/LoROM) ; l'heuristique de titre DSP-2/3/4 et Cx4 est fragile aux traductions/hacks | `header_test` | faible | aligner `cartridge.cpp` sur `snes_header_map` |
| Taille SRAM : champs $18 = 1..5 → 2/4/8/16/32 Kio ; $18=6/7 (64/128 Kio) | `fullsnes.txt` 7358, 8516–8518 | `snes_header.h:17-19`, `snes.h:347` (`sram[32768]`) | **partiel** : 6 et 7 renvoient 0 (aucune SRAM) et le tableau est fixé à 32 Kio | `header_test` (tailles 1..5) | faible (quelques jeux seulement) | agrandir `sram` à 128 Kio ou dimensionner dynamiquement, accepter 6/7 ; test d'en-tête |
| Détection des coprocesseurs par chipset ($D6/$D5/$BF) et titre | `fullsnes.txt` 7490–7545 | `snes_header.h:37-126` | conforme pour DSP 0x03–0x06, GSU 0x1x, OBC1 0x2x, SA-1 0x3x, S-DD1 0x4x, S-RTC 0x55, SPC7110 0x?A, ST010/11 0xF6/0xBF, Cx4 0xF3/titre ; **ST018** détecté non émulé ; quelques faux négatifs possibles (0x12 OBC1 spécial, titres modifiés) | `header_test`, `extra_mappers_test` | faible | utiliser [FFBF] pour Cx4/ST01x quand présent |
| FastROM `$420D` : ROM $80-$FF à 6 clocks quand bit0=1, sinon 8 ; $00-$7F toujours 8 ; $40-$7D WS1 lent | `fullsnes.txt` 446–450, 30161–30174 | `snes.h:501-508` | conforme | `speed_test` | nul | — |

### 7.2 Fenêtres SRAM

| Élément | Référence | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| SRAM HiROM : banques $30-$3F/$B0-$BF:$6000-$7FFF (miroirs fréquents en $20-$2F/$10-$1F) | `fullsnes.txt` 405–410 | `snes.c:529-534`, `824-829`, `909-916` | conforme (accepte $20-$3F/$A0-$BF) | `snes_runtime` bus/SRAM | nul | — |
| SRAM LoROM : banques $70-$7D/$F0-$FF:$0000-$7FFF (anciennes cartes : 64 Kio ; récentes : 32 Kio bas), miroir éventuel $8000-$FFFF selon carte | `fullsnes.txt` 406–411, 8510–8518 | `snes.c:538-544`, `827-829`, `913-916` | conforme pour $70-$7D/$F0-$FF (sauf S-DD1 où $F0-$FF est la ROM, correct) ; ne gère pas les cartes à SRAM dans la moitié haute ni les tailles 64/128 Kio | `sdd1_test` (fenêtre $F0) | faible | — |
| **Fenêtre SRAM « fantôme » en $00-$3F/$80-$BF:$6000-$7FFF pour LoROM** | `w_LoROM.txt` (zone système : Expansion en $6000-$7FFF ; SRAM LoROM en $70-$7D/$F0-$FF) ; `fullsnes.txt` 405–406, 13730 (cas bootleg rare à $31:6000) | `snes.c:529-534` : `!(hirom||exhirom)` laisse passer les banques $00-$3F/$80-$BF en $6000-$7FFF → lit/écrit `machine.sram` pour **toute** LoROM avec batterie ; et sans SRAM, le `else` final `snes.c:852-860` lit la ROM à l'offset $6000-$7FFF au lieu de l'open bus | **divergent** : la zone Expansion des LoROM est détournée vers la SRAM (ou la ROM), ce qui casse les jeux qui testent l'expansion/l'open bus et peut rendre persistantes des écritures qui ne devraient pas l'être ; les banques $00-$3F:$6000-$7FFF sans SRAM doivent être open bus (hors cartes spéciales) | aucun test d'expansion LoROM | faible à moyen | limiter `sram_window` aux HiROM/ExHiROM (et cartes explicitement détectées comme Gamars/32K LoROM) et laisser $6000-$7FFF en open bus pour LoROM ; test lecture/écriture en $00:6000 et $80:6000 sur LoROM sans SRAM |
| Zone $6000-$7FFF des banques système pour HiROM sans SRAM | `w_HiROM.txt` ; `fullsnes.txt` 405 | `snes.c:852-860` | **divergent** mineur : sans SRAM, le `else` lit la ROM à `(bank&0x3F)*$10000 + off` pour off $6000-$7FFF (ROM[0x6000..]) au lieu d'open bus | aucun | faible | renvoyer `c->mdr` hors cartes à SRAM/coprocesseur |

### 7.3 Coprocesseurs

| Puce | Référence | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| **DSP-1 / 1A / 1B** : protocole DR/SR (DRC/DRS/RQM), commandes $00–$2F, gel $1A/$2A/$3A, mode continu raster $0A, tables ROM internes | `fullsnes.txt` 10700–11300 ; `w_DSP-1.txt` (plages DR/SR) | `snes_dsp1.c:1-851` (FSM `722-856`, fonctions `355-716`, ROM constantes `36-240`) ; `snes.c:548-556`, `821-823`, `906-908` | **divergent sur le décodage d'adresse DR/SR** : la référence mappe DR sur $8000-$BFFF (LoROM) / $6000-$6FFF (HiROM) et SR sur $C000-$FFFF (LoROM) / $7000-$7FFF (HiROM), soit un décodage par bit14 (LoROM) ou bit12 (HiROM) ; le code décode DR/SR par la parité d'octet (`off & 1`) et étend les deux registres sur tout $8000-$FFFF, si bien que le statut lu en $30C000/$007000 retombe sur le DR (bit RQM lu dans le DR, DRC/DRS faux, écritures en zone statut interprétées comme des écritures DR, lecture des octets bas/hauts non pilotée par A0 : `snes_dsp1_sr_read` alterne 0/octet à chaque lecture `snes_dsp1.c:841-847`) ; **divergent sur la fenêtre HiROM** : `dsp1_window` (`snes.c:548-556`) n'accepte que les banques $00-$0F/$80-$8F en $6000-$7FFF, alors que les cartes DSP-1 HiROM (SHVC-1K0N/1K1B) mappent **$00-$1F/$80-$9F** et les DSP1B **$00-$0F,$20-$2F/$80-$8F,$A0-$AF** (`fullsnes.txt` 10762–10782) ; les banques $10-$1F et $20-$2F ne répondent pas ; DRS togglé par mot dans la FSM au lieu d'après la référence (`fullsnes.txt` 10873–10877) | `dsp1_test` (LoROM banque $30, mais avec $308000/$308001 comme DR/SR **et l'alternance 0/état**, donc conforme à la mauvaise interprétation du code) ; **aucune ROM DSP-1 réelle** | **élevé pour les jeux DSP-1** (Super Mario Kart, Pilotwings, etc. : statut mal décodé, octets SR/DR décalés selon A0) | décoder SR par bit14 (LoROM) / bit12 (HiROM) et DR le reste de la fenêtre, lire l'octet bas/haut selon A0 (SR bas = bits7-0, SR haut = bits15-8 avec RQM bit7 ; DR bas/haut), accepter les banques HiROM $00-$1F/$80-$9F et $20-$2F/$A0-$AF, revoir DRS ; réécrire `dsp1_test` avec $30C000/$30C001 (statut) et $308000/$308001 (données), ajouter des tests HiROM ($00:6000 / $00:7000) et rejouer une ROM DSP-1 réelle |
| **DSP-2 / 3 / 4, ST010/ST011** (NEC uPD77C25/96050) : firmware utilisateur, 24 bits, ALU, flags, branchements, RAM/constantes, port DR/SR, RAM ST010 | `fullsnes.txt` 10698–11150 | `snes_upd.c:1-269`, `snes.c:717-725`, `973-997`, `snes_firmware.h` | partiel/isolé : cœur interprété d'après fullsnes, firmware jamais embarqué (fourni par `--firmware`, `$SNES_FIRMWARE`, nom à côté de l'image ou collé en fin de dump) ; timing 1 instruction/clock (7,6/11/15 MHz) ; ALU/opcodes non couverts par des tests exhaustifs ; DSP-3 et ST018 non émulés ; DSP-2/3/4 LoROM fenêtre `snes_upd_window` ($20-$3F/$A0-$BF, DSP4 $30-$3F) et ST010 $60-$67 + RAM $68-$6F à confirmer banc par banc ; pas de test ROM réelle | `upd_test` (petits programmes synthétiques) ; `extra_mappers_test` | moyen (jeux Dungeon Master, Top Gear 3000, SD Gundam GX, F1 Grand Prix, Super Air Diver 2, etc. dépendent du firmware fourni et des opcodes) | ajouter tests d'opcodes NEC exhaustifs et une validation sur ROM réelle/firmware ; vérifier fenêtres $60-$6F pour ST010/11 et miroirs |
| **SuperFX / GSU (GSU1/GSU2)** : 16 registres, SFR, pipeline, cache 512 o, buffers ROM/RAM, pixel cache/PLOT/RPIX, RAM 64 Kio, miroirs d'E/S | `fullsnes.txt` 9370–10450 | `snes_fx.c:1-851`, `snes.c:565-595`, `817-820`, `853-854`, `899-905` | partiel : sémantique d'instructions très complète ; **écarts** : (1) `snes_fx_reg_read` renvoie VCR=4 (GSU2) en dur (`snes_fx.c:691`) même pour GSU1/MC1 ; (2) fenêtre CPU de la RAM GSU limitée aux banques $70-$7F (et $00-$3F:$6000), **absente pour $F0-$F1** (`snes.c:582-588`) qui est le miroir RAM sur GSU1/GSU2 (`fullsnes.txt` 9460–9495) ; (3) miroirs d'E/S GSU2 $3300-$33FF renvoient 0 au lieu du miroir du bloc $3000 (le masque `off & 0x3FF` dans `snes.c:815`/`snes_fx.c:671` ne mappe que $3000-$32FF et $3400-$34FF) ; (4) les écritures de registres R0–R15 ne respectent pas le LATCH (écriture paire = mémorise seulement le latch, impaire = applique LSB latch + MSB data, `fullsnes.txt` 9650–9658) : `snes_fx_reg_write` écrit le low immédiatement et réutilise l'ancien low ; (5) horloge/cycles approximés, ROMBR/RAMBR et buffer latencies simplifiés ; pas de RAM de sauvegarde batterie GSU (SRAM d'extension $BD) traitée comme .srm (présente en `fx_ram` seulement) | `fx_test` (IWT/FROM/MULT/COLOR/PLOT/STOP + IRQ) ; Yoshi's Island Europe atteint le niveau 1 (comparé à l'œil, hors dépôt) ; **GSU1 non testé** | moyen (Star Fox, Stunt Race FX, Dirt Trax, Doom, Winter Gold, Yoshi ; accès $F0-$F1 ou miroir $3300, VCR) | corriger le mapping des fenêtres et le latch des registres ; lire VCR selon la carte/option ; ajouter des tests de miroirs $3300-$34FF, latch R14/R15, $F0:$0000 ; tester Star Fox (GSU1) |
| **SA-1** : second 65C816 ×3, bus I-RAM 2 Kio, BW-RAM 256 Kio, Super MMC, messages/IRQ/NMI, vecteurs CRV/CNV/CIV/SNV/SIV, maths 40 bits, DMA normal, conversion de caractères types 1/2, bitmap 2/4 bits | `fullsnes.txt` 8561–9300 | `snes_sa1.c:1-573`, `snes.c:801-807`, `861-864`, `887-893`, `1249` | partiel : protocole et bus bien couverts par tests synthétiques ; **absents** : timers H/V (TMC/CTR/HCNT/VCNT, IRQ timer) — les lectures HCR/VCR sont des approximations (`snes_sa1.c:342-348`) et les écritures $2210–$2215 sont ignorées ; contention et durée du DMA/des accès partagés ; carry-in arithmétique ; bitmap 8 bpp ; les 256 Kio de BW-RAM suffisent au matériel courant ; I-RAM/BW-RAM sauvées dans l'état | `sa1_test`, `sa1_dma_test`, `sa1_bitmap_test`, `sa1_conversion_test`, `sa1_coverage_test` ; **aucune ROM SA-1 réelle** | moyen (Kirby's Dream Land 3, Super Mario RPG, Marvelous, J. League, Kirby Super Star utilisent timers/IRQ) | implémenter les timers SA-1 (compteur H/V ou linéaire 9 bits + IRQ) ; cadencement DMA/contention ; tests dédiés ; valider sur ROM réelle |
| **S-DD1** : registres $4800/$4801 enable, banques $4804-$4807 (1 Mio), fenêtre $C0-$FF, flux Golomb/PEM, DMA à source fixe | `fullsnes.txt` 12970–13160 | `snes_sdd1.c:1-152`, `snes.c:624-631`, `790-793`, `840-850` | conforme (décompresseur réécrit le 23/12/2026, comparé à bsnes sur Star Ocean : 53 octets de VRAM différents à la trame 1800 ; 12 000 trames identiques sur Wram/VRAM/ARAM/OAM/CGRAM/registres) ; dépend du canal DMA actif/source fixe ; **aucun test Street Fighter Alpha 2** | `sdd1_test`, film Star Ocean 493M (hors dépôt, profil snes9x) | faible à moyen (jeu Star Ocean vérifié ; SFA2 non testé) | test synthétique du mode à source fixe et banques $4805/$4807 bit7 ; rejouer SFA2 |
| **SPC7110 (+ Epson RTC-4513)** : $4800 DCU, $4801-$480C, reader $4810-$481A, mult/div $4820-$482F, banques $4830-$4834, RAM SRAM, RTC | `fullsnes.txt` 13160–13490 | `snes_spc7110.c:1-287`, `snes.c:677-700`, `727-741` ; `snes_rtc.c:100-235` | partiel : décompression mode 0/1/2 conforme aux exemples de flux (`spc7110_stream_test`) mais **instantanée** (pas de busy), statut $480C bit7 non effacé à la lecture, banque $50 traitée comme lecture séquentielle de $4800 (`snes.c:678`) au lieu d'une mémoire adressable à l'offset $4805/$4806 en mode 02 ; offset $4805/$4806 appliqué en sautant des lignes dans le flux (`snes_spc7110.c:203-210`) ; multiplicateur/division signés, reset $482E ; RTC-4513 calendrier/registres conformes à la table mais sans horloge murale | `spc7110_stream_test`, `extra_mappers_test` ; **aucune ROM SPC7110 réelle** | faible à moyen (2-3 jeux : Far East of Eden Zero, Momotaro Dentetsu Happy, Super Power League 4) | implémenter la RAM $50 adressable (64 Kio) et le bit de statut, ou documenter le mode 00 ; tests de lecture aléatoire $50:xxxx |
| **OBC1** (Metal Combat) : ports $7FF0-$7FF7, tables d'objets dans SRAM 8 Kio, bases $1C00/$1800, index, bits partagés | `fullsnes.txt` 12907–12960 | `snes_obc1.c:1-53`, `snes.c:706-710`, `747-750`, `659-662` | conforme (base bit0 → $7C00/$7800, index 7 bits, 7FF4 lit l'octet entier et écrit 2 bits, mode ignoré comme la doc) | `extra_mappers_test` | faible (un seul jeu, aucune ROM réelle) | test d'écriture/lecture des 4 champs et des tables |
| **Cx4** (Mega Man X2/X3) : processeur HG51B169 24 bits, 3 Kio RAM, ROM de constantes, DMA, opcodes | `fullsnes.txt` 10430–10700 | `snes_cx4.c:1-260`, `snes_cx4_rom.inc`, `snes.c:711-716`, `751-755` | partiel : interpréteur complet d'après fullsnes, ROM de constantes générée par `tools/snes_cx4_rom.py` ; certaines opcodes laissés NOP faute de doc ; timing 1 instr/20 MHz approximé ; pas de ROM réelle testée (Mega Man X2/X3 absents) | `cx4_test` | faible à moyen (2 jeux) | tests sur ROM réelle ; vérifier opcodes inconnus et fenêtre des registres/port $7F40-$7FAF |
| **S-RTC** (Daikaijuu Monogatari II) : $2800 lecture / $2801 écriture, protocole 0Eh/04h/0Dh, 13 chiffres BCD | `fullsnes.txt` 13806–13880 | `snes_rtc.c:28-99`, `snes.c:742-746` | conforme au protocole décrit ; date initiale fixe 2000-01-01, avance avec l'horloge machine, pas d'heure murale ni persistance | `extra_mappers_test` | faible | — |
| **ST018** | `fullsnes.txt` 10730–10760 | `snes_header.h:120-126`, `snes.c:988`, `snes_firmware.h:19` | absent (signalé à l'exécution, aucune émulation) | aucun | faible (jeu japonais isolé) | — |
| **BS-X, Sufami Turbo, Satellaview, multitap, souris, Super Scope, Justifier** | `docs/SNES.fr.md` | absents | absent (assumé) | aucun | faible selon usage | — |

---

## 8. Sauvegardes et états

Références : `w_Save_file_formats.txt` (SRM = dump linéaire de la SRAM batterie, taille donnée par l'en-tête ; savestates non standardisés) ; `fullsnes.txt` 397–411, 8510–8518, 13241–13490, 13806–13880.

| Élément | Référence | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| SRAM batterie en mémoire (fenêtres LoROM/HiROM, miroirs selon taille déclarée, drapeau `sram_dirty`) | `fullsnes.txt` 397–411 | `snes.c:529-544`, `824-829`, `909-916` ; `snes.h:347-349` | partiel (fenêtres LoROM fantômes et tailles 64/128 Kio : voir §7.1–7.2) ; `sram_dirty` positionné mais jamais exploité | `snes_runtime` bus/SRAM, `sdd1_test` | moyen | corriger les fenêtres ; agrandir la SRAM à 128 Kio |
| **Persistance `.srm` sur disque** (harnais, fenêtre PC, player) | `w_Save_file_formats.txt` (« Emulators generally save SRM files automatically… ») | `snes_host.c:243-260` (aucune option `--sram`/`--load-sram`), `snes_pc.c` (aucun chargement/sauvegarde de SRAM), `player/machines/snes.c` (aucun I/O sauvegarde), `snes.c:1668-1683` (l'état contient la SRAM mais pas de fichier `.srm`) | **absent** : toute progression batterie est perdue à la fermeture ; le harnais imprime seulement `sram_dirty` | aucun test de persistance | **élevé pour l'usage émulateur** (sauvegardes de jeu), nul pour les tests de cœur | ajouter dans le harnais `--sram FICHIER` (lecture au démarrage, écriture si `sram_dirty` ou à la fin), dans la fenêtre PC le chargement/écriture `<rom>.srm` dans le même dossier que la ROM (ou dossier de config), dans le player l'équivalent M0Machine ; gérer la taille réelle de l'en-tête et les 512 octets de copier ; tests : ROM synthétique qui écrit en SRAM, relance, relecture ; aller-retour fichier ↔ octets |
| États de sauvegarde complets (CPU, WRAM, VRAM/CGRAM/OAM, APU, DSP, tous coprocesseurs, RTC, SRAM, ring, options) | `docs/platform/snes/RECOMPILATION.fr.md`; code | `snes.c:1668-1683` (`snes_state_io`, `snes_t` entier sauf pointeurs hôtes) ; `memscan/src/mach/snes_machine.c:436-456` (`save`/`load`, `sizeof machine + sizeof input`, pointeurs exclus) | conforme sur le principe ; l'état contient aussi les buffers hôtes (écran, ring audio) et les options de compatibilité ; pas de numéro de version interne au flux (m0_state_io gère la structure) | `snes_machine_dsy4`, `test_pc_target.py` (états) | faible | ajouter un test aller-retour d'état sur une machine active (APU + HDMA + PPU en cours de trame) |
| Horloges RTC : S-RTC et RTC-4513, dates de départ fixes (2000-01-01 / 1995-01-01), avance sur horloge maître machine | `fullsnes.txt` 13241–13490, 13806–13880 | `snes_rtc.c:44-58`, `106-116`, `224-234` | partiel : la logique de calendrier/BCD et le protocole sont là ; **pas d'horloge murale** ni de sauvegarde de l'heure entre sessions ; l'heure de départ est inventée (déterministe pour les replays, faux pour un joueur) ; `MASTER_HZ` constant NTSC même en PAL | `extra_mappers_test` (calendrier synthétique) | faible à moyen pour les deux jeux concernés | en mode interactif, initialiser depuis l'heure système et persister le décalage dans un fichier aux côtés du `.srm` ; garder le mode déterministe pour les films ; test PAL/année bissextile |
| `sram_dirty` et `snes_reset` : SRAM conservée au reset chaud | `fullsnes.txt` ; `w_Save_file_formats.txt` | `snes.c:921-1014`, `1072-1150` ; `warm_reset_test` | conforme (reset ne touche pas `sram`, sauf `snes_init` qui la remet à zéro) | `warm_reset_test` | nul | — |

---

## 9. Hôtes, fenêtre, deepeel, tests et documentation

| Élément | Référence / attente | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| Harnais `snes_host` : ROM, `--frames`, `--input`/`--input2`, `--capture` PPM 256×224, `--wav` 32000 Hz stéréo, `--interp`, `--coverage`, `--vram`, `--wram`, `--ppu` | `docs/SNES.fr.md` | `snes_host.c:243-436`, `snes_hash.h` | conforme ; pas de `--sram` (voir §8) ; la cadence n'est pas limitée (headless) | `test_snes_e2e.py`, `test_snes_recomp.py`, `test_snes_port.py` | faible | ajouter option SRAM |
| Fenêtre PC (`snes_pc.c`) : clavier/manette, SDL2, Vulkan optionnel, `--ppm`, `--wav`, `--input`, états | `docs/SNES.fr.md`, `VULKAN.fr.md` | `snes_pc.c:1-239` | conforme ; **rythme fixe NTSC 60,0988 Hz** (`snes_pc.c:129`, `177-181`) même pour une ROM PAL (312 lignes/frame, 50 Hz) : la ROM PAL tourne ~20 % trop vite et l'audio 32000 Hz est joué à la mauvaise cadence | aucun test PAL | faible à moyen (ROMs PAL : jeu accéléré, musique aiguë) | lire `machine.pal`/destination de l'en-tête et choisir 50,0 Hz (ou la fréquence calculée 21,28137 MHz / (312×1364)) ; test d'une fixture PAL |
| Player `player/machines/snes.c` : `load` limite la ROM à 8 Mio, mappe les boutons, `audio()` draine le ring | `player/machines/snes.c:9-59` | conforme ; ne charge pas de SRAM ; `state_io` complet | aucun test dédié ici | faible | — |
| Générateur (`generator.cpp`) : carte, SRAM, copies des sources, options `SNES_NATIVE`, `SNES_PORT`, assembleur `m0romsim` (coût hors sujet), `cartridge.cpp` | `docs/SNES.fr.md` | `generator.cpp:99-386`, `cartridge.cpp:12-75` | conforme ; `cartridge.cpp` ne connaît pas ExHiROM ; les macros 65C816 héritent des écarts §2 | `test_snes_recomp.py`, `test_snes_port.py` | faible | aligner `cartridge.cpp` |
| `memscan` / deepeel : domaines DSY4 complets (wram, vram, aram, oam, cgram, sram, scpu_regs, smp/dsp/ppu/dma/io/mapper_state, états et tous coprocesseurs), entrées/sorties historiques, reprise, films SMV/LSMV/BK2 | `memscan/docs/platform/snes/*.md` | `memscan/src/mach/snes_machine.c:1-868`, `src/platform/snes/movie.c:1-163`, `src/profiles/snes.c` | conforme sur la déclaration et la lecture des films ; noter que le chemin matériel de deepeel met `spc_ports_in_ram = 1` alors que le harnais m0boy le laisse à 0 (écart hôte, cf. §6.1) ; le profil snes9x isole ses quirks (`s9x_idle_skip`, `mdma_bulk`, `spc_clock_hz`, `onecycle`, etc.) ; `snes_machine.c:436-456` sérialise `machine` + `input` sans les pointeurs hôtes | `snes_machine_dsy4`, `test_snes_machine.c` | faible pour deepeel, moyen pour la cohérence hôte | aligner `spc_ports_in_ram` sur le matériel dans les deux chemins ; ajouter un test harnais == machine deepeel sur une fixture SPC qui écrit $F4 |
| Documentation interne (`docs/SNES.fr.md`, `SNES_STATUS`, `MATERIEL.fr.md`, `MAPPERS.fr.md`) | — | — | fidèle sur les limites connues (sortie 256, entrelacement, mid-line, coprocesseurs sans ROM réelle, ExHiROM non validé, .srm non mentionné) ; deux affirmations sont **contredites par la référence** : « LoROM : banques $40-$7D miroirs de $00-$3D » (§7.1) et « DSP-1 LoROM banques $30-$3F, HiROM $00-$0F » (fenêtre HiROM incomplète et décodage DR/SR par parité d'octet au lieu de bit14/bit12, §7.3) ; la note sur le plateau S-DD1 (53 octets de VRAM vs bsnes) est une comparaison à un émulateur, pas à une console, ce qui est dit | — | — | mettre à jour la doc après corrections |
| Couverture de tests existante (pour mémoire) | — | `tests/test_snes_runtime.c` (35 fonctions : bus/SRAM/en-têtes, interruptions VM/NAT, WAI/STP, DMA/HDMA, IRQ H/V, vitesse, opcodes/cpu_index/direct_page, muldiv, DSP-1/FX/SA-1/S-DD1/SPC7110/Cx4/uPD/OBC1/RTC, fenêtres/math/mosaïque, modes 3/2/7/5, APU/SPC/IPL, compteurs, sinks) ; `tests/test_snes_recomp.py` (256×8) ; `tests/test_snes_e2e.py` ; `tests/test_snes_port.py` ; `memscan/tests/test_snes_machine.c` | solide pour le contrat interne et les fixtures synthétiques ; **aucun** test des écarts listés ci-dessous (LoROM >2 Mio, ExHiROM $80-$BF, WRIO reset, luminosité, demi-teinte backdrop, SBC BCD V, JML [abs] page, auto-joy busy, SRAM .srm, DSP-1 cartographie DR/SR et fenêtres HiROM, GSU latch/miroirs, SA-1 timers) | — | — | voir tests proposés dans chaque section et §10 |

---

## 10. Écarts classés par impact

### Impact élevé

1. **LoROM : masque de banque `& 0x3F` au lieu de `& 0x7F`** (`snes.c:88-95`, `640-650` ; `snes_cpu.c:1590-1606` ; `emitter.cpp:354-370`) — les banques $40-$7D et $C0-$FF sont repliées sur les 2 premiers Mio ; toute cartouche LoROM de plus de 2 Mio (Super Metroid, Donkey Kong Country…) lit les mauvaises données au-delà de $1FFFFF ; en dessous, $40-$7D:$8000+ renvoie la ROM au lieu de l'open bus. Correction S (remplacer 0x3F par 0x7F aux quatre endroits + tests 4 Mio interpréteur/natif).
2. **Aucune sauvegarde batterie `.srm` sur disque** (harnais, fenêtre PC, player) — progression perdue à la fermeture ; s'ajoute l'absence des tailles 64/128 Kio (`snes_header.h:17-19`, `snes.h:347`). Impact élevé pour l'usage émulateur ; correction M (E/S fichier + dimensionnement SRAM + tests de relance).

### Impact moyen

3. **DSP-1 : décodage DR/SR faux et fenêtre HiROM incomplète** (`snes.c:548-556`, `821-823`, `906-908` ; `snes_dsp1.c:841-847`) — DR attendu en $8000-$BFFF (LoROM) / $6000-$6FFF (HiROM) et SR en $C000-$FFFF / $7000-$7FFF (sélection par bit14/bit12), pas par parité d'octet ; le test `dsp1_test` ($308000/$308001) valide la mauvaise cartographie ; banques HiROM $10-$1F et $20-$2F absentes. Impact élevé pour les jeux DSP-1 (Super Mario Kart, Pilotwings…), aucun test ROM réelle. Correction S/M + tests de cartographie + validation ROM.
4. **ExHiROM : banques $80-$BF envoyées dans la mauvaise moitié** (`snes.c:90-92`, `emitter.cpp:364-365`, `snes_cpu.c:1598-1600`) — $80-$BF doivent être le miroir rapide de $C0-$FF. Correction S + test synthétique 8 Mio.
5. **WRIO non initialisé à $FF au reset** (`snes.c:1072-1150`, `snes_ppu.c:173`, `225`) — $2137 ne verrouille pas les compteurs et $213F bit6 est faux avant toute écriture de $4201. Correction S + test.
6. **Luminosité INIDISP en N/15 au lieu de (N+1)/16** (`snes_ppu.c:1096-1103`, `snes_ppu.comp`) — rampe de fondu décalée (surtout N=1). Correction S + test des 16 niveaux + mise à jour du test `window_math_test`.
7. **Demi-teinte refusée sur backdrop principal en mode couleur fixe** (`snes_ppu.c:1039`, `1063-1065`, `snes_ppu.comp`) — comportement Snes9x appliqué au cœur matériel, contraire à `fullsnes.txt` 1661–1664 ; le test `window_math_test` le verrouille. Correction S + test.
8. **SRAM LoROM fantôme en $00-$3F/$80-$BF:$6000-$7FFF et ROM/Open bus erroné en $6000-$7FFF** (`snes.c:529-534`, `852-860`) — zone Expansion détournée ; lire la ROM ou la SRAM au lieu de l'open bus. Correction S + test.
9. **SA-1 : timers H/V et IRQ timer absents, DMA/contention non cadencés** (`snes_sa1.c:6`, `216-245`, `342-348`) — plusieurs jeux SA-1 utilisent le timer. Correction M + tests + validation ROM.
10. **SuperFX : VCR figé à GSU2 (4), fenêtre CPU $F0-$F1 absente, miroir $3300-$33FF faux, latch R0–R15 non respecté** (`snes_fx.c:671-752`, `snes.c:582-588`, `815`) — impact sur Star Fox/GSU1 et les accès par miroirs ; s'ajoute l'absence de sauvegarde batterie de la RAM GSU. Correction M + tests + Star Fox.
11. **SPC700 : écritures $F4-$F7 non répercutées en A-RAM dans le harnais m0boy** (contrairement à fullsnes 2105 et au chemin matériel de deepeel) (`snes_smp.c:170-183`, `memscan/src/mach/snes_machine.c:827`) — incohérence hôte/deepeel et écart matériel. Correction S + test aligné.
12. **Auto-joypad : valeurs publiées dès le début du VBlank** au lieu de la fin de l'auto-lecture (~3 lignes) et bus non « sale » pendant busy (`snes.c:1387-1402`, `1422`). Correction S + tests aux lignes 225/227/228.
13. **PPU : sortie 256 (hi-res 512 moyennée), entrelacement une seule trame, overscan 224 lignes sur 239, pas de changements de registres en cours de ligne** (limites documentées, `snes_ppu.c:1-10`, `1139-1199`, `snes.c:1426-1435`) — impact visuel réel sur jeux hi-res/entrelacés/effets raster. Correction L pour la sortie 512/rendu par dot ; M pour l'overscan et la seconde trame.
14. **DMA : source MMIO non filtrée, alignement d'atterrissage approximatif, HDMA réactivé en cours de trame non modélisé** (`snes_ppu.c:298-305`, `snes_cpu.c:351-413`, `snes_ppu.c:573-621`). Correction M + tests/trace de référence.
15. **SPC7110 : banque $50 non adressable (lecture séquentielle de $4800) et statut $480C non effacé** (`snes.c:678`, `snes_spc7110.c:249-262`) — jeux SPC7110 en mode 02. Correction M + test.
16. **SBC décimal 8 bits : drapeau V non mis à jour** (`snes_cpu.c:568-577`, `snes_gen.h:214-228`) — correction S, test BCD 8/16.
17. **Reset incomplet des registres PPU/DMA/I/O** ($2100 forced blank, $43x0-$43xB à $FF, etc.) et rechargement OAMADD en sortie de forced blank sur la ligne 225 (`snes.c:1072-1150`, `921-1014`, `snes_ppu.c:61-63`, `97-102`) — impact sur les jeux qui se reposent sur les valeurs de reset ou le reset chaud. Correction S/M.

### Impact faible

18. `JML [abs]` ($DC) sans repli de page (`snes_cpu.c:1371-1376`, `emitter.cpp:1180-1185`) — écart documenté par fullsnes 30535–30537.
19. `long,X`/`long,Y` 8 bits sans masque 24 bits (`snes_cpu.c:519-520`, formes `967-988`).
20. `$43xF` non miroir de `$43xB`, `$43xC-E` non open bus (`snes.c:316`, `428`).
21. `$2134-$2136` MPY figé en mode 7 pendant le dessin (`snes_ppu.c:199-206`).
22. H-IRQ/V-IRQ et GSU/SA-1 IRQ aux frontières approximatives (`snes.c:1187-1276`, `1424-1594` ; `snes_fx.c:279-287`).
23. Fenêtre PC à cadence NTSC fixe pour ROMs PAL (`snes_pc.c:129`, `177-181`).
24. Ligne RTC sans heure murale ni persistance, constante `MASTER_HZ` NTSC en PAL (`snes_rtc.c:44-58`, `106-116`, `224-234`).
25. Délais de calcul multiplication/division CPU non modélisés (`snes.c:461-475`).
26. `$00F0 TEST` SPC700 absent (lu/écrit comme RAM au lieu de 0x0A/fonctions) (`snes_smp.c:114-123`, `170-211`).
27. Fenêtres/fonctionnalités non supportées assumées : multitap, souris, Super Scope, Justifier, BS-X, Sufami Turbo, ST018 (`snes.c:418-419`, `snes_header.h:120-126`).
28. `cartridge.cpp` ignore ExHiROM pour le titre/mapper (`cartridge.cpp:12-75`).
29. Mosaïque verticale ancrée sur la ligne écran et non la ligne 0 masquée (non vérifié, à confirmer par comparaison).
30. `DSP-1`/`SPC7110`/`OBC1`/`Cx4`/`NEC`/RTC : tests synthétiques seulement, aucune ROM réelle rejouée ; pas de preuve au-delà des fixtures. Le cas DSP-1 montre le risque : la cartographie DR/SR du test synthétique ne correspond pas à la référence (`w_DSP-1.txt`).

---

## 11. Ce qui n'a pas été couvert

- **Aucune exécution** : ni test compilé/exécuté, ni jeu, ni BIOS, ni fenêtre ; les statuts reposent sur la lecture du code et les tests existants déclarés dans les sources/docs. Les tests `snes_runtime`, `snes_recompilation_total`, `snes_native_end_to_end`, `snes_port_end_to_end`, `snes_vulkan`, `snes_machine_dsy4` n'ont pas été relancés pendant cet audit.
- **Pas de comparaison à une console réelle** ni à une trace matérielle cycle par cycle ; les seules références sont les documents publics listés en §1.1 et les notes internes. Les comparaisons à bsnes/Snes9x citées par la doc projet sont des observations de l'outil, pas des mesures matérielles.
- **65C816** : matrice de cycles non confrontée exhaustivement à la fiche WDC (seuls les cas représentatifs et les notes ont été recalculés) ; comportement exact des redirections/ABORTB (non utilisé sur SNES) non traité ; décimal 16 bits non testé exhaustivement ; `JML [abs]` à cheval sur une page non tranché sur WDC (seule la note fullsnes est citée) ; accès 16 bits à cheval sur une banque dans tous les modes d'adressage non vérifié un par un.
- **PPU** : rendu par dot, changements de registres en cours de ligne, effets raster hors HDMA, largeur 512 réelle, trame impaire entrelacée, overscan complet, accès VRAM/CGRAM/OAM pendant le rendu, latch lightgun, position exacte des compteurs H/V à toutes les lignes, mosaïque verticale, priorités de sous-écran en math couleur (priorité relative main/sub non modélisée et discutée par fullsnes lui-même), timing exact des frontières H/V, comportement de `$213B`/`$213C` en open bus.
- **APU** : comparaison bit à bit de la sortie S-DSP avec une référence (BRR, filtres, gaussien, ADSR/GAIN, écho/FIR/EDL, bruit, PMON) ; table de cycles SPC700 comparée seulement par échantillonnage (la doc projet avoue ne pas l'avoir comparée à une machine) ; DIV SPC X=0 ; comportement des waitstates TEST ; jitter d'horloge APU/CPU ; exactitude du modèle de dette/yield non confrontée à une machine ; débordement du ring audio.
- **DMA/HDMA** : alignement exact du DMA lancé en cours de ligne, préfetch opcode, réactivation HDMA en cours de trame (cas 2 de fullsnes), HDMA en VBlank, conflits DMA/HDMA, timings des coprocesseurs (DSP-1/NEC/SA-1) non modélisés.
- **Cartouches/coprocesseurs** : aucune ROM réelle DSP-1/2/3/4, SuperFX GSU1, SA-1, SPC7110+RTC, OBC1, Cx4, ST010/ST011, S-RTC, S-DD1 (SFA2), ExHiROM ; cartes exotiques (BigLoROM/SpecialLoROM, miroirs SRAM variables selon PCB, 64/128 Kio, FastROM + save), en-têtes étendus/early extended, checksum ; ST018, BS-X, Sufami Turbo, Satellaview, MSU1, multitap, souris, Super Scope, Justifier.
- **Sauvegardes** : pas de test de persistance .srm (fonction inexistante), pas de test de reprise d'état avec RTC, pas de format de sauvegarde alternatif.
- **Hôtes** : pas de test de la fenêtre PC en PAL, pas de test de charge/underrun audio, pas de vérification du shader sur GPU réel (seulement lavapipe selon la doc projet), pas de test de `--rom-trace-out`/`m0romsim` au-delà de ce que dit la doc, pas d'audit ligne à ligne de `m0_state_io.h`, `pc_frontend`, `snes_capture`/`m0_vcapture` au-delà de leur usage SNES.
- **Documentation** : les notes internes n'ont pas été vérifiées exhaustivement ; deux affirmations contredites par la référence sont signalées (§9). Certaines valeurs de reset ou subtilités (ENDX au reset, flag de latch $213F quand WRIO.7=0, ordre exact du latch `BG_old`/`M7_old` en écritures entrelacées, cas 2 HDMA) restent **non vérifiées** faute de document ou de test matériel.

---

*Fin du rapport. Aucun fichier de code n'a été modifié ; seuls `./rapports/snes.md` et les documents publics téléchargés dans `./refs/snes/` ont été écrits.*


