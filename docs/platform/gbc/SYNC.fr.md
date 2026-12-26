# GB/GBC — synchronisation des films (TAS)

Ce qu'un rejeu de film doit reproduire, au-delà du matériel. Extrait de
`docs/platform/gbc/COUVERTURE.fr.md` (§Rejeu TAS 0.24, §Compatibilité TAS hors de m0boy 0.25,
§Fenêtre `--watch`), `docs/platform/gbc/VBA-RR.fr.md` et `docs/DESYNC.fr.md` (§Rejeu
GBC sur deux cœurs). Les mesures citées sont des observations de l'outil.

## Principe

m0boy ne garde que les corrections matérielles (fidélité DMG vérifiée
contre SameBoy et Gambatte). Les réglages propres à l'émulateur qui a
enregistré le film vivent dans deepeel : `gbl_sync_*`, injectés par
`cmake/m0boy-tas-compat.patch` (voir l'écart d'architecture dans
[HLE.fr.md](HLE.fr.md)). Réglages appliqués par `gb_tas_tune`
(`src/mach/gb_machine.c`), par instance et pour la durée du film.

| réglage | effet |
|---|---|
| `gbl_sync_div_skew` | cycles ajoutés à l'horloge quand `DIV` est lu (VBA-rr facture les cycles d'une instruction avant de l'exécuter) |
| `gbl_sync_vba_off_clock` | horloge de trame autour de l'extinction/rallumage du LCD : 1 = VBA-rr v24 (V8), 2 = VBA 1.7.2 (V7), 3 = BizHawk/Gambatte (`VBlankDrivenFrames`), 4 = BizHawk 2.3 (CGB Gambatte) |
| `gbl_sync_vba_cycles` | table de cycles de VBA à la place de celle du SM83 (`inc/dec rp` 8 cycles au lieu de 4, `ld (ff00+c),a` et `ld a,(ff00+c)` 8 au lieu de 12) ; posé puis appliqué par `gbl_sync_cycles_apply()` ; activé pour tout film par `gb_tas_tune` (`DEEPEEL_TAS_HWTIMING=1` garde la table matérielle) ; **à resserrer** par enregistreur |
| `gbl_sync_ly_lag` | `LY` lu en début d'instruction + N cycles (V7) |
| `gbl_sync_irq_trim` | ticks non comptés à la distribution d'IRQ (V7) |
| `gbl_sync_halt_snd` | réveil d'un HALT sur la grille son de 96 cycles (V7) |
| `sync_pad_delay`, `sync_div_extra`, `sync_ppu_phase` | GBHawk (BizHawk) : manette verrouillée à +14 481 cycles, phase `DIV` `$FE4D`, phase PPU 405 |

## Trame 0 (tous formats)

L'entrée de la trame 0 est tenue dès la première instruction (VBA v23.1+,
BizHawk) ; chaque vblank fournit la suivante. VBA 1.7.2 fait exception :
l'entrée de la trame k est lue à la k-ième vblank. Corrigé dans
`sessions.c` (0.24.0).

## RAM à l'allumage (conventions de l'enregistreur)

| enregistreur | WRAM | HRAM | remarque |
|---|---|---|---|
| m0boy | zéro | zéro | |
| BizHawk Gambatte DMG | image fixe `dp_gambatte_wram` | `dp_gambatte_hram` | dump d'émulateur, pas du boot ROM |
| BizHawk Gambatte CGB | image fixe `dp_gambatte_cgb_wram` (4 banques) | `dp_gambatte_cgb_hram` | le boot ROM ne nettoie pas tout |
| VBA-rr V8 (VBM mineur 1) | `FF`×8 / `0F`×8 alternés par blocs de `$800`, OAM `FF` | `FF` | |
| BizHawk, VBA (sauf `DEEPEEL_TAS_NOINIT`) | SRAM `FF` | | Mario Land 2 lit ses sauvegardes |

## Boot ROM dans les films

- **DMG (Gambatte, GBHawk)** : le film contient `DP_TAS_GAMBATTE_DMG_BOOT_FRAMES`
  trames de boot ; deepeel les retire (`dp_tas_skip_boot`) et démarre à
  `$0100`. La phase PPU est calée pour GBHawk.
- **CGB (Gambatte, power-on, trames rythmées par le VBlank)** : le film
  nomme son boot ROM par `GBC_Firmware_World` (SHA-1, 2 304 octets).
  deepeel **exige** le fichier (`DEEPEEL_TAS_CGB_BIOS` ou recherche dans
  `DP_FIRMWARE_DIR`), vérifie le SHA-1, puis **exécute** le boot ROM
  (`dp_mach_start_cgb_bios`). C'est le dernier cas où un BIOS est
  obligatoire : le HLE ([HLE.fr.md](HLE.fr.md)) doit le rendre inutile.
- **Gambatte 2.3, mode compatibilité GBA** (`GBACGB: true` dans le BK2) :
  13 octets du boot ROM sont patchés en mémoire après vérification du
  SHA-1 (`tas.c`, delta à partir de `$00F3`) : l'appel à la routine
  d'animation (`call $05D0`) est neutralisé. **À revoir** : dans notre
  machine (`deepeel desync gb-boot --gba-cgb`, observation de l'outil), le
  boot patché dure toujours 186 trames — il ne saute pas l'animation. Il
  passe la main avec `BC=$0100`, `F=$80`, +4 cycles et un octet de HRAM
  (`$FFFC`) de différent. Les `BC=$0100/$0000` notés « AGB » viennent en
  fait des images sans animation (BizHawk `cgb_boot.bin` : 1 trame,
  `DE=$0008 HL=$007C`). Le HLE doit porter cette variation comme un mode à
  part entière, une fois son effet réel établi.
- **Horloge et `DIV` en 2.3.2** : RTC compté en cycles CPU, diviseur
  `0x400000` + offset du film (`DEEPEEL_TAS_RTCOFF`, fourni par l'API
  TASVideos via `tools/tasmeta.py`) ; le cœur 2.3 démarre son compteur à 8.

## Outils

- `deepeel desync run --rom R --movie F --bios cgb.bin --core m0boy --core source` :
  m0boy contre la lib Gambatte de BizHawk (ABI 2.3 et 2.3.2), domaines DSY2
  communs (registres, IE, WRAM visible et banques, VRAM, OAM, HRAM, SRAM).
- `deepeel desync inspect DIR`, `--sustain N` (divergence soutenue).
- `--watch` : deux écrans côte à côte, la référence cadencée par m0boy.
- `tools/gb_sync_check.py`, `tools/vba_rr_dsy.patch` (deuxième référence).
- `deepeel desync gb-boot ROM [--bios F] [--bios-b F]` — vrai boot ROM
  contre boot ROM réel ou HLE, premier octet divergent à la passation (ou
  à la trame de budget si les deux se verrouillent) ;
  [HLE.fr.md](HLE.fr.md) §Protocole d'oracle.

## Observations (campagne `scan_all` bornée, Super Mario Land et autres)

| ROM | 0.22 | 0.24 | résidu |
|---|---|---|---|
| Super Mario Land (World) | 99,991 % | 100,0 % | 0 octet |
| Super Mario Land (Rev A) | — | 99,7 % | 170 octets (films Rev A désynchronisés : défauts du cœur V7 non reproduits) |
| Zelda LA (France) | 91,88 % | 92,5 % | 39 579 octets |
| Pokémon Jaune | 80,30 % | 80,8 % | 201 161 octets |

Limites assumées des cœurs VBA : `RES b,(HL)` à 12 cycles au lieu de 16,
réveil de HALT décalé, `DIV` à 0 au démarrage — non reproduits.
