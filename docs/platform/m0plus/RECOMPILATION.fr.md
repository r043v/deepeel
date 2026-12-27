# Cortex-M0+ (Gamebuino META, Pokitto) : exploration et recompilation

État relevé le 27 décembre 2026. Les firmwares sont des images `.bin` synthétiques ou des
firmwares fournis par l'utilisateur ; aucune ROM commerciale n'est utilisée dans les tests.

## Machines dans deepeel

- **META** (`meta`, `--system meta`) : la machine réutilise le runtime SAMD21 de m0boy
  (`targets/m0plus/runtime/m0_machine.c`, `samd21.c`) autour du cœur Cortex-M0+ commun.
  La flash est vue à `0x4000`, la RAM à `0x20000000` ; le registre de périphériques compte
  97 entrées (SYSCTRL, GCLK, NVMCTRL, PORT, DMAC, SERCOM4/5, TC4/5, ADC, DAC, SysTick,
  NVIC, IOBUS) et l'IRQ SysTick/NVIC. Le registre est consultable par `deepeel regs meta`.
- **Pokitto** (`pokitto`, `--system pokitto`) : modèle LPC11U68 propre, autour du même cœur
  et du même bus `M0Machine` ; flash à `0`, RAM principale à `0x10000000` avec les banques
  SRAM/USB, registres USART0/1, CT32B0/1, ADC, RTC, SPI0/1, IOCON, SYSCON, GPIO (banques
  octet/mot/principale et drapeaux d'interruption). Le registre compte 133 entrées et
  7 IRQ ; `deepeel regs pokitto` l'affiche.

Les deux machines exposent les lectures et écritures **de données** du CPU aux observateurs
du noyau (`on_read`/`on_write`) ; les prélèvements d'opcodes passent par la lecture brute
et ne déclenchent pas d'observation. L'exploration se lance par :

```sh
deepeel meta explore firmware.bin --cov meta.cov
deepeel pokitto explore firmware.bin --cov pokitto.cov
# alias : deepeel m0plus explore firmware.bin --system meta|pokitto
```

Les couvertures sont au format v1 commun, avec l'index de fichier (décalage dans le
firmware) comme position de banque/offset :

```text
# deepeel meta coverage v1 (generic kernel): bank offset flags(...) hits
00 0008 21 1
00 0020 8 1
```

Les essais synthétiques du 27 décembre 2026 vérifient que les accès aux registres des
cartes sont vus (`register accesses: 1 of 97` ou `1 of 133`) et que les données lues par
littéraux sont marquées `8` (données).

## Recompilation et couverture v1

`m0recomp firmware.bin --system meta|pokitto --target pc --coverage F -o projet` lit la
couverture v1 directement (`m0boy/deepeel_cov.h`) en plus de l'ancien format à deux
colonnes. Les projets générés copient `m0_partial_cov.h` : avec `M0_COVERAGE=FICHIER`,
l'interpréteur de repli écrit les têtes qu'il a dû exécuter au format v1, relisible par
`m0recomp --coverage` et deepeel. Un tableau `m0_native_compiled.h` généré par le
recompilateur évite de signaler comme manquantes les têtes déjà traduites lorsqu'elles
retombent sur l'interpréteur à une frontière d'évènement.

- META : chaînes Thumb-1 par pages (`src/m0_native_page_*.c`), avec `--interp` comme
  oracle ; les têtes manquantes sont signalées par `m0_cpu_step` en v1.
- Pokitto : chemin intégré gm0 (`src/gm0.c`, `gm0_native.inc`) et harnais
  `m0_native_pc` pour la comparaison CPU/SRAM ; les têtes manquantes sont signalées en v1
  par `gm0_cov_report`/`m0_cpu_step`.

## Coût mesuré sur fixture synthétique

Boucle de 9 instructions / 12 cycles (ALU, décalage, lecture-écriture RAM, branchement),
sans boucle d'attente ; `perf stat -e instructions:u` le 27 décembre 2026, observations
d'outil et non mesures matérielles. Le nombre d'instructions invitées est déduit des cycles
affichés (~18,08 M sur 30 trames) ; pour META le coût de la même boucle d'attente
d'événement est retranché (brut 7,5). Pour Pokitto, le harnais est `m0_board_test` de gm0
(chemin carte) ; la même boucle donne 18,08 M instructions invitées en 30 trames.

| Cible | Code traduit | Interpréteur du même projet | Remarque |
|---|---:|---:|---|
| Cortex-M0+ META | 6,6 | 210,7 | attente d'événement retranchée (7,5 brut) |
| Cortex-M0+ Pokitto | 87,4 | 103,6 | gm0, `M0_INTERP=1` pour l'oracle |

Ces chiffres mesurent le chemin CPU d'une fixture, pas un jeu ni un portage natif complet.
