# Game Boy Advance : journal détaillé

Notes de version et de campagne, de la plus ancienne à la plus récente. Résumé : [HISTORIQUE.fr.md](HISTORIQUE.fr.md).
Les chiffres sont des observations de l'outil, pas des mesures de matériel.

## Game Boy Advance (0.612.0, 23 décembre 2026)

`deepeel gba explore jeu.gba` passe par le noyau commun : `DpMachine` sur le runtime GBA de m0boy, même jeu
d'instructions ARMv4T que la GP32 (code commun dans `src/mach/arm_common.c`), BIOS en C ou `--bios FICHIER`. Le code
copié en IWRAM ou en EWRAM est rattaché à ses octets de cartouche. `--code` écrit la carte lue par `m0recomp`.
Tests : `core_gba`, `gba_regs_parity`, et la GBA dans `core_outputs`. Une image multiboot n'est pas encore acceptée.

## Les capteurs GBA d'un film BizHawk ne sont plus des touches (0.614.6, 24 décembre 2026)

- La première ligne d'entrée d'un `.bk2` décide des colonnes analogiques : un nombre suivi d'une virgule en est une, quel
  que soit son nom. Les colonnes d'inclinaison et de lumière de la GBA passaient pour des boutons : la fenêtre
  comparative tenait les mêmes touches du début à la fin, des deux côtés, et le jeu restait sur le titre.
- Un film d'au moins 600 trames dont les touches ne changent jamais est refusé (« unknown column layout »).

## Films GBA de BizHawk 2 : Minish Cap rejoué en entier (0.614.5, 24 décembre 2026)

- Le film 6214M se rejoue du démarrage à la fin du jeu, 286 443 trames, sans décalage avec le mGBA de BizHawk 2.9.1. Le
  profil `BizHawk 2` choisit la prélecture créditée et la durée de l'EEPROM ; `--bios` donne l'intro au film.
- La dernière cause d'écart était dans m0boy : un DMA de 2,23 trames faisait disparaître une fin de trame, donc une entrée
  du film. `desync screens` nomme désormais ces trames.
- `tools/gba_dsy.c` : `--save-state N PRÉFIXE` et `--load-state FICHIER` pour rouvrir le film loin du début.

## Instantanés GBA et GP32 autonomes, code en RAM gardé par la campagne (0.614.2, 24 décembre 2026)

- Les instantanés rapides de ces deux machines ne contenaient que des numéros de pages, valables dans le seul processus
  qui les avait écrits. Repris par un autre, ils donnaient une mémoire vide. Ils portent maintenant leurs pages (et les
  morceaux modifiés de la carte SMC). Les instantanés antérieurs sont à refaire.
- `--from-state` avec un fichier illisible arrête la commande. Elle continuait depuis le démarrage.
- GBA : `--ram-profile FICHIER` écrit les instructions exécutées en RAM et relit celles d'une passe précédente. La campagne
  fusionne ces listes entre ses passes (`coverage.ram`) et les reporte dans la carte finale, lue par `m0recomp --coverage`.

## Campagne GBA : films trouvés, disque plein annoncé (0.614.1, 24 décembre 2026)

- Le profil GBA ne déclarait pas son système TASVideos : la campagne ne rejouait aucun film, sans le dire. Elle rejoue
  maintenant ceux de la ROM, films VBA-rr compris. L'exclusion de VBA-rr devient une donnée du profil
  (`skip_emulator`) et ne concerne plus que la Game Boy.
- Sous 4 Gio libres sur le disque de sortie, la campagne ne lance rien. Elle l'écrit désormais dans son journal.
- La machine GP32 suit le nouveau décompte des cycles de m0boy : ceux en attente se déduisent de `idle_budget`.

## Game Boy Advance : films TAS et images multiboot (0.614.0, 24 décembre 2026)

`deepeel gba explore jeu.gba --tas FILM` lit les VBM de VBA-rr (deux octets par trame, manette 1) et les BK2 de BizHawk.
Un VBM qui part d'une sauvegarde ou d'un instantané est refusé. Pour un film de VBA, l'écriture EEPROM est instantanée
comme dans cet émulateur (`GBA_EEPROM_CYCLES=0`, table `emuprofile`). Observé : A Link to the Past 2139M (VBA-RR v24)
suit le film environ 8 600 trames, puis un chargement plus court ici décale la suite.
Une image multiboot s'explore depuis l'EWRAM (`base 02000000` dans la carte de code), et une copie dont la source est
déjà en RAM reste rattachée à ses octets d'origine. Test : `core_gba`, fixture `fix_gba_multiboot`.
`tools/gba_dsy.c` (cible `gba_dsy`) écrit la machine GBA de m0boy en DSY4.

## GBA — natif temporaire (26 décembre 2026)

Sous Linux, `gba explore` journalise sur stderr les modules temporaires,
les pas natifs et les replis par machine. Voir le [jalon 51](../gp32/ARMv4T.fr.md#jalon-51--natif-temporaire-gba).

- 26 décembre 2026, [jalon 52](../gp32/ARMv4T.fr.md#jalon-52--branches-natives-et-cache-par-machine) : les branches ARM et Thumb
  passent au natif ; la ligne `gba native:` compte aussi les remplissages du pipeline (`refills=`). Les rapports et la fenêtre ne changent pas.

<a id="m1"></a>
## M1 — Référence GBA fidèle du 27 décembre 2026

Depuis memscan `6b6bf015`, construction isolée de m0boy `ded449c5`
(référence locale `origin/main`, copie de travail restée sur `b4c4baf2`).
Ryzen 7 PRO 6850H, Linux x86-64, Clang 23.1.1, CMake 4.4, projets PC
`-O3 -DNDEBUG -flto=thin -march=x86-64-v3 -ffp-contract=off`.
BIOS HLE, aucune entrée, aucune sauvegarde chargée, pixels logiciels actifs.
La carte reconstruite donne 235 instructions ARM et 7 441 Thumb dont
222 instructions en RAM, trois parties de C.

| Contrôle | Interprété et AOT fidèle |
|---|---|
| Trames et pas | 300 et 22 670 535 |
| État | `76b4d337a2fb7d72` |
| Images | `1edd65ff7475f9c3` |
| Son | `dba1f1d31eefbe7f` |
| Comparaison octet par octet | 300 lignes de trace, PCM et IWRAM finale identiques |

AOT intégral, zéro pas interprété. Le nombre de pas et les replis
reproduisent le jalon 54. Son ancienne trace `/tmp/gba46/ref` a disparu.
Les empreintes ci-dessus comparent les deux exécutions actuelles.
Le profilage reste à faire. Pour M2, le projet AOT de cette session
se trouve dans `/tmp/gba-m1-ded449c5/aot`. Régénérer si nécessaire.

Depuis memscan, dans un shell Bash neuf, avec la cartouche hors dépôt :

```bash
set -eo pipefail
export ROM="$(realpath '../m0boy/roms/gba/Super Mario Advance 2 - Super Mario World (USA, Australia).gba')"
D=$(mktemp -d)
mkdir "$D/src"
git -C ../m0boy archive ded449c5 -- . ':!roms' | tar -x -C "$D/src"
cd "$D"
cmake -S src -B build -DBUILD_GUI=OFF -DBUILD_LTO=OFF -DBUILD_TESTS=OFF
cmake --build build --target m0recomp -j6
export GEN="$D/build/bin/m0recomp"
set -eu
unset M0_FRAMES M0_PPM M0BOY_VIDEO M0_GBA_ROM
for mode in ref aot; do
    set --
    if [ "$mode" = aot ]; then set -- --coverage "$PWD/map.code"; fi
    "$GEN" "$ROM" --target desktop -o "$PWD/$mode" "$@"
    cmake -S "$mode" -B "$mode/build" -DCMAKE_C_COMPILER=clang \
        -DCMAKE_BUILD_TYPE=Release -DM0_GBA_WINDOW=OFF -DM0_ARM_PORT_CLOCK=OFF
    cmake --build "$mode/build" -j4
    set --
    if [ "$mode" = ref ]; then set -- --code map.code; fi
    "$mode/build/m0_gba" "$ROM" --frames 300 --trace "$mode.trace" \
        --sound "$mode.pcm" --dump "$mode.iwram" "$@" > "$mode.txt"
    cat "$mode.txt"
    head -1 "$mode.txt" > "$mode.summary"
done
test "$(wc -l < ref.trace)" -eq 300
for suffix in trace pcm iwram summary; do cmp "ref.$suffix" "aot.$suffix"; done
grep 'recompiled=22670535 interpreted=0 ' aot.txt
sha256sum "$ROM" map.code ref.trace ref.pcm ref.iwram
```

SHA-256 de référence :

```text
63d9fff04c635990a5c205a99ea64bfa698aa5cb9ec1333360063bbee949a4f3  ROM
722bf3c62c8c834744a805fe2866801721af51b57705bfe0d4e9d8c339e26854  map.code
cc15fdace23f3cb9396ab76c298171fbb3cac5d0996f0a4ff517e3b38cc95954  ref.trace
d1e466fed5f0098db16e4369064e8b2ecf23590cea74a4517326350ae454bcee  ref.pcm
b77d5b55210e70b9828b8f125aea2e3d9070c993309fab12b695a49ea61c1959  ref.iwram
```
