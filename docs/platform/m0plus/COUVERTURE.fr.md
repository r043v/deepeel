# Cortex-M0+ : couverture deepeel

La machine Cortex-M0+ est ajoutée à deepeel (`src/mach/m0plus_machine.c`,
`src/mach/m0plus_isa.c`, profil `src/profiles/m0plus.c`) autour du runtime
m0boy `targets/m0plus/runtime` (`m0_cpu.c`, `m0_machine.c`). Elle couvre les
firmwares ARMv6-M des deux cartes m0boy :

| Carte | commande | flash | RAM | entrée |
|---|---|---|---|---|
| Gamebuino META | `meta explore` | `$4000` | `$20000000` | vecteur reset à `$4000` |
| Pokitto | `pokitto explore` | `$0000` | `$10000000` | vecteur reset à `$0000` |

## Exécution

```sh
timeout -k 30 -s INT 120 build/memscan/deepeel meta explore FIRMWARE.bin \
    --cov FIRMWARE.cov [options communes]
```

- `deepeel m0plus explore FIRMWARE [--board meta|pokitto]` choisit la carte d'après la pile initiale si
  `--board` est absent. Les extensions `.bin` et `.m0` sont reconnues à la détection automatique.
- META repose sur le runtime SAMD21 de m0boy, Pokitto sur sa carte LPC11U68 (`lpc11u68.c`) : les mêmes modules que
  les programmes recompilés. La carte Pokitto n’a ni écran, ni son, ni carte SD ([journal](JOURNAL.fr.md)).
  Les registres sont listés par `regs meta` et `regs pokitto`.
- Les accès aux données du processeur passent par `on_read` / `on_write` ; la flash est indexée par offset dans
  le fichier.
- Limites : le code en RAM n’est ni exploré ni traduit ; les exceptions de base (NVIC, SysTick, PendSV, WFI) et les périphériques des cartes utilisés par les firmwares sont modélisés (SAMD21 pour META, LPC11U68 pour Pokitto), mais pas nécessairement tous les périphériques de chaque carte.

## Couverture v1

Le noyau écrit `# deepeel meta coverage v1 (generic kernel)` (ou `pokitto`) et des lignes
dont l'index est l'offset fichier du firmware. `m0recomp --system meta` (ou
`pokitto`) reconnaît cet en-tête via `m0boy/deepeel_cov.h` et enregistre les
entrées à `base + index` ; l'hôte `--profile` écrit désormais lui aussi cette v1
et l'ancien format « adresse hexadécimale » est refusé. Sur la fixture `m0fix.bin` (branche `BNE` prise par fourche
forcée et non prise naturellement, boucle finale), l'exploration produit une
section `rom-index 8-25`, 14 octets naturels et 4 forcés ; le projet META
généré compile et contient les régions `$4008`/`$400A`. Ces nombres sont des
observations de l'outil, pas des mesures matérielles.
