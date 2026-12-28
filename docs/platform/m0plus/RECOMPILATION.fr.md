# Cortex-M0+ (Gamebuino META, Pokitto) : exploration et recompilation

> [Plan permanent META et Pokitto](../RECOMPILATION-M0PLUS.fr.md). Les mentions de gm0 ci-dessous décrivent le chemin historique à supprimer.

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
couverture v1 directement (`m0boy/deepeel_cov.h`) ; l'ancien format à deux colonnes ou sans
`kStart` n'est plus accepté. Les projets générés copient `m0_partial_cov.h` : avec `M0_COVERAGE=FICHIER`,
l'interpréteur de repli écrit les têtes qu'il a dû exécuter au format v1, relisible par
`m0recomp --coverage` et deepeel. Un tableau `m0_native_compiled.h` généré par le
recompilateur évite de signaler comme manquantes les têtes déjà traduites lorsqu'elles
retombent sur l'interpréteur à une frontière d'évènement.

- META : chaînes Thumb-1 par pages (`src/m0_native_page_*.c`), avec `--interp` comme
  oracle ; les têtes manquantes sont signalées par `m0_cpu_step` en v1.
- Pokitto : harnais `m0_native_pc` en chaînes Thumb-1 par pages
  (`src/m0_native_page_*.c`, `m0_native_run` avec budget d'instructions et
  `m0_machine_room`), même vocabulaire que META sur le bus générique `M0Machine`
  (`targets/m0plus/runtime/m0_machine_native.c`) ; le projet garde aussi le chemin
  intégré gm0 (`src/gm0.c`, `gm0_native.inc`) pour le firmware et `m0_board_test`.
  Les têtes manquantes sont signalées en v1 par `gm0_cov_report`/`m0_cpu_step`.

## Coût mesuré sur fixture synthétique

Relevé du 27 décembre 2026 avec le code courant, `perf stat -e instructions:u`, sans boucle
d'attente, via `memscan/tests/bench_platforms.py` (observations d'outil, pas mesures
matérielles). La fixture Thumb-1 commune est une boucle de 9 instructions (deux lectures RAM,
une écriture, arithmétique et `BNE`), K=100 000/200 000 ; le nombre d'instructions invitées est
le delta connu de la boucle (900 000), et le coût fixe est annulé par la différence K2−K1.

| Cible | Code traduit | Interpréteur du même projet | Méthode |
|---|---:|---:|---|
| Cortex-M0+ META | 12,33 | 218,78 | hôte `m0_native_step`/`m0_cpu_step` sur la même image, arrêt par encodage réservé, hash et cycles identiques, `-O2` |
| Cortex-M0+ Pokitto | 19,00 | 206,00 | hôte généré `m0_native_pc` (chaînes par pages, `--interp` pour l'oracle), même boucle et même delta, sans LTO |

Le 28 décembre, le profil de Pokitto montrait que le coût venait de la traduction
instruction par instruction (`m0_native_page_*` et `m0_native_step`) et d'un
`m0_machine_tick` (comptabilité SysTick/NVIC) appelé après chaque instruction :
environ 43 % dans la page, 20 % dans `account`, 14 % dans `m0_machine_tick` et
12 % dans le dispatch, pour 117,78 instructions hôte par instruction invitée sans
LTO (103,67 avec le LTO par défaut du projet généré). Les mêmes pages en chaînes
que META, sur `M0Machine` avec `m0_machine_room`, un budget d'instructions exact
(`m0_native_run`, `m0_native_step` enveloppe d'une instruction) et des accès
lents génériques, donnent 19,00 sans LTO (18,67 avec LTO), même `run_hash`,
mêmes cycles et même RAM à `--interp`. Les têtes non traduites (CBZ/CBNZ, SVC/UDF,
MRS/MSR, encodages réservés) retombent sur l'interpréteur au lieu d'être
approximées. `tests/test_m0plus_random.py` compare natif et interpréteur sur des
firmwares Thumb-1 aléatoires (couverture complète et amincie, cas de faute
compris) ; `tests/test_m0plus_e2e.py` reste l'essai de bout en bout META/Pokitto.
META remesuré à 12,33 (écart de bruit avec 12,11).

Les anciens chiffres (6,6/210,7 pour META et 87,4/103,6 pour Pokitto, avec 18,08 M
instructions invitées sur 30 trames) venaient d'une autre boucle de 9 instructions/12 cycles,
d'un décompte par les cycles et, pour Pokitto, du harnais `m0_board_test` ; ils ne sont pas
comparables à ce relevé et ne sont plus cités comme coût courant. Ces chiffres mesurent le
chemin CPU d'une fixture, pas un jeu ni un portage natif complet.
