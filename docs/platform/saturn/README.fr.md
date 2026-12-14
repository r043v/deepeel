# Sega Saturn — état de la plateforme

Point d'entrée de la Saturn dans deepeel. Ce fichier donne **l'état actuel de
tout** et les **règles générales** ; les détails matériels sont dans
[MATERIEL.fr.md](MATERIEL.fr.md), les recherches de synchronisation jeu par jeu
dans [SYNC.fr.md](SYNC.fr.md), et le timing des processeurs dans
[cpu/SH2.md](cpu/SH2.md) et [cpu/SATURN-CHIPS.md](cpu/SATURN-CHIPS.md).

Les nombres sont des **observations de l'outil** (machine concrète, RAM à zéro,
registres événementiels statiques), pas des mesures du matériel.

## Lancer

```
deepeel saturn play IMAGE [--bios FICHIER | --bios-handoff FICHIER [--boot-cache DIR] | --bios-hle PROFIL]
deepeel saturn explore IMAGE [--load ADDR] [--entry ADDR] [--sh2-coverage FILE] [options]
deepeel regs saturn
```

Rejeu d'un film avec fenêtre (depuis `output/nights`) :

```sh
DEEPEEL_TASDB=$PWD/../../build/tasdb DEEPEEL_TAS_EMU="BizHawk 2.2.1" \
../../build-nolto/deepeel saturn explore "IMAGE.cue" \
  --bios "../../../m0boy/roms/saturn/BIOS.bin" \
  --tas ../../build/tasdb/movies/2080/3810M/*.bk2 \
  --dsy-run /dev/null --dsy-window --dsy-frames 69997
```

`--watch` n'ouvre pas de fenêtre en mode `explore` : utiliser `--dsy-window`.

## État actuel (14 décembre 2026)

| domaine | état | preuve / détail |
|---|---|---|
| exécution SH-2 (maître + esclave) | interpréteur, deux sides, IRQ/FRT/DMAC | `MATERIEL.fr.md` (historique) |
| **timing SH-2** | **table complète, 4 profils** | [cpu/SH2.md](cpu/SH2.md), `test_sh2_timing` |
| bus partagé + cache SH7604 | actif par défaut | WRAM 7/4, ligne 7, on-chip +9 |
| **68000 son** | 11,2896 MHz, table du manuel MC68000 par opcode, budget 420/394 | `test_saturn_m68k_timing` |
| SCSP | 32 slots, timers, IRQ, échantillon / 256 | partiel : DSP interne absent |
| **SCU DSP** | interpréteur complet (256 mots, AC/P 48 bits, DMA, branchement à slot), 1 instruction / 2 cycles | `test_saturn_scu_dsp`, [cpu/SATURN-CHIPS.md](cpu/SATURN-CHIPS.md) |
| **VDP1** | parcours de liste au fil des cycles, échange à la ligne 9 (`9 × ligne`) | coûts par commande exacts (fetch 16, 12/ligne, 1/pixel), Draw End à 16 381-16 384 |
| VDP2 | 1 708/1 820 cycles/ligne, VBlank 424 060 / 14 560 | aligné sur les IRQ mesurées |
| SMPC | commandes, INTBACK, SF (388 268), RTC | automate complet non modélisé |
| CD block | dispatch 64 cycles, secteur 190 909, seeks | chargeur en avance (voir SYNC) |
| DMA / DMAC | coût par unité | priorités et vol de cycle absents |
| tests Saturn + SH-2 | **31/31** | `ctest --test-dir build-nolto -R 'saturn\|sh2'` |

### Synchronisation (résumé)

- Dernier marqueur **documenté** : tick **909**, copie **908-909** pour la
  référence **912 / 910-912** (TAS NiGHTS 3810M).
- **Constat du 14/12** : ce tick ne se reproduit plus sur l'arbre courant — la
  sonde `DEEPEEL_SAT_WATCHW=060d2880:4` donne **897**
  (`clock=415161143` contre `420666399` documenté). Un patch intermédiaire a
  déplacé la chronologie sans revalidation : il est traité comme suspect (voir
  la règle « un patch ancien est possiblement faux »).
- Le drive CD est fidèle (mêmes 15 `Seek`, même cadence) ; ce sont les
  commandes du jeu qui partent 10-18 trames plus tôt. Détail et mesures :
  [SYNC.fr.md](SYNC.fr.md).
- Le SCU DSP exécute désormais le programme que le jeu démarre à la trame 206
  (fin par `END` au PC 33) ; le marqueur de rejeu reste identique.

### Profils de compatibilité de relecture (valués)

Le défaut est **matériel**. Un film a été enregistré sur un émulateur donné ;
la compatibilité se choisit à la compilation, jamais à l'exécution :

| `-DDP_SAT_COMPAT=` | `SAT_COMPAT_PROFILE` | effet |
|---|---|---|
| `none` (défaut) | 0 | timings matériels |
| `saturnus` | 1 | 1 état/instruction + bus ; patch VRAM 28/40 et 6/2 |
| `ymir` | 2 | `MUL.L` 3, `DMULS/DMULU` 2, `TAS.B` 4 + accès, branches 3/2 |
| `yabause` | 3 | `MUL.L` 2, `TAS.B` 4, `TRAPA` 8, `RTE` 4, branches 4/2 |

`DP_SATURNUS_TAS_COMPAT=ON` reste un alias de `saturnus`. Le détail des cycles
par instruction : [cpu/SH2.md](cpu/SH2.md). Les autres puces et leur ordre de
travail : [cpu/SATURN-CHIPS.md](cpu/SATURN-CHIPS.md).

## Règles générales

1. **Aucune ROM dans le dépôt** ; les fixtures sont générées à la construction
   (`tests/build_fixtures.py`), les essais manuels restent dans `output/`.
2. **Les nombres sur ROM réelle sont des observations**, pas des mesures du
   matériel. Ne pas les présenter autrement.
3. **Clés ROM compactes** : `bank * 0x4000 + (addr & 0x3FFF)` (`dp_rom_index`),
   jamais `bank << 16`.
4. **Un patch ancien est possiblement faux.** Patcher un problème de fidélité
   réel implique qu'un ancien patch n'était peut-être qu'un bidouillage partiel
   du même problème, ou un effet de bord : le réexaminer avec les oracles
   (Saturnus, Ymir, Yabause, doc matérielle) et vérifier qu'il reproduit encore
   ses mesures avant de le conserver, de l'empiler ou de le généraliser.
5. **Le noyau d'exploration est le seul moteur** ; ses contrats sont épinglés
   par les tests (`test_core`, `test_coverage`, fixtures).
6. **La couverture prime** sur le temps et les ressources ; `--unbounded` lève
   les plafonds et le trop-plein va sur disque (`spool.bin`).
7. **Langue** : code et identifiants en anglais, commentaires en anglais, docs
   utilisateur en français.
8. **Version** : tout changement visible (rapports, fenêtre, timing) incrémente
   la version du projet et/ou est noté dans `docs/GB-HISTORIQUE.fr.md`.
9. **Métadonnées TAS** : l'API TASVideos est la source unique et obligatoire
   (`deepeel tasdb emu ROM TRAMES`) ; jamais l'en-tête du film, jamais la
   mémoire.
10. **Commits** : l'auteur reste la session git (r043v) ; un agent signe
    `Co-Authored-By` avec son nom.

## Index

| fichier | contenu |
|---|---|
| [MATERIEL.fr.md](MATERIEL.fr.md) | référence matérielle détaillée (registres, VDP, CD, BIOS, commandes) |
| [SYNC.fr.md](SYNC.fr.md) | recherches de synchronisation : NiGHTS 3810M, Clockwork Knight, Bomberman |
| [PERF-CONTEXTE.fr.md](PERF-CONTEXTE.fr.md) | journal de performance et de vitesse |
| [cpu/SH2.md](cpu/SH2.md) | timing SH-2 instruction par instruction, 3 oracles + 4 profils |
| [cpu/SATURN-CHIPS.md](cpu/SATURN-CHIPS.md) | 68000, SCSP, SCU DSP, VDP1/VDP2, SMPC, CD, DMA : état et plan |
| `docs/GB-HISTORIQUE.fr.md` | historique daté (sections Saturn incluses) |
