# SNES — état de la plateforme

Point d'entrée du chantier SNES dans deepeel/m0boy. Ce fichier donne l'état
actuel, les raccourcis, les règles et l'index des documents ; les détails
sont dans [MATERIEL.fr.md](MATERIEL.fr.md) (machine et runtime),
[MAPPERS.fr.md](MAPPERS.fr.md) (brochages mémoire et coprocesseurs),
[SNES9X-143.fr.md](SNES9X-143.fr.md) (profil de compatibilité Snes9x 1.43),
[DESYNC.fr.md](DESYNC.fr.md) (pilotes et outillage `desync`) et
[SYNC.fr.md](SYNC.fr.md) (journal de synchronisation Star Ocean / Illusion of
Gaia).

Les nombres sur ROM réelle sont des **observations de l'outil** (machine m0boy
concrète, RAM à zéro, registres événementiels statiques), pas des mesures de
matériel. Le cœur matériel m0boy et le profil de rejeu Snes9x sont distincts :
les écarts du profil sont isolés dans `snes9x` (`s9x_idle_skip`, `mdma_bulk`,
etc.), le cœur matériel restant la référence par défaut hors TAS.

## État actuel (22 décembre 2026)

| domaine | état | détail / preuve |
|---|---|---|
| **S-CPU 65C816** | interpréteur + recompilateur C | 256 opcodes, timing WDC natif et tables Snes9x, `JMP (abs)`/`[abs]` banc 0, `MVN/MVP` reprenables ; `test_snes_runtime` |
| **PPU** | modes 0–7, offset-per-tile, direct color, hires 5/6, EXBG, mode 7, objets, fenêtres, mosaïque, color math | rendu ligne par ligne ; correctif backdrop/couleur fixe sans bit half (trame 180 771) ; `window_math_test` |
| **APU** | SPC700 interprété + S-DSP (8 voix BRR, écho, bruit, PMON, gaussien) | amorce IPL réelle, ports, timers WIP/continus, profil Snes9x (OneCycle 13/15/21) ; `apu_test` |
| **DMA / HDMA / IRQ** | DMA général modes 0–7, HDMA direct/indirect, timers H/V | profil Snes9x : DMA bulk sans catch-up APU immédiat, B→A gratuit, HDMA indirect 32 cycles, DRAM refresh coupé ; `snes.c`, `snes_ppu.c` |
| **Cartouches** | LoROM, HiROM, ExHiROM détecté, SRAM jusqu’à 128 Kio, FastROM | **ExHiROM non validé sur ROM réelle** ; voir [MAPPERS.fr.md](MAPPERS.fr.md) |
| **Coprocesseurs** | **DSP-1, DSP-2/3/4 (firmware requis), SuperFX/GSU, SA-1, S-DD1, SPC7110(+RTC), OBC1, CX4, ST010/ST011, S-RTC** | détectés par l'en-tête (et le titre pour DSP-2/4, CX4) et interprétés ; tests `dsp1_test`, `fx_test`, `sa1_test`, `sdd1_test`, `extra_mappers_test` ; état détaillé dans [MAPPERS.fr.md](MAPPERS.fr.md) |
| **Non supportés** | DSP-3, SETA ST018, BS-X, Sufami Turbo, brochages exotiques | DSP-3/ST018 sont détectés sans être attachés/émulés ; tableau des manques dans [MAPPERS.fr.md](MAPPERS.fr.md) |
| **Synchronisation** | Star Ocean `fuzi2-starocean.smv` : watch complet **407 606 trames**, 0 divergence écran (seuil 5 %) | [SYNC.fr.md](SYNC.fr.md), harnais Snes9x corrigé ([SNES9X-143.fr.md](SNES9X-143.fr.md)) |
| **Recompilation** | 65C816 complet : 256 opcodes × 8 contextes K/DBR/D/M-X-E | test `snes_recompilation_total` (2048 cas natifs = interpréteur, pas de contexte perdu) ; seul le S-CPU est recompilé |
| **Yoshi's Island TAS 2751M** | bloqué : ROM USA V1.0 requise absente | la ROM Europe locale ne résout pas le film dans TASVideos ; détail dans [SYNC.fr.md](SYNC.fr.md) |
| **Illusion of Gaia** | 859M/360M : écarts Snes9x/lsnes réduits, pas de synchro 100 % annoncée | historique dans [SYNC.fr.md](SYNC.fr.md) et [SNES9X-143.fr.md](SNES9X-143.fr.md) |
| **deepeel** | `--platform snes`, domaines DSY4 complets, watch, couverture, harnais Snes9x, `tasdb` | domaines de référence + `sram`, état runtime (`scpu_state`, `smp_state`, `dsp_state`, `ppu_state`, `dma_state`, `io_state`, `mapper_state`) et chaque puce attachée (`dsp1`, `fx`, `sa1_*`, `sdd1`, `spc7110*`, `epsonrtc`, `cx4`, `obc1`, `dsp2`, `dsp4`, `st0010`, `srtc`) ; test `snes_machine_dsy4` ; voir [MATERIEL.fr.md](MATERIEL.fr.md) et [DESYNC.fr.md](DESYNC.fr.md) |

### Limites connues

- Coprocesseurs non supportés listés dans [MAPPERS.fr.md](MAPPERS.fr.md) ;
  ExHiROM détecté mais pas testé sur ROM réelle.
- DSP-1, SPC7110+RTC, OBC1, CX4, ST010/ST011 et S-RTC testés synthétiquement,
  aucune ROM locale de ces puces ; DSP-3 et ST018 non émulés.
- SA-1 : le DMA n'est pas cadencé (temps de transfert/contention absents) ;
  SA-1, SPC700 et GSU non recompilés (seul le S-CPU l'est).
- SuperFX : comparaison principalement visuelle sur Yoshi's Island, pas de
  parité cycle-exacte complète.
- S-DD1 : le harnais Snes9x exige le pack pré-décompressé `SDD1GFX.IDX/DAT`
  sur Star Ocean ; *Street Fighter Alpha 2* non rejoué dans les preuves
  consignées.
- Yoshi's Island TASVideos 2751M : la ROM USA V1.0 (`CB472164…` MD5) manque
  dans la collection locale ; la ROM Europe ne résout pas le film.
- PPU : pas de changement de registres au milieu d'une ligne, pas de largeur
  512 en sortie, une seule trame d'entrelacement.
- Le timing est comparé à Snes9x/profil de compatibilité, pas à une console
  réelle.

## Lancer et vérifier

```sh
# construction Linux et test runtime SNES
cmake -G Ninja -B build-nolto -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTS=ON
ninja -C build-nolto deepeel test_snes_runtime
./build-nolto/bin/test_snes_runtime

# harnais de référence Snes9x 1.43 (source rr instrumentée)
tools/snes9x_ref/build_snes9x_ref.sh SOURCE build/snes9x-capture

# rejeu / comparaison mémoire ciblée
./build-nolto/deepeel desync run --platform snes \
  --rom ROM.sfc --movie FILM.smv --reference build/snes9x-capture \
  --allow-unpinned-reference --batch --sample-every 1 \
  --from-frame 132500 --frames 132900 --screen-every 0 --out output/snes-run

# watch visible du film (Star Ocean, S-DD1 pack à côté de la ROM)
env DEEPEEL_SDD1_PACK_DIR=ROM_DIR DISPLAY=:0 \
  ./build-nolto/deepeel desync watch --platform snes \
  --rom "Star Ocean (Japan).sfc" --movie fuzi2-starocean.smv \
  --reference build/snes9x-capture --allow-unpinned-reference \
  --flight-dir output/snes-flight --fps 2000 --out output/snes-watch
```

Pour le détail des profils (`snes9x`, `lsnes-v085`,
`bsnes-v087-randomized`), des options et des sondes, voir
[DESYNC.fr.md](DESYNC.fr.md) et le document général
[../../DESYNC.fr.md](../../DESYNC.fr.md). Pour le journal des divergences et
les commandes de diagnostic Star Ocean : [SYNC.fr.md](SYNC.fr.md).

## Règles de travail

1. **Aucune ROM dans le dépôt** ; les essais manuels restent dans `output/` ou
   le workspace hors dépôt.
2. **Les nombres sur ROM réelle sont des observations de l'outil**, pas des
   mesures matérielles.
3. **Clés ROM compactes** : `bank * 0x4000 + (addr & 0x3FFF)` via
   `dp_rom_index`, jamais `bank << 16`.
4. **Un patch ancien est possiblement faux** : le réexaminer avec la référence
   Snes9x/lsnes/bsnes et les documents matériels avant de l'empiler ou de le
   généraliser.
5. **Profil de compatibilité isolé** : toute bizarrerie propre à Snes9x 1.43
   reste dans le profil `snes9x` décrit dans [SNES9X-143.fr.md](SNES9X-143.fr.md) ;
   le cœur matériel m0boy garde les timings matériels.
6. **Harnais de référence** : capturer l'image après le flush complet de la
   trame (`S9xDeinitUpdate`), pas au hook de film ; charger le pack S-DD1 pour
   Star Ocean.
7. **Langue** : code et identifiants en anglais, commentaires en anglais,
   documentation utilisateur en français.
8. **Version / historique** : tout changement visible met à jour
   `CMakeLists.txt` et/ou `docs/JOURNAL.fr.md` (les entrées SNES y sont
   consignées avec les autres plateformes).
9. **Métadonnées TAS** : l'API TASVideos est la seule source
   (`deepeel tasdb emu ROM TRAMES`) ; jamais l'en-tête du film ni la mémoire.

## Fraîcheur et origine des documents

| document | jugement |
|---|---|
| [MATERIEL.fr.md](MATERIEL.fr.md) | extrait et mis à jour depuis `../m0boy/docs/platform/snes/README.fr.md`, les sources runtime et `src/mach/snes_machine.c` ; état machine et tests |
| [MAPPERS.fr.md](MAPPERS.fr.md) | état de support cartouches/coprocesseurs m0boy + deepeel, avec les puces restant à faire |
| [PLAN-PORTAGE-SON.fr.md](PLAN-PORTAGE-SON.fr.md) | plan du portage natif du son (SPC700, DSP, API du pilote) |
| [SNES9X-143.fr.md](SNES9X-143.fr.md) | ex-`docs/platform/snes/SNES9X-143.fr.md`, déplacé ici et mis à jour (NMI, DMA/APU, S-DD1, color math, capture du harnais) ; sections 9–14 = journal historique Illusion of Gaia |
| [SYNC.fr.md](SYNC.fr.md) | Star Ocean complet + archive extraite de `docs/DESYNC.fr.md` pour Illusion of Gaia |
| [DESYNC.fr.md](DESYNC.fr.md) | extrait SNES de `docs/DESYNC.fr.md` : profils, pilotes, watch, harnais natif bsnes |
| `docs/DESYNC.fr.md` | document général de l'outil ; les sections SNES y renvoient ici |
| `docs/COUVERTURE.fr.md` | document général ; le paragraphe SNES renvoie ici |
| `docs/COMPATIBILITE-MATRICE.fr.md` | matrice générée multi-plateformes ; la section SNES y reste pour la table globale |
| `docs/JOURNAL.fr.md` | journal daté global, sections SNES incluses |
| `../m0boy/docs/platform/snes/README.fr.md` | référence interne du runtime m0boy, reprise dans MATERIEL |

## Index

| fichier | contenu |
|---|---|
| [MATERIEL.fr.md](MATERIEL.fr.md) | machine SNES, CPU, PPU, APU, timing, recompilateur, vérifications, limites |
| [MAPPERS.fr.md](MAPPERS.fr.md) | LoROM/HiROM/ExHiROM, SRAM, DSP-1, SuperFX, SA-1, S-DD1, puces non supportées, domaines deepeel |
| [SNES9X-143.fr.md](SNES9X-143.fr.md) | particularités Snes9x 1.43 (v9/improvement7), harnais, journal historique |
| [SYNC.fr.md](SYNC.fr.md) | synchronisation Star Ocean et Illusion of Gaia, diagnostics et commandes |
| [DESYNC.fr.md](DESYNC.fr.md) | pilotes et profils SNES de `deepeel desync`, harnais natif bsnes |
| [../../DESYNC.fr.md](../../DESYNC.fr.md) | outil `deepeel desync` général, toutes plateformes |
| [../../GB-HISTORIQUE.fr.md](../../JOURNAL.fr.md) | historique daté global (sections SNES incluses) |
