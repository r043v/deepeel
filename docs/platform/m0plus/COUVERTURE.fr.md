# Cortex-M0+ : couverture deepeel

La machine Cortex-M0+ est ajoutée à deepeel (`src/mach/m0plus_machine.c`,
`src/mach/m0plus_isa.c`, profil `src/profiles/m0plus.c`) autour du runtime
m0boy `targets/m0plus/runtime` (`m0_cpu.c`, `m0_machine.c`). Elle couvre les
firmwares ARMv6-M des deux cartes m0boy :

| Carte | `--board` | flash | RAM | entrée |
|---|---|---|---|---|
| Gamebuino META | `meta` (défaut) | `$4000` | `$20000000` | vecteur reset du tableau à `$4000` |
| Pokitto | `pokitto` | `$0000` | `$10000000` | vecteur reset du tableau à `$0000` |

## Exécution

```sh
timeout -k 30 -s INT 120 build/memscan/deepeel m0plus explore FIRMWARE.bin \
    --board meta --cov FIRMWARE.cov [options communes]
```

- Le modèle de carte commun (flash copiée, 40 Kio de RAM, SysTick, NVIC,
  priorité d'exceptions) exécute `m0_cpu_step` une instruction Thumb à la
  fois ; les sauts, appels `BL/BLX`, `BX`, `POP {pc}`, `BKPT` et les flags
  N/Z/C/V sont décodés par `m0plus_isa.c` pour les fourches. Les accès
  mémoire passent par les hooks `on_read`/`on_write` (les octets de
  l'instruction courante sont exclus des lectures de données).
- Limites : les périphériques propres à une carte (SERCOM/ST7735, DMAC,
  GPIO) ne sont pas modélisés ici — un accès hors flash/RAM/SysTick/NVIC
  produit la faute de bus du runtime ; l'écran, le son et les cartes SD ne
  sont pas exposés ; le format v1 est linéaire sur l'image firmware (index
  = offset dans le fichier), que `m0recomp` décale par `flash_base` (0x4000
  pour META, 0 pour Pokitto).

## Couverture v1

Le noyau écrit `# deepeel m0plus coverage v1 (generic kernel)` et des lignes
dont l'index est l'offset fichier du firmware. `m0recomp --system meta` (ou
`pokitto`) reconnaît cet en-tête via `m0boy/deepeel_cov.h` et enregistre les
entrées à `base + index` en plus des anciennes lignes « adresse hexadécimale »
du profil hôte. Sur la fixture `m0fix.bin` (branche `BNE` prise par fourche
forcée et non prise naturellement, boucle finale), l'exploration produit une
section `rom-index 8-25`, 14 octets naturels et 4 forcés ; le projet META
généré compile et contient les régions `$4008`/`$400A`. Ces nombres sont des
observations de l'outil, pas des mesures matérielles.
