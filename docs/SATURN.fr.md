# Sega Saturn dans deepeel

État au 2026-12-03. Les nombres ci-dessous sont des **observations de l'outil** (machine concrète, RAM à zéro),
pas des mesures de matériel.

## Commande

```
deepeel saturn explore IMAGE [--bios FICHIER] [--unbounded] [--max-steps N]
deepeel regs saturn
```

`IMAGE` est une image de piste de données `MODE1/2352` (en-tête `SEGA SEGASATURN ` à l'octet 16) ou un binaire
plat (`--load`). Les pistes audio d'un `.cue` ne sont pas lues.

## Cœur

SH-2 du runtime m0boy (`targets/saturn/runtime`), noyau d'exploration générique (`dp_core_explore`) : les deux
côtés des conditionnels, copies ROM→WRAM, `exec_outside` / `exec_wram_rom`, SCU/DMA direct, interruptions
V-Blank, SMPC au niveau commande.

## BIOS : shunt (HLE)

Le BIOS n'est pas exécuté par défaut : il a été **observé** (exécution du BIOS v1.00 JP jusqu'à son attente du
boot CD) et l'état qu'il laisse dans la zone de travail `0x06000000..0x060007FF` est rejoué sans image BIOS
(`src/platform/saturn/bios_hle.c`, 461 longs). Les vecteurs de service qui visent le code ROM du BIOS restent
tels qu'observés : un appel de service est donc compté, non exécuté.

`--bios FICHIER` exécute le vrai BIOS (reset par ses vecteurs) ; c’est l’outil de relevé de l’état post-BIOS, pas le chemin normal (le chemin normal shunte le BIOS).

### SMPC (HLE)

Une écriture octet dans COMREG (`$20100000+$1F`) exécute la commande immédiatement, efface SF (`+$63`), recopie
le code dans OREG31 (`+$5F`), met SR (`+$61`) à `0x40` pour INTBACK et lève l'interruption « System Manager ».
Avec ce modèle le BIOS réel sort de l'attente SMPC et atteint sa boucle d'attente logicielle en WRAM.

## Registre matériel

`src/platform/saturn/registry.c`, adapté de la memory map de r043v
(`github.com/r043v/sega.saturn.memory.map`, révision `ff901a8`). Décalages d'octets explicites, indépendants
de l'ordre des champs de bits du compilateur (défini par l'implémentation, C11 §6.7.2.1).

## Limites connues (techniques ou à faire)

- Pas encore modélisés : bloc CD (lecture de secteurs, HIRQ), VDP1/VDP2 au-delà des registres, SCU DMA indirect,
  registres internes SH-2 (watchdog, FRT, DMAC), SH-2 esclave, SCSP/68000.
- Sonic Jam (Rev A) : l'exploration borne sur la saturation de sites (288) après 7 020 pas ; le mode
  `--unbounded` ne termine pas dans un délai raisonnable (états de 12 Mio). Aucun chiffre de couverture n'est
  donc avancé ici.
- Test de parité memory map ↔ `registry.c` (C3) : à écrire.
