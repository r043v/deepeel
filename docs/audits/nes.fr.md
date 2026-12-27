> Audit par DeepSeek (27/12/2026), **pas encore contre-vérifié** : revérifier avant de corriger.

# Audit de fidélité — NES / Famicom (2A03 + 2C02)

Audit statique du cœur NES présent dans `./m0boy` (`targets/nes/runtime`, `targets/nes/video`,
`targets/nes/host`, `targets/nes/platform`, traduction `recompiler/src/cpu/m6502`,
`recompiler/src/system/nes`, `player/machines/nes.c`) et dans `./memscan`
(`src/mach/nesmach.c`, `src/mach/nes_machine.c`, `src/platform/nes`, `src/profiles/nes.c`,
`src/cpu/m6502`). Aucun code n'a été modifié, aucun jeu ni BIOS n'a été exécuté, aucune fenêtre
n'a été ouverte, aucun code d'émulateur tiers n'a été copié.

Date de l'audit : 27/12/2026.

## 1. Périmètre, méthode et références

### 1.1 Documents de référence utilisés

La documentation matérielle présente dans le dépôt est limitée à des notes d'ingénierie
(`m0boy/docs/platform/nes/RECOMPILATION.fr.md`, `VULKAN.fr.md`,
`memscan/docs/platform/nes/COUVERTURE.fr.md`, `HISTORIQUE.fr.md`, `JOURNAL.fr.md`,
`memscan/docs/COMPATIBILITE-EMULATEURS.fr.md`). Ces notes décrivent l'outil et ses mesures ;
elles ne constituent pas une référence matérielle et sont citées comme telles.

Les documents techniques publics téléchargés dans `./refs/nes/` (User-Agent générique
`Mozilla/5.0 (X11; Linux x86_64) audit-doc-fetch/1.0`) sont les pages de la **NESdev Wiki**
(archive HTML et transcription texte `*.txt`). Les sections citées ci-dessous renvoient à ces
fichiers :

| Fichier `refs/nes/` | Sujets utilisés |
|---|---|
| `CPU.txt` | fréquences NTSC/PAL, absence de mode décimal du 2A03 |
| `CPU_addressing_modes.txt` | modes d'adressage, cycles, pénalité de franchissement de page |
| `CPU_unofficial_opcodes.txt` | table complète des opcodes non officiels, jeux concernés |
| `CPU_interrupts.txt` | NMI sur front, IRQ sur niveau, séquence BRK/NMI/IRQ, hijacking, délai CLI/SEI/PLP |
| `CPU_power_up_state.txt` | état CPU/APU/RAM à l'allumage et au reset |
| `CPU_registers.txt`, `CPU_status_flag_behavior.txt` | registres, rôle des drapeaux, B à l'empilement |
| `PPU_registers.txt` | `$2000`–`$2007`, `$4014`, open bus, lecture palette, NMI immédiat |
| `PPU_scrolling.txt` | modèle `v`/`t`/`x`/`w`, incréments, copies, `$2007` pendant rendu |
| `PPU_rendering.txt` | lignes/dots, régions, priorité, rendu désactivé, PAL |
| `PPU_frame_timing.txt` | trame paire/impaire, alignement CPU/PPU, timing VBL et NMI |
| `PPU_OAM.txt` | OAM, Y décalé d'une ligne, attributs, sprite 0, DMA |
| `PPU_sprite_evaluation.txt` | évaluation des 8 sprites, bug de débordement |
| `PPU_sprite_priority.txt` | priorité : indice OAM le plus bas devant, quirk arrière-plan |
| `PPU_power_up_state.txt` | valeurs et écritures ignorées après allumage/reset |
| `PPU_palettes.txt` | palette, miroirs, gris/emphasis |
| `APU.txt` | canaux, registres, conditions de sortie, mixeur, frame counter |
| `APU_Pulse.txt`, `APU_Sweep.txt`, `APU_Envelope.txt`, `APU_Triangle.txt`, `APU_Noise.txt`, `APU_Length_Counter.txt` | détail des unités |
| `APU_Frame_Counter.txt` | modes 4/5 pas, cadence, IRQ de trame |
| `APU_DMC.txt` | DMC, DMA, IRQ, tableau des périodes |
| `APU_Mixer.txt` | formule non linéaire et filtres |
| `DMA.txt` | cadence get/put, OAM DMA 513/514 cycles, DMC DMA, conflits |
| `Controller_reading.txt`, `Standard_controller.txt` | `$4016/$4017`, strobe, 8 bits puis 1, open bus, conflit DMC |
| `INES.txt`, `NES_2.0.html` | en-tête iNES/NES 2.0, trainer, miroir, TV system |
| `UxROM.txt`, `CNROM.txt`, `AxROM.txt`, `GxROM.txt`, `Color_Dreams.txt`, `Camerica.txt`, `MMC1.txt`, `MMC3.txt`, `MMC5.txt` | cartes déclarées |

Quand un point n'est pas couvert par ces documents, la mention
« **d'après mes connaissances, non vérifié** » est utilisée.

### 1.2 Avertissement de méthode

Les numéros de bits ont été recalculés à partir des macros et des masques du code, pas
seulement des commentaires. En particulier, la largeur du flux de pixels du PPU a été
revérifiée : le flux fait 33 tuiles × 8 = 264 pixels (`ppu.c:383`, `ppu.c:677`), le pixel
écran `c` est au flux `c + x` (`ppu.h:57-60`, `ppu.c:705-741`), et les hôtes comme le
renderer panneau lisent bien `pixels[x + machine.ppu.x]` (`nes_host.c:54-56`,
`nes_main.cpp:101-108`) et `ROW_AT(ppu->x + px)` (`ppu.c:411-412`, `ppu.c:423`,
`ppu.c:461-465`). **Aucune divergence de largeur n'a été trouvée** ; les tests
`panel_rows`/`out_mismatch=0`/`hit_mismatch=0` (`test_nes_e2e.py:302-306`)
couvrent ce point sur les fixtures.

### 1.3 Synthèse

Le cœur utilise un interpréteur 6502 commun (`targets/nes/runtime/6502.c`) et un PPU
événementiel par ligne (`ppu.c`), avec un APU échantillonné (`apu.c`). `m0boy` génère des
projets pour NROM (0) et UxROM (2) uniquement ; `memscan` ajoute une passerelle pour
douze cartes (0, 1, 2, 3, 4, 5, 7, 11, 66, 71, 94, 180) avec des fenêtres PRG/CHR composées.
Le cœur 6502 de `memscan/src/cpu/m6502` est un exécuteur/décodeur séparé, utilisé par les
tests et le désassembleur, pas par la machine NES d'exploration (qui utilise le runtime
`m0boy`).

| Poste | État général |
|---|---|
| 6502 officiel | conforme pour la sémantique et les cycles ; quelques écarts sur BRK, le reset, le délai d'IRQ après CLI/PLP et la granularité des interruptions |
| 6502 non officiel | divergent/absent dans le runtime exécuté (`m0boy`) ; partiellement implémenté dans le cœur `memscan/src/cpu/m6502` (non branché) |
| DMA OAM | conforme pour le principe, partiel pour le timing (513 fixe, 513/514 matériel ; pas de conflit DMC) |
| DMA DMC | absent (pas de DMC, pas de DMA DMC, pas d'IRQ DMC) |
| PPU registres | partiel/divergent : `$2002` sans débordement, `$2007` palette mal lue, open bus partiel, gris/emphasis absents |
| PPU défilement | loopy `v`/`t`/`x`/`w` conforme au niveau ligne ; effets intra-ligne et timing par dot absents |
| PPU sprite 0 | présent et testé ; priorité des sprites inversée (indice OAM le plus haut gagne) — écart majeur |
| PPU débordement | absent (bit 5 jamais levé) |
| PPU temps par ligne, NTSC/PAL | NTSC 262×341 lignes approximé par lignes entières ; PAL absent ; trame impaire non sautée ; NMI/VBL décalés d'environ une ligne |
| APU canaux | pulse/triangle/bruit partiels avec plusieurs bugs audibles (enveloppe, sweep, bruit, triangle) ; DMC absent |
| APU compteur de trame / IRQ | `$4017` ignoré, IRQ de trame absente, mode 5 pas absent |
| Entrées | lecture standard conforme pour 8 bits + 1 ; manque open bus `$40`/`$41`, conflit DMC, Famicom expansion/micro |
| Mappers | NROM/UxROM natifs ; 12 cartes côté pont `memscan` avec limites (miroir, IRQ MMC3 approximée, MMC5 sous-ensemble) ; pas de bus conflicts, pas de miroir piloté par mapper, pas de trainer dans le générateur |
| Sauvegardes | états de sauvegarde en mémoire/fichier présents ; **sauvegarde batterie (SRAM `.sav`) absente** |

Les sections suivantes détaillent chaque élément avec la référence, le code, le statut, le
test existant, l'impact et la correction proposée.

---

## 2. CPU 6502 2A03

Référence générale : `CPU.txt` (fréquences : NTSC 1,789773 MHz, PAL 1,662607 MHz ; pas de
mode décimal), `CPU_addressing_modes.txt`, `CPU_interrupts.txt`,
`CPU_power_up_state.txt`, `CPU_unofficial_opcodes.txt`, `CPU_status_flag_behavior.txt`.
Le 2A03/2A07 exécute le même jeu d'opcodes non officiels (`CPU.txt`, section Notes).

### 2.1 État des registres, reset, pile

| Élément | Référence (document, section) | Code | Statut | Test existant | Impact | Correction et test |
|---|---|---|---|---|---|---|
| Registres A/X/Y, S, PC, P, vector reset | `CPU_power_up_state.txt` §CPU : à l'allumage A=X=Y=0, S=`$FD`, PC=`($FFFC)`, C=Z=D=V=N=0, I=1 ; **après reset** A/X/Y inchangés, S = S−3, I=1, autres drapeaux inchangés | `6502.c:138-147` : remet A=X=Y=0, S=`$FD`, P=`I\|U`, PC=reset, `cycles=7` dans tous les cas | **divergent** (reset logiciel) | `test_nes_e2e.py` (reset initial seulement), `test_nes_cpu.c:159-186` (NMI/IRQ, pas reset) | faible (le reset menu de `nes_main.cpp:173-175` réinitialise tout ; peu de jeux lisent A/X/Y après reset) | `6502.c:138` : séparer allumage et reset, ou conserver A/X/Y/P et faire `S -= 3` ; test unitaire reset après avoir modifié A/X/Y/S/P. Effort S |
| Pile `$0100-$01FF` | `CPU_registers.txt` §Stack Pointer | `6502.c:76-77` `push`/`pop` sur `ram_[0x100\|s]` ; S décrémenté après push, incrémenté avant pop | conforme | exercé par `test_nes_e2e.py` (JSR/PHA/PLA) | nul | — |
| Drapeaux `P` : N V U B D I Z C | `CPU_status_flag_behavior.txt` §Flags ; B n'existe pas physiquement, poussé à 1 par PHP/BRK, 0 par NMI/IRQ | `6502.h:37-45` ; `6502.c:120-135` pousse `P\|U\|(brk?B:0)` ; `PLP` `6502.c:470` et `RTI` `6502.c:447` font `(pop & ~B)\|U` ; `PHP` `6502.c:468` pousse `P\|B\|U` | conforme | `test_nes_e2e.py` (PHP/PLP) ; pas de test B poussé par NMI/IRQ/BRK | nul | — |
| Drapeau D | `CPU.txt` (2A03 sans décimal) ; `CPU_status_flag_behavior.txt` §D : D existe, modifiable, sans effet | `6502.c:458-459` SED/CLD modifient D ; `nes_adc`/`nes_sbc` (`nes_native.h:42-51`) ignorent D | conforme (2A03) | `test_nes_e2e.py` EXERCISE (SED puis ADC #1) | nul | — |

### 2.2 Modes d'adressage

| Mode | Référence (`CPU_addressing_modes.txt`) | Code | Statut | Test existant | Impact | Correction et test |
|---|---|---|---|---|---|---|
| Immédiat, zéro page, zéro page X/Y (repli `$FF→$00`) | §Indexed addressing : `(arg + X) % 256` ; cycles 2/3/4 | `6502.c:90-92` `A_ZP`, `A_ZPX`, `A_ZPY` avec cast `uint8_t` | conforme | `test_nes_e2e.py` EXERCISE (`ldx $10`, `sta $0300,x`, etc.) | nul | — |
| Absolu, absolu X/Y, pénalité de page sur lecture | §Indexed addressing : `4+` si page franchie en lecture ; toujours 5 pour les stores | `6502.c:93`, `6502.c:98-99` `CROSS` ; lectures `6502.c:261-279`, `299-316`, `322-362` ; stores `6502.c:284-287` à 5 cycles | conforme | `test_nes_e2e.py` (lectures `table,x` et `$0300,y`) ; `test_nes_cpu.c:190-207` (modèle `memscan` seulement) | nul | — |
| Indirect X `(d,x)` | §Indexed addressing : pointeur zéro page replié `(arg+X+1)%256`, 6 cycles | `6502.c:94-95` `A_IZX` avec `(b_+1)&0xFF` | conforme | `test_nes_e2e.py` (`lda ($22,x)`) | nul | — |
| Indirect Y `(d),y` | §Indexed addressing : `PEEK(arg)+PEEK((arg+1)%256)*256+Y`, 5+ | `6502.c:96-97` `A_IZY`, `6502.c:157` cycle via `CROSS` | conforme | `test_nes_e2e.py` (`lda ($20),y`, `sta ($20),y`) | nul | — |
| Absolu indirect `JMP (a)` avec alias de page | `CPU_interrupts.txt` / usage 6502 : octet haut lu à `(ptr & 0xFF00) \| ((ptr+1)&0xFF)` | `6502.c:436-440` ; émetteur `emitter.cpp:564-570` | conforme | `test_nes_cpu.c:143-150` teste le cœur `memscan`, pas le runtime `m0boy` ; aucun test runtime | faible (surtout tests) | ajouter un test runtime `m0boy` avec pointeur en `$xxFF`. Effort S |

### 2.3 Instructions officielles, famille par famille

La table de `6502.c` couvre les 151 opcodes officiels ; les cycles de base et les pénalités
correspondent à `CPU_addressing_modes.txt` et à la table standard du 6502. Les vérifications
ci-dessous portent sur la sémantique et les drapeaux.

| Famille | Référence | Code | Statut | Test existant | Impact | Correction et test |
|---|---|---|---|---|---|---|
| Chargement/transfert `LDA/LDX/LDY/STA/STX/STY` (tous modes) | Table officielle 6502, `CPU_addressing_modes.txt` | `6502.c:257-293` ; drapeaux N/Z par `nes_zn` (`nes_native.h:27-29`) | conforme | `test_nes_e2e.py` EXERCISE (tous modes sauf `LDY abs,y`/`LDX zpy` peut-être) | nul | test exhaustif opcode par opcode à ajouter (voir §9) |
| Arithmétique `ADC/SBC` (8 modes chacun) | `CPU_status_flag_behavior.txt` §C, §V ; 2A03 sans décimal | `6502.c:295-316` ; `nes_adc`/`nes_sbc` (`nes_native.h:33-51`) : C, V, N, Z corrects, SBC par `ADC(~M)` | conforme | `test_nes_e2e.py` (ADC/SBC imm/zp/abs), `test_nes_cpu.c:77-91` (cas 0x7F+1, SBC avec emprunt) | nul | ajouter test exhaustif des 256×256 paires ADC/SBC avec C=0/1 (ou vecteurs ciblés) sur le runtime. Effort S |
| Logique `AND/ORA/EOR` (8 modes chacun) | table 6502 | `6502.c:318-350` ; flags N/Z | conforme | `test_nes_e2e.py` (AND imm/absx, ORA absy/izx, EOR imm/zp/zpx/abs) | nul | — |
| `BIT` zp/abs | `CPU_status_flag_behavior.txt` : N=bit7, V=bit6, Z=(A&M)==0 | `6502.c:369-374` | conforme | `test_nes_e2e.py` (`bit $12`) | nul | — |
| Comparaisons `CMP/CPX/CPY` | `CPU_status_flag_behavior.txt` §C : C=1 si r>=m, N/Z sur r−m | `6502.c:352-368` ; `nes_cmp` (`nes_native.h:52-56`) | conforme | `test_nes_e2e.py` (CMP imm/zp/absx/izy, CPX imm/zp, CPY imm/abs) | nul | — |
| Décalages `ASL/LSR/ROL/ROR` accumulateur et mémoire | table 6502 ; RMW : lecture puis écriture | `6502.c:376-403` ; `ASL/LSR` macros `6502.c:100-101`, `nes_rol/nes_ror` (`nes_native.h:71-86`) | conforme | `test_nes_e2e.py` (ROL A, ROR zp/absx, ASL zp/absx, LSR zp/zpx) | nul | — |
| Incrément/décrément `INC/DEC` mémoire et `INX/INY/DEX/DEY` | table 6502 | `6502.c:405-424` | conforme | `test_nes_e2e.py` | nul | — |
| Branches conditionnelles (8) | `CPU_addressing_modes.txt` (relatif) ; `CPU_interrupts.txt` §Branch instructions and interrupts | `6502.c:105-117` `BRANCH` : 2 non pris, 3 pris, +1 si page franchie | conforme pour la sémantique/cycles | `test_nes_e2e.py` (bvc/bmi/bcc/bne) ; `test_nes_cpu.c:93-104` (BNE) | nul | le point d'échantillonnage des interruptions pendant une branche prisée n'est pas modélisé (voir §2.6) ; test branch pris/non pris/page franchie sur runtime. Effort S |
| `JMP abs`, `JSR`, `RTS`, `RTI` | `CPU_interrupts.txt` §IRQ and NMI tick-by-tick ; `CPU_registers.txt` §PC | `6502.c:435`, `441-450` ; JSR pousse `pc+2` (`441-442`), RTS ajoute 1 (`445-446`) | conforme | `test_nes_e2e.py` (JSR/RTS, JMP RAM, RTI du NMI) ; `test_nes_cpu.c` (JSR/RTS) | nul | — |
| `BRK` | `CPU_interrupts.txt` §Interrupt hijacking et tick-by-tick : PC est incrémenté de 2 (opcode + octet de remplissage), PC+2 est poussé, B=1, I=1, vecteur `$FFFE` | `6502.c:451` : `case 0x00: pc_++; INTERRUPT(cpu, 0xFFFE, 1);` ; `INTERRUPT` pousse `pc_` (`6502.c:120-135`) → **pousse PC+1 au lieu de PC+2** | **divergent** | aucun test BRK dans `m0boy` ; `test_nes_cpu.c` ne teste pas BRK | faible (BRK rare en jeu ; casse les tests `cpu_interrupts` et les gestionnaires de crash) | `6502.c:451` : `pc_ += 2;` avant `INTERRUPT` (ou pousser `pc_+2`) ; test poussant PC et vérifiant PC+2 sur pile + B=1. Effort S |
| `CLC/SEC/CLI/SEI/CLV/CLD/SED` | `CPU_status_flag_behavior.txt` §I, §D | `6502.c:453-459` | conforme | `test_nes_e2e.py` (SEI/CLD/CLC/SEC) | nul | le délai d'IRQ après CLI/SEI/PLP est traité en §2.6 |
| `TAX/TAY/TXA/TYA/TSX/TXS`, `PHA/PHP/PLA/PLP` | table 6502 ; `CPU_status_flag_behavior.txt` §B | `6502.c:460-470` ; TXS ne met pas à jour N/Z (`466`) conforme | conforme | `test_nes_e2e.py` (tax/tya/tsx/txs/pha/pla/php/plp) | nul | — |
| `NOP` officiel `$EA` | table 6502, 2 cycles | `6502.c:471-483` (branche `default`) → `pc_ += 1; left = 2` | conforme | pagination `\xEA` des fixtures | nul | — |

### 2.4 Instructions non officielles

Référence : `CPU_unofficial_opcodes.txt` §Arrangement et §Games using unofficial opcodes
(table complète : SLO, RLA, SRE, RRA, SAX, LAX, DCP, ISC, ANC, ALR, ARR, XAA, AXS/SBX, LAS,
SHY/SHX/TAS/AHX, NOP multi-octets, STP/JAM). Le document liste des jeux commerciaux
concernés : Beauty and the Beast (`$80`), Aladdin (`$07` SLO), Dynowarz (`$DA`/`$FA`),
F-117A (`$89`), Puzznic (`$89`), Infiltrator (`$89`), Ninja Jajamaru-kun (`$04`),
Super Cars (`$B3` LAX), et des homebrews (MUSE : `$8F`, `$B3`, `$CB` ; Attribute Zone :
`$0B`, `$2F`, `$4B`, `$A7`, `$B3`, `$CB`, `$D3`, `$DB`).

| Élément | Référence | Code | Statut | Test existant | Impact | Correction et test |
|---|---|---|---|---|---|---|
| NOP 1 octet `$1A,$3A,$5A,$7A,$DA,$FA` | `CPU_unofficial_opcodes.txt` table : 2 cycles, 1 octet | `6502.c:473-474` : `pc_+=1; left=2` | conforme | aucun | nul | — |
| NOP immédiat `$80,$82,$89,$C2,$E2` | table : 2 cycles, 2 octets | `6502.c:475-476` : `pc_+=2; left=2` | conforme | aucun | nul | — |
| NOP zp `$04,$44,$64` (3 cycles) et zp,X `$14,$34,$54,$74,$D4,$F4` (4 cycles) | table : 2 octets | `6502.c:477-479` : longueurs 2, cycles 3/4 | conforme | aucun | nul | — |
| NOP abs `$0C` (4 cycles) et abs,X `$1C,$3C,$5C,$7C,$DC,$FC` (4 ou 5 si page franchie) | table : 3 octets, 4+ | `6502.c:480-482` : longueur 3, cycles **4 fixes** (pénalité de page absente) | partiel | aucun | faible (NOP abs,X en fin de page ; plupart des jeux utilisent `$80/$89`) | appliquer `CROSS` pour `$1C`…`$FC` ; test page franchie. Effort S |
| Tous les autres non officiels (SLO `$07`…, RLA, SRE, RRA, SAX `$83`…, LAX `$A3`…, DCP, ISC, ANC `$0B/$2B`, ALR `$4B`, ARR `$6B`, XAA `$8B`, AXS `$CB`, LAS `$BB`, SHY/SHX/TAS/AHX, STP/JAM `$02,$12,…,$F2`) | `CPU_unofficial_opcodes.txt` : multi-octets, opérations mémoire/registres, ou arrêt (STP/JAM) | `6502.c:471-484` branche `default` : **tout le reste devient `pc_+=1; left=2`** ; aucune sémantique, mauvaise longueur pour tous les opcodes à 2/3 octets (SLO `$07`, LAX `$B3`, SAX `$8F`, ANC `$0B`, AXS `$CB`…) et les STP/JAM continuent l'exécution | **divergent / absent** | aucun test ; commentaires `6502.c:1-5` et `memscan/docs/platform/nes/COUVERTURE.fr.md` (opcodes illégaux en NOP) l'assument | **moyen** (Aladdin, Super Cars, homebrews MUSE/Attribute Zone ; dans un flux de code, PC désynchronisé sur 1 octet) | implémenter les familles stables au moins : LAX, SAX, DCP, ISC, SLO, RLA, SRE, RRA, ANC, ALR, ARR, AXS, XAA, LAS ; traiter STP/JAM comme arrêt bloquant (ou au minimum longueur/cycles justes) ; brancher la même sémantique dans l'émetteur ou forcer le repli interpréteur sur ces opcodes. Effort M. Tests : un test par famille (drapeaux et mémoire) et un test de longueur/cycle sur les 105 opcodes non officiels |
| `memscan/src/cpu/m6502/m6502.c` (analyse/exécuteur séparé) | `CPU_unofficial_opcodes.txt` ; `CPU_status_flag_behavior.txt` §Z, §B ; `CPU_addressing_modes.txt` (branches) | `m6502.c:41-298` table illégale et `m6502.c:538-718` exécuteur ; **mais** `set_zn` `m6502.c:415-418` fait `Z = !(v & 0x7F)` (Z faussement levé pour `$80`), `m6502_step` branche ajoute 1 cycle inconditionnel `m6502.c:575-576` (branche non prise à 3 cycles au lieu de 2), `dispatch` pousse `p\|0x10` donc B=1 aussi pour NMI/IRQ (`m6502.c:512-518`), `m6502_reset` `p=0x34` contient B | **divergent** | `test_nes_cpu.c` passe (il ne teste pas Z après `$80`, ni le cycle de branche non prise, ni B sur NMI/IRQ) | moyen si ce cœur est utilisé par un outil ou un test ; **nul pour l'exécution NES actuelle** (non branché à `nesmach.c`) | corriger `set_zn` (`Z = (v == 0)`), branche (`cycles += 0`, +1 si prise), `dispatch` (`push(p \| 0x20 \| (brk?0x10:0))`), reset `p=0x24` ; tests ciblés. Effort S |
| Recompilateur : décodage des non officiels | idem | `recompiler/src/cpu/m6502/translator.cpp:24-118` table NES officielle seulement ; `decode()` `translator.cpp:333` refuse `Op::none` ; `decoder.cpp:108-130` connaît une longueur partielle pour le balayage | partiel (repli interpréteur) | `test_nes_e2e.py` aucune instruction illégale | moyen pour les jeux concernés (mêmes que ci-dessus) | une fois l'interpréteur corrigé, soit traduire les familles, soit garantir que `nes_gen_lookup` ne trouve pas de région à un octet illégal et que le repli interpréteur conserve les bonnes longueurs. Test : ROM avec `$07` et LAX exécutée en mode interprété et recompilé précis. Effort M |

### 2.5 Temps, cycles et mode fidèle/recompilé

| Élément | Référence | Code | Statut | Test existant | Impact | Correction et test |
|---|---|---|---|---|---|---|
| Comptage des cycles par instruction (officiel) | `CPU_addressing_modes.txt` (table des cycles, `+` page) | `6502.c:254-488` ; table cohérente avec le 6502 standard | conforme | `test_nes_e2e.py` (hash précis = interpréteur), `6502_bench.py` | nul | ajouter une table de cycles exhaustive par opcode/mode (test). Effort S |
| Budget par ligne et report du dépassement | Timing NES : 1 ligne = 341 dots = 113,667 cycles CPU ; 262 lignes ; l'ancien audit signalait une dérive de ~10 % | `nes.c:235-267` : `line_until += 113` + tiers (`dots += 2`) ; `6502.c:193-208` budget signé `until - cpu->cycles` ; `nes.c:247-248` échéance absolue | conforme pour le budget ligne | `test_nes_e2e.py:348-354` (`same_time` tolère 600 cycles) ; `memscan/docs/platform/nes/RECOMPILATION.fr.md` signale P1 corrigé dans le code actuel | nul | test de cycles exacts à la fin de N trames sans DMA (comparer 60×262×341/3) ; effort S |
| Mode recompilé « fidèle » non précis | Contrat `m0boy/docs/platform/nes/RECOMPILATION.fr.md` (modèle fidèle) ; `memscan/docs/platform/nes/RECOMPILATION.fr.md` (échéance, repli) | `6502.c:519-577` ; `emitter.cpp:629-631` `opt.timed = !port`, `opt.precise = options.precise` ; `translator.cpp:429-465` : sans `precise`, contrôles de budget seulement aux labels et tous les 48 cycles | partiel | `test_nes_e2e.py:361-430` vérifie le mode `--meta-precise` ; le mode rapide n'est testé que par `run_hash != 0` | moyen (dérive de quelques dizaines de cycles par ligne et événements PPU décalés) | soit documenter que seul `--meta-precise` est fidèle, soit rendre `precise` par défaut pour la NES ; test comparant les cycles/hash exacts en mode rapide. Effort M |
| Traduction 6502 -> C : sémantique des opcodes officiels | table 6502 | `emitter.cpp:451-600`, `nes_gen.h:60-104` : ADC/SBC/V/C/N/Z, BIT, shifts, CMP, branches, JSR/RTS/RTI, PHA/PHP/PLA/PLP | conforme (revue des masques et formules) | `test_nes_e2e.py:361-430` (hash précis = interpréteur, y compris RAM, JMP RAM, PHP/PLP, NMI/RTI, DMA) | nul | ajouter un test de chaque opcode officiel en mode recompilé précis (aujourd'hui un seul programme synthétique). Effort M |
| Traduction : écritures indexées dans `$8000-$FFFF` sur cartouche bankée | `UxROM.txt` §Bank select : toute écriture `$8000-$FFFF` change la banque | `emitter.cpp:362-373` : sortie de région (`after`) seulement pour `mode abs` et si `in.bank != BANK_FIXED` ; `store()` pour `absx/absy/izy/izx` appelle `nes_bus_write`/`nes_gen_wr` sans sortie ; `6502.c` mode interprété bascule bien (`nes.c:66-70`) mais le code traduit continue la banque compilée | **divergent** (recompilé) | `test_nes_e2e.py` UxROM bascule par `STA $FFF0` absolu depuis la banque fixe | moyen pour les jeux UxROM qui écrivent la banque via `STA table,x`/`(zp),y` en exécutant dans `$8000-$BFFF` | dans `emitter.cpp`, toute écriture susceptible de toucher `$8000-$FFFF` (`abs`, `absx`, `absy`, `izx`, `izy`) sur cartouche bankée doit sortir vers le dispatcher (`after`) ou invalider la région ; test UxROM avec bascule indexée depuis la fenêtre commutable. Effort M |
| Traduction : adressage matériel constant | `CPU memory map` / `PPU_registers` | `emitter.cpp:310-334`, `376-392` ; `nes_gen.h:106-160` (mode port) | conforme pour les accès constants | `test_nes_port.py` vérifie la résolution des constantes | nul | — |
| Mode port `--nes-port` | Contrat `m0boy/docs/platform/nes/RECOMPILATION.fr.md` §Mode portage natif : synchronisation à la trame, effets par ligne exclus | `6502.c:580-657` ; `emitter.cpp:211-218`, `528-531` `portwait` | conforme à ses limites documentées | `test_nes_port.py` (images/sons identiques à la fixture) | moyen pour jeux à effets raster (sprite 0/écritures en cours d'image figés à la trame) | documenter comme non fidèle pour les jeux à splits ; ne pas l'utiliser comme oracle. Test dédié d'un split mi-trame doit échouer explicitement ou être documenté. Effort S (documentation) |

### 2.6 Interruptions

Référence : `CPU_interrupts.txt` (§Detailed interrupt behavior, §Delayed IRQ response
after CLI, SEI, and PLP, §Branch instructions and interrupts, §Interrupt hijacking,
§IRQ and NMI tick-by-tick execution) ; `CPU_status_flag_behavior.txt` §I, §The B flag.

| Élément | Référence | Code | Statut | Test existant | Impact | Correction et test |
|---|---|---|---|---|---|---|
| NMI sur front, non masquable | `CPU_interrupts.txt` : NMI actif sur transition, échantillonné en φ2, latch jusqu'au service ; NMI prioritaire sur IRQ | `6502.c:217-224` ; `nes.c:259` met `nmi_edge=1` au retour de `nes_ppu_line` ; dispatcher natif `6502.c:532-542` | conforme pour le front et la priorité | `test_nes_e2e.py` (NMI + RTI, compteur `$1B`) ; `test_nes_cpu.c:156-175` (cœur `memscan`) | nul | ajouter test NMI pendant handler et NMI+IRQ simultanés sur runtime. Effort S |
| IRQ sur niveau, masqué par I | `CPU_interrupts.txt` : IRQ actif sur niveau, échantillonné avant chaque instruction | `6502.c:225-231` ; `nes6502_reset` P=I\|U ; IRQ de mapper (MMC3) ou APU (absent) lèvent `irq_line` | conforme pour le masque et le niveau | `test_nes_cpu.c:177-186` (cœur `memscan`) ; aucun test runtime IRQ faux ou MMC3 (m0boy) ; `test_nes_mmc3.c` côté memscan | moyen (IRQ MMC3/APU utilisées par des jeux) | test runtime avec `irq_line` piloté par un mapper simulé et vérification de RTI. Effort S |
| Délai d'IRQ après `CLI`, `SEI`, `PLP` | `CPU_interrupts.txt` §Delayed IRQ response : CLI/SEI/PLP changent I après l'échantillonnage, l'IRQ est différée d'une instruction ; RTI l'applique immédiatement | Interpréteur : `6502.c:455-456` `CLI` efface I, puis la boucle revérifie `irq_line` en tête d'itération (`6502.c:225`) → IRQ servie **avant l'instruction suivante** ; `PLP` `470` idem ; `SEI` n'a pas le comportement de report ; Émetteur `emitter.cpp:509-518` : `after` sort immédiatement si `irq_line` après `CLI`/`PLP` | **divergent** | aucun test (pas de `cpu_interrupts_v2`) | faible à moyen (timing de handlers IRQ ; jeux qui font `CLI; NOP` ou `PLP` en fin de handler) | différer la prise en compte d'un cycle d'instruction après CLI/PLP (drapeau « irq delay »), et sortir après cette instruction ; tests ciblés CLI/PLP/SEI avec IRQ déjà pendante. Effort M |
| Échantillonnage des interruptions et branches | `CPU_interrupts.txt` §Branch instructions and interrupts | Interruptions testées uniquement entre instructions (`6502.c:208-231`) ; pas de point d'échantillonnage intra-instruction | partiel | aucun | faible (sauf tests de précision) | modèle « poll au dernier cycle » si l'on veut passer les tests `cpu_interrupts` ; documenter la granularité. Effort L |
| Hijacking NMI/IRQ/BRK | `CPU_interrupts.txt` §Interrupt hijacking (§IRQ and NMI tick-by-tick) | Aucun : chaque séquence utilise son vecteur d'origine (`6502.c:120-135`, `217-231`) | absent | aucun | faible (BRK/IRQ rarement concernés en jeu ; tests de précision) | implémenter le vecteur décidé au 4e tick ; test NMI pendant BRK. Effort M |
| NMI/VBlank : timing exact et course `$2002` | `PPU_frame_timing.txt` §VBL Flag Timing, `PPU_registers.txt` §Vblank NMI : VBL mis à dot 1 de la ligne 241, NMI supprimé si lecture `$2002` un dot avant/au/après | `nes.c:241-266` : CPU exécute toute la ligne puis `nes_ppu_line` met VBL et NMI ; NMI servi au début de la ligne suivante ; lecture `$2002` ne supprime pas le NMI déjà armé ; `$2000` bit7 armé pendant VBlank ne déclenche pas de NMI immédiat | **divergent** (décalage d'environ une ligne, courses absentes) | `test_nes_e2e.py` (NMI attendu, pas de test de course) ; `memscan/docs/COMPATIBILITE-EMULATEURS.fr.md` signale une divergence SMB non résolue liée à l'instant du NMI | **moyen à élevé** (musique/splits dépendant du timing VBlank ; SMB et jeux sensibles) | passer à un découpage par dots ou au minimum placer VBL/NMI au début de la ligne 241 et gérer l'effet immédiat de `$2000`/`$2002` ; tests `$2002` avant/après VBL et NMI activé pendant VBlank. Effort L |
| NMI/IRQ pendant le code recompilé | Contrat modèle fidèle | `6502.c:532-575` : NMI/IRQ testés par le dispatcheur avant l'entrée de région ; dans une région, seuls les marqueurs `marks_after` (`emitter.cpp:74-79` : JSR, CLI, PLP, écriture `$4014`) et la fin de budget/sortie permettent de servir une IRQ | partiel | `test_nes_e2e.py` (NMI/RTI en précis) | moyen (IRQ MMC3/APU latence) | sortir de région sur `irq_line` aux frontières d'instruction ou contrôler aux labels si `--meta-precise` ; test IRQ injectée au milieu d'une boucle serrée. Effort M |

### 2.7 DMA OAM (`$4014`)

Référence : `DMA.txt` §Summary, §Behavior/OAM DMA, §DMC DMA ; `PPU_registers.txt`
§OAMDMA ; `PPU_OAM.txt` §DMA ; `Standard_controller.txt` (DMC conflict).

| Élément | Référence | Code | Statut | Test existant | Impact | Correction et test |
|---|---|---|---|---|---|---|
| Copie de 256 octets, source page `value<<8`, écriture OAM via `oam_addr+i` modulo 256 | `PPU_registers.txt` §OAMDMA ; `PPU_OAM.txt` §DMA : page alignée, 256 octets, commence au cycle suivant l'écriture | `nes.c:74-79` : boucle 256 `nes_bus_read((value<<8)\|i)` → `oam[(oam_addr+i)&0xFF]` | conforme (contenu) | `test_nes_e2e.py` (STA $4014 depuis `$0300`), `test_nes.c:55-60` (DMA depuis ROM) | nul | test du repli `oam_addr` non nul et de la source page ROM/PPU. Effort S |
| Durée de blocage 513/514 cycles | `DMA.txt` §OAM DMA : 1 cycle halt + alignement optionnel + 256 paires get/put = 513 ou 514 cycles ; délai max 3 cycles selon cycle d'écriture | `nes.c:77` `nes6502_stall(&nes->cpu, 513)` ; `6502.c:208-213` soustrait `stall_pending` au tour suivant ; pas d'alignement ni de dépendance au cycle courant | partiel (513 fixe, ±1 cycle ; halt au début de l'instruction suivante) | `test_nes_e2e.py` (DMA exécuté, pas de mesure exacte) | faible (513/514 ; certains jeux TAS/timing fins) | calculer 513/514 selon la parité du cycle CPU et le type de cycle (lecture/écriture) ; test de cycles exacts sur `STA $4014` à parités paires/impaires. Effort M |
| DMA OAM et lecture des registres avec effet de bord | `DMA.txt` §Register conflicts : DMA lit le bus comme le CPU (peut lire `$2007`, `$4015`, etc.) et les lectures ont leurs effets | `nes.c:76` utilise `nes_bus_read` → passe par `nes_ppu_read`/`nes_apu_read` pour `$2000-$3FFF`/`$4015` ; `$4016/$4017` non lus par DMA si page $40xx (nes_bus_read gère aussi) ; pas de conflit DMC | conforme pour les lectures, sauf conflits DMC absents | aucun | faible | test DMA depuis page `$20` et `$40` (effets `$2007`/`$4015`). Effort S |
| DMA OAM pendant rendu / OAMADDR | `PPU_registers.txt` §OAMDATA : écritures pendant rendu non effectives et incrément glitcheux ; `DMA.txt` | `nes.c:74-79` écrit toujours OAM et ne touche pas `oam_addr` (équivalent modulo 256) ; pas de distinction rendu/allumage | partiel | aucun | faible | si l'on veut être fidèle : ignorer/incrémenter glitch pendant rendu ; test. Effort M |
| DMA OAM et DMC (priorité, conflits, cycle volé) | `DMA.txt` §DMC DMA during OAM DMA : DMC prioritaire, pause OAM, conflit contrôleur | Aucun DMC | absent | aucun | moyen (jeux avec DPCM et DMA ; conflits `$4016/$2007`) | voir §2.8 et §6.3. Effort L |
| DMA OAM en mode recompilé rapide | Contrat modèle fidèle | `emitter.cpp:388-390`, `413-415` : sortie immédiate seulement en `precise` ; en mode rapide, `stall_pending` n'est consommé qu'au retour au dispatcher, les instructions suivantes s'exécutent avant le stall | partiel | `test_nes_e2e.py` en précis seulement | faible à moyen | consommer le stall dans le code émis ou sortir systématiquement après `$4014` (quel que soit `precise`) ; test de timing en mode rapide. Effort S |

### 2.8 DMA DMC et DMC

Référence : `APU_DMC.txt` (§Registers, §Sample playback unit operation, §Conflict with
controller and PPU read) ; `DMA.txt` §DMC DMA, §DMC DMA during OAM DMA ;
`APU.txt` §DMC, §Master Control / Status.

| Élément | Référence | Code | Statut | Test existant | Impact | Correction et test |
|---|---|---|---|---|---|---|
| Registres DMC `$4010-$4013` et niveau direct `$4011` | `APU_DMC.txt` : `$4010` IL..RRRR, `$4011` −DDD DDDD (niveau 7 bits), `$4012` adresse `$C000+A*64`, `$4013` longueur `L*16+1` | `apu.c:51-60` : `voice = reg >> 2` ; pour `reg >= 0x10` seul `reg == 0x15` est traité, tous les autres (`$4010-$4013`, `$4014`, `$4016`, `$4017`) retournent sans effet ; `$4011` ignoré | **absent** (dans le runtime exécuté) | `memscan/tests/test_nes.c` commentaire `test_dmc` non implémenté ; `core_nes_dmc_copy` teste seulement le typage côté pont (`nes_machine.c:78-86`), pas la lecture/le son ; aucun test audio | **moyen à élevé** (samples DPCM de nombreux jeux perdus ; bruit/percussions et voix) | implémenter le DMC dans `apu.c`/`nes.c` (compteur 7 bits, buffer, shift register, taux, boucle, lecture mémoire par DMA) ; exposer `$4015` bit4 et l'IRQ. Effort L. Test audio de référence (sortie niveaux pour un échantillon) et test de lecture mémoire/cycles |
| DMA DMC (vol de cycles 3/4, halt, alignement, conflits contrôleur/PPU) | `DMA.txt` §DMC DMA, §Summary ; `APU_DMC.txt` §Conflict with controller and PPU read | Aucun : pas de machine d'état DMC ni de `stall_pending` pour DMC | **absent** | `core_nes_dmc_copy` vérifie seulement l'enregistrement de copie par `nes_machine.c` | moyen (synchronisation CPU/PPU et lecture manettes ; jeux utilisant DMC IRQ comme timer, cf. `Camerica.txt` MiG 29) | implémenter DMC DMA + conflits ; tests de cycles et de lecture `$4016` pendant fetch DMC. Effort L |
| IRQ de fin d'échantillon DMC | `APU_DMC.txt` §Sample playback unit operation : drapeau IRQ si I=1 et L=0, effacé par écriture `$4015`/`$4010` | Aucune IRQ DMC ; `$4015` bit4 toujours 0 | **absent** | aucun | moyen (jeux utilisant DMC IRQ pour des splits, ex. `Camerica.txt` MiG 29) | implémenter avec le DMC ; test IRQ et acquittement. Effort L |
| Note sur la doc interne | `memscan/docs/platform/nes/COUVERTURE.fr.md` tableau « Surfaces matérielles » : « DMC DMA ✅ (J9) ... lectures DMC typées samples » | `nes_machine.c:78-86` synthétise un `on_copy` de 17 octets sur écriture `$4015` bit4, uniquement pour l'explorateur | la mention « ✅ » couvre le **typage pour l'exploration**, pas l'émulation du DMC | test `core_nes_dmc_copy` | — | préciser dans la doc que le DMC n'est pas émulé (ni son, ni DMA, ni IRQ) |

---

## 3. PPU 2C02

Référence générale : `PPU_registers.txt` (`$2000`–`$2007`, `$4014`), `PPU_scrolling.txt`,
`PPU_rendering.txt`, `PPU_frame_timing.txt`, `PPU_OAM.txt`,
`PPU_sprite_evaluation.txt`, `PPU_sprite_priority.txt`, `PPU_power_up_state.txt`,
`PPU_palettes.txt`.

Le PPU est **événementiel par ligne** : `nes_frame_rest` exécute le CPU pendant la durée
d'une ligne (113 cycles + tiers), puis appelle `nes_ppu_line` (`nes.c:237-266`,
`ppu.c:801-864`). Toutes les écritures CPU d'une ligne s'appliquent donc au rendu de cette
ligne, et tous les événements PPU (sprite 0, VBL, NMI) sont vus par le CPU à partir de la
ligne suivante. Ce modèle est cohérent au niveau ligne mais ne représente pas les effets
intra-ligne (dots/pixels) décrits par `PPU_rendering.txt` et `PPU_scrolling.txt`.

### 3.1 Registres `$2000`–`$2007` (miroirs `$2008`–`$3FFF`)

Référence : `PPU_registers.txt` §Summary et §MMIO registers. Le miroir tous les 8 octets
est implémenté par `at & 7` (`nes.c:29`, `nes.c:73`).

| Registre | Référence (document, section) | Code | Statut | Test existant | Impact | Correction et test |
|---|---|---|---|---|---|---|
| `$2000` PPUCTRL | `PPU_registers.txt` §PPUCTRL : VPHB SINN ; bits 0-1 → `t[11:10]` ; bit 2 incrément 1/32 ; bit 3 table sprites ; bit 4 table fond ; bit 5 taille 8×16 ; bit 7 NMI ; **NMI immédiat si bit 7 passe à 1 alors que VBL=1** | `ppu.c:138-142` écrit `ctrl` et met à jour `t = (t & 0x73FF) \| ((v & 3) << 10)` (bits 10-11 ; `0x73FF` conserve bits 12-14 et bas, efface 10-11 — vérifié) ; `CTRL_SPR16` met `oam_dirty` ; incrément/table utilisés dans `ppu.c:128`, `196`, `350`, `212` ; **pas de NMI immédiat** lors de 0→1 du bit 7 pendant VBL ; pas de gestion du bit 6 maître/esclave (normal sur console stock) | partiel (NMI immédiat absent) | `test_nes_e2e.py` (NMI activé avant la trame), `nes_port_fixture.py` | faible à moyen (jeux armant le NMI après lecture `$2002` ; cf. `PPU_registers.txt` §Vblank NMI) | dans `nes_ppu_write` cas 0 : si `(value & CTRL_NMI)` et `!(old & CTRL_NMI)` et `status & ST_VBLANK`, lever l'événement NMI (retour ou callback) ; test lecture `$2002` puis `STA $2000` avec NMI attendu. Effort S |
| `$2001` PPUMASK | `PPU_registers.txt` §PPUMASK : BGRs bMmG ; rendu actif si bit 3 ou 4 ; colonnes gauches bits 1/2 ; gris bit 0 ; emphasis bits 5-7 ; effet 3-4 dots après écriture | `ppu.c:143` stocke `mask` ; bits 2-4 utilisés (`MASK_BG 0x08`, `MASK_SPR 0x10`, `MASK_BG_LEFT 0x02`, `MASK_SPR_LEFT 0x04` lignes 39-42, `ppu.c:411-412`, `454`, `564`, `736`, `771`) ; **bits 0 (gris), 5-7 (emphasis) ignorés** dans les deux renderers (`nes_colors` index direct `ppu.c:289`, `597`, `619`) et le shader (`nes_ppu.comp:33-40`, `pal()`) ; pas de délai 3-4 dots | partiel | `test_nes_e2e.py` (mask `$1E` seulement), `nes_vulkan_test.c` (masks aléatoires mais comparaison au même modèle logiciel) | moyen (gris/emphasis utilisés pour fondus/effets ; masque gauche et rendu on/off sont corrects) | appliquer `value & 0x30` en gris et les bits d'emphasis dans la table de couleurs/rendu (CPU, panneau, GPU) ; test pixel avec `$2001` bit 0 et bits 5-7. Effort M |
| `$2002` PPUSTATUS (lecture) | `PPU_registers.txt` §PPUSTATUS : VSOx xxxx ; bit 7 VBL effacé à la lecture ; bit 6 sprite 0 ; bit 5 débordement ; bits 4-0 open bus (ou id 2C05) ; lecture remet `w=0` | `ppu.c:113-119` : `out = (status & (ST_VBLANK\|ST_SPRITE0\|0x20)) \| (open_bus & 0x1F)` ; `ST_OVERFLOW` n'est jamais mis dans `status` → **bit 5 toujours 0** ; bit 4-0 = `open_bus & 0x1F` ; efface VBL et `w=0` | partiel/divergent (débordement absent ; open bus partiel) | `test_nes_e2e.py` (lecture `$2002` dans EXERCISE, pas de vérification de bits) ; `test_nes.c` (sonde `$2002`), `nes_machine.c:247-274` | moyen (jeux testant le débordement, ex. Bee 52 cité par `Camerica.txt` §Notes ; jeux lisant l'open bus) | implémenter le bit 5 (évaluation avec bug matériel, voir §3.5) ; mettre à jour `open_bus` aussi sur les lectures (`PPU_registers.txt` intro : « Reading any readable port also fills the latch with the bits read ») ; test des 3 bits et de l'open bus. Effort M |
| `$2003` OAMADDR | `PPU_registers.txt` §OAMADDR : `AAAA AAAA` ; remis à 0 pendant les ticks 257-320 des lignes visibles/pré-rendu si rendu actif ; écritures peuvent corrompre OAM (2C02G) ; non remis à 0 par reset | `ppu.c:144` écrit `oam_addr` ; **jamais remis à 0 pendant le rendu** ; pas de corruption 2C02G ; reset `nes_ppu_reset` ne touche pas `oam_addr` (correct pour reset) | partiel | aucun test dédié | moyen (jeux écrivant OAM via `$2004` partiellement après rendu ; `PPU_OAM.txt` §Internal operation) | remettre `oam_addr = 0` à la fin de chaque ligne rendue (ou modéliser les ticks 257-320) ; test `$2003=$80` puis rendu puis écriture `$2004`. Effort S |
| `$2004` OAMDATA | `PPU_registers.txt` §OAMDATA : écriture incrémente OAMADDR, lecture ne l'incrémente pas ; bits 2-4 de l'attribut non implémentés lisent 0 (`PPU_OAM.txt` §Byte 2) ; lectures/écritures pendant rendu = secondary OAM/glitch | `ppu.c:120` lit `oam[oam_addr]` sans masquer bits 2-4 ; `ppu.c:145-147` écrit et incrémente `oam_addr`, `oam_dirty=1` ; aucune distinction rendu/hors rendu | partiel | `test_nes_vulkan_test` écrit OAM via `$2004` hors rendu | faible (surtout lecture retour OAM bits 2-4 et écritures pendant rendu) | masquer `oam` attributs sur lecture (`& 0xE3`), ignorer/glitcher écritures pendant rendu ; test. Effort S |
| `$2005` PPUSCROLL | `PPU_scrolling.txt` §§$2005 first/second write : `w=0` : `x = d & 7`, `t[4:0] = d >> 3` ; `w=1` : `t[14:12] = d & 7`, `t[9:5] = d >> 3` ; `w` partagé avec `$2006` et remis à 0 par `$2002` | `ppu.c:149-158` : `x = value & 7` ; `t = (t & 0x7FE0) \| (value >> 3)` ; puis `t = (t & 0x0C1F) \| ((value & 7) << 12) \| ((value & 0xF8) << 2)` ; bascule `w` ; `$2002` remet `w=0` (`ppu.c:117`) | conforme (bits recalculés : `0x7FE0` efface 0-4 ; `0x0C1F` garde NT 10-11 et coarse X 0-4 ; `&7 <<12` fine Y, `&F8 <<2` coarse Y bits 5-9) | `test_nes_e2e.py` (écritures `$2005`), `nes_port_fixture.py` (défilement variable) | nul sur le calcul ; les effets intra-ligne sont traités §3.2 | ajouter test unitaire des écritures 2005/2006 entrelacées et du `w` remis par `$2002`. Effort S |
| `$2006` PPUADDR | `PPU_scrolling.txt` §§$2006 first/second write : 1re écriture `t[13:8] = d & 0x3F`, bit 14 de `t` à 0, `w=1` ; 2e écriture `t[7:0] = d`, `v = t`, `w=0` | `ppu.c:159-168` : `t = (t & 0x00FF) \| ((value & 0x3F) << 8)` (efface bien bits 8-15 puis met 13-8, donc bit 14 à 0) ; puis `t = (t & 0x7F00) \| value; v = t; w = 0` | conforme | `test_nes_e2e.py` (écritures `$2006`), `nes_vulkan_test.c` (adresses aléatoires) | nul | test unitaire des bits 14/15 et de l'effet immédiat `v=t`. Effort S |
| `$2007` PPUDATA lecture | `PPU_registers.txt` §PPUDATA, §The PPUDATA read buffer, §Reading palette RAM : lecture normale renvoie le buffer et charge le buffer avec la mémoire à `v` ; **lecture palette `$3F00-$3FFF` renvoie immédiatement la valeur de palette (6 bits + open bus bits 7-6, modifiée par gris), pas le buffer**, et charge le buffer avec la nametable sous-jacente | `ppu.c:121-130` : `out = ppu->buffer` ; si palette, `buffer = nametable[mirror(at & 0x2FFF)]` ; sinon buffer = nametable/CHR ; **retourne toujours `out` (ancien buffer), jamais `palette[...]`** ; pas de miroir de palette à la lecture ni de gris | **divergent** (lecture palette) ; conforme pour le buffer hors palette | `test_nes_e2e.py` n'écrit/lit que `$2007` sans lecture palette ; `nes_vulkan_test.c` écrit `$2007` palette sans la relire | moyen (jeux copiant/relisant la palette, fade, tests) | dans `nes_ppu_read` cas 7 : si adresse palette, retourner `(open_bus & 0xC0) \| (palette[idx_mirror] & (gris ? 0x30 : 0x3F))` tout en chargeant le buffer depuis la nametable sous-jacente ; test lecture des 32 entrées et des miroirs `$3F10...`. Effort S |
| `$2007` PPUDATA écriture | `PPU_registers.txt` §PPUDATA : écrit VRAM/palette/CHR-RAM, incrémente `v` de 1 ou 32 ; pendant rendu incrément glitcheux (coarse X + Y) selon `PPU_scrolling.txt` §$2007 reads and writes | `ppu.c:169-197` : palette miroir `(idx & 0x13)==0x10` → `idx &= 0x0F` (vérifie `$3F10/$14/$18/$1C`) ; nametable via `mirror` ; CHR-RAM si `chr_writable` ; incrémente `v` de 1/32 sans masque 15 bits ; **pas d'incrément glitcheux pendant rendu** | partiel | `test_nes_e2e.py` (écrit palette/nametable/CHR-RAM), `nes_vulkan_test.c` (CHR-RAM) | faible à moyen (écritures `$2007` pendant rendu : Young Indiana Jones, Burai Fighter cités par `PPU_scrolling.txt`) | reproduire l'incrément spécial pendant rendu et masquer `v` à 15 bits ; test écriture `$2007` en ligne visible. Effort M |
| Miroirs de registres PPU | `PPU_registers.txt` §Summary : miroirs `$2008-$3FFF` tous les 8 octets | `nes.c:29`, `73` : `at & 7` pour `$2000-$3FFF` | conforme | indirectement `test_nes_e2e.py` | nul | test explicite d'accès `$3456`. Effort S |
| Open bus PPU | `PPU_registers.txt` intro : latch `_io_db`, écrit tout port PPU, lu par toute lecture PPU, décroissance ms | `ppu.c:136` `open_bus = value` sur toute écriture `$2000-$3FFF` ; lectures de `$2002` combinent `open_bus & 0x1F` ; lectures de `$2000/$2001/$2003/$2005/$2006` renvoient `open_bus` (`ppu.c:131`) ; **les lectures `$2002/$2004/$2007` ne mettent pas à jour `open_bus`** ; pas de décroissance | partiel | aucun | faible à moyen (jeux utilisant l'open bus PPU) | mettre à jour `open_bus` avec la valeur lue sur `$2002/$2004/$2007` (et la valeur renvoyée) ; test lecture `$2002` puis lecture d'un registre write-only. Effort S |
| Miroirs de nametables (CPU `$2000-$2FFF`) | `PPU_registers.txt` §PPUADDR / `PPU_scrolling.txt` : arrangement H/V, 4-screen et single-screen selon carte | `ppu.c:99-103` `mirror` : vertical → `at & 0x7FF` ; horizontal → `(at & 0x3FF) \| ((at & 0x0800) >> 1)` (vérifié conforme H/V) ; espace nametable 2 Kio seulement, pas de 4-screen ni single-screen/piloté mapper | partiel | `test_nes_e2e.py` (miroir header), `nes_vulkan_test.c` (alterne vertical/horizontal) | moyen (MMC1/MMC3/AxROM à miroir commutable ou 4-screen, cf. §5) | stocker 4 Kio de VRAM ou une fonction de miroir dynamique par mapper ; tests MMC1 modes 0/1, MMC3 `$A000`, AxROM bit 4. Effort M |

### 3.2 Défilement (`v`/`t`/`x`/`w`), incréments et timing par ligne

Référence : `PPU_scrolling.txt` (§PPU internal registers, §$2005/$2006, §At dot 256,
§At dot 257, §During dots 280-304, §Wrapping around, §$2007 reads and writes) ;
`PPU_rendering.txt` §Line-by-line timing ; `PPU_frame_timing.txt`.

| Élément | Référence | Code | Statut | Test existant | Impact | Correction et test |
|---|---|---|---|---|---|---|
| Structure `v`/`t` 15 bits, `x` 3 bits, `w` 1 bit | `PPU_scrolling.txt` : `yyy NN YYYYY XXXXX` ; bits 12-14 fine Y, 10-11 NT, 5-9 coarse Y, 0-4 coarse X | `ppu.h:31-33` ; `ppu.c:138-168` ; incréments Y `ppu.c:843-857` : fine Y +0x1000, wrap 0x7000 ; coarse Y y=29 → 0 + bascule bit 11 (`^= 0x0800`) ; y=31 → 0 sans bascule ; sinon y+1 ; puis reload horizontal `v = (v & ~0x041F) \| (t & 0x041F)` | conforme au niveau ligne (relire masques : `0x03E0` = bits 5-9, `0x041F` = bit10 + bits0-4, `0x0800` = bit11) | `test_nes_e2e.py` (défilement simple), `nes_port_fixture.py` (défilement variable) | nul sur la logique de ligne ; voir §3.2 | correction : voir §3.2 |
| Incrément vertical en fin de ligne (dot 256) et reload horizontal (dot 257) | `PPU_scrolling.txt` §At dot 256 / §At dot 257 : uniquement si rendu actif ; le reload horizontal a lieu à chaque scanline visible et pré-rendu | `ppu.c:843-856` : fait à la fin de `nes_ppu_line` pour `line < 240` si `mask & (BG\|SPR)` ; pas exécuté pour `line == 261` (pré-rendu) en dehors de `v=t` ligne 812 ; pas de dot 256/257 réel | partiel (valeurs équivalentes en fin de ligne visible ; pas d'incrément horizontal de fetch pendant la ligne) | tests de défilement ci-dessus | moyen pour les effets raster/`$2007` | séparer la logique par dots si l'on veut les splits et `$2007` en cours de ligne ; au minimum traiter le pré-rendu ligne 261 (reload vertical seulement, pas tout `v=t` si `x`/fine Y diffèrent ? `t` contient tout ; vérifier `PPU_scrolling.txt` §During dots 280-304) ; tests par ligne. Effort L |
| Pré-rendu ligne 261 : `v = t` si rendu actif, effacement VBL/sprite 0, `frame++` | `PPU_scrolling.txt` §During dots 280-304 : copie des bits verticaux de `t` vers `v` (et horizontaux à dot 257) ; `PPU_registers.txt` §PPUSTATUS : VBL/sprite 0 effacés à dot 1 du pré-rendu ; `PPU_frame_timing.txt` §VBL Flag Timing : VBL effacé 6820 dots (20 lignes) après mise | `ppu.c:807-815` : `line == 261` efface `ST_VBLANK\|ST_SPRITE0` puis si rendu actif `v = t` ; `frame++` ; mais le tout arrive **après le slice CPU de la ligne 261** (donc le CPU voit encore VBL=1 pendant la ligne 261 et le nouveau `v` seulement en ligne 0) | partiel | `test_nes_e2e.py`, `nes_vulkan_test.c` | faible à moyen (lecture `$2002` en fin de VBlank, écritures de scroll tardives) | déplacer l'effacement VBL/sprite 0 et la copie `v=t` au début de la ligne 261 (ou gérer par dots) ; test lecture `$2002` ligne 261 et scroll appliqué ligne 0. Effort M |
| Effets mi-trame / mi-ligne (`$2000/$2001/$2005/$2006` en cours d'image) | `PPU_scrolling.txt` §§Split X scroll, Split X/Y scroll ; `PPU_registers.txt` §PPUMASK (délai 3-4 dots ; corruption OAM/palette) ; `PPU_rendering.txt` §Visible scanlines | Écritures appliquées à la ligne suivante (CPU exécute la ligne puis PPU rend la ligne) ; `ppu.c:561-568` utilise `ppu->v`, `mask`, `x` au moment du rendu de fin de ligne ; pas de dot exact, pas de corruption OAM/palette, pas de délai 3-4 dots | partiel (granularité ligne) | `test_nes_e2e.py` (écrit `$2005/$2000` dans NMI, pas de split mi-trame) ; `nes_port_fixture.py` | **moyen à élevé** pour jeux à splits (SMB, Mega Man, etc. ; cf. `memscan/docs/COMPATIBILITE-EMULATEURS.fr.md` divergence SMB frame 393) | passer le PPU à un découpage par dots (ou au moins par segments de 8 dots) ; tests de split X/Y et de sprite 0 avec attente. Effort L |
| Incrément de `v` par `$2007` pendant rendu | `PPU_scrolling.txt` §$2007 reads and writes : pendant rendu, `$2007` incrémente coarse X et Y simultanément (sans dépendre du bit 2) | `ppu.c:128`, `196` : incrément linéaire 1/32 dans tous les cas | divergent (cas pendant rendu) | aucun | faible (quelques jeux cités par la doc) | détecter rendu actif (ligne 0-239 ou pré-rendu et mask BG/SPR) et appliquer l'incrément combiné ; test. Effort M |
| Rendu désactivé : affichage du backdrop, override si `v` pointe palette | `PPU_rendering.txt` §Rendering disabled : si rendu désactivé, backdrop sauf si les 14 bits bas de `v` sont dans `$3F00-$3FFF`, alors la couleur à cette adresse est affichée | `ppu.c:562-563` : si `mask & MASK_BG` est 0, `line_clear` (indice 0 → backdrop `palette[0]`) ; pas de cas `v` dans `$3F00-$3FFF` | partiel | aucun | faible (quelques jeux utilisent l'override) | si rendu désactivé et `(v & 0x3FFF)` dans `$3F00-$3FFF`, utiliser `palette[v & 0x1F]` (avec miroirs) comme couleur de tous les pixels ; test. Effort S |

### 3.3 Fond et attributs

Référence : `PPU_rendering.txt` (§Picture region, §Cycles 1-256, table de priorité),
`PPU_scrolling.txt` (§Tile and attribute fetching, §Wrapping around).

| Élément | Référence | Code | Statut | Test existant | Impact | Correction et test |
|---|---|---|---|---|---|---|
| Décodage tuile/attribut, 33 tuiles par ligne, stream 264 pixels, fine X | `PPU_rendering.txt` §Cycles 1-256 ; `PPU_scrolling.txt` §Tile and attribute fetching | `ppu.c:343-369` `nes_ppu_tile_row` : 33 tuiles depuis coarse X, attribut = `nt + 0x3C0 + (cy>>2)*8 + (cx>>2)`, palette `(attr >> ((cy&2)<<1 \| (cx&2))) & 3` ; `ppu.c:378-391` expansion via table `expand` ; `ppu.c:705-734` chemin de référence ; fine X appliqué par l'hôte/panneau (`ppu->x`) | conforme (masques vérifiés : shift 0/2/4/6 et palette ×8) | `test_nes_e2e.py` (tuile 1 sur fond bleu, hash/image), `nes_vulkan_test.c` (aléatoire) | nul | ajouter test des 4 quadrants d'attribut et des 4 palettes. Effort S |
| Miroir de nametable pour le fond | `PPU_scrolling.txt` §Tile and attribute fetching ; arrangement H/V | `ppu.c:346-368` : vertical (`vertical_mirror`) → `half = table & 1` (bit 10) ; horizontal → `half = table >> 1` (bit 11) ; stockage `nametable + half*0x400` | conforme H/V (vérifié : bit10 pour vertical, bit11 pour horizontal) | `test_nes_e2e.py` (miroir vertical header), `nes_vulkan_test.c` alterne | nul H/V ; voir §5 pour miroir mapper | — |
| Masquage colonne gauche 8 pixels (fond) | `PPU_registers.txt` §PPUMASK ; `PPU_rendering.txt` §Rendering control | `ppu.c:411-412` : si `!(mask & MASK_BG_LEFT)`, zéroïse `line[ROW_AT(s)]` pour `s = x .. x+7` ; `ppu.c:736-740` même chose dans `render_line` (`bg_pack` et `row`) | conforme | `nes_vulkan_test.c` (masques aléatoires) | nul | — |
| Cache de ligne de tuiles (`tile_row`) | — | `ppu.c:325-369`, `405-409` : clé `v & 0x0FFF \| (ctrl & CTRL_BG_PAGE) << 8 \| nt_writes << 13` ; invalidé sur écriture nametable (`nt_writes++`) et reset/chargement d'état (`tile_key = ~0`) ; les pointeurs CHR pointent la mémoire vivante | conforme pour NROM/CHR-RAM (les écritures CHR-RAM modifient les octets pointés) | tests indirects | — | — |
| Rendu désactivé (fond seul) | `PPU_rendering.txt` §Rendering disabled | `ppu.c:401-403` `line_clear` si pas de CHR ; `ppu.c:562-563` ; `render_line` remplit backdrop (`ppu.c:675-685`) | conforme hors override palette (`v` dans palette) | `test_nes_e2e.py` (première trame avant activation ?) | faible | voir §3.2 |

### 3.4 Sprites, priorité, sprite 0, débordement

Référence : `PPU_OAM.txt` (§Byte 0-3, §Sprite 0 hits, §Sprite overlapping, §Internal
operation) ; `PPU_sprite_priority.txt` (§In short et §Detailed internals) ;
`PPU_sprite_evaluation.txt` (§Overview, §Details, §Sprite overflow bug) ;
`PPU_registers.txt` §PPUSTATUS (sprite 0, overflow).

| Élément | Référence | Code | Statut | Test existant | Impact | Correction et test |
|---|---|---|---|---|---|---|
| Position Y décalée d'une ligne, X, taille 8×8/8×16, flips H/V, palette | `PPU_OAM.txt` §§Byte 0-3 : sprite à Y couvre `Y+1`..`Y+height` ; 8×16 : bit 0 de la tuile choisit la table, tuile paire/paire+1 ; bits 2-4 attribut non implémentés ; `PPU_rendering.txt` §Picture region | `ppu.c:205-214` `sprite_pattern` : `flip_v = height-1-row` si bit7 ; 8×16 `((oam[1]&1)?0x1000:0) + (oam[1]&0xFE)*16 + (flip_v&7) + (flip_v&8?16:0)` ; `ppu.c:305-318` `sprite_lines` : `y = oam[s*4]+1`, `if (y>=240) continue` ; `ppu.c:440-471` et `render_line` `ppu.c:744-783` | conforme (vérifié : 8×16 bascule les deux tuiles et le flip vertical les échange ; Y=0 → lignes 1..8 ; Y>=239 hors écran) | `test_nes_e2e.py` (sprite 0 8×8), `nes_vulkan_test.c` (8×16, flips aléatoires) | nul | ajouter test dédié bords Y=0/238/239/255, flips 8×16, palette. Effort S |
| **Priorité entre sprites (indice OAM le plus bas prioritaire)** | `PPU_sprite_priority.txt` : « Sprites with lower OAM indices are drawn in front. For exam […]» ; quirk : un sprite de priorité arrière d'indice plus bas masque un sprite avant d'indice plus haut et laisse voir le fond | `ppu.c:437-471` (panneau) : liste par indices OAM croissants (`440-451`), puis boucle **`while (n--)`** dessine de l'indice le plus **haut** au plus bas ; chaque sprite saute si `cur & 32` (`467`) → l'indice le plus **haut** gagne ; `ppu.c:744-783` (référence) : boucle `sprite` croissante (`753` ou `__SSE2__` `748`) et réécrit `ppu->row[spx]` à chaque sprite opaque → l'indice le plus **haut** écrase le plus bas ; `nes_ppu.comp:77-116` boucle `s=0..63` croissante et réécrit `result` → même inversion | **divergent (majeur)** : priorité des sprites inversée dans les 3 renderers | `nes_vulkan_test.c` compare GPU au renderer logiciel (même modèle faux) ; `test_nes_e2e.py` n'a qu'un sprite | **élevé** (dès que deux sprites se chevauchent : SMB3, nombreux jeux ; le quirk de priorité SMB3 est explicitement cité par `PPU_sprite_priority.txt`) | réécrire la composition : sélectionner pour chaque pixel le premier sprite opaque en ordre OAM croissant (0→63), mémoriser sa priorité, puis composer avec le fond (sprite arrière + fond opaque → fond, mais le sprite d'indice inférieur bloque quand même les sprites d'indice supérieur) ; appliquer la même règle au panneau, au renderer de référence et au shader Vulkan ; test à 2 sprites qui se chevauchent avec indices/priorités croisés et pixel de fond opaque (attendu selon `PPU_sprite_priority.txt`). Effort M/L |
| Limite de 8 sprites par ligne | `PPU_OAM.txt` §Internal operation : les 8 premiers sprites en portée (ordre OAM) sont copiés ; `PPU_sprite_evaluation.txt` §Overview | `ppu.c:442-451` : construit `list[8]` en ordre OAM croissant et s'arrête à 8 ; `ppu.c:758` `if (++found > 8) break;` | conforme pour le choix des 8 | `nes_vulkan_test.c` (aléatoire) | nul | test >8 sprites sur une ligne vérifiant que les 9e+ sont ignorés. Effort S |
| Sprite 0 hit : conditions, x=255 exclu, masque gauche, opacité, priorité ignorée, une fois par trame | `PPU_OAM.txt` §Sprite 0 hits ; `PPU_registers.txt` §Sprite 0 hit flag ; `PPU_rendering.txt` §Visible scanlines (cycle 2, premier hit) | `ppu.c:417-430` `nes_ppu_hit` : parcourt `px<255` (`423`), saute si `!(mask & MASK_SPR_LEFT) && px<8` (`424`), teste `((lo\|hi)&0x80)` et `line[ROW_AT(s)] & 6` (`425`), pose `ST_SPRITE0` ; appelé avant de dessiner les sprites (`453`) et seulement si `list[0]==0 && BG && !ST_SPRITE0` ; `render_line` `ppu.c:778-779` : `sprite == 0 && bg_index && px < 255 && bg_on` ; effacement seulement ligne 261 (`807-808`) | conforme pour les conditions ; **timing ligne** (hit vu par le CPU une ligne plus tard) | `test_nes_e2e.py` (sprite 0 sur tuile, `hit_mismatch=0`), `nes_vulkan_test.c` (hit CPU) | faible à moyen (splits décalés d'une ligne ; conditions elles-mêmes correctes) | conserver la logique ; déplacer le hit au dot exact si passage par dots ; tests x=254/255, colonne gauche, transparence, priorité arrière, sprite 0 masqué par sprite 1 ? (non, sprite 0 est premier s'il est en portée) ; test double hit bloqué. Effort M |
| Débordement sprites (`$2002` bit 5) et bug matériel | `PPU_registers.txt` §Sprite overflow flag ; `PPU_sprite_evaluation.txt` §Sprite overflow bug : flag posé après 8 sprites si la recherche « en diagonale » trouve une valeur Y en portée (faux positifs/négatifs) | Aucun : `ppu.c:758` commentaire « no overflow flag yet » ; `ST_OVERFLOW` inexistant ; bit 5 de `$2002` toujours 0 | **absent** | aucun | moyen (jeux utilisant le débordement comme timer ; `Camerica.txt` cite Bee 52 ; la doc cite aussi des jeux de test) | implémenter l'évaluation avec le bug (algorithme `PPU_sprite_evaluation.txt` §Details) ou au minimum le drapeau exact basé sur l'algorithme ; test 9 sprites alignés (faux positif/négatif attendu) et `$2002` bit 5 effacé ligne 261. Effort M |
| Évaluation depuis OAMADDR pendant le rendu | `PPU_registers.txt` §OAMADDR §Values during rendering : OAMADDR détermine le début de l'évaluation et peut faire d'un autre sprite le « sprite 0 » | `ppu.c:305-318` évalue toujours les 64 sprites depuis l'indice 0 ; `sprite0_on`/`nes_ppu_hit` supposent le sprite 0 (`oam[0..3]`) ; OAMADDR ignoré | divergent (cas OAMADDR non nul au démarrage du rendu) | aucun | faible à moyen (jeux laissant OAMADDR non nul ; `PPU_OAM.txt` §Internal operation / `PPU_registers.txt`) | si OAMADDR non nul au début d'évaluation, commencer la lecture à `(oam_addr>>2)` et traiter le premier trouvé comme unité 0 ; test `$2003=$10` en début de ligne. Effort M |
| Rendu sprites pendant le rendu (secondaire/OAMADC) et OAM décroissance | `PPU_OAM.txt` §Dynamic RAM decay ; `PPU_registers.txt` §OAMDATA ; `PPU_sprite_evaluation.txt` §Rendering disable or enable | OAM statique, pas de décroissance, pas de secondary OAM visible ; décroissance rarement utile (doc : « Most emulators do not simulate the decay ») | conforme aux usages courants | — | faible | documenter ; test optionnel. Effort S |

### 3.5 Couleurs, palette, gris/emphasis

Référence : `PPU_palettes.txt` ; `PPU_registers.txt` §PPUMASK §Color control ;
`PPU_registers.txt` §PPUDATA §Reading palette RAM.

| Élément | Référence | Code | Statut | Test existant | Impact | Correction et test |
|---|---|---|---|---|---|---|
| Table de 64 couleurs RGB565 | `PPU_palettes.txt` (palette composite NTSC, dépend des révisions et de l'emphasis) | `ppu.c:21-32` : table `nes_colors[64]` commentée « classic 2C02 mix used by nes-py (FCEUX-style) » ; mêmes valeurs dans `nes_ppu.comp:12-21` | partiel (approximation FCEUX ; pas de variante PAL/Dendy/2C02 réelle) | `test_nes_e2e.py:317-347` (backdrop bleu et tuile grise), `nes_vulkan_test.c` compare au renderer logiciel | faible à moyen (couleurs différentes d'une capture composite réelle ; les jeux ne testent pas les valeurs RGB) | garder la table comme approximation documentée ; ajouter éventuellement une table par révision/PAL ; test de stabilité seulement. Effort S |
| Miroirs de palette `$3F10/$3F14/$3F18/$3F1C` | `PPU_palettes.txt` (miroirs de `$3F00/$3F04/$3F08/$3F0C`) | `ppu.c:171-174` : si `(idx & 0x13) == 0x10` alors `idx &= 0x0F` ; écrit bien `$3F10→0`, `$14→4`, `$18→8`, `$1C→12` | conforme à l'écriture | `nes_vulkan_test.c` écrit des palettes aléatoires | nul | test explicite des 4 miroirs en écriture/lecture (voir lecture palette divergente). Effort S |
| Couleurs 0 des 4 palettes de fond = backdrop ; 4/8/12 non lues | `PPU_registers.txt` §PPU palettes / `PPU_registers.txt` §$2007 write : « colour 0 of every palette shows the backdrop; 4, 8 and 12 are never read » | `ppu.c:289` `spal[i] = ... palette[(i & 3) ? i : 0]` ; `ppu.c:596-598` `palette_color` ; `render_line` `pair_build` `pair_idx` color 0 → 0 (`ppu.c:614-619`) ; `palette[16]` (sprite palette 4 couleur 0) jamais utilisé | conforme | `nes_vulkan_test.c` | nul | — |
| Gris (bit 0 PPUMASK) | `PPU_registers.txt` §Color control : `couleur &= $30` ; s'applique aussi à la lecture palette | Non implémenté (`mask` bit 0 ignoré) | absent | aucun | moyen (écrans de pause/mort/fondus en gris dans plusieurs jeux) | appliquer `& 0x30` à l'index palette effectif dans les tables de rendu (panneau, référence, GPU) et à la lecture `$2007` palette ; test avec `$2001` bit 0 et palette `$16` → `$10`. Effort S |
| Emphasis (bits 5-7 PPUMASK) | `PPU_registers.txt` §Color control : assombrit les deux autres composantes ; ordre PAL/Dendy différent ; indépendant du gris | Non implémenté | absent | aucun | faible à moyen (effets de teinte/assombrissement ; certains jeux changent l'emphasis pour des transitions) | appliquer un assombrissement/teinte aux couleurs RGB565 selon les 3 bits (table dédiée) ; test des 8 combinaisons. Effort M |
| Lecture palette via `$2007` | `PPU_registers.txt` §Reading palette RAM : valeur immédiate, 6 bits + open bus bits 7-6, modifiée par gris ; buffer chargé depuis nametable sous-jacente | `ppu.c:121-129` retourne toujours `ppu->buffer` (ancien contenu) ; le buffer est bien chargé depuis `nametable[mirror(at & 0x2FFF)]` mais la valeur palette n'est jamais renvoyée | **divergent** | aucun | moyen (jeux relisant la palette ; tests) | voir §3.1 `$2007` ; test des 32 adresses + miroirs + gris. Effort S |
| Palette corruption / écriture pendant rendu | `PPU_registers.txt` §Palette corruption, §PPUMASK (couper rendu avec `v` dans `$3C00-$3FFF`) | Non modélisé | absent | aucun | faible (rare) | optionnel ; documenter. Effort L |

### 3.6 OAM et DMA côté PPU

Référence : `PPU_OAM.txt` ; `PPU_registers.txt` §OAMDMA ; `DMA.txt`.

| Élément | Référence | Code | Statut | Test existant | Impact | Correction et test |
|---|---|---|---|---|---|---|
| OAM 256 octets, adressage `$2004`/`$4014`, `oam_dirty` | `PPU_OAM.txt` ; `PPU_registers.txt` | `ppu.h:38-46`, `nes.h:47-48`, `nes.c:74-79`, `ppu.c:120`, `145-147`, `305-319` | conforme pour le stockage et le cache des masques par ligne (`oam_dirty` invalidé sur `$2004`, DMA, changement 8×16, chargement d'état) | `test_nes_e2e.py` (DMA OAM), `nes_vulkan_test.c` | nul | test DMA puis lecture `$2004` et rendu. Effort S |
| Décroissance OAM / secondary OAM / lecture `$2004` pendant rendu | `PPU_OAM.txt` §Dynamic RAM decay ; `PPU_registers.txt` §OAMDATA | Pas de décroissance ; `$2004` lit toujours `oam[oam_addr]` | partiel/absent (mineur) | aucun | faible | documenter ; optionnellement modéliser la secondary OAM pour Micro Machines (cité par `PPU_registers.txt`). Effort M |

### 3.7 Timing par ligne, NTSC/PAL, warm-up, trame impaire

Référence : `PPU_rendering.txt` §Line-by-line timing et §PAL ;
`PPU_frame_timing.txt` (§Even/Odd Frames, §CPU-PPU Clock Alignment, §VBL Flag Timing) ;
`PPU_power_up_state.txt` ; `PPU_registers.txt` intro (écritures ignorées ~29658 cycles).

| Élément | Référence | Code | Statut | Test existant | Impact | Correction et test |
|---|---|---|---|---|---|---|
| Trame NTSC 262 lignes × 341 dots, 3 dots par cycle CPU | `PPU_rendering.txt` §Line-by-line timing : 262 lignes, 341 dots, 1 cycle CPU = 3 dots ; `CPU.txt` : 1,789773 MHz, trame ≈ 29780,667 cycles CPU | `nes.c:237-266` : 262 lignes, `line_until += 113`, `dots += 2` puis +1 tous les 3 → 341/3 cycles ; `nes_frame_rest` boucle `line < 262` | conforme pour le nombre de lignes/dots et le budget CPU (moyenne exacte sur 3 trames) | `test_nes_e2e.py` (60 trames stables), `6502_bench.py` | nul sur la durée moyenne ; voir NMI/timing ligne | test de durée exacte sur 3 trames (au cycle près). Effort S |
| Trame paire/impaire : saut d'un dot sur trame impaire si rendu actif | `PPU_frame_timing.txt` §Even/Odd Frames ; `PPU_rendering.txt` §Pre-render scanline : la trame impaire est un dot plus courte si rendu actif | `nes.c:237-266` : 262×341 dots fixes pour toutes les trames ; aucun drapeau pair/impair ni saut | absent | aucun | faible (tests vidéo composites ; quelques jeux à dot crawl) | ajouter un drapeau de trame et retrancher un dot à la ligne 261 les trames impaires si rendu actif ; test de durée sur 2 trames rendu actif/inactif. Effort S |
| PAL (312 lignes, 70 lignes de VBlank, 3,2 dots/cycle CPU, CPU 1,662607 MHz) | `PPU_rendering.txt` §Line-by-line timing §PAL ; `CPU.txt` §Frequencies ; `PPU_registers.txt` §PPUMASK/PPU_rendering §PAL (bord noir) | Aucun support : `nes.c:237` 262 lignes, `nes.c:239-245` tiers 2/3 (341/3), `apu.c:27` `NES_APU_CPU_HZ 1789773`, `nes_ppu_reset` pas de région ; générateur `generator.cpp:181` ne lit pas le bit TV system | **absent** | aucun | **élevé** pour les ROMs PAL (vitesse ~20 % trop rapide, mauvaise cadence VBlank/IRQ/APU, mauvaise hauteur d'image) ; nul pour NTSC | ajouter un mode région PAL (lire flag iNES/NES 2.0 ou forcer par option) : 312 lignes, 341 dots à 3,2 dots/cycle, CPU 1662607 Hz, APU 50/100/200 Hz, tables PAL noise/DMC, bord noir ; tests de cycles/trame et de tempo audio. Effort L |
| Bordure / overscan | `PPU_rendering.txt` §Border region, §PAL ; `PPU_overscan.html` | Le renderer ne produit que 256×240 (pas de bordure 16/11/2; pas de bord noir PAL) | partiel (sans bordure ; acceptable pour émulation écran) | aucun | faible | documenter ; optionnellement générer la bordure si capture composite. Effort M |
| Alignement CPU/PPU et courses VBL/NMI | `PPU_frame_timing.txt` §CPU-PPU Clock Alignment, §VBL Flag Timing : alignement à 3 dots près, lecture `$2002` à ±1 dot supprime VBL/NMI, VBL effacé à 6820 dots | Modèle par ligne : pas d'alignement fin, pas de course `$2002`/NMI, VBL posé après le slice CPU de la ligne 241 et effacé après celui de la ligne 261 ; `nes_ppu_line` `ppu.c:801-815` ; NMI armé `nes.c:258-259` | divergent (granularité ligne, courses absentes) | aucun test de course ; `PPU_frame_timing` est la référence des tests `ppu_vbl_nmi` | moyen (voir §2.6 ; tests de précision) | passer à une horloge PPU par dots et échantillonner le CPU à 3 dots/cycle ; implémenter la course de lecture `$2002` ; tests avant/au/après VBL. Effort L |
| Warm-up PPU (écritures ignorées ~29658 cycles, premier VBL à ~27384 cycles) | `PPU_power_up_state.txt` §Initial Register Values et notes ; `PPU_registers.txt` intro | `ppu.c:80-95` `nes_ppu_reset` : pas de verrouillage des écritures ; `ppu->warmup` seulement décrémenté à la ligne 241 (`ppu.c:803`) et positionné par `memscan/src/mach/nesmach.c:11-12,325` (`DP_NES_WARMUP`, défaut 1) ; les projets générés ne le règlent pas (`generator.cpp`, `nes_init` laisse 0) | partiel (seule la première VBlank peut être sautée côté `memscan` ; pas de verrouillage des écritures) | `memscan/tests` / profils compat (BizHawk `DP_NES_WARMUP=0`, FCEUX `DP_NES_RAM_FILL`), pas de test matériel | faible à moyen (ROMs d'init/tests ; jeux commerciaux attendent deux VBlanks) | implémenter le compteur de cycles de warm-up et ignorer `$2000/$2001/$2005/$2006` avant ~29658 cycles ; test d'écriture précoce ignorée et VBL à la bonne ligne. Effort M |
| Timing VBL exact (début ligne 241 dot 1 ; effacement ligne 261 dot 1) | `PPU_frame_timing.txt` §VBL Flag Timing ; `PPU_registers.txt` §PPUSTATUS | `ppu.c:802-815` : événements en fin de ligne (après CPU), ligne 241/261 ; VBL reste lisible pendant la ligne 261 | partiel/divergent (décalage d'environ une ligne, effacement trop tardif) | aucun test exact | moyen | voir lignes précédentes (découpage par dots). Effort L |
| NMI PPU (`$2000` bit 7, ligne 241 dot 1, désactivation) | `PPU_registers.txt` §PPUCTRL §Vblank NMI ; `PPU_rendering.txt` §Vertical blanking lines | `ppu.c:802-806` : renvoie 1 à `line==241` si `ctrl & CTRL_NMI` ; `nes.c:259` met `cpu.nmi_edge=1` ; NMI immédiat à l'activation absent ; NMI non supprimé si `$2002` lu au mauvais moment | partiel/divergent | `test_nes_e2e.py` (NMI à chaque trame), `nes_port_fixture.py` | moyen | implémenter au moment du dot 1 de la ligne 241, l'activation immédiate pendant VBL et la course `$2002` ; tests. Effort M/L |

### 3.8 Renderers panneau, référence, GPU et hôtes

| Élément | Référence | Code | Statut | Test existant | Impact | Correction et test |
|---|---|---|---|---|---|---|
| Renderer panneau 160×128 (ou 176) | `ppu.h:78-84` (contrat interne) ; filtre boîte 256→160, lignes fusionnées | `ppu.c:216-593` ; `nes_ppu_set_rows` `ppu.c:76-78` ; tables `pair53`/`pair44` ; masque assembleur ARM `ppu_asm.S` ; tests `test_nes_e2e.py` (`out_mismatch=0`, `hit_mismatch=0`, rows 128/176) | conforme au contrat interne (largeur et filtres vérifiés) ; hérite des divergences du modèle de rendu (priorité sprites inversée, gris/emphasis) | `test_nes_e2e.py` (plusieurs plans, skip), `nes_vulkan_test.c` | hérite des impacts §3.4/§3.5 | corriger le modèle commun ; garder le test panneau contre référence interne mais ajouter un oracle matériel externe pour la priorité/couleurs. Effort S/M |
| Renderer de référence 256×240 (`NES_PPU_REFERENCE`) | Idem contrat `ppu.h:56-62, 71-74` | `ppu.c:595-799` : `render_line`, `palette_color`, `pair_build` (SSE2/`M0_PAL16`) ; utilisé par hôte, PC, `nes_ppu.comp` oracle ; `nes_host.c:51-57` découpe `pixels[x + ppu.x]` | conforme au contrat interne (largeur 264→256 avec fine X vérifiée) ; **même bug de priorité sprites** ; palette/read/gris absents | `test_nes_e2e.py` (hash/image), `nes_vulkan_test.c` (comparaison pixel à pixel) | élevé via priorité sprites | corriger `render_line` avec la règle `PPU_sprite_priority.txt` ; ajouter test de chevauchement. Effort M |
| Shader GPU `nes_ppu.comp` et capture | `m0boy/docs/platform/nes/VULKAN.fr.md` (contrat : oracle = `render_line`, pixels identiques) | `nes_capture.c:17-41` capture ctrl/mask/x/v/miroir + CHR/NT dirty + palette + OAM par ligne ; `nes_ppu.comp:53-119` ; test `nes_vulkan_test.c` (24+8 trames aléatoires, CHR-RAM) ; test PC `test_pc_target.py` avec/sans Vulkan | conforme au renderer de référence (même modèle, donc mêmes divergences de priorité/couleur/grille ligne) | `nes_vulkan` (si Vulkan présent), `test_pc_target.py` | hérite de §3.4/§3.5 | aligner le shader sur la composition corrigée ; capture déjà par ligne, donc les corrections ligne s'appliquent ; test pixel chevauchement. Effort M |
| Capture : écritures en cours de ligne | `VULKAN.fr.md` §Fonctionnement : « écritures en cours de ligne ne sont pas représentées » | `nes_capture.c:17-41` capture l'état de la ligne au moment de `nes_ppu_line` ; pas d'historique intra-ligne | conforme à sa limite documentée | `nes_vulkan_test.c` (écritures mi-trame entre lignes, pas mi-ligne) | moyen pour effets mi-ligne | documenter ; si passage par dots, capturer par segment. Effort L |
| Hôte `--no-render` (`nes_skip_render`) | Commentaire `ppu.h:25-26` : « guest-visible PPU event timing stays » | `ppu.c:817` `if (nes_skip_render) return 0;` **avant** le calcul sprite 0 et **avant** les incréments `v`/reload (`ppu.c:843-855`) → le mode mesure modifie l'état PPU visible par le CPU (scroll, sprite 0) | **divergent** (par rapport à son propre contrat) | utilisé par `6502_bench.py`/mesures de port, pas testé pour l'état invité | faible (outil de mesure ; les benchmarks sans PPU ne voient pas les écritures) | déplacer le test `nes_skip_render` après les mises à jour d'état invité (sprite 0, incréments `v`, panel_row) et ne sauter que le calcul des pixels/tables ; test comparant l'état CPU/PPU avec/sans `--no-render` sur fixture utilisant sprite 0/scroll. Effort S |
| Hôte, PPM/WAV, état | Contrat hôte `nes_host.c` | `nes_host.c:166-196` (frames, input, audio), `338-350` PPM 256×240, `317-337` WAV 8 bits mono 11025 Hz ; `--save-state/--load-state` `293-316` | conforme pour l'hôte ; voir §3.4/§4 pour le rendu et §5 pour les sauvegardes | `test_nes_e2e.py` (PPM, WAV via port), `test_pc_target.py` | nul (hôte) | — |

---

## 4. APU (2A03)

Référence générale : `APU.txt`, `APU_Pulse.txt`, `APU_Sweep.txt`, `APU_Envelope.txt`,
`APU_Triangle.txt`, `APU_Noise.txt`, `APU_Length_Counter.txt`,
`APU_Frame_Counter.txt`, `APU_DMC.txt`, `APU_Mixer.txt`.

L'APU de `m0boy` est un modèle échantillonné : `nes_apu_render` avance chaque canal de
`cycles` CPU par échantillon (`apu.c:333-387`), sans horloge APU liée au CPU pendant
`nes_frame`. `apu.h:1-5` annonce explicitement les limites : DMC silencieux, IRQ de
compteur de trame masquée, « Sound renders a frame at a time ». Le registre `memscan`
décrit l'APU dans `src/profiles/nes.c:99-102`.

### 4.1 Vue des registres `$4000-$4017`

| Adresse | Référence | Code | Statut | Test existant | Impact | Correction et test |
|---|---|---|---|---|---|---|
| `$4000`/`$4004` (pulse 0/1 `$4000/$4004`) | `APU.txt` §Pulse ; `APU_Pulse.txt` §Pulse settings : `DDLC VVVV` duty, halt/loop, constante, volume | `apu.c:62-68` stocke `duty`, `envelope_halt`, `envelope_const`, `envelope_vol` | conforme pour le stockage ; voir sémantique en §4.2 | `test_nes_e2e.py` n'utilise pas l'APU ; `nes_port_fixture.py` écrit `$4000/$4001/$4002/$4003` (SOURCE_HEAD) et compare WAV port/fidèle seulement (même modèle) | — | — |
| `$4001`/`$4005` (sweep) | `APU_Sweep.txt` §Sweep control : `EPPP NSSS` ; écriture met le drapeau reload du sweep | `apu.c:75-82` stocke `sweep_on`, `sweep_period`, `sweep_negate`, `sweep_shift`, `sweep_reload=1` | stockage conforme ; sémantique divergente §4.2 | aucun | — | — |
| `$4002`/`$4006` (timer bas) | `APU_Pulse.txt` : 8 bits bas du timer, conserve bits hauts | `apu.c:84-86` `(timer & 0x0700) \| value` ; pour noise réécrit `timer[3]` avec `noise_period[value & 0x0F]` | conforme pour pulse ; bruit §4.3 | aucun | — | — |
| `$4003`/`$4007` (timer haut + longueur) | `APU_Pulse.txt` : `LLLL LTTT`, longueur chargée si bit enable, redémarre enveloppe et phase | `apu.c:88-94` : met bits hauts `(value & 7) << 8` ; si enable met `length[voice] = length_table[(value >> 3) & 0x1F]` et `seq[voice] = 0` pour pulse | partiel (longueur/phase ; **pas de redémarrage d'enveloppe**) | aucun | moyen (enveloppes) | voir §4.2 |
| `$4008` triangle | `APU_Triangle.txt` §Linear counter control : `CRRR RRRR` (C = halt length + contrôle linear ; R = reload linear) | `apu.c:68` `/ $4008` : `apu->triangle_halt = value & 0x80;` **les 7 bits de reload R sont ignorés** | divergent/absent | aucun | moyen (coupures/durées triangle ; `APU_Triangle.txt` §Halting triangle) | stocker `triangle_reload_value = value & 0x7F` et implémenter le compteur linéaire (§4.3) ; tests $4008=$80 puis $FF, et R variable. Effort M |
| `$4009`/`$400D`/`$400E` bruit | `APU_Noise.txt` §Noise mode and period : `M--- PPPP`, M = mode périodique 93/31 pas, P = période | `apu.c:84-86` : `$400E` met `timer[3] = noise_period[value & 0x0F]` ; **bit 7 M ignoré** | partiel (période seulement) | aucun | moyen (bruit métallique/percussions) | stocker le bit M et choisir la rétroaction bit 0 ^ (M ? bit 6 : bit 1) ; test LFSR mode périodique. Effort S |
| `$400F` longueur bruit | `APU_Noise.txt` §Length counter load : `LLLL L---`, redémarre l'enveloppe (sans changer la période) | `apu.c:88-94` : met la longueur si enable, **ET `apu->timer[3] = noise_period[value & 0x0F]`** (`apu.c:90`) avec `value` = octet de longueur (dont les bits 3-6 sont l'index de longueur) → **écrase la période du bruit à chaque écriture de longueur** | **divergent** | aucun | **moyen à élevé** (pitch du bruit faux à chaque note : index de longueur pair → période 4, impair → période 202, etc.) | supprimer la réécriture de `timer[3]` dans le cas 3 ; test $400E=$05 puis $400F=$08/$00 vérifiant la période inchangée. Effort S |
| `$4010` DMC flags/rate | `APU_DMC.txt` §Flags and sample playback rate : `IL.. RRRR` | `apu.c:53-60` : `voice > 3` et `reg != 0x15` → retour sans effet | absent | aucun | voir §2.8 | implémenter DMC. Effort L |
| `$4011` DMC direct load | `APU_DMC.txt` §Direct counter load : niveau 7 bits même hors lecture | ignoré | absent | aucun | moyen (nombreux jeux utilisent `$4011` pour volume triangle/bruit ou PCM) | implémenter le compteur 7 bits et son mélange ; test niveau `$4011` audible dans le mixer. Effort M |
| `$4012`/`$4013` DMC adresse/longueur | `APU_DMC.txt` : adresse `$C000+A*64`, longueur `L*16+1` | ignorés dans le runtime ; mémorisés côté `memscan/src/mach/nes_machine.c:78-79` pour le typage de copie seulement | absent (émulation) / partiel (exploration) | `core_nes_dmc_copy` | voir §2.8 | implémenter. Effort L |
| `$4015` écriture | `APU.txt` §Master Control / Status : `---D NT21` ; 0 force la longueur à 0 ; D pilote DMC ; toute écriture efface l'IRQ DMC | `apu.c:54-58` : `enable = value & 0x1F` ; si bit i (0..3) à 0, `length[i] = 0` ; bit 4 seulement stocké, aucun DMC | partiel (canaux 0-3 ; DMC absent) | `nes_port_fixture.py` écrit `$4015=$0F` | faible à moyen | ajouter DMC et effacement IRQ ; test `$4015` bit4 et lecture. Effort L |
| `$4015` lecture | `APU.txt` §Master Control / Status : `IF-D NT21` ; bit 6 IRQ trame, bit 5 open bus, bit 4 DMC actif, bits 3-0 length>0 ; lecture efface IRQ trame | `apu.c:100-105` : renvoie uniquement `bits 0..3 = length[i] != 0` ; bit 4/5/6/7 toujours 0 ; pas d'effacement d'IRQ trame | partiel | aucun | moyen si jeux interrogent DMC/IRQ ; statut length correct | retourner bit4 DMC actif, bit6 frame IRQ, bit5 open bus ; effacer frame IRQ à la lecture ; test. Effort M |
| `$4017` frame counter | `APU_Frame_Counter.txt` §Control register : `MI.. ....` ; M = mode extern sync (5 pas), I = inhibit IRQ ; écriture remet le compteur à 0, génère quarter+half si M=1 (effets 3/4 cycles après) | `apu.c:59` : retour immédiat, **`$4017` totalement ignoré** | absent | aucun | moyen (IRQ de trame et mode 5 pas utilisés par certains jeux/musiques ; synchronisation des enveloppes) | implémenter le compteur de trame (4/5 pas, reload sur écriture, demi/quart frames immédiats, IRQ trame) ; tests de cadence et d'IRQ. Effort M |
| Note registre `memscan/src/profiles/nes.c:101-102` | `APU.txt` §Master Control / Status et `APU_Frame_Counter.txt` | texte : « `$4015` ... bit 6 DMC » (faux : bit 4 = DMC actif, bit 6 = IRQ de trame) ; « `$4017` bit 7 inhibe l'IRQ de trame, bit 6 masque vers IRQ » (faux : bit 7 = mode M, bit 6 = inhibit I) | divergent (documentation/registre seulement ; le code runtime ignore de toute façon `$4017`) | `nes_regs_parity.py` (adresses seulement) | faible (trompe les développeurs d'outils) | corriger les libellés de `dp_nes_regs` ; test de parité textuelle si souhaité. Effort S |

### 4.2 Pulse 1 et 2 (duty, timer, enveloppe, sweep, longueur)

| Élément | Référence | Code | Statut | Test existant | Impact | Correction et test |
|---|---|---|---|---|---|---|
| Séquence de duty 12,5/25/50/75 % | `APU_Pulse.txt` §Duty Cycle Sequences (table de séquence et forme d'onde ; le compteur lit la table dans l'ordre 0,7,6,5,4,3,2,1) | `apu.c:11-14` : `duty_table` reprend la table de séquence ; `seq` incrémenté par `timer_run` (`apu.c:253`) et indexe `duty_table[seq]` dans l'ordre croissant 0..7 ; reset `$4003` `seq=0` | partiel (rapport cyclique correct 1/8, 2/8, 4/8, 6/8 ; **phase/ordre inversés** par rapport à la forme d'onde matérielle) | aucun test APU dédié | faible (phase/décalage d'un huitième de période ; inaudible isolément, sensible en battement entre canaux) | faire défiler la séquence selon l'ordre matériel (index 0,7,6,5,4,3,2,1 ou table réordonnée) ; test de forme d'onde sur un cycle complet. Effort S |
| Timer pulse : pas tous les `2*(t+1)` cycles CPU, période `fCPU/(16*(t+1))` | `APU_Pulse.txt` §Sequencer operation et §Timer ; `APU.txt` §Pulse : `f = fCPU / (16 × (t+1))` | `apu.c:232`, `252`, `247` : `timer_run(&c, 2u * timer + 1u, ...)` ; `timer_run` `apu.c:161-176` période = argument + 1 → `2*(timer+1)` cycles CPU par pas | conforme | aucun | nul | test de fréquence mesurée pour t=100 et t=0. Effort S |
| Silence si `t < 8` | `APU.txt` §Pulse et `APU_Pulse.txt` §Mixer output : `t < 8` silence | `apu.c:210` `on = length[i] && timer[i] >= 8` ; `229` `if (!length \|\| timer<8)` passe silencieuse | conforme | aucun | nul | test t=7 vs t=8. Effort S |
| Enveloppe pulse : start flag, decay 15→0, période V+1 × 240 Hz, boucle L, constante C | `APU_Envelope.txt` : écriture `$4003` met start flag ; au tick : si start → decay=15, diviseur rechargé à V, start effacé ; sinon décrémente diviseur (recharge V à 0), décrémente decay, reboucle à 15 si L ; C sélectionne sortie mais l'enveloppe tourne toujours | `apu.c:109-113` : `if (envelope_const) return;` (enveloppe **arrêtée** en volume constant, contraire à la doc) ; `pulse_envelope` décrémente `envelope` à chaque tick 240 Hz sans diviseur V+1 ; **aucun start flag** : `$4003` ne recharge pas l'enveloppe (`apu.c:91-94`), `nes_apu_reset` met `envelope=0` (`apu.c:42`) → une note sans boucle (L=0) démarre à 0 et ne monte jamais à 15 ; avec L=1 elle reboucle à 15 seulement après 0 ; `envelope_vol` sert seulement si C=1 | **divergent** | aucun test audio ; `nes_port_fixture.py` utilise C=1 volume 0 | **élevé** en audio (instruments à enveloppe dégressive/percussion souvent silencieux ou mauvais rythme) | implémenter start flag + diviseur V+1 + boucle, faire tourner l'enveloppe même en C=1 ; tests : note `$4003` avec L=0/V=2 → 15,13,11… ; L=1 reboucle ; C=1 n'arrête pas le compteur. Effort M |
| Sweep pulse : période, reload, negate (Pulse 1 = complément à 1 : `−delta−1`, Pulse 2 = complément à 2 : `−delta`), mute si cible > `$7FF` ou période < 8, cible bornée à 0 | `APU_Sweep.txt` §Sweep unit operation | `apu.c:123-136` : `sweep_reload`/`sweep_div` ; mais `target = negate ? timer - delta - (i ? 1 : 0) : timer + delta` → **Pulse 1 (`i=0`) n'a pas le −1, Pulse 2 (`i=1`) l'a** (inversé) ; update seulement si `sweep_on && shift && timer >= 8` et `target < 0x800` (cible négative non bornée à 0, pas de mute si cible > `$7FF` : le canal continue à l'ancienne période ; mute absent même sweep désactivé) | **divergent** | aucun | moyen (sweeps montants/descendants : mauvaise note d'un cran, notes aiguës non coupées) | corriger `-(i==0 ? 1 : 0)`, borner la cible à 0, calculer le mute séparément de l'activation du sweep et couper la sortie si cible > `$7FF` ; test Pulse 1 vs 2 en negate, mute cible > `$7FF` et sweep désactivé. Effort M |
| Longueur pulse : chargement si enable, décrément à 120 Hz bloqué par halt L, silence à 0 | `APU_Length_Counter.txt` §Clocking, §Length table ; `APU_Pulse.txt` §$4003 | `apu.c:119-122` : `halted = i<2 ? envelope_halt[i] : ...` ; `apu.c:91-92` chargement `length_table` si enable | conforme pour pulse | aucun | nul | test des 32 entrées de table et du halt. Effort S |

### 4.3 Triangle

| Élément | Référence | Code | Statut | Test existant | Impact | Correction et test |
|---|---|---|---|---|---|---|
| Timer triangle cadencé au cycle CPU, période `fCPU/(32*(t+1))` | `APU_Triangle.txt` §Sequencer operation | `apu.c:262-298` `timer_run(c, timer[2], run)` avec `run` en cycles CPU ; `timer_run` période = `timer+1` cycles | conforme | aucun | nul | test de fréquence (t=100). Effort S |
| Séquence 32 pas 4 bits `15..0, 0..15` | `APU_Triangle.txt` §Sequencer operation : « 15,14,...,0,0,1,...,15 » ; phase non remise à zéro ; à l'allumage/reset phase 0 sortie 15 (`CPU_power_up_state.txt`) | `apu.c:15-18` `triangle_steps` = `0,1,...,15,15,...,0` ; sortie `>> 1` (`apu.c:294`) donc **0..7** au lieu de 0..15 ; phase inversée ; reset `seq=0` → sortie 0 | **divergent** (phase inversée et amplitude divisée par 2) | aucun | moyen (timbre/phase et équilibre de volume faussés) | utiliser la séquence `15..0,0..15` sans `>>1` ; test des 32 pas et de la valeur reset. Effort S |
| Compteur linéaire : reload R sur tick 240 Hz, décrément, clear reload si C=0 ; halt triangle si length=0 ou linear=0 | `APU_Triangle.txt` §Linear counter control ; `APU.txt` §Linear Counter | `apu.c:68` ignore R ; `apu.c:262-269` `triangle_run` : aucun compteur linéaire ; `triangle_linear` n'est **jamais écrit** ; `triangle_reload` mis à 1 par `$400B` (`apu.c:95`) et n'est effacé que si `!length && !halt` bizarrement → le triangle joue tant que length>0 ; écrire `$4008=$80` pour le couper ne coupe pas si `triangle_reload` reste 1 | **absent / divergent** | aucun | **élevé** en audio (notes triangle qui ne s'arrêtent pas, méthode `$4008=$80` inopérante, durées fausses) | implémenter le compteur linéaire (reload R sur quart de trame si reload flag, décrément sinon, clear reload si C=0) et la condition de sortie `length && linear` ; tests $4008/$400B, `$80` halt, durée R. Effort M |
| Silence triangle : « hache » le séquenceur mais conserve la dernière valeur de sortie | `APU.txt` §Triangle | `apu.c:294` `if (apu->length[2]) ch->mix[s] += ...` : si length=0, sortie 0 (au lieu de dernière valeur) ; pas de compteur linéaire | divergent (cas silence) | aucun | faible à moyen (pop/clic ; certains jeux coupent le triangle) | maintenir un niveau de sortie constant égal au dernier pas quand le séquenceur est arrêté ; test. Effort S |

### 4.4 Bruit

| Élément | Référence | Code | Statut | Test existant | Impact | Correction et test |
|---|---|---|---|---|---|---|
| Périodes NTSC 4,8,16,32,64,96,128,160,202,254,380,508,762,1016,2034,4068 cycles CPU | `APU_Noise.txt` §Noise mode and period : table NTSC | `apu.c:19-21` table conforme ; mais `timer_run(&c, apu->timer[3], ...)` (`apu.c:306,311,320,326`) a une période `timer+1` → **une période de 5,9,17… cycles CPU au lieu de 4,8,16…** (décalage systématique +1) | **divergent** (off-by-one) | aucun | moyen (hauteur du bruit globalement fausse, surtout aux périodes courtes : 4→5 = −25 %) | passer `timer[3] - 1` à `timer_run` ou corriger la table ; test des 16 périodes mesurées. Effort S |
| LFSR 15 bits, feedback bit0 ^ bit1 (mode long 32767), mode périodique bit0 ^ bit6 (93/31), init 1, reset inchangé | `APU_Noise.txt` §Operation ; `CPU_power_up_state.txt` §APU : LFSR initial `$0000` (premier clock insère 1) ; reset ne change pas le LFSR | `apu.c:45` `lfsr = 1` dans `nes_apu_reset` (y compris reset) ; `apu.c:183-187` `lfsr_run` feedback `(r ^ (r>>1)) & 0x3FFF` → bit14 = bit0 ^ bit1 (mode long) ; **bit 6 (mode périodique) jamais utilisé** ; `apu.c:327` sortie quand `!(lfsr & 1)` | partiel (mode long conforme à la table, mode périodique absent, reset remet 1) | aucun | moyen (bruit métallique/percussion manquant) | ajouter le mode périodique (bit 7 de `$400E`), ne pas réinitialiser le LFSR au reset ; test de séquence 93 pas. Effort S |
| Volume/enveloppe bruit | `APU_Noise.txt` §Noise envelope settings ; `APU_Envelope.txt` | `apu.c:114-118`, `300-331` : même bug d'enveloppe que pulse (start flag absent, diviseur V+1 absent, `envelope_const` arrête l'enveloppe) ; **`length_clock` pour i=3 utilise `halted=0` (`apu.c:120`) au lieu de `envelope3_halt`** → le bruit avec loop L=1 s'arrête quand la longueur expire | **divergent** | aucun | moyen à élevé (bruit en boucle coupé, enveloppe silencieuse) | corriger `halted` pour le bruit (`envelope3_halt`), partager l'enveloppe corrigée ; tests loop/halt et enveloppe. Effort S |

### 4.5 DMC, compteur de trame, IRQ, mixeur, horloge audio

| Élément | Référence | Code | Statut | Test existant | Impact | Correction et test |
|---|---|---|---|---|---|---|
| Canal DMC (lecture mémoire, buffer, shift, compteur 7 bits, taux, boucle, IRQ) | `APU_DMC.txt` (§Sample playback unit operation, §Registers, §Pitch table) | absent (`apu.c:3` commentaire « The DMC plays nothing » ; `apu.c:53-60`) | **absent** | aucun (sauf typage `memscan`) | **moyen à élevé** (audio DPCM absent ; timers DMC IRQ cassent certains jeux) | implémenter DMC + DMA + IRQ (§2.8). Effort L |
| Compteur de trame : pas 1 à 3728/7456/11185/14914 APU cycles (NTSC), 4 pas, demi-trame aux pas 2/4, IRQ au pas 4 si I=0 ; mode 5 pas (M=1) aux pas 1/2/3/4/5 | `APU_Frame_Counter.txt` §Control register, tableaux 4 pas et 5 pas | `apu.c:197-198` : `APU_ENV_CYCLES = 1789773/240 = 7457`, `APU_LEN_CYCLES = 1789773/120 = 14914` cycles CPU ; ticks d'enveloppe chaque 7457, longueurs/sweeps chaque 14914, **pas de mode 5 pas, pas d'IRQ, pas de reset sur écriture `$4017`, pas de clocks immédiats** ; ordre `pulse_mark` (`apu.c:219-222`) enveloppe puis longueur/sweep ; cadence moyenne proche du matériel (±0,01 %) | partiel (cadence de base) / absent (mode 5 pas, IRQ, reset) | aucun | **moyen** (IRQ de trame utilisée comme source de tempo/effets par certains jeux ; `memscan/docs/platform/nes/COUVERTURE.fr.md` reconnaît « IRQ de trame APU non modélisée ») | implémenter le séquenceur complet 4/5 pas, reset sur `$4017`, IRQ bit6 de `$4015` et lignée IRQ CPU ; tests de pas et d'IRQ. Effort M |
| Mixeur non linéaire (formules `pulse_out` + `tnd_out`, interaction DMC/triangle/bruit) et filtres passe-haut/bas | `APU_Mixer.txt` §Formule et §Emulation : `pulse_out = 95.88 / (8128/(pulse1+pulse2)+100)` ; `tnd_out` avec DMC ; filtres 90 Hz/14 kHz (NES) | `apu.c:27-35` table **linéaire** `mix_level[43]` = `128 + mix*120/42` ; somme plafonnée à **42** (`apu.c:383`) alors que le maximum du modèle est 15+15+7+15 = **52** (pulses 15×2, triangle 7, bruit 15) → **écrêtage** des sons forts ; pas de DMC ; pas de filtres ; pas d'interaction de gain | **divergent** (linéaire + écrêtage) | aucun test audio numérique ; `test_nes_port.py` compare deux builds du même modèle | moyen (distorsion/écrêtage, timbre et équilibre différents ; certains jeux utilisent `$4011` pour baisser triangle/bruit, impossible sans DMC) | implémenter les tables non linéaires (`pulse_table[31]`, `tnd_table[203]`) ou la formule exacte, dimensionner la table à 52 minimum (ou sortie 16 bits/filtre), ajouter DMC ; test de niveaux pour combinaisons maximales et de la table. Effort M |
| Horloge APU liée au CPU et rendu audio | `APU.txt` : APU cadencée par l'horloge CPU/2 ; `CPU.txt` 1,789773 MHz NTSC ; trame = 29780,667 cycles CPU | `nes_frame` (`nes.c:235-267`) n'appelle jamais `nes_apu_render` ; l'hôte appelle `nes_audio` après la trame (`nes_host.c:181-192`), avec un nombre d'échantillons calculé sur **29780 cycles** (commentaire `29780.5`) au lieu de 29780,667 ; le frontend console appelle `m0_audio_frame` dans `frame()` (`nes_main.cpp:264`, `301-308`) ; **sans `--wav`, l'hôte n'avance pas du tout l'APU** (longueurs/enveloppes/sweep figés) | **divergent** (couplage et timing) | aucun test ; `test_nes_e2e.py` sans `--wav` n'exerce pas l'APU ; `test_nes_port.py` avec WAV compare port/fidèle | moyen (timing des écritures APU décalé d'une trame, dérive lente ; état `$4015` dépend de la présence de `--wav`) | horloger l'APU dans `nes_frame` au fil des cycles CPU (ou par ligne) et produire les échantillons à partir de l'historique ; au minimum appeler le rendu à chaque trame même sans WAV et utiliser 29780,667 ; test : écriture APU en milieu de trame et vérification de l'échantillon ; `$4015` identique avec/sans `--wav`. Effort M |
| Reset APU | `CPU_power_up_state.txt` §APU : registres à 0 à l'allumage, après reset « unchanged? » ; `$4015` reset = $00 ; LFSR reset inchangé ; triangle phase reset 0 (sortie 15) | `apu.c:37-49` ne réinitialise pas : `envelope_vol`, `envelope_const`, `envelope_halt`, `envelope3_const/vol`, `envelope3`, `envelope3_halt`, `sweep_on/period/negate/shift/reload`, `triangle_halt`, `triangle_linear` ; `lfsr=1` remis à 1 | divergent (reset logiciel incomplet) | aucun | faible à moyen (menu restart sans rechargement process : réglages stale) | initialiser tous les champs (ou conserver ce que la doc dit inchangé) ; test reset après réglages. Effort S |
| `$4017` / IRQ de trame dans `memscan` | Docs internes : `COUVERTURE.fr.md` tableau surfaces : couples NMI/IRQ ✅ mais « IRQ de trame APU non levée par le runtime » ; `src/profiles/nes.c:102` | `nesmach.c` ne lève `cpu.irq_line` que pour MMC3 (`nesmach.c:423-431`) ; aucun APU IRQ | absent (cohérent avec le runtime) | `test_nes_mmc3.c` (MMC3 uniquement) | moyen pour jeux à IRQ APU | implémenter côté APU, puis exposer dans `nesmach` ; test IRQ trame + fork `irq_alt`. Effort M |

---

## 5. Entrées (manettes)

Référence : `Controller_reading.txt` (§$4016 Write, §$4016/$4017 Read, §Clock timing,
§DPCM conflict, §Unconnected data lines and open bus) ; `Standard_controller.txt`
(§Report, §Input, §Output, §Famicom, §PAL) ; `APU_Frame_Counter.txt` (conflits avec `$4016`).

| Élément | Référence | Code | Statut | Test existant | Impact | Correction et test |
|---|---|---|---|---|---|---|
| Séquence standard : écrire 1 puis 0 sur `$4016` bit 0, lire 8 bits A,B,Select,Start,Up,Down,Left,Right sur `$4016` (port 1) et `$4017` (port 2) | `Controller_reading.txt` §Intro et §$4016 Write ; `Standard_controller.txt` §Report | `nes.c:31-42` lecture : si `strobe` haut, retourne `(pad ? input2 : input) & 1` ; sinon compteur `pad_reads` par port (nibble 4 bits), au-delà de 8 retours = 1 ; `shift[pad] & 1` puis `>>=1` ; écriture `$4016` `nes.c:81-89` : `if ((value & 1) && !strobe) { shift[0]=input; shift[1]=input2; pad_reads=0; } strobe = value & 1;` ; `nes_frame` `nes.c:221-222` : si `strobe` haut, recharge `shift` au début de trame | partiel/conforme pour la séquence usuelle 1→0 ; **verrouillage au front montant au lieu du niveau haut/descendant** ; `nes_frame` recharge `shift` mais pas `pad_reads` | `test_nes_e2e.py` (latche 1 puis 0 sur `$4016`, lit A), `test_nes_jmpind.c:60-83` (port 2, `arm_read`), `nes_machine.c` sondes manettes, `test_nes_port.py` | faible (séquences usuelles correctes ; changer l'état des boutons entre front montant et descendant est rare) | verrouiller les 8 bits en continu tant que strobe=1 et figer sur transition 1→0 (ou recharger à chaque écriture 1) ; remettre `pad_reads=0` sur chaque nouveau latch ; tests d'écriture 1/1/0 et changement d'entrée entre 1 et 0. Effort S |
| 9e lecture et suivantes = 1 (manette officielle) | `Standard_controller.txt` §Report : « After 8 bits are read, all subsequent bits will report 1 » | `nes.c:38` : si compteur >= 8 retourne 1 ; compteur saturé (n'incrémente plus) | conforme | `test_nes_e2e.py` ne lit qu'un bit ; `nes_machine.c` doc | nul | test 10 lectures successives → bits 9/10 = 1. Effort S |
| Bits 5-7 / open bus des lectures `$4016/$4017` (retour `$40`/`$41` attendu par Paperboy) | `Standard_controller.txt` §Output : « top three (or five) bits are not driven... games such as Pa […]» ; `Controller_reading.txt` §Unconnected data lines and open bus | `nes.c:31-42` retourne seulement 0 ou 1 (bit 0), bits 7-1 toujours 0 | **divergent** | aucun | faible à moyen (Paperboy et quelques jeux vérifiant l'open bus ; la plupart ne lisent que `AND #$01`) | retourner `0x40 \| bit` (ou `(open_bus & 0xE0) \| ...` avec open bus du bus CPU ; `$4016`/`$4017` selon adresse) ; test lecture avec bouton 0/1 et vérification `$40/$41`. Effort S |
| Strobe haut : lecture répétée renvoie l'état courant du bouton A | `Standard_controller.txt` §Input : « While S is high, shift registers continuously reloaded... r […]» | `nes.c:33` retourne `input & 1` / `input2 & 1` quand `strobe` | conforme | aucun test explicite | nul | test lecture répétée pendant strobe=1 avec A pressé/relâché. Effort S |
| Port 2 (`$4017`) | `Controller_reading.txt` : `$4016` port 1, `$4017` port 2 ; `Standard_controller.txt` §Famicom : manette 2 NES a Start/Select, Famicom non | `nes.c:34-42` `pad = at & 1`, `input2` distinct, `shift[1]` ; `nes_machine.c:149-159` mappe port 2 ; `dp_nesmach_set_input` `nesmach.c:463-467` | conforme pour 2 manettes NES standard | `test_nes_jmpind.c:60-73` (port 2), `nes_machine.c` `DP_IN_PORT2` | nul (hors accessoires) | ajouter test 8 bits complets port 2 et strobe. Effort S |
| Manettes Famicom : micro (`$4016` D2), expansion (`$4016` D1), deuxième manette sans Start/Select | `Standard_controller.txt` §Famicom ; `Controller_reading.txt` §Unconnected data lines | Non modélisé : `$4016` ne renvoie que D0 ; pas de micro ni de manette d'extension ; `input2` accepte Start/Select | absent | aucun | faible pour NES ; moyen pour jeux Famicom utilisant le micro (ex. quelques jeux japonais) | ajouter un mode Famicom/extension si cible Famicom ; tests dédiés. Effort M |
| Conflit DPCM : fetch DMC pendant lecture `$4016/$4017` décale le bit (double horloge, bit droit fantôme) | `Controller_reading.txt` §DPCM conflict ; `Standard_controller.txt` §Report | Aucun DMC, donc aucun conflit ; lecture directe | absent (conséquence du DMC absent) ; à noter : jeux utilisant la technique « OAM DMA synchronisé » ne voient pas de différence | aucun | faible à moyen (jeux avec DPCM : pressions fantômes de Droite si le jeu ne filtre pas ; les jeux avec lecture multiple sont OK) | implémenter le conflit avec le DMC (double clock sur lecture `$4016/$4017` pendant fetch DMC) ; test reproduisant le bit droit fantôme. Effort M |
| Conflit OAM/DMA et synchronisation get/put | `DMA.txt` §Cadence ; `Controller_reading.txt` §Synchronized OAM Solution | Pas de notion de cycle get/put ; OAM DMA stall fixe sans alignement | partiel/absent | aucun | faible à moyen (timing de lecture manette sur NES NTSC) | avec le DMA fidèle, modéliser get/put et alignement ; tests. Effort M |
| Périphériques (Zapper, Four Score, paddles, etc.) | `Controller_reading.txt` §$4016/$4017 Read (lignes D1-D4) | Non modélisés | absent | aucun | faible (hors scope standard) | hors périmètre sauf demande. Effort L |

---

## 6. Mappers (cartouches)

Référence : `INES.txt`, `NES_2.0.html`, `UxROM.txt`, `CNROM.txt`, `AxROM.txt`,
`GxROM.txt`, `Color_Dreams.txt`, `Camerica.txt`, `MMC1.txt`, `MMC3.txt`, `MMC5.txt`.

**Deux étages différents** :

1. **`m0boy` runtime + générateur** (`recompiler/src/system/nes/generator.cpp`,
   `player/machines/nes.c`) : seuls **NROM (0)** et **UxROM (2)** sont acceptés
   (`generator.cpp:125-132`), avec PRG 16–128 Kio, CHR 8 Kio ROM ou CHR-RAM, miroir
   horizontal/vertical fixe. Les autres mappers sont refusés à la génération.
2. **Passerelle `memscan`** (`src/mach/nesmach.c`, `src/mach/nes_machine.c`) : les
   cartouches sont ouvertes avec `nes_init` puis les fenêtres PRG/CHR sont composées en
   mémoire (`prgbuf`, `chrbuf`) et recopiées à chaque écriture de registre ; 12 cartes
   acceptées (`nesmach.c:258-327`). Cette passerelle sert l'exploration et le rejeu, pas la
   génération de portages `m0boy`.

### 6.1 Chargement de l'image iNES / NES 2.0, en-tête, trainer, miroir

Référence : `INES.txt` §iNES file format (header, flags 6, 7, 8, 9, 10, trainer) ;
`NES_2.0.html`.

| Élément | Référence | Code | Statut | Test existant | Impact | Correction et test |
|---|---|---|---|---|---|---|
| En-tête 16 octets `NES\x1a`, tailles PRG/CHR, mapper bas/haut | `INES.txt` §Format | `generator.cpp:113-133` ; `nesmach.c:258-309` ; `cartridge.cpp:37-75` ; `player/machines/nes.c:14-23` | conforme pour iNES 1.0 standard | `test_nes_e2e.py` (en-têtes générés) | nul pour iNES 1.0 simple | — |
| **Trainer 512 octets** (flag 6 bit 2) | `INES.txt` §Trainer : 512 octets entre en-tête et PRG ; à charger en `$7000-$71FF` (ou au moins sauté) | `generator.cpp:134-142` lit le PRG **immédiatement à l'offset 16** sans vérifier `header[6] & 0x04` ; `player/machines/nes.c:17,25-26` le saute correctement ; `nesmach.c:272-276` refuse les images avec trainer ; `cartridge.cpp:59-61` le compte pour la taille | **divergent** (projets générés : trainer interprété comme PRG → vecteurs/ROM décalés) | aucun | faible à moyen (ROMs anciennes avec trainer) | dans `generator.cpp`, si `header[6]&4`, lire/sauter 512 octets et les placer en `$7000-$71FF` (ou les refuser explicitement comme `nesmach`) ; test avec en-tête trainer + PRG décalé. Effort S |
| NES 2.0 (tailles hautes, mapper 12 bits, submapper, région TV) | `NES_2.0.html` | `generator.cpp:119-121`, `nesmach.c:264-277`, `player/machines/nes.c:15-28` : mapper = `(header[7]&0xF0)\|(header[6]>>4)` (8 bits), tailles = octets 4/5 seulement ; aucune lecture des octets 8/9/10 (PRG-RAM, TV system, tailles hautes) | partiel (iNES 1.0) / divergent pour NES 2.0 étendu | aucun | faible pour les ROMs courantes (<256K PRG, mapper <256) ; moyen pour les grosses ROMs NES 2.0 et la détection PAL | lire NES 2.0 (identifier `(header[7]&0x0C)==0x08`), tailles hautes, mapper 12 bits, submapper, TV system ; tests d'en-têtes NES 2.0. Effort M |
| Miroir nametable header bit 0 (vertical/horizontal) | `INES.txt` §Flags 6 bit 0 : 0 = agencement vertical (« horizontal mirrored », CIRAM A10=A11), 1 = horizontal (« vertical mirrored », CIRAM A10=A10) ; le bit 3 = alternative/4-screen | `generator.cpp:181` transmet `header[6] & 1` à `nes_init` ; `ppu.c:99-103` `vertical_mirror` : bit0=1 → `at & 0x7FF` (NT horizontaux distincts), bit0=0 → `(at&0x3FF)\|((at&0x800)>>1)` (NT verticaux distincts) | conforme pour H/V ; **bit 3 (4-screen/alternative) ignoré**, pas de 4-screen | `test_nes_e2e.py` (ROMs avec bit0=1), `nes_vulkan_test.c` alterne | moyen (cartes 4-screen rares, mappers à miroir dynamique courants) | voır §6.2 ; au minimum lire/refuser explicitement 4-screen ou allouer 4 Kio ; tests. Effort M |
| Flags 8/9/10 : taille PRG-RAM, système TV | `INES.txt` §Flags 8-10 | ignorés | absent/partiel | aucun | faible à moyen (détection PAL, tailles de SRAM) | lire le système TV pour PAL et la taille de PRG-RAM ; tests. Effort S |
| Présence de PRG-RAM selon flag batterie | `INES.txt` §Flags 6 bit 1 : « battery-backed PRG RAM ($6000-7FFF) ou autre mémoire persistante » ; note : certaines cartes ont RAM sans batterie (UxROM doc : Alwa's Awakening 8 Kio batterie, Subor sans batterie) | `generator.cpp:182` `NES_NO_PRG_RAM = (header[6]&2) ? 0 : 1` : si pas de bit batterie, **le tableau `wram` est supprimé à la compilation** et `$6000-$7FFF` n'est pas décodé (`nes.c:44-46`, `59-61`, `nes.h:49-54`) ; `nesmach.c` runtime par défaut `NES_NO_PRG_RAM=0` donc a toujours 8 Kio | partiel/divergent (ROMs avec PRG-RAM non batterie ou NES 2.0) | `test_nes.c` (fix_nes_sram) ; pas de test générateur | faible à moyen (jeux utilisant `$6000` sans flag batterie) | conserver `wram` pour tous les projets (8 Kio par défaut) ou lire la taille NES 2.0, et activer/désactiver par mapper ; test ROM écrivant/lisant `$6000` sans flag batterie. Effort S |

### 6.2 Cartes implémentées

| Carte (iNES) | Référence (`refs/nes/`) | Implémentation | Statut | Test existant | Impact | Correction et test |
|---|---|---|---|---|---|---|
| **NROM (0)** | `INES.txt`, `PPU_registers.txt` ; PRG 16/32 Kio, CHR 8 Kio ROM/RAM, miroir H/V | `nes.c:47-51`, `62-71` ; `nes_init` `nes.c:100-147` : PRG 16 Kio miroir (`fixed_base=0`, `bank_base=0`) ou 32 Kio (`$8000` 1er 16K, `$C000` 2e 16K) ; `generator.cpp` accepte PRG 16/32K, CHR 8K ou 0 ; CHR-RAM via `$2007` (`ppu.c:188-195`) | conforme (hors trainer/miroir 4-screen et bus conflicts) | `test_nes_e2e.py` (NROM 32K), `test_nes.c` (NROM 32K), `test_nes_port.py` | nul | ajouter test NROM 16 Kio miroir (`$8000` et `$C000` identiques) et CHR-RAM. Effort S |
| **UxROM (2)** | `UxROM.txt` §§Banks, Bank select : `$8000-$FFFF` écrit sélectionne banque 16 Kio à `$8000`, dernière banque fixe `$C000` ; bus conflicts selon sous-mapper ; 32 Kio possible ? | Runtime : `nes.c:66-70` `bank = value & (banks-1)` (masque puissance de 2), `bank_base = bank * 16384` ; `fixed_base = prg_size - 16384` (`nes.c:127-130`) ; `banked = prg_bytes > 32768` ; générateur accepte UxROM >32K jusqu'à 128K, CHR 8K ROM/RAM ; **UxROM 32 Kio : `banked=0` → écritures ignorées, pas de commutation** ; banque non puissance de 2 (ex. 48 Kio) : `banks-1` masque faux ; bus conflicts ignorés (documentés comme ignorables pour jeux licenciés) | conforme pour UxROM 64/128 Kio courant ; partiel pour 32 Kio et tailles non puissance de 2 | `test_nes.c` (UxROM 4 banques, bascule), `test_nes_e2e.py` (UNROM 4 banques, CHR-RAM) | faible à moyen (UxROM 32 Kio rare) | `banked = mapper==2` ; utiliser `value % banks` (ou masque selon carte) ; gérer UxROM 32 Kio ; tests 2/3/8 banques. Effort S |
| **MMC1 (1)** | `MMC1.txt` §§Banks, Interface, Registers : port série 5 bits LSB d'abord, reset bit7 (PRG mode 3), modes PRG 0-3, CHR 4/8 Kio, miroir 0-3, PRG-RAM 8-32 Kio, écritures consécutives ignorées, variantes SNROM/SXROM | `nesmach.c:93-111` `maps_of` : PRG modes 0/1 → 32 Kio `(p&~1)*2`, mode 2 → `$8000`=0/`$C000`=p, mode 3 → `$8000`=p/`$C000`=dernière ; CHR 8 Kio (`(chr1&~1)*4`) ou 4+4 Kio (`chr1*4`,`chr2*4`) ; `regs_write` `nesmach.c:168-176` : 5 écritures LSB, reset bit7 met `ctrl\|=0x0C` ; `mapper_regs_init` `nesmach.c:135` control=`0x0C`, shift=`0x10` ; **miroir 0-3 ignoré** (header H/V fixe) ; **écritures consécutives non ignorées** ; **PRG-RAM enable/disable (bit4 SNROM) et banques 16/32 Kio ignorés** (wram 8 Kio fixe) ; 512 Kio outer bank ignoré | partiel : banques PRG/CHR correctes pour jeux courants ; miroir, PRG-RAM banking, writes consécutifs, variantes SxROM absents | `test_nes.c:210-248` (MMC1 4 banques, port série, banque 1), fixtures `nes_mmc1table`, `S6 MMC1` (commenté) | **moyen** pour jeux MMC1 (miroir single-screen très utilisé ; Zelda/Metroid etc. souvent H/V fixe, mais certains changent ; jeux SXROM 32K SRAM) | ajouter miroir dynamique MMC1 (bits 0-1 control), ignorer écritures sur cycles consécutifs, gérer PRG-RAM disable/banking, 512K ; tests Bill & Ted's (`INC` reset), miroir 0/1, PRG-RAM. Effort L |
| **CNROM (3)** | `CNROM.txt` §§Banks, Bank Select : `$8000-$FFFF` sélectionne banque CHR 8 Kio, PRG fixe 32 Kio (ou 16 ?), bus conflicts AND, oversize jusqu'à 128 Kio, mapper 185 séparé | `nesmach.c:89-92` : `chr[i] = (r->v[0]*8+i)%c`, PRG `prg[i]=i%n` (fixe) ; `regs_write` `nesmach.c:160` écrit `r->v[0]` sur toute adresse `$8000-$FFFF` ; **pas de contrôle `$6000` (speech) ni mapper 185** ; **pas de bus conflict AND** ; `mapper_apply` pour mapper 3 ne recopie pas `prgbuf` (PRG fixe) mais recopie `chrbuf` si CHR ROM ; `nesmach.c:283-287` exige CHR ROM et PRG 16/32K | conforme pour CNROM simple (banque CHR) ; partiel (bus conflicts, 185) | `test_nes.c:130-180` (CNROM banque 0→2, reset/état, typage CHR) | faible à moyen (certains jeux CNROM dépendent des bus conflicts ou CHR 128K) | implémenter le bus conflict AND (option ou par défaut pour mapper 3), mapper 185 si besoin ; test écriture avec ROM byte différent ; test CHR 64K. Effort S/M |
| **MMC3 (4)** | `MMC3.txt` : PRG 8K×2+16K, CHR 2K×2+1K×4, inversion CHR A12 bit7, mode PRG bit6, miroir `$A000`, protect RAM `$A001`, IRQ A12 `$C000/$C001/$E000/$E001`, révisions | `nesmach.c:113-124` : banques PRG/CHR conformes (vérifié table de correspondance R0..R7 et inversion bit7) ; `regs_write` `177-192` : `$8000`/`$8001` (sélection + données), `$C000/$C001/$E000/$E001` ; **miroir `$A000` ignoré** ; **protection PRG-RAM ignorée** ; **IRQ = un compteur par ligne visible** (`nesmach.c:423-431`) sans filtrage A12, sans dépendance au rendu/aux pattern tables, relâchée seulement par `$E000` ; compteur mis à jour à la fin de chaque ligne (décalage d'une ligne, `$C001` reload le lendemain, pas de comportement NEC/Sharp `$C000=0`) ; pas de MMC3 dans le générateur `m0boy` | partiel (banking PRG/CHR correct ; miroir et IRQ approximatifs) | `test_nes.c:250-300` (MMC3 banque R6=3), `test_nes_mmc3.c` (IRQ scanline, fork), fixtures MMC3 | **moyen** (jeux MMC3 utilisant le miroir dynamique ou un timing IRQ précis ; IRQ de scanline utilisée dans de nombreux jeux pour splits/status bars) | côté passerelle : miroir `$A000` (extension PPU miroir dynamique), compteur A12 (sur les fetchs de tuiles/lignes), sémantique reload/latch ; côté `m0boy` : supporter MMC3 si des projets doivent être générés. Tests de reload `$C001`, IRQ à N+1 lignes, miroir. Effort L |
| **MMC5 (5)** | `MMC5.txt` : PRG modes 0-3 (`$5100`, `$5114-$5117`, bit7 RAM/ROM, `$5113` PRG-RAM), CHR modes 0-3 (`$5101`, `$5120-$5127`, `$5130` bits hauts, 8×16 banques séparées `$5128-$512B`), ExRAM `$5C00`, attributs étendus `$5104`, mapping nametables `$5105`, fill `$5106/$5107`, IRQ scanline, audio `$5000-$5015`, `$5200` split | `nesmach.c:44-61` : modes PRG 0-3 et CHR 0-3 conformes à la table (`$5117`/`$5115`/`$5116`, `R[3]&~3`, `R[1]&~1`, etc. — vérifié ligne à ligne) ; `regs_write` `162-166` mémorise seulement `$5100/$5101/$5114-$5117/$5120-$5127` ; `mapper_regs_init` `$5117 = $80\|last` ; **bit 7 RAM/ROM des `$5114-$5116` ignoré (toujours ROM)** ; **PRG-RAM banking `$5113` absent** (wram 8 Kio fixe) ; **CHR upper bits `$5130` absents** ; **ExRAM/attributs étendus/mapping nametables/fill/vertical split absents** ; **IRQ MMC5 absent** ; **audio MMC5 absent** ; 8×16 CHR séparé absent | **partiel** (sous-ensemble PRG/CHR de base seulement) | `test_nes.c:302-333` (MMC5 modes PRG 0/3), fixtures | **moyen à élevé** pour les jeux MMC5 (Castlevania III, Just Breed, Uchuu Keibitai SDF, etc. : ExRAM/nametables/IRQ/audio) | compléter par priorité : mapping nametables/ExRAM, IRQ scanline, PRG-RAM, bit7 RAM/ROM, CHR upper/8×16 ; audio MMC5 optionnel. Si non supporté, refuser explicitement les ROMs qui en dépendent plutôt que planter silencieusement. Tests Castlevania III-like (ExRAM/nametable) et IRQ. Effort L |
| **AxROM (7)** | `AxROM.txt` : `$8000-$FFFF` bits 0-2 = banque PRG 32 Kio, bit 4 = page VRAM 1 Kio pour les 4 nametables (single-screen), bus conflicts selon carte, CHR RAM 8 Kio | `nesmach.c:63-67` : `b = (v & 7) * 4`, `prg[i]=(b+i)%n` (correct pour banque 32K) ; `regs_write` `160` écrit `r->v[0]` ; **bit 4 (miroir single-screen) ignoré** ; CHR RAM : `mapper_apply` ne copie pas CHR pour mapper 7 (`nesmach.c:150`), `nes_init` avec chr=0 pointe `chr_ram` (correct) ; `open` accepte CHR ROM ou RAM ; pas de génération `m0boy` | partiel (PRG/CHR basics ; **single-screen mirroring absent**) | `test_nes.c:180-207` (AxROM banque 32K) | moyen (jeux AxROM comme Battletoads utilisent le single-screen mirroring et le changement de page VRAM) | ajouter miroir 1 Kio dynamique piloté par bit 4 (nécessite PPU miroir configurable), ou au moins miroir single-screen avec les 2 Kio existants (page sélectionnée dupliquée) ; test changement de nametable `$8000` bit4. Effort M |
| **Color Dreams (11)** | `Color_Dreams.txt` : `$8000-$FFFF` `CCCC LLPP` (bits 4-7 CHR 8K, bits 0-1 PRG 32K, bits 2-3 lockout), bus conflicts AND, PRG 32K, CHR jusqu'à 128K | `nesmach.c:82-88` : `pb = r->v[0] & 3`, `cb = (r->v[0] >> 4) & 15` (conforme), CHR `cb*8+i`, PRG `(pb*4+i)%n` ; pas de bus conflicts ; générateur ne supporte pas | conforme pour le mapping ; partiel (bus conflicts) | `test_nes.c` ne teste pas Color Dreams ; fixtures non citées | faible (jeux Color Dreams/Wisdom Tree ; bus conflicts souvent requis) | ajouter option bus conflicts AND pour mapper 11 ; tests banques PRG/CHR. Effort S |
| **GxROM (66)** | `GxROM.txt` : `$8000-$FFFF` `xxPP xxCC`, bits 4-5 PRG 32K, bits 0-1 CHR 8K, PRG 64/128K, CHR 32K, bus conflicts AND | `nesmach.c:82-88` : `pb=(v>>4)&3`, `cb=v&3` (conforme), `open` exige PRG multiple 32K et CHR ROM (`nesmach.c:292-295`), `regs_write` `160` ; pas de bus conflicts ; générateur non supporté | conforme au mapping ; partiel (bus conflicts, taille CHR/PRG >128K non testée) | `test_nes.c:96-128` (GxROM 4 banques PRG, refus sans CHR) | faible à moyen (bus conflicts cités par `GxROM.txt` ; jeux simples) | bus conflicts AND ; test banques CHR et PRG 128K. Effort S |
| **Camerica (71)** | `Camerica.txt` : `$C000-$FFFF` banque PRG 16K pour `$8000-$BFFF`, dernière banque fixe `$C000`, pas de bus conflict, CHR RAM 8K, miroir H/V fixe ou single-screen Fire Hawk `$9000`, banques disponibles 2/3/4 bits | `nesmach.c:68-74` : `b = r->v[0]`, `n16=(n+1)/2`, `b %= n16`, `prg[0]=b*2`, `prg[1]=b*2+1`, `prg[2/3]=last-1/last` ; `regs_write` `161` : case 71 écrit seulement si `a >= 0xC000` (conforme) ; **miroir Fire Hawk `$9000` ignoré** ; CHR RAM non recopié pour mapper 71? `mapper_apply` copie CHR seulement si `d->chr_rom` (null pour Camerica) → `machine.chr=chr_ram` (CHR-RAM) ; `open` exige PRG multiple 16K >= 32K (ok) | conforme PRG/CHR RAM ; partiel miroir Fire Hawk | `test_nes.c` pas de test Camerica dans le fichier lu ? fixtures S6 Camerica citées ; pas de test visible direct | faible à moyen (Fire Hawk ; Bee 52 dépend aussi du débordement sprites absent) | miroir Fire Hawk + débordement sprites ; test banque 16K et CHR RAM. Effort M |
| **UN1ROM / mapper 94** | `UxROM.txt` §Variants : HVC-UN1ROM déplace les bits de banque (bits 2-4), 16K switch `$8000`, dernière fixe | `nesmach.c:68-74` : `b = (r->v[0] >> 2) & 7` pour mapper 94 (conforme au doc UxROM §Variants et `Camerica` 94 ? vérifié : bits 2-4), `b %= n16` ; `regs_write` `160` écrit sur `$8000-$FFFF` ; générateur non supporté | conforme | fixtures `fix_nes_...`/docs S6 (pas de test unitaire dédié visible) | faible (un seul jeu, Senjou no Ookami) | test banque 94 (écriture bits 2-4). Effort S |
| **Crazy Climber / mapper 180** | `UxROM.txt` §Variants : première banque fixe `$8000-$BFFF`, banque 16K commutable `$C000-$FFFF`, mêmes PCB UNROM | `nesmach.c:75-81` : `b = v & 7`, `prg[0]=0`, `prg[1]=1%n`, `prg[2]=b*2`, `prg[3]=b*2+1` (conforme) ; `regs_write` `160` écrit `$8000-$FFFF` (registre sur toute la plage ; à vérifier hardware mais probable) ; `nesmach.c:735` fenêtre `$C000-$FFFF` pour `dp_nesmach_window` | conforme | fixtures S6 mapper 180 citées (commentaire), pas de test visible dans `test_nes.c` | faible (un jeu) | test banque `$C000` et fixed `$8000`. Effort S |
| **Bus conflicts (NNROM/UxROM/CNROM/AxROM/GxROM/Color Dreams)** | `UxROM.txt` §Bank select note (sous-mappers 1/2), `CNROM.txt` (AND), `AxROM.txt`, `GxROM.txt`, `Color_Dreams.txt` | Tous ignorés : `nes.c:63-65` (commentaire UxROM), `nesmach.c:139-155` pas de lecture ROM lors de l'écriture | partiel/absent | aucun | faible à moyen (jeux licenciés UxROM/CNROM contournent ; homebrews et certains jeux CNROM dépendent du AND) | ajouter un mode bus conflict par mapper/sous-mapper (AND avec l'octet ROM à l'adresse écrite) ; tests avec écriture valeur ≠ ROM. Effort M |
| **Miroir piloté par mapper / single-screen / 4-screen** | `INES.txt` §Nametable Arrangement ; `MMC1.txt` §Control bits 0-1 ; `MMC3.txt` §$A000 ; `AxROM.txt` bit4 ; `Camerica.txt` Fire Hawk ; `MMC5.txt` `$5105` | Aucun : `nes_ppu_t` n'a que `vertical_mirror` (booléen) et 2 Kio de nametable (`ppu.h:37,43`, `ppu.c:99-103`, `nes.h` static nametable[2048] `nes.c:108`) ; tous les mappers utilisent le miroir fixe de l'en-tête | **absent** | `nes_vulkan_test.c` alterne `vertical_mirror` seulement | **moyen** (nombreux jeux MMC1/MMC3/AxROM/Camerica/MC5 changent le miroir : écrans single-screen, 4-screen, Fire Hawk) | étendre le PPU à un miroir 4 Kio (ou 4 nametables) avec table de mapping configurable par mapper ; exposer `ppu_set_mirror` appelé par `regs_write`/`maps_of` ; tests MMC1 modes 0/1, MMC3 bit N, AxROM bit4, Fire Hawk, 4-screen. Effort L |

### 6.3 PRG-RAM / sauvegarde cartouche, état d'exploration

Référence : `INES.txt` §Flags 6 bit 1, `CPU_power_up_state.txt` §RAM contents,
`MMC1.txt` §SxROM, `MMC3.txt` §PRG RAM protect, `MMC5.txt` §PRG Bankswitching.

| Élément | Référence | Code | Statut | Test existant | Impact | Correction et test |
|---|---|---|---|---|---|---|
| PRG-RAM `$6000-$7FFF` 8 Kio fixe | Cartes à PRG-RAM (MMC1/MMC3/MMC5, NROM/UxROM avec batterie) | `nes.h:49-54` `wram[8192]` ; `nes.c:44-46`, `59-61` lecture/écriture ; `nes_init` `nes.c:105-107` l'efface à zéro ; `nesmach.c` `dp_nesmach_domain` expose `sram` | conforme pour 8 Kio sans banking ; pas de banque 16/32 Kio SxROM ni MMC5 128 Kio ; pas de désactivation (MMC1 SNROM bit4, MMC3 `$A001`, MMC5 bit7) | `test_nes.c` (`fix_nes_sram` exploration, `dp_nesmach_poke`), `test_ctx_projection` | moyen (jeux à sauvegarde >8 Kio ou RAM désactivée) | ajouter banques PRG-RAM et enable/disable par mapper, taille NES 2.0 ; tests. Effort M |
| Persistance batterie (`.sav`) entre sessions | `CPU_power_up_state.txt` §RAM contents : batterie conservée entre allumages ; `INES.txt` §Flags 6 bit 1 | **Aucun code** de chargement/écriture de fichier de sauvegarde batterie dans `m0boy` (hôte, joueur, frontends META/Pokitto/PC) ni `memscan` ; `wram` est seulement dans l'image d'état (`nes_state_io`) et remis à zéro par `nes_init` à chaque lancement ; les états de sauvegarde (`*.ST8`, `--save-state`) ne sont pas une sauvegarde batterie automatique | **absent** | aucun test de persistance | **élevé** pour les jeux à sauvegarde interne (Zelda, Metroid, Kirby, RPGs, etc.) : progression perdue à chaque lancement | ajouter un fichier `.sav` par ROM (8 Kio ou taille PRG-RAM) chargé avant `nes_reset` et écrit après les écritures `$6000-$7FFF` / à la sortie / périodiquement ; sur console, secteur SD dédié ; test aller-retour sauvegarde puis rechargement. Effort M |
| Initialisation PRG-RAM/WRAM | `CPU_power_up_state.txt` : contenu non fiable à l'allumage, inchangé au reset | `nes_init` efface `wram`, `ram`, `oam`, nametable, palette, CHR-RAM à 0 ; `nes_reset` ne les efface pas (sauf `nes_init` non rappelé) ; APU reset incomplet (§4.5) | conforme au choix « zéro » ; reset ne préserve pas wram? `nes_reset` n'efface pas wram, bon ; `nes_init` appelé au chargement d'un jeu efface tout, bon | tests snapshot | nul | documenter le choix zéro ; test reset vs power-on. Effort S |
| État de sauvegarde complet (`nes_state_io`) | Contrat `nes.h:105-109`, `nes.c:166-216` | `nes_state_bytes = sizeof(machine)+2048+32` ; `nes_state_io` sauvegarde `nes_t` (cpu, ppu, apu, ram, oam, wram, chr_ram, compteurs, line/dots/line_until), puis nametable 2 Kio et palette 32 o ; restaure les pointeurs vivants (`ram`, `nametable`, `palette`, `oam`, `prg`, `chr`, callbacks `panel`/`panel_out`/`row`/`render_row`, host) ; `nes_ppu_state_loaded` invalide caches (`pal_dirty`, `nt_writes`, `tile_key`, `oam_dirty`, `pair_init`, dirty capture) ; `nesmach.c:478-490` ajoute `DpNesMapRegs` et rappelle `mapper_apply` | conforme (état complet, pointeurs reconstruits) ; **ne sauvegarde pas** les caches dérivés (voulu) ; pour les projets générés `NES_NO_PRG_RAM` change la taille du struct selon compilation mais reste cohérent dans un projet ; pas de version/magie ni de CRC (format brut) | `test_nes_e2e.py` (save/load hôte et reprise 30+30 trames = hash), `test_nes.c:335-370` (snapshot, hash), `nes_platform` F5 | faible à moyen (format non versionné ; compatibilité entre builds avec/sans `NES_NO_PRG_RAM` impossible ; pas de sauvegarde batterie) | ajouter un en-tête de version/taille et migrer ; documenter l'incompatibilité de format entre options de compilation ; test de chargement d'un état de taille différente refusé. Effort S |
| États de sauvegarde sur console et joueur | `m0boy/player/machines/nes.c:50` `nes_state_io` ; `m0boy/targets/nes/platform/nes_main.cpp:225-232`, `364-380` `m0_state` | `m0_state_init` sur SD/META/Pokitto (10 slots), F5/snapshot PC via `pc_state_save` ; `nes_state_io` utilisé pour `m0_train_frame`/scout PC | conforme pour états | `test_nes_e2e.py` (`--save-state` hôte), `test_meta_target_e2e.py`/`test_pc_target.py` (état PC ?), `player` tests | faible à moyen (pas de format versionné, pas de sauvegardes batterie) | voir ci-dessus ; test console F5 réel non exécuté ici. Effort S |

---

## 7. Écarts classés par impact

### Impact élevé

1. **Priorité des sprites inversée dans tous les renderers PPU** (`ppu.c:437-471`,
   `ppu.c:744-783`, `nes_ppu.comp:77-116`) : l'indice OAM le plus **haut** gagne au lieu du
   plus bas ; le quirk « sprite arrière d'indice bas masque un sprite avant d'indice haut »
   est absent. Référence : `PPU_sprite_priority.txt`. Correction : recomposer les sprites en
   ordre OAM croissant avec un premier pixel opaque retenu, puis appliquer la priorité
   arrière/avant ; Effort M/L ; test de chevauchement à 2 sprites + fond.
2. **APU : enveloppes pulse/bruit sans start flag ni diviseur V+1** (`apu.c:109-118`,
   `88-95`) ; en volume non constant les notes ne montent jamais à 15 (reset à 0) ou
   bouclent avec un mauvais rythme ; l'enveloppe est arrêtée en volume constant
   (`envelope_const`). Référence : `APU_Envelope.txt`. Correction M ; tests d'enveloppe.
3. **APU : compteur linéaire du triangle absent, valeur de reload `$4008` ignorée**
   (`apu.c:68`, `262-269`) : le triangle ne se coupe jamais par linear counter (méthode
   `$4008=$80` inopérante), durées fausses ; amplitude divisée par 2 (`>>1`). Référence :
   `APU_Triangle.txt`. Correction M ; tests `$4008/$400B`.
4. **APU : bruit — période écrasée à chaque écriture de `$400F`** (`apu.c:90`), période
   off-by-one (`timer_run` +1), mode périodique bit7 absent, longueur non haltée par
   `envelope3_halt` (`apu.c:120`). Référence : `APU_Noise.txt`. Correction S/M ; tests des
   16 périodes, mode M, loop.
5. **APU : DMC totalement absent** (canal, `$4011`, DMA, IRQ, `$4015` bit4) dans le runtime
   exécuté (`apu.c:3,53-60`), alors que la doc interne `COUVERTURE.fr.md` affiche « DMC DMA
   ✅ » pour le seul typage explorateur. Référence : `APU_DMC.txt`, `DMA.txt`. Impact élevé
   sur l'audio des jeux à DPCM et moyen sur ceux utilisant le DMC IRQ. Correction L.
6. **Sauvegarde batterie absente** : aucun chargement/écriture de `.sav`/PRG-RAM persistante
   (`nes.c:105-107`, hôtes/frontends). Référence : `INES.txt` flag 6 bit 1,
   `CPU_power_up_state.txt` §RAM contents. Impact élevé pour les jeux à sauvegarde.
   Correction M ; test aller-retour.
7. **PAL absent** : trame NTSC fixe 262×341, CPU 1,789773 MHz, APU NTSC
   (`nes.c:237-266`, `apu.c:27`, `generator.cpp:181`). Référence : `CPU.txt`,
   `PPU_rendering.txt` §PAL. Impact élevé pour les ROMs PAL. Correction L.

### Impact moyen

8. **PPU lecture palette `$2007` renvoie le buffer au lieu de la palette** (`ppu.c:121-130`) ;
   `PPU_registers.txt` §Reading palette RAM. Correction S.
9. **Débordement sprites (`$2002` bit 5) jamais levé** (`ppu.c:758`, `ppu.c:113-119`) ;
   `PPU_sprite_evaluation.txt` §Sprite overflow bug. Jeux concernés (Bee 52 etc.).
   Correction M.
10. **Effets intra-ligne / timing par dot absents** : écritures appliquées à la ligne,
    sprite 0/VBL/NMI décalés d'environ une ligne, `$2002` non effacé au bon moment, courses
    VBL/NMI absentes (`nes.c:235-267`, `ppu.c:801-864`). Référence : `PPU_frame_timing.txt`,
    `PPU_rendering.txt`, `PPU_scrolling.txt`. Impact moyen à élevé selon les jeux ; la doc
    interne `COMPATIBILITE-EMULATEURS.fr.md` note une divergence SMB non expliquée.
    Correction L.
11. **NMI immédiat à l'activation `$2000` bit 7 pendant VBlank absent** (`ppu.c:138-142`) ;
    `PPU_registers.txt` §Vblank NMI. Correction S.
12. **Gris et emphasis PPUMASK absents** (`ppu.c:143`, tables `ppu.c:21-32`, shader) ;
    `PPU_registers.txt` §Color control. Correction M.
13. **OAMADDR non remis à 0 pendant le rendu** (`ppu.c:144`) et évaluation des sprites
    toujours depuis l'indice 0 (`ppu.c:305-318`) ; `PPU_registers.txt` §OAMADDR,
    `PPU_sprite_evaluation.txt`. Correction M.
14. **DMC DMA et conflits** (contrôleur/PPU `$4016/$4017/$2002/$2007`), moteur get/put,
    OAM DMA 513/514 (`nes.c:74-79`, `DMA.txt`). Correction L.
15. **IRQ de trame APU et `$4017` absents** (`apu.c:51-60`, `COUVERTURE.fr.md`) ;
    `APU_Frame_Counter.txt`. Correction M.
16. **Instructions non officielles divergentes/absentes dans le runtime exécuté**
    (`6502.c:471-484`) ; jeux listés par `CPU_unofficial_opcodes.txt` (Aladdin `$07`, Super
    Cars `$B3`, homebrews). Correction M.
17. **Délai d'IRQ après CLI/PLP/SEI absent** (`6502.c:225-231,455-456,470`,
    `emitter.cpp:509-518`) ; `CPU_interrupts.txt` §Delayed IRQ response. Correction M.
18. **BRK pousse PC+1 au lieu de PC+2** (`6502.c:451`) ; `CPU_interrupts.txt`. Correction S.
19. **Reset logiciel divergent** (A/X/Y effacés, S non décrémenté, P remis à I|U ;
    `6502.c:138-147`) ; `CPU_power_up_state.txt`. Correction S.
20. **Mixeur APU linéaire avec écrêtage à 42 pour un maximum de 52** (`apu.c:27-35,383`) et
    horloge APU non liée au CPU / rendu seulement après trame / pas d'avancement sans WAV
    (`nes.c:235-267`, `nes_host.c:181-192`) ; `APU_Mixer.txt`, `APU.txt`. Correction M.
21. **Mappers : miroir piloté par mapper / single-screen / 4-screen absent** (`ppu.c:99-103`,
    `nesmach.c`, 2 Kio de nametable) ; concerne MMC1 (bits 0-1), MMC3 `$A000`, AxROM bit 4
    (Battletoads...), Camerica Fire Hawk, MMC5 `$5105`. Correction L.
22. **MMC3 IRQ approximée par ligne** sans filtre A12, sans rendu/pattern tables, décalage
    de ligne (`nesmach.c:423-431`) ; `MMC3.txt` §IRQ Specifics. Correction L.
23. **MMC5 limité au sous-ensemble PRG/CHR de base** (pas d'ExRAM, attributs étendus,
    nametables `$5105`, IRQ, audio, `$5130`, 8×16 séparé, PRG-RAM `$5113`) ;
    `MMC5.txt`. Correction L.
24. **MMC1 incomplet** : miroir, écritures consécutives, PRG-RAM enable/banking 16/32 Kio,
    outer 512K (`nesmach.c:93-111,168-176`). Correction L.
25. **CNROM/GxROM/Color Dreams sans bus conflicts AND** (`nesmach.c:89-92,82-88,160`) ;
    `CNROM.txt`, `GxROM.txt`, `Color_Dreams.txt`. Correction M.
26. **Générateur `m0boy` : trainer non sauté** (`generator.cpp:134-142`) ; `INES.txt`
    §Trainer. Correction S.
27. **Recompilé : écritures indexées vers `$8000-$FFFF` sur cartouche bankée sans sortie de
    région** (`emitter.cpp:362-373`) ; `UxROM.txt`. Correction M.
28. **Mode recompilé rapide non fidèle** (contrôles de budget aux labels / 48 cycles,
    `translator.cpp:429-465` ; documenté P1 dans `memscan/docs/platform/nes/RECOMPILATION.fr.md`)
    ; `m0boy/docs/platform/nes/RECOMPILATION.fr.md` ne garantit l'identité qu'en précis.
    Correction M (ou recommandation d'utiliser `--meta-precise`).
29. **Recompilé : `$4014` en mode rapide ne consomme le stall qu'au retour au dispatcheur**
    (`emitter.cpp:388-390`) ; `DMA.txt`. Correction S.
30. **Entrées : open bus `$40/$41` absent** (`nes.c:31-42`, Paperboy cité par
    `Standard_controller.txt`) ; latch au front montant plutôt qu'au niveau/descendant.
    Correction S.
31. **UxROM 32 Kio non bankée et tailles non puissance de 2** (`nes.c:129,67-69`,
    `generator.cpp:128`) ; `UxROM.txt`. Correction S.
32. **PRG-RAM non batterie supprimée à la compilation** (`generator.cpp:182`) ;
    `INES.txt` flag 6 bit 1, `UxROM.txt` §Variants. Correction S.
33. **`nes_skip_render` saute les mises à jour PPU visibles** (sprite 0, `v`, reload)
    (`ppu.c:817`) ; contrat `ppu.h:25-26`. Correction S.
34. **Cœur `memscan/src/cpu/m6502` : Z faux pour `$80`, branche non prise à 3 cycles, B=1
    sur NMI/IRQ, reset `p=0x34`** (`m6502.c:415-418,575-576,515,530`) ; `CPU_status_flag_behavior.txt`,
    `CPU_addressing_modes.txt`, `CPU_interrupts.txt`. Non branché à l'exécution NES
    actuelle, mais utilisé par tests/désassembleur. Correction S.

### Impact faible

35. NOP abs,X illégaux sans pénalité de page (`6502.c:481-482`).
36. NMI/IRQ hijacking absent (`6502.c:217-231`) ; échantillonnage intra-instruction absent.
37. Open bus PPU incomplet (lectures ne remplissent pas le latch, `ppu.c:136`), open bus
    CPU à 0 (`nes.c:53`).
38. `$2003` corruption 2C02G, `$2004` écritures/lectures pendant rendu, bits 2-4 attribut
    non masqués à la lecture (`ppu.c:120,145-147`).
39. `$2007` pendant rendu : incrément linéaire au lieu de l'incrément combiné
    (`ppu.c:128,196`).
40. Rendu désactivé : override backdrop si `v` pointe `$3F00-$3FFF` absent (`ppu.c:562-563`).
41. Trame impaire non sautée d'un dot (`nes.c:237-266`).
42. Warm-up PPU (verrouillage des écritures ~29658 cycles) absent ; seul `DP_NES_WARMUP`
    saute la première VBlank côté `memscan` (`nesmach.c:11-12`, `ppu.c:803`).
43. `$2004`/OAM décroissance/secondary OAM non modélisés ; lecture `$2004` pendant rendu.
44. Palette/composite : table FCEUX approximative sans variante par révision ni PAL
    (`ppu.c:21-32`).
45. Largeur/bordure de l'image : pas de bordure 16/11/2 ni bord noir PAL (`PPU_rendering.txt`).
46. Table de duty pulse en ordre inversé (phase) ; triangle phase inversée (déjà cité avec
    linear mais impact phase faible) ; `$4015` bits 5-7/trame absents.
47. Reset APU incomplet (`apu.c:37-49`) ; LFSR remis à 1 au reset (`apu.c:45`).
48. Manette Famicom (micro/expansion) absente ; périphériques Zapper/Four Score absents.
49. Documentation/registre `memscan/src/profiles/nes.c:101-102` : bits `$4015` et `$4017`
    décrits à l'envers ; `nesmach.h:4-5` cite encore « mappers 0, 2, 3, 7 » seulement alors
    que le code accepte 12 cartes.
50. `nes_state_io` : format brut sans version ni CRC ; incompatibilité de taille entre
    compilation `NES_NO_PRG_RAM=1/0` (`nes.h:49-54`, `nes.c:166-206`) ; déjà couvert §6.3.

---

## 8. Tests existants et tests à écrire (synthèse)

### 8.1 Tests existants identifiés

- `m0boy/tests/test_nes_e2e.py` : image de synthèse NROM (tuile + sprite 0 + backdrop),
  comparaison panneau/référence (`out_mismatch=0`, `hit_mismatch=0`), plans 128/176 et
  `--skip`, stabilité du hash, état sauvegardé/repris, exercice de nombreuses instructions
  officielles (ADC/SBC, décalages, BIT, indexé avec page, `(zp),y`, `(zp,x)`, JSR/RTS, JMP
  RAM, PHP/PLP, NMI/RTI, OAM DMA, code en RAM), hash précis = interpréteur, couverture,
  UxROM 4 banques (bascule, CHR-RAM, couverture par banque), Pokitto (si toolchain).
- `m0boy/tests/test_nes_port.py` + `nes_port_fixture.py` : mode `--nes-port`, image/WAV
  identiques au fidèle, résolution des registres constants, attente `$2002`, absence de
  budget ; option self-JMP NMI.
- `m0boy/tests/6502_bench.py` : performances interpréteur/recompilé (pas un test de
  fidélité matérielle) ; `m0boy/targets/nes/tests/nes_vulkan_test.c` (GPU vs renderer
  logiciel, si Vulkan) ; `m0boy/tests/test_pc_target.py` (fenêtre PC NES, Vulkan vs SDL,
  entrées enregistrées).
- `memscan/tests/test_nes.c` : NROM (flux, OAM DMA ROM, lecture ROM indexée), UxROM 4
  banques, refus mappers 9/19, CNROM (banque CHR, reset/état, typage CHR), AxROM 32K, GxROM,
  MMC1 (port série + banque), MMC3 (R6), MMC5 (modes 0/3), snapshot/hash, chargement TAS
  FM2, identité SHA-1, projection de contexte.
- `memscan/tests/test_nes_cpu.c` : décodage, conditions/forçage, quelques instructions et
  drapeaux (ADC 0x7F+1, SBC, branche, STA zp,X, JSR/RTS, INC abs, `(zp),Y`, JMP indirect
  alias, JAM), service NMI/IRQ (front/niveau/cycles), cycles INX et LDA abs,Y page.
- `memscan/tests/test_nes_jmpind.c`, `test_nes_mmc3.c` (IRQ scanline, fork IRQ), fixtures
  `tests/build_fixtures.py` (`nes_pce.py`) pour de nombreux scénarios d'exploration
  (branches, NMI, RAM, index, RNG, registres, static closure, MMC1/MMC3/Camerica/180,
  provenance RTS, copies, typage DMC, etc.).
- `memscan/tests/nes_regs_parity.py` : parité des adresses I/O du registre NES.

### 8.2 Tests manquants (à écrire)

| Sujet | Test proposé |
|---|---|
| 6502 officiel exhaustif | table de vecteurs par opcode/mode (résultat, drapeaux N/V/Z/C, cycles, page franchie) exécutée sur l'interpréteur `m0boy` et comparée à un modèle 6502 de référence (pas de code tiers copié) ; inclut ADC/SBC exhaustifs, BRK PC+2/B=1, JMP ind alias |
| Interruptions | NMI sur front, IRQ niveau, IRQ pendant handler, NMI+IRQ, délai CLI/PLP/SEI (une instruction), hijacking, B poussé 0 pour NMI/IRQ |
| Reset | reset logiciel conserve A/X/Y, S−3, I=1 ; reset APU/PPU |
| Non officiels | un test par famille (SLO/RLA/SRE/RRA/SAX/LAX/DCP/ISC/ANC/ALR/ARR/AXS/XAA/LAS, NOP multi-octets, STP/JAM) sur interpréteur et recompilé ; test des jeux cités (Aladdin `$07`, Super Cars `$B3`) en fixture |
| Recompilation | un test par opcode officiel en précis (hash état = interpréteur) ; test UxROM bascule indexée ; test DMA `$4014` en mode rapide/précis ; test `--meta-precise` par défaut recommandé |
| PPU registres | écriture/lecture de chaque registre et miroirs `$2008-$3FFF` ; `$2002` bits V/S/O/open bus ; NMI immédiat `$2000` bit7 ; lecture palette `$2007` (32 entrées + miroirs + gris) ; open bus mis à jour par lectures |
| PPU défilement/rendu | `$2005/$2006/$2000` combinaisons et `w` ; 4 quadrants d'attribut/palettes ; miroirs H/V ; gauche 8 px ; rendu off/on ; backdrop override `v` palette ; `$2007` pendant rendu |
| PPU sprites | priorité OAM croissante + quirk arrière/avant avec pixel de fond (oracle `PPU_sprite_priority.txt`) ; >8 sprites ; 8×16 flips ; Y=0/239/255 ; sprite 0 hit x=254/255, gauche, transparence, déjà hit ; débordement bit5 avec faux positifs/négatifs ; OAMADDR non nul ; `$2004` attribut masqué |
| PPU timing | durée exacte 262×341/3, trame impaire sautée si rendu actif, VBL ligne 241 dot 1 et effacement ligne 261 dot 1, course `$2002`/NMI, warm-up (écritures ignorées ~29658 cycles), PAL (312 lignes, 3,2 dots/cycle, 1,662607 MHz, tables PAL) |
| APU | enveloppe (start flag, période V+1, boucle, C=1 tourne) ; sweep (Pulse1 vs Pulse2 negate, reload, mute cible > `$7FF`) ; longueur (32 entrées, halt noise) ; triangle (séquence 32 pas, linear counter, halt `$4008=$80`, sortie conservée) ; bruit (16 périodes exactes, mode 93/31, LFSR non réinitialisé) ; DMC (registres, DMA 3/4 cycles, boucle, IRQ, `$4015`) ; compteur de trame 4/5 pas, IRQ, `$4017` reset ; mixeur non linéaire (niveaux max sans écrêtage) ; horloge APU liée au CPU (état identique avec/sans WAV) ; reset APU |
| Entrées | 8 bits complets + 9e/10e = 1 ; strobe haut relit A ; changement d'entrée entre 1 et 0 ; port 2 ; open bus `$40/$41` (Paperboy) ; conflit DMC ; manette Famicom si cible |
| Mappers | NROM 16 Kio miroir et CHR-RAM ; UxROM 32 Kio, tailles non puissance de 2, bus conflicts ; CNROM/GxROM/Color Dreams bus conflicts AND et banques CHR >8K ; MMC1 miroir 0-3, writes consécutifs (`INC` reset), PRG-RAM 16/32K, 512K ; MMC3 miroir `$A000`, IRQ reload `$C001`/NMI, timing N+1 lignes, révisions `$C000=0`, PRG-RAM protect ; MMC5 ExRAM/nametables `$5105`, IRQ, PRG-RAM `$5113`, `$5130`, 8×16 ; AxROM bit4 single-screen ; Camerica Fire Hawk miroir ; mapper 94 bits 2-4 ; mapper 180 fenêtre `$C000` ; 4-screen ; trainer iNES ; NES 2.0 (tailles hautes, TV system) |
| Sauvegardes | persistance `.sav` (chargement/écriture, reset/power cycle) ; sauvegarde d'état avec version/CRC et refus de format incompatible ; sauvegarde d'état en milieu de trame |
| Outils | `--no-render` ne change pas l'état PPU visible ; `nes_host` `$4015` avec/sans `--wav` |

---

## 9. Ce qui n'a pas été couvert / limites de l'audit

- Aucun jeu commercial ni ROM réelle n'a été exécuté (interdiction de l'énoncé) : les
  impacts par jeu sont déduits de la documentation (`CPU_unofficial_opcodes.txt`,
  `Camerica.txt`, `PPU_sprite_priority.txt`, `PPU_registers.txt`, etc.) et de la lecture du
  code, pas mesurés sur ROM.
- Pas de compilation ni d'exécution des tests (aucun binaire lancé, aucune fenêtre) ; les
  tests existants sont recensés par lecture des sources et des CMakeLists, pas rejoués.
  Les tests GPU Vulkan dépendent d'un périphérique Vulkan et n'ont pas été exécutés.
- L'APU n'a pas été audité par analyse spectrale ou comparaison à un enregistrement
  matériel ; les déductions reposent sur les équations et tables de la NESdev Wiki.
- Le comportement analogique/vidéo composite (palette par révision de PPU, filtres APU,
  bordure, synchronisation demi-trame, Dendy) n'est pas couvert au-delà de ce qui est cité.
- Les cartes d'expansion audio (VRC6, VRC7, N163, Sunsoft 5B, FDS, MMC5 audio) ne sont pas
  implémentées et n'ont pas fait l'objet d'un audit détaillé (seule la mention MMC5 audio
  figure ci-dessus).
- Les périphériques d'entrée autres que les deux manettes standard (Zapper, Four Score,
  périphériques Famicom, claviers, tapis) ne sont pas couverts.
- Le cœur `memscan/src/cpu/m6502/m6502.c` a été audité comme composant présent dans le
  dépôt ; son usage effectif dans d'autres plateformes ou outils n'a pas été tracé
  exhaustivement (grep : utilisé par `test_nes_cpu.c` et `dp_isa_m6502`/désassembleur, pas
  par `nesmach.c` qui exécute le runtime `m0boy`).
- Les aspects de performance et de budget mémoire des firmwares META/Pokitto/PC, la
  compilation croisée ARM, et les chemins de portage `--nes-port` au-delà de ce qui est
  documenté n'ont pas été validés sur cible matérielle.
- Les détails temporels internes du PPU (numéros de dots exacts, corruption OAM/palette
  mi-ligne, comportement 2C05, décroissance OAM) ne sont couverts que par la documentation
  citée ; aucune simulation cycle par cycle n'a été écrite pour les vérifier.
- Les points marqués « d'après mes connaissances, non vérifié » n'ont pas été utilisés
  comme citations ; tous les constats ci-dessus renvoient à un fichier de `refs/nes/` ou à
  une source du dépôt. Les seules affirmations non tirées d'un document téléchargé portent
  sur des évidences de code (numéros de lignes, masques, tailles de tableaux).

### 9.1 Corrections prioritaires suggérées (si le code devait évoluer)

1. Corriger la priorité des sprites dans les trois renderers (impact visuel immédiat,
   effort M/L, test oracle simple).
2. Corriger l'APU : enveloppes (start/diviseur), triangle (linear counter + reload + séquence
   + amplitude), bruit (`$400F` et off-by-one + mode périodique), sweep (négation/mute) —
   effort M, tests unitaires de forme d'onde.
3. Corriger `$2007` lecture palette, OAMADDR rendu, gris/emphasis, débordement sprites —
   effort M, tests registres.
4. Corriger BRK (`pc+2`), reset logiciel, délai CLI/PLP/SEI, non officiels stables —
   effort M, tests CPU.
5. Ajouter la sauvegarde batterie et un format d'état versionné — effort M.
6. Traiter le timing VBL/NMI (au minimum ligne 241 début et course `$2002`) et évaluer un
   PPU par dots ; implémenter PAL si les ROMs PAL sont une cible — effort L.
7. Compléter les mappers selon les ROMs ciblées (miroir dynamique d'abord, DMC/IRQ
   MMC3/APU ensuite, MMC5/MMC1 ensuite) — effort L.


