# Game Boy / Game Boy Color — référence matérielle de deepeel

Ce que deepeel sait de la machine, et d'où ça vient. Les relevés de boot
sont des **observations de l'outil** (boot ROM réelles exécutées par la
machine m0boy de deepeel, build `DP_GBL_CGB=1`), pas des mesures de console.

Sources internes : `docs/platform/gbc/COUVERTURE.fr.md` (§Registre matériel, §Machine embarquée,
§Modélisation), `src/mach/gb_machine.c`, `src/mach/m0boy.c`,
`../m0boy/targets/meta/runtime/`.

## La machine

deepeel embarque la **runtime GB de m0boy** (`targets/meta/runtime/gbl_*`,
dépendance `M0BOY_DIR`). L'exécution, le PPU (rendu par ligne 160×144),
l'APU, le timer et le joypad sont ceux de m0boy.

- **Variantes** : `GBL_MBC`/`GBL_ERAM_SIZE` sont compile-time. Le build
  compile les formes MBC×RAM de `DP_GBL_VARIANTS` et `DP_MACHINES` (18)
  instances par forme ; `dp_mach_pick_variant` choisit d'après l'en-tête
  (`$147`, `$149`).
- **Instances = threads** : la runtime vit dans des statics ; chaque worker
  reçoit une copie des symboles préfixée (`objcopy --redefine-syms`). Les
  crochets (`trace`, `gbl_rd`/`gbl_wr`, vblank, lignes PPU) sont recâblés
  par instance vers le moteur (`dp_gbl_hook_*` dans `src/mach/m0boy.c`).
- **États** : une image d'état (`gbl_state_io`, ~17 Kio + RAM cartouche) se
  sauve et se charge à frontière d'instruction. Banques de boot : MBC1-3
  démarrent en banque 1, **MBC5 en banque 0**.
- **Garde-fous** : HALT que rien ne réveille (8 trames sans instruction) et
  glissade dans du padding (4096 pas) coupent par `longjmp`
  (`DP_CUT_HALT`, `DP_CUT_PAD`).
- **Mode couleur** : `DP_GBL_CGB=1` (défaut). Un cartouche CGB se reconnaît
  à `$143 & $80`.

### Mappers non implémentés mais explorés (`dp_mach_mapper_note`)

| `$147` | traité comme | ce qui manque |
|---|---|---|
| `$20` MBC6 | MBC5 | flash, seconde fenêtre de banque |
| `$22` MBC7 | MBC5 | accéléromètre, EEPROM |
| `$FC` Pocket Camera | MBC5 | capteur, registres caméra |
| `$FE` HuC3 | MBC5 | horloge, haut-parleur, infrarouge |
| `$FF` HuC1 | MBC1 | port infrarouge |

## Registre matériel

Table complète dans `src/platform/gb/` (`deepeel regs gb` la liste) : 69
entrées — fenêtres de mapper (RAMG, ROMB0, ROMB1, RAMB, MODE), registres
système/audio/vidéo (P1, SB/SC, DIV/TIMA/TMA/TAC, IF, NR10…NR52 + WAVE,
LCDC…WX, DMA), registres CGB (KEY1, VBK, BOOTROM, HDMA1-5, RP, BCPS/BCPD,
OCPS/OCPD, OPRI, SVBK, FF72-77) et IE. Chaque entrée porte sa catégorie,
son sens et ses implications de mapping (`bank-lo`, `bank-hi`, `ram-bank`,
`ramg`, `mode`, `dma`, `hdma`, `irq`, `event`, `window`).

Les IRQ (VBlank `$40`, LCDSTAT `$48`, Timer `$50`, Serial `$58`, Joypad
`$60`) ont leur vecteur et leur bit IE/IF. Graines d'entrée : `$100`, les
8 RST, les 5 IRQ, puis le balayage de pointeurs (`src/platform/gb/seeds.c`) :
un mot `$4000+` encadré de deux autres mots de la fenêtre `$4000` est une
entrée de table de dispatch, semée dans toutes les banques commutables.

## Boot ROM

### Variantes et identification

| variante | taille | MD5 | SHA-1 | disponible sur cette machine |
|---|---|---|---|---|
| DMG « Rev 1 » (aussi MGB) | 256 | `32fbbd84…` | `4ed31ec6b0b175bb109c0eb5fd3d193da823339f` | `~/dev/m0boy/roms/gb/[BIOS]…(Rev 1).gb` |
| DMG sans animation (BizHawk `dmg_boot.bin`) | 256 | `87b64ab9…` | `95fedf7461ed0a9c11a899f96251d5825ffa2afe` | `BizHawk/src/BizHawk.Emulation.Cores/Resources/dmg_boot.rom.zst` |
| CGB « Rev 1 » | 2304 | `dbfce9db…` | `1293d68bf9643bc4f36954c1e80e38f39864528d` | `~/dev/m0boy/roms/cgb/[BIOS]…(Rev 1).gbc` (= `BizHawk/output/Firmware/GBC_cgb.bin`) |
| CGB sans animation (BizHawk `cgb_boot.bin`) | 2304 | `858d4012…` | `0e36c93c90da6edc866d6b6a2f5e6fb65aa2a5a8` | idem `Resources/` |
| AGB, mode GB (BizHawk `agb_boot.bin`) | 2304 | `c7abdd4b…` | `1d0e892a317d593cc4a35f5be5473cb79cbda5e9` | idem `Resources/` |
| SameBoy DMG / CGB / AGB (libres) | 256 / 2304 | `60f1d849…` / `2c12a5f8…` / `30e7564f…` | | idem `Resources/sameboy_*` |

Ce qui est **certain** (mesuré) :

- les deux images DMG diffèrent partout dans `$0000-$00FF` : deux programmes
  différents. `dmg_boot.bin` est plein de `nop`, ne fait défiler rien et
  passe la main en **1 trame** (cycle 70704) : ce n'est pas le boot DMG
  complet.
- `cgb_boot.bin` et `agb_boot.bin` diffèrent de **2 octets** et se
  comportent l'un comme l'autre : passation en **1 trame**, registres de
  l'AGB.
- DMG Rev 0 et CGB Rev 0 ne sont **pas** sur cette machine : leur
  comportement n'est pas relevé.

Ce qui n'est **pas** établi : à quelle image correspond exactement le nom
`GBC_Firmware_World` du BK2 (le rejeu actuel identifie le fichier par le
SHA-1 porté par le film, jamais par son nom).

### État à la passation (première instruction de la cartouche, pc = `$0100`)

Toutes les variantes : `SP = $FFFE`, boot ROM dés mappée, `IE = $00`.
Les registres sont ceux de Pandocs (« BOOT », *Boot ROM state*) :
le relevé les confirme à l'octet près.

| variante / mode | A | F | BC | DE | HL | trame | cycles (machine deepeel) |
|---|---|---|---|---|---|---|---|
| DMG Rev 1 (Super Mario Land, Zelda LA France) | `01` | `30` (Z) | `0013` | `00D8` | `014D` | 335 | 23 524 740 (constant sur 2 ROM) |
| DMG sans animation (BizHawk) | `01` | `30` | `0013` | `00D8` | `014D` | 1 | 70 704 |
| CGB Rev 1, mode CGB (Tetris DX) | `11` | `00` | `0000` | `FF56` | `000D` | 186 | 13 053 560 |
| CGB Rev 1, mode CGB (Pokémon Crystal Rev A) | `11` | `00` | `0000` | `FF56` | `000D` | 186 | 13 053 888 |
| CGB Rev 1, cartouche DMG (Super Mario Land) | `11` | `00` | `4600` | `0008` | `007C` | 186 | 13 054 776 |
| CGB sans animation (BizHawk), mode CGB | `11` | `00` | `0100` | `0008` | `007C` | 1 | 71 188 |
| CGB sans animation (BizHawk), cartouche DMG | `11` | `00` | `0000` | `0008` | `007C` | 1 | 71 200 |
| AGB, mode CGB | `11` | `00` | `0100` | `0008` | `007C` | 1 | 71 188 |
| AGB, cartouche DMG | `11` | `00` | `0000` | `0008` | `007C` | 1 | 71 200 |

Observations :

- **Le temps de boot CGB dépend de la ROM** (+328 cycles entre Tetris DX et
  Crystal) : le HLE doit le **calculer**, pas le tabuler.
- `F = $00` en CGB (Z effacé), `$30` en DMG.
- Mode DMG sur CGB : `BC = $4600` (CGB Rev 1) — `B` vaut `00` sur CGB et
  `01`... la ligne « sans animation » donne `BC = $0100` : **à relier aux
  modifs Gambatte `GBACGB`**, voir [SYNC.fr.md](SYNC.fr.md).

### Cas d'échec

- **Somme de contrôle d'en-tête fausse** (`$134-$14C` vs `$14D`, CRC7 de
  `$134-$14C` à `00` / `19`) : le boot ROM **boucle forever** à `$00EC`
  (`jr nz,$00EC`) sur CGB Rev 1 ; la passation n'a jamais lieu. Vérifié en
  altérant `$143` sans recalculer `$14D` : trace immobile à pc `$00ED`.
- **Logo absent ou altéré** (`$0104-$0133`) : verrouillage de la console ;
  le boot CGB stocke le résultat de la comparaison dans la HRAM
  `$FF80-$FFAF` avant de décider.

## Ce que le boot laisse dans la machine à la passation

Relevé (image finale), uniquement les octets non nuls. Ces valeurs sont
des **contrats du HLE** : il doit les reproduire à l'identique.

**Commun à toutes les variantes relevées**

- `OAM $FE00-$FE9F` à zéro ; `IE = $00` ; `IF = $01` (drapeau VBlank levé).
- `P1 = $30`, `LCDC = $91`, `BGP = $FC`, `OBP0 = $OBP1 = $FF`.
- Audio : `NR52 = $80`, `NR11 = $80`, `NR12 = $F3`, `NR24 = $77`,
  `NR25 = $F3`, WAVE `$FF30-$FF3F` = `00 FF` ×4.
- `BOOTROM $FF50 = $01` (hors DMG), `KEY1 $FF4C` : `$C0` (CGB Rev 1),
  `$04` (CGB Rev 1 en mode DMG), `$80` (variantes en 1 trame).

**DMG Rev 1** : `NR13 = $C1`, `NR14 = $87` (le « ding » a été déclenché) ;
HRAM `$FFFA-$FFFC` = `39 01 2E`. VRAM : tuiles du logo `$8010-$805F`
(2 bpp, plan bas), tuile « ® » `$8190-$819E` (plan haut, lignes paires
nulles), carte `$9900-$9910` = tuiles `00`…`18`, `$19` en `$9910`.

**CGB Rev 1, mode CGB** : `NR13 = $C1`, `NR14 = $87` ; HRAM `$FF80-$FFAF`
porte le résultat de la comparaison du logo (les 48 octets du logo de
l'en-tête, zéro aux rangs 6, 10, …, c'est-à-dire un octet sur quatre),
`$FFF2-$FFFC` = `71 02 4D 01 C1 FF 0D .. D3 05 F9`.

**CGB Rev 1, mode DMG** : même HRAM sauf `$FFF6` nul et
`$FFFA-$FFFC` = `F5 05 F9` ; `SVBK $FF70 = $01` ; `OPRI $FF6C = $01`.

**AGB et variantes en 1 trame** : `NR13 = $FF`, `NR14 = $80` (pas de
son) ; HRAM `$FFFA-$FFFC` = `39 01 7D`.

Le détail octet par octet, pour toute ROM, est à produire par
`deepeel desync gb-boot` (voir [HLE.fr.md](HLE.fr.md)) : ce document ne
doit pas contenir de dump.
