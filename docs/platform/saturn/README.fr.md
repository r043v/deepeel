# Sega Saturn — état de la plateforme

[Plan permanent et audit Saturn](PLAN.fr.md) — priorités, preuves et prochaine étape.

[Sega Rally — audit vidéo et reprise par étape](PLAN-SEGA-RALLY.fr.md)

[Guide complet du natif PC](NATIF.fr.md) — campagne, compilation, jeu,
collecte du `-found.code`, recompilation et comparaison des exécutions.


Point d'entrée de la Saturn dans deepeel. Ce fichier donne **l'état actuel de
tout** et les **règles générales** ; les détails matériels sont dans
[MATERIEL.fr.md](MATERIEL.fr.md), les recherches de synchronisation jeu par jeu
dans [SYNC.fr.md](SYNC.fr.md), et le timing des processeurs dans
[cpu/SH2.md](cpu/SH2.md) et [cpu/SATURN-CHIPS.md](cpu/SATURN-CHIPS.md).

[État de reprise NiGHTS PC](AVANCEMENT.fr.md) — capture, commandes, décisions et travail restant.

Le [plan de recompilation statique SH-2](RECOMPILATION.fr.md) détaille les régions C, la couverture et les tests de parité.
Le [HLE BIOS par services](HLE.md) décrit le remplacement du BIOS sans image : profils de révision, services, stubs générés, tests et limites.
[PLAN-NATIF.fr.md](PLAN-NATIF.fr.md) pilote la reprise du 20 décembre : un cœur par CPU, régions, 68000 natif, GPU.

Les nombres sont des **observations de l'outil** (machine concrète, RAM à zéro,
registres événementiels statiques), pas des mesures du matériel.

## Lire la couverture en direct

Le profil `DEEPEEL_SAT_TAS_ATTRACT=1` lance le film et le démarrage sans
entrée en parallèle. Il attend leur fin avant l’analyse statique. La
[procédure NiGHTS](AVANCEMENT.fr.md#reprendre-la-couverture-avec-la-carte)
fixe le plafond du film à 10 000 trames. Le film conserve son BIOS.
L’attract utilise le cache d’amorçage et commence à l’entrée IP.

Les enfants publient les blocs modifiés toutes les dix secondes environ.
Le parent fusionne leurs drapeaux par octet. La sauvegarde `coverage.bin`
peut donc être en retard sur le dernier relevé. La taille apparaît au
premier relevé LDV1 ou COV1. Le pourcentage porte sur la carte compacte,
pas sur la somme des tailles des pistes du CD.

**Un octet connu ne compte qu’une fois.** Une donnée ensuite exécutée
passe dans le code. Pendant la campagne NiGHTS du 20 décembre, le code
est passé de 97 833 à 97 879 octets et les données de 2 473 277 à
2 473 231. Les deux unions contenaient exactement 2 571 110 octets sur
17 233 276, soit 14,91945 %. Le total affiché reste à 14,9 % jusqu’à
2 576 375 octets. Chaque pourcentage est arrondi séparément.

Pour vérifier la progression, suivre les lignes `ROM bytes natural` de
`data/m1/log.txt`, les dates des fichiers `.flags` et les colonnes code
et données du journal parent. Le compteur de pas de la longue session b2
peut rester à zéro pendant le chemin actif. Une carte stable à elle seule
ne permet pas de conclure à un arrêt.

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
  --dsy /dev/null --dsy-window --dsy-frames 69997
```

`--watch` n'ouvre pas de fenêtre en mode `explore` : utiliser `--dsy-window`.

## État actuel (16 décembre 2026)

| domaine | état | preuve / détail |
|---|---|---|
| exécution SH-2 (maître + esclave) | interpréteur, deux sides, IRQ/FRT/DMAC | `MATERIEL.fr.md` (historique) |
| **timing SH-2** | **table complète, 4 profils** | [cpu/SH2.md](cpu/SH2.md), `test_sh2_timing` |
| bus partagé + cache SH7604 | actif par défaut | WRAM 7/4, ligne 7, on-chip +9 ; données de cache réelles et fenêtres directes (`$60000000`, `$80000000`, `$C0000000`) |
| **68000 son** | 11,2896 MHz, table du manuel MC68000 par opcode, budget 420/394 | `test_saturn_m68k_timing` |
| SCSP | 32 slots, timers, IRQ, échantillon / 256 | partiel : DSP interne absent |
| **SCU DSP** | interpréteur complet (256 mots, AC/P 48 bits, DMA, branchement à slot), 1 instruction / 2 cycles | `test_saturn_scu_dsp`, [cpu/SATURN-CHIPS.md](cpu/SATURN-CHIPS.md) |
| **VDP1** | parcours au fil des cycles, échange à la ligne 9 après un VBlank-in, mélange half-background / half-foreground | coûts par commande exacts (fetch 16, 12/ligne, 1/pixel), Draw End à 16 381-16 384 |
| VDP2 | 1 708/1 820 cycles/ligne, VBlank 424 060 / 14 560 | aligné sur les IRQ mesurées |
| SMPC | commandes, INTBACK, SF (388 268), RTC | automate complet non modélisé |
| CD block | dispatch 84 horloges CDB + avance du bus, HIRQ secondaires différés, CD-DA à 75 secteurs/s, fin de lecture | modèle repris de Saturnus (`cdb.cpp`), actif aussi dans le profil matériel |
| DMA / DMAC | coût par unité | priorités et vol de cycle absents |
| tests Saturn + SH-2 | 17/29 réussis le 20/12 | Construction complète `build`, détails dans [SYNC.fr.md](SYNC.fr.md) |

### Synchronisation (résumé)

- NiGHTS 3810M, 20 décembre. Le départ est vérifié dans la campagne.
  La perte de synchro signalée au boss vers 8 800 reste à localiser.
  Les 10 000 trames de capture ne garantissent pas la synchro.
- Historique du 16 décembre. Synchronisation annoncée jusque vers la trame 8000
  (watch de référence Saturnus 2.2.1). Le dernier watch de la session DeepSeek
  s'arrête sur « candidate stopped at frame 7852 » : le candidat n'a plus
  avancé pendant plus de 10 s ; rien n'est établi au-delà.
- Les constats antérieurs (ticks 897/909, fondu en avance de 34 trames) datent
  d'avant les commits du 16/12 ; détail et historique :
  [SYNC.fr.md](SYNC.fr.md).

### Écarts ouverts (16/12)

- Le profil `none` contient des timings calés sur Saturnus (voir la section
  du 16/12 de [SYNC.fr.md](SYNC.fr.md)) : il n'est plus un profil purement
  matériel.
- Mise à jour du 27/12. Le profil `saturnus` se configure et compile à nouveau.
  Le test de timing échoue sur `MUL.L`. Voir [F0 et les commandes de reproduction](PLAN.fr.md).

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
   la version du projet et/ou est noté dans `docs/JOURNAL.fr.md`.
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
| `docs/JOURNAL.fr.md` | historique daté (sections Saturn incluses) |

## Contribution du matériel à la carte

Tout consommateur matériel doit pouvoir créditer les octets du jeu dont
l’origine est établie. La carte compte chaque octet une seule fois.
Une adresse de registre, une valeur synthétisée ou une lecture de diagnostic
ne suffisent pas à établir une origine.

- Les deux SH-2 et leur DMAC passent par le bus observé. Le DMA SCU
  crédite la source CD ou WRAM de chaque transfert, y compris vers les
  VDP. Le type de destination distingue désormais VRAM, CRAM et RAM son.
  La RAM son peut aussi contenir un programme 68000.
- Avec un m0boy exposant `SATURN_HAS_DEVICE_READ`, les 12 octets de
  chaque descripteur SCU indirect consommé et les lectures DMA externes
  du DSP passent par une observation distincte des chargements CPU.
  Une origine WRAM connue les rattache à la carte comme données.
- Une texture transférée est déjà comptée avant le dessin. Les mots de contrôle et de lien VDP1 sont suivis après DMA. La provenance
  VDP1 ajoute 2 Mio par état et le cache de boot passe en version 3. Les
  lectures de textures, VDP2, 68000 et SCSP n’ont pas encore de suivi autonome
  de provenance en mémoire locale. Distinguer à terme les commandes,
  textures, palettes, instructions et échantillons réellement utilisés
  exige de conserver cette provenance au fil des écritures et restaurations.
  Les journaux DSY seuls ne donnent pas cette preuve.
