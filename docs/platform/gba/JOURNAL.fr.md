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

<a id="m2"></a>
## M2 — Profil du parcours fidèle du 27 décembre 2026

memscan `fc81ea15`, projet AOT M1 conservé dans `/tmp/gba-m1-ded449c5`,
m0boy `ded449c5` (copie de travail `b4c4baf2`). Même hôte, mêmes options
et entrées que M1, SHA-256 de la ROM et de la carte vérifiés. Les deux
constructions reproduisent les sorties M1 octet pour octet, y compris les
300 lignes de trace, le PCM et l’IWRAM. Aucun écart sur les empreintes,
22 670 535 pas recompilés, aucun repli.

Les mesures excluent les sorties facultatives de contrôle. Moyenne de cinq
exécutions du processus entier, démarrage et empreintes compris, dispersion
affichée par perf de 0,00 % après arrondi dans les deux cas.

| Construction | Instructions x86 utilisateur | Par pas invité |
|---|---:|---:|
| Normale | 1 247 567 615 | 55,03 |
| Fonctions séparées pour le profilage | 1 259 097 213 | 55,54 |

Les sondes isolent les fonctions avec `noinline`. Leur surcoût global est
de 11 529 598 instructions (+0,92 %). La répartition ci-dessous estime les
parts par échantillonnage, en regroupant les symboles de même nom.
Les pourcentages de chaque colonne ont leur propre dénominateur.

| Symbole | Normal (6 235 échantillons) | Sondes (6 293) |
|---|---:|---:|
| `gba_draw_line` | 28,47 % | 10,25 % |
| `backgrounds` (fonds et mosaïque) | inclus dans le dessin | 9,80 % |
| `objects` (objets et initialisation) | inclus dans le dessin | 7,93 % |
| `hash` (images, son et état) | inclus dans `main` (6,16 %) | 6,29 % |
| `gba_access` | 9,25 % | 10,11 % |
| `gba_begin_thumb` | 8,12 % | 9,18 % |
| `gba_memory` | 7,87 % | 7,63 % |
| `region_arm_03001400` | 7,28 % | 6,98 % |
| `gba_rom_run` | 6,99 % | 6,36 % |
| `region_thumb_0809e000` | 4,47 % | 4,43 % |
| `gba_refill_at` | 4,20 % | 3,86 % |
| `devices` | 4,11 % | 3,99 % |

Avec sondes, le dessin résiduel regroupe composition, fenêtres, effets,
blanc forcé et avance affine. La conversion pour affichage, la présentation
et l’export PPM sont absents. Le hachage lit directement les pixels BGR555.
Les 55,03 instructions par pas restent propres à cette construction et à
ce parcours. La comparaison avec les 60,29 historiques ne permet pas
d’attribuer l’écart à une optimisation précise.

Depuis memscan, avec `D` et `ROM` de M1, dans un répertoire M1 sans copie `m2` :

```bash
set -eo pipefail
probe="$PWD/tools/gba_profile/m2.patch"
cd "$D"
mkdir m2
cp -r aot/{gba,app,common,consoles,aot,*.cmake,CMakeLists.txt} m2/
patch -d m2 -p1 < "$probe"
cmake -S m2 -B m2/build -DCMAKE_C_COMPILER=clang -DCMAKE_BUILD_TYPE=Release \
    -DM0_GBA_WINDOW=OFF -DM0_ARM_PORT_CLOCK=OFF
cmake --build m2/build -j4
for v in aot m2; do
    bin=$v/build/m0_gba
    "$bin" "$ROM" --frames 300 --trace check.trace --sound check.pcm \
        --dump check.iwram > check.txt
    for s in trace pcm iwram txt; do cmp check.$s aot.$s; done
    LC_ALL=C perf stat -r 5 -e instructions:u "$bin" "$ROM" --frames 300
    perf record -q -o "$v.data" -e instructions:u -c 200003 "$bin" "$ROM" --frames 300
    perf script -i "$v.data" -F ip,sym |
        awk '{n[$2]++} END{print NR; for(i in n) printf "%.2f %s\n",100*n[i]/NR,i}' | sort -rn
done
```

<a id="a1"></a>
## A1 — Coûts dynamiques du 27 décembre 2026

memscan `fc81ea15`, m0boy `ded449c5` isolé (copie de travail `b4c4baf2`).
Même projet, hôte, options et entrées que M1. Les compteurs mesurent
des fréquences. Pour les parts d’instructions x86 sans sondes, voir M2.
Avec sondes, 1 283 817 862 instructions utilisateur en moyenne sur trois
passes (+2,91 % par rapport à M2 normal), impression des compteurs comprise.

**Données.** Les 3 798 441 appels à `gba_memory` incluent CPU, DMA et
BIOS HLE. Les lectures d’instructions, le PPU et les lectures directes de
la boucle accélérée échappent à ce compteur. Les lignes suivent l’octet
haut de l’adresse, avant décodage des périphériques.

| Zone | Lectures | Écritures |
|---|---:|---:|
| 00 | 407 | 82 |
| 02 EWRAM | 71 521 | 124 930 |
| 03 IWRAM | 1 630 622 | 733 849 |
| 04 E/S | 7 041 | 35 184 |
| 05 palette | 0 | 9 218 |
| 06 VRAM | 0 | 125 200 |
| 07 OAM | 0 | 107 776 |
| 08 cartouche | 244 659 | 0 |
| 0D cartouche | 685 412 | 22 540 |
| Total | 2 639 662 | 1 158 779 |

**Régions.** Les 29 régions émises tournent toutes. Elles rendent 34 491
fois `AGAIN` (dont 5 545 depuis `region_thumb_0809e000`), 1 683 fois
`LEAVE` depuis trois régions (296 VBlank prioritaires, zéro HALT, 1 387
IRQ restantes) et jamais `MISS`. Les 16 417 recherches sans région dans
`find` ont toutes un PC inférieur à 0x4000 avec HLE actif. Les compter
comme des instructions interprétées fausserait le bilan.

**Séquences ROM.** Les 1 765 sites émis sont tous sollicités. Sur
1 822 327 essais, 1 730 788 réussissent sur 1 664 sites, soit 4 877 306
pas groupés. Les 91 539 refus touchent 572 sites, dont 101 sans succès.
Le premier test bloquant répartit les refus sans double compte.

| Motif | Refus |
|---|---:|
| Échéance atteinte ou franchie | 58 999 |
| FIFO encore en avance ou déjà suffisant | 29 824 |
| FIFO saturé au départ | 1 506 |
| Attention en attente | 1 210 |
| Préchargement mGBA | 0 |

**Attentes.** Le seul site stable, Thumb 08000534 → 0800052E, donne
116 105 appels à `gba_poll_cost`, 115 216 coûts non nuls et 3 287 827
tours groupés (13 151 308 pas). En dehors de ces tours, la branche est
prise 115 922 fois sur 116 132 passages. Les 84 autres sites `ARM_WAIT`
restent non classés. Tous sont atteints et 73 reviennent en arrière au
moins une fois (836 084 retours sur 845 803 passages).

La branche 0809E378 → 0809E36C domine avec 658 560 retours. Les 658 756
charges à 0809E36C lisent toutes en zone 0D. Une lecture peut modifier
l’état série si `gba_eeprom_selected` sélectionne l’EEPROM. La fréquence
seule ne prouve aucune stabilité. À 0809E36E, la séquence de trois pas
réussit 648 592 fois sur 659 289 essais.

**Contrôles et reproduction.** Aucun écart sur les 300 lignes de trace,
le PCM, l’IWRAM, les empreintes et le bilan M1 (22 670 535 pas, zéro
interprété). Compteurs identiques avec et sans fichiers de contrôle.
Les sondes ciblent la forme du C généré pour M1. Depuis memscan, reprendre
`D` et `ROM` de M1 avec un répertoire `a1` neuf.

```bash
set -eo pipefail
tools="$PWD/tools/gba_profile"
cd "$D"
mkdir a1
cp -r aot/{gba,app,common,consoles,aot,*.cmake,CMakeLists.txt} a1/
python3 "$tools/a1.py" a1
cmake -S a1 -B a1/build -DCMAKE_C_COMPILER=clang -DCMAKE_BUILD_TYPE=Release \
    -DM0_GBA_WINDOW=OFF -DM0_ARM_PORT_CLOCK=OFF
cmake --build a1/build -j4
bin=a1/build/m0_gba
"$bin" "$ROM" --frames 300 --trace a1.trace --sound a1.pcm --dump a1.iwram \
    >a1.txt 2>a1.counts
for s in trace pcm iwram txt; do cmp a1.$s aot.$s; done
"$bin" "$ROM" --frames 300 >plain.txt 2>plain.counts
cmp plain.txt aot.txt
diff <(grep '^A1 ' a1.counts) <(grep '^A1 ' plain.counts)
awk -f "$tools/a1.awk" plain.counts | sort
grep 'A1 taken' plain.counts | sort -k6nr | sed -n '1,4p'
grep 'A1 .*0809e36e' plain.counts
perf stat -r 3 -e instructions:u "$bin" "$ROM" --frames 300
```

<a id="a2"></a>
## A2 — Séquences et avance du FIFO, 27 décembre 2026

memscan `fc81ea15`, m0boy M1 `ded449c5`. Le fichier `gba_aot_code.h`
est identique dans la copie locale `b4c4baf2` et dans M1. Aucun changement
du runtime GBA entre M1 et la référence locale `origin/main` (`7fb0a170`).
Même hôte, ROM, HLE, carte de code et options que [M1](#m1).

Le [patch expérimental](../../../tools/gba_profile/a2.patch) étend les
séquences ROM ARM et Thumb. Pour un FIFO non saturé, chaque lecture consomme
au moins un demi-mot par cycle et le bus en fournit au plus un. Si la dernière
lecture peut commencer sans attente, toutes les précédentes le peuvent aussi.
Pour N lectures et une période D, le chemin unitaire matérialise exactement
`(âge + N − 1) div D` arrivées. Le dernier cycle reste à comptabiliser lors
de la lecture suivante. La date finale doit précéder strictement l’événement.
Le FIFO saturé et le mode mGBA gardent leurs refus.

Le [test différentiel](../../../tools/gba_profile/test_a2.c) compare 33 696
configurations à `gba_fetch_at` avec trois échéances chacune (fin − 1, fin,
fin + 1), périodes 2, 3, 5 et 9, tailles des séquences émises et retour
à zéro de l’horloge. Les refus préservent l’état. Le scénario intégré
change WAITCNT, réécrit un MOV en EWRAM par le CPU et en IWRAM par DMA0,
puis vérifie les valeurs exécutées, l’IRQ de fin de DMA et les rappels
`trace` et `trace_dma` (une écriture et une copie). Le générateur réserve
ces séquences à la ROM. Les réécritures sont exécutées par `gba_step`.
Les quatre tests deepeel GBA passent sur le build local existant.

Reproduction depuis memscan avec `D` et `ROM` de M1 et un dossier a2 neuf.

```bash
set -eo pipefail
tools="$PWD/tools/gba_profile"
ctest --test-dir build -R '^(core_gba|gba_regs_parity|gba_native_check|gba_live_native)$' --output-on-failure
cd "$D"
mkdir a2
cp -r aot/{gba,app,common,consoles,aot,*.cmake,CMakeLists.txt} a2/
patch -d a2 -p2 < "$tools/a2.patch"
r=a2/gba/runtime
clang -O2 -DGBA_TRACE -I"$r" "$tools/test_a2.c" \
    "$r"/gba_{audio,bios,bus,code,ppu,run,save}.c -o a2/test
a2/test
cmake -S a2 -B a2/build -DCMAKE_C_COMPILER=clang -DCMAKE_BUILD_TYPE=Release \
    -DM0_GBA_WINDOW=OFF -DM0_ARM_PORT_CLOCK=OFF
cmake --build a2/build -j4
ref/build/m0_gba "$ROM" --frames 300 --trace oracle.trace --sound oracle.pcm \
    --dump oracle.iwram --code oracle.code >oracle.txt
cmp oracle.code map.code
a2/build/m0_gba "$ROM" --frames 300 --trace a2.trace --sound a2.pcm --dump a2.iwram >a2.txt
for s in trace pcm iwram; do cmp a2.$s oracle.$s; done
cmp a2.txt aot.txt
for b in aot a2; do
    LC_ALL=C perf stat -r 7 -e instructions:u "$b/build/m0_gba" "$ROM" --frames 300
done
```

**Résultat.** Aucun premier écart sur les 300 trames, la carte de code de
l’interpréteur, la trace, le PCM, l’IWRAM ou le bilan M1. Les 22 670 535
pas sont recompilés sans repli. Dans une copie instrumentée séparée, un
compteur global incrémenté juste avant `unsigned arrivals` donne 29 625
séquences acceptées par le nouveau chemin. Les 29 824 refus A1 proviennent
d’une exécution différente, où un refus pouvait conduire à un autre essai.

Sans sondes, sur sept passages, M1 coûte 1 247 567 827 instructions hôte
et A2 1 248 445 037 (+0,070 %). Indiquer la branche rare au compilateur,
extraire une fonction séparée ou comparer les dates signées a aussi augmenté
le coût (respectivement 1 251 776 174, 1 255 945 157 et 1 252 260 220).
Le temps mural varie trop pour conclure. L’extension reste disponible
comme patch dans memscan. Le runtime par défaut de m0boy reste inchangé.

<a id="a3"></a>
## A3 — Attente EEPROM du 27 décembre 2026

memscan fc81ea15 (origin/master dee7d967), m0boy b4c4baf2
(origin/main 7fb0a170). Export M1 ded449c5 sans A2. Aucun changement
dans targets/gba/runtime entre ded449c5 et 7fb0a170.

**Décision.** Conserver les lectures unitaires. Aucun tour supplémentaire
supprimé, aucun changement de M0_ARM_PORT_CLOCK. Le regroupement existant
à 0800052E reste actif. Les autres sites non classés en A1 restent exclus
du regroupement automatique.

Sur 300 trames, les 658 756 LDRH à 0809E36C visent 0D000000 avec
gba_eeprom_selected vrai. R3 vaut 1. AND puis CMP testent le bit bas.
Sur les 658 560 résultats nuls, LDRB à 0809E374 lit zéro à 030022F4
(IWRAM), puis CMP et BEQ reviennent au début. Un octet non nul ferait
sortir à 0809E37A. Les 196 résultats à un sortent directement à 0809E386.
R1, R2 et R3 sont invariants dans le corps. R0 est réécrit dès le tour
suivant. Les CMP remplacent NZCV, mais il faut restituer R0 et les
drapeaux au point exact d’une interruption ou d’une sortie.

Dans gba_bus.c, le premier accès arrête le préchargement et avance
l’horloge avant l’échantillonnage. Dans gba_save.c, eeprom_read vaut
toujours zéro à cet instant sur ce site et eeprom_busy vaut encore un.
Chaque sortie correspond à une lecture qui efface busy à partir de
eeprom_ready. Aucune échéance franchie entre début de charge et lecture
sur ce parcours. En mode série une lecture consommerait un bit.
L’IWRAM peut changer lors d’une IRQ ou d’un DMA. Sur les retours,
1 176 intervalles entre débuts de charge diffèrent de 32 cycles.
Extrapoler ce coût jusqu’à ready serait incorrect. gba_poll_cost ne
modélise ni cette deuxième lecture ni l’arrêt du préchargement et refuse
la zone 0D. Toute extension devra borner les tours avant le premier
événement machine et la disponibilité EEPROM, puis reproduire l’état
du bus. Les observations seules ne garantissent pas cette équivalence.

Reproduction avec D et ROM de M1 et un répertoire a3 neuf.

```bash
set -e
tools="$PWD/tools/gba_profile"
cd "$D"
mkdir a3
cp -r aot/{gba,app,common,consoles,aot,*.cmake,CMakeLists.txt} a3/
(cd a3 && python3 "$tools/a3.py")
cmake -S a3 -B a3/build -DCMAKE_C_COMPILER=clang -DCMAKE_BUILD_TYPE=Release \
    -DM0_GBA_WINDOW=OFF -DM0_ARM_PORT_CLOCK=OFF
cmake --build a3/build -j6
a3/build/m0_gba "$ROM" --frames 300 --trace a3.trace --sound a3.pcm \
    --dump a3.iwram >a3.txt 2>a3.events
awk -f "$tools/a3.awk" a3.events
for s in trace pcm iwram; do cmp a3.$s oracle.$s; done
cmp a3.txt aot.txt
```

Aucun écart de trace, PCM, IWRAM ou bilan AOT avec les témoins M1/A2.
La comparaison des autres états internes relève de A4.

<a id="a4"></a>
## A4 — Comparaison aux frontières de trame du 27 décembre 2026

memscan fc81ea15, m0boy b4c4baf2, références locales dee7d967 et
7fb0a170. Exports ref et aot M1 de ded449c5, sans A2 ni A3, mêmes
300 trames sans entrée. Les quatre tests deepeel GBA passent.

Juste après chaque gba_run_frame, avant la remise à zéro du compteur
audio, comparaison octet par octet des 612 800 octets de GbaBus sur
cette ABI. Les pointeurs BIOS/ROM sont neutralisés et les pas comparés
séparément dans la trace. Cela inclut PC, registres et banques, CPSR,
horloges, préchargement, IRQ, DMA, minuteries, RAM, entrées-sorties,
pixels BGR555, audio et sauvegarde avec état série. Les fichiers bruts
locaux contiennent 300 états puis la ligne de durée sur stderr, exclue
de la comparaison. Ces instantanés ne sont pas un format portable.

| Variante | Pas à 300 trames | Premier écart machine |
|---|---:|---|
| Interpréteur | 22 670 535 | référence |
| AOT sans regroupement à 0800052E | 22 670 535 | aucun |
| AOT M0_ARM_PORT_CLOCK OFF puis ON | 22 670 535 | aucun |
| AOT M0_ARM_EVENT_WAIT | 9 939 575 | aucun |

Zéro repli AOT. Le C M1 groupe déjà les tours dans les deux configurations
PORT_CLOCK. Seul EVENT_WAIT compte un tour par groupe et conserve la phase
du fetch. Premier écart de compteur à l’index 87, PC 08000530, cycle
0177E6C1, 5 341 254 contre 5 312 022 pas. Total de 12 730 960 pas retirés
du décompte (3 182 740 tours de quatre pas). Les autres colonnes concordent.
Cette égalité aux frontières ne garantit pas les états intermédiaires.

Sans sondes, moyenne de trois passages, M1 coûte 1 247 567 822 instructions
hôte, soit 4 158 559 par trame, contre 1 246 774 324 et 4 155 914 avec
EVENT_WAIT (−0,064 %). Les pas retirés du bilan ne représentent donc pas
un gain proportionnel sur l’hôte. Aucun changement de défaut.

Reproduction avec ROM et D de M1, oracle.trace de A2 et a4 neuf.

```bash
set -e
ctest --test-dir build -R '^(core_gba|gba_regs_parity|gba_native_check|gba_live_native)$' --output-on-failure
tools="$PWD/tools/gba_profile"
cd "$D"
bash "$tools/a4.sh"
cmake -S aot -B a4/perf -DCMAKE_C_COMPILER=clang -DCMAKE_BUILD_TYPE=Release \
    -DM0_GBA_WINDOW=OFF -DM0_ARM_PORT_CLOCK=OFF -DCMAKE_C_FLAGS=-DM0_ARM_EVENT_WAIT
cmake --build a4/perf -j4
for b in aot/build a4/perf; do
    LC_ALL=C perf stat -r 3 -e instructions:u "$b/m0_gba" "$ROM" --frames 300
done
```

## V1

27 décembre 2026. memscan `fc81ea15` (origin/master `dee7d967`), m0boy
local `b4c4baf2` laissé intact. Essai sur origin/main `7fb0a170` avec le
[patch V1](../../../tools/gba_profile/v1.patch). En amont, trois appels
dans le rendu et un test direct de BG2 qui conservait le blanc forcé.
Désormais `gba_visible_hblank` laisse le rendu ou la capture lire les
origines puis avance BG2 et BG3 une seule fois, même sans pixels.
Les deux programmes de test vidéo appellent aussi cette fonction.

Six tests sur six réussis après réapplication sur extraction propre.
En mode 3 et en blanc forcé, comparaison des 228 lignes avec et sans pixels
(état CPU après un pas par ligne, mémoire, audio synchronisé, LCD et IRQ).
Premier écart du test initial à la ligne 160, où le runtime recharge les
registres. Le test écrit maintenant BG2Y par le bus et vérifie ce rechargement.
Sur la première ligne, progression au cycle 1007, demande DMA à 1008,
IRQ à 1009. La capture de la deuxième ligne lit 2 et 3 avant passage à 4 et 6.
Fixtures synthétiques uniquement, sans validation Vulkan ni mesure matérielle.

```sh
P=$PWD/tools/gba_profile/v1.patch
D=$(mktemp -d)
git -C ../m0boy archive 7fb0a170 targets/common targets/gba | tar -x -C "$D"
cd "$D"
git apply "$P"
cat > CMakeLists.txt <<'CMAKE'
cmake_minimum_required(VERSION 3.16)
project(v1 C)
enable_testing()
set(BUILD_TESTS ON)
add_subdirectory(targets/gba/runtime)
CMAKE
cmake -S . -B build -G Ninja
ninja -C build -j6
ctest --test-dir build --output-on-failure
```

## V2

27 décembre 2026. memscan `fc81ea15`, m0boy local `b4c4baf2` intact.
Sur origin/main `4c71848e`, appliquer [V1](../../../tools/gba_profile/v1.patch)
puis [V2](../../../tools/gba_profile/v2.patch). Le code GBA amont est inchangé
depuis `7fb0a170`. La capture commune invalidait une trame non consommée au
retour à la ligne zéro. Le patch ferme désormais la capture à LCD_LINE 160,
avant la demande DMA à LCD_MATCH, et conserve les trames dans une file
réutilisable. La fenêtre les retire dans l’ordre et vide la file au chargement
d’état. En cas d’échec d’allocation, le chemin de présentation signale
l’échec et repasse au logiciel. Ce cas n’a pas été provoqué.

- `gba_capture` reconstruit les registres et les trois mémoires depuis les
  versions successives. Aucun écart sur 320 lignes, soit 76 800 pixels BGR555
  des modes 3 et 4 avec changements de page, objets, effets, blanc forcé et
  palette écrite à chaque HBlank. La seconde trame dépend de la première.
- Les accès CPU, DMA, le service HLE CpuSet et le stockage Thumb STRH du
  support AOT sont testés. Les raccourcis de `gba_memory` et de
  `dp_ram_store` dans `src/mach/gba_native_code.h` ne traitent directement
  que les régions 2 et 3. Les écritures vidéo passent par le bus.
- Un DMA3 de 65 536 mots EWRAM vers EWRAM fournit trois trames complètes
  avant retour au CPU. Un autre test force 160 versions intégrales, soit
  16 056 320 octets conservés après croissance des tampons.
- Volumes des données vidéo seules. La colonne 1 Kio regroupe les blocs
  touchés par ligne sur la même trace. Ce calcul compare les volumes,
  sans chronométrage. Les blocs de 256 octets sont conservés.

| Trame | Versions de 256 o | Octets | Plages contiguës | Versions de 1 Kio | Octets |
|---|---:|---:|---:|---:|---:|
| Initiale | 869 | 222 464 | 478 | 575 | 588 800 |
| Suivante | 162 | 41 472 | 162 | 162 | 165 888 |

Six tests sur six avec Clang, ASan, UBSan et détection de fuites hors bac
à sable (ptrace indisponible dedans). Compilation syntaxique de la fenêtre
avec Vulkan. Pas de présentation ni de comparaison GPU à cette étape.

```sh
P=$PWD/tools/gba_profile
D=$(mktemp -d)
git -C ../m0boy archive 4c71848e targets/common targets/gba targets/consoles/pc | tar -x -C "$D"
cd "$D"
git apply "$P/v1.patch"
git apply "$P/v2.patch"
printf '%s\n' 'cmake_minimum_required(VERSION 3.16)' 'project(v1 C)' 'enable_testing()' \
  'set(BUILD_TESTS ON)' 'add_subdirectory(targets/gba/runtime)' > CMakeLists.txt
cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=clang \
  -DCMAKE_C_FLAGS="-fsanitize=address,undefined -fno-sanitize-recover=all"
ninja -C build -j6
ctest --test-dir build --output-on-failure
build/targets/gba/runtime/test_gba_capture
cd targets/gba/runtime
glslangValidator -V ../video/gba_ppu.comp --vn gba_ppu_spirv -o ../../../gba_ppu_spirv.h
cc -fsyntax-only -DM0BOY_PC_VULKAN -DGBA_VIDEO_CAPTURE -I. -I../../.. \
  -I../../consoles/pc -I../video -I../../common/video -I../../common/runtime \
  $(pkg-config --cflags sdl2) gba_play.c
```

<a id="v3"></a>
## V3 — Mode 3 Vulkan hors écran, 27 décembre 2026

memscan `fc81ea15` avec les travaux locaux GBA, m0boy `4c71848e` extrait
à part, patches V1 à V3 de `tools/gba_profile/`. Le dépôt m0boy de travail
reste à `b4c4baf2`. Seule la variante de test du shader conserve le BGR555
dans chaque mot de sortie. La variante de présentation compile également.

Sur Radeon 680M (RADV REMBRANDT), 7 tests réussis sur 7. Aucun écart sur
38 400 pixels à 1× pour une trame synthétique de 160 plages capturées.
Les 80 premières lignes relisent le même texel modifié en HBlank. Les
suivantes utilisent un pas horizontal négatif et des pas fractionnaires
avec sorties de l’image. Une inversion temporaire du bit 0 côté CPU sous
Lavapipe a bien signalé (11, 81), CPU 0a64, Vulkan 0a65, les 40 registres
et les plages appliquées jusqu’à cette ligne. Injection retirée du test.
Sans périphérique Vulkan, le code 77 indique un test ignoré.

```sh
P=$PWD/tools/gba_profile
D=$(mktemp -d)
git -C ../m0boy archive 4c71848e targets/common targets/gba targets/consoles/pc | tar -x -C "$D"
cd "$D"
for v in 1 2 3; do git apply "$P/v$v.patch" || exit 1; done
printf '%s\n' 'cmake_minimum_required(VERSION 3.16)' 'project(v3 C)' 'enable_testing()' \
  'set(BUILD_TESTS ON)' 'add_subdirectory(targets/common/video)' \
  'add_subdirectory(targets/gba/runtime)' > CMakeLists.txt
cmake -S . -B build -G Ninja
ninja -C build -j6
VK_DRIVER_FILES=/usr/share/vulkan/icd.d/radeon_icd.json ctest --test-dir build -V
glslangValidator -V targets/gba/video/gba_ppu.comp -o normal.spv
```

<a id="v4"></a>
## V4 — Fonds, objets et composition Vulkan à 1×, 27 décembre 2026

memscan `fc81ea15` avec travaux locaux GBA, m0boy `4c71848e` extrait
à part avec V1 à V3 puis `tools/gba_profile/v4.patch`. Application de V4
vérifiée sur l’index V3. Dépôt m0boy de travail inchangé à `b4c4baf2`.

Le premier fil de chaque groupe de 32 pixels construit la liste de la
ligne dans l’ordre OAM. Les objets hors écran consomment leur budget avant
le filtrage horizontal. Une barrière précède la sortie des fils hors image.
La liste est recalculée huit fois par ligne. Le test seul instrumente le PPU
et utilise le mot réservé 39 pour lire les indices GPU avant composition.

Sur Radeon 680M (RADV REMBRANDT), 7 tests réussis sur 7. Le test
`gba_video` concorde également sous Lavapipe (LLVM 23.1.1). Par pilote,
aucun écart sur 307 200 couleurs BGR555 de huit trames synthétiques et
sur une trame de listes (160 lignes, 240 cases par ligne, zéros compris).

- Mode 3 de V3, modes 4 et 5 avec alternance des pages et sorties de zone.
  En mode 4, seul le fond de palette s’éclaircit pour distinguer l’indice zéro.
- Modes 0, 1 et 2 avec défilement, tailles, priorités et rebouclage affine.
- Objets avec égalité de priorité, don transparent, affine double, fenêtre
  objet et semi-transparence. Après 15 objets hors écran de largeur 64,
  l’objet 21 reste visible à 1 210 cycles et disparaît à 954.
- Fenêtres superposées, mosaïque, mélange, luminosité, saturation des
  coefficients, échange du vert et blanc forcé.

Reprendre le bloc de commandes V3 avec `for v in 1 2 3 4`, puis exécuter
dans le même répertoire les contrôles suivants.

```sh
VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json build/targets/gba/runtime/test_gba_mode3
spirv-val normal.spv
```

La variante normale convertit encore en XRGB dans le calcul. Le déplacement
de cette conversion vers la présentation reste ouvert pour V5. Les tests
hors écran ne mesurent ni le débit en jeu ni la fidélité au matériel GBA.

<a id="v5"></a>
## V5 — Exports PC et mesure des trois chemins, 27 décembre 2026

memscan `fc81ea15` avec les travaux locaux GBA, m0boy `4c71848e` extrait
à part. Application vérifiée de V1 à V5 sur une seconde extraction. Le
dépôt m0boy de travail reste à `b4c4baf2`. Le générateur embarquait déjà
les shaders avec `--target pc`. Le patch `tools/gba_profile/v5.patch`
ajoute le choix CMake `M0_GBA_VULKAN=OFF` et garde SDL par défaut.
Le calcul conserve le BGR555. Le fragment le convertit avant les filtres.
La relecture explicite restitue encore le XRGB. Calcul et présentation
partagent une soumission par trame normale, sans attente par ligne.
La capture d’écran garde un chemin séparé. Une seule trame est en vol.

Les sept tests de V4 passent sous Lavapipe. Sur Radeon 680M, RADV REMBRANDT,
Mesa 26.2.4, la construction sans Vulkan reproduit trace, PCM et IWRAM de M1.
Sur les trois chemins de l’export avec Vulkan, 22 670 535 pas AOT sans
repli pour les 300 trames de M1. Les autres séquences utilisent l’interpréteur
et 900 trames par ROM avec des impulsions de 12 trames tous les 30 pas vidéo
(Start, A, droite, A en boucle). Ce sont des débuts de jeu animés, sans
garantie de charge maximale. Aucun film TAS ni sauvegarde initiale.

Aucun écart sur les 3 000 trames par chemin. En contrôle séparé, comparaison
des 38 400 pixels par trame avec le PPU logiciel, des registres r0 à r15,
CPSR, pas, pending, irq_at, canaux DMA et PCM en fin de trame. La lecture
porte sur le tampon de calcul converti, sauf pour Mario animé présenté où
elle échantillonne le centre de chaque cellule 3×3 dans la fenêtre 720×480.
Les contrôles IRQ et DMA ne constituent pas une trace de chaque événement.

Trois passages sans temporisation, audio SDL factice. Les temps en µs
excluent les 60 premières trames de chaque passage. Moyennes du temps CPU
du fil principal avant présentation (machine et PPU ou capture), pendant
la préparation et présentation, puis pendant la synchronisation finale.
Attente en temps mural jusqu’à la clôture Vulkan, octets moyens des plages
et registres transmis par la capture, durée GPU par timestamps Vulkan.
La médiane et le p95 regroupent les trames des trois passages, du sondage
des entrées au retour de SDL ou à la clôture Vulkan, sans mesurer le balayage
de l’écran. SDL ne fournit pas de clôture équivalente ici. Les instructions
utilisateur par pas incluent tout le processus, lancement et chauffe compris
(perf stat). Les temps GPU et CPU se chevauchent.

| Séquence | Vidéo | Inst./pas | CPU machine | CPU présentation | CPU synchro | Attente | Octets | GPU | Médiane | p95 |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| M1 | SDL | 128,9 | 724,7 | 546,6 | 2,6 | — | — | — | 1538,1 | 3175,4 |
| M1 | Vulkan hors écran | 46,8 | 429,0 | 71,8 | 17,6 | 240,4 | 27450,7 | 147,9 | 738,0 | 1088,7 |
| M1 | Vulkan présenté | 78,8 | 468,0 | 214,0 | 21,3 | 289,0 | 27450,7 | 197,9 | 939,7 | 1904,0 |
| A Link to the Past | SDL | 594,4 | 1625,7 | 353,5 | 1,8 | — | — | — | 2074,5 | 4193,9 |
| A Link to the Past | Vulkan hors écran | 394,7 | 1626,5 | 74,2 | 15,5 | 530,2 | 26624,6 | 416,6 | 1987,4 | 4674,9 |
| A Link to the Past | Vulkan présenté | 422,6 | 1646,7 | 197,3 | 18,0 | 548,6 | 26624,6 | 470,6 | 2212,0 | 4812,8 |
| Fushigi | SDL | 576,7 | 2650,5 | 448,8 | 2,3 | — | — | — | 2797,7 | 6517,9 |
| Fushigi | Vulkan hors écran | 391,8 | 1754,7 | 65,4 | 15,2 | 565,0 | 26633,1 | 454,1 | 2080,1 | 5359,6 |
| Fushigi | Vulkan présenté | 413,7 | 2175,1 | 230,0 | 20,1 | 769,4 | 26633,1 | 651,5 | 3509,9 | 6461,3 |
| Mario animé | SDL | 445,4 | 4247,8 | 508,2 | 2,5 | — | — | — | 5463,7 | 6600,9 |
| Mario animé | Vulkan hors écran | 371,3 | 4364,7 | 124,2 | 23,9 | 972,1 | 30168,7 | 781,0 | 5979,6 | 6969,4 |
| Mario animé | Vulkan présenté | 382,2 | 4200,9 | 273,6 | 22,8 | 1001,4 | 30168,7 | 873,6 | 6071,1 | 6894,7 |

**Décision.** Garder SDL. Vulkan présenté réduit le nombre d’instructions
par pas sur les quatre séquences. Le p95 augmente sur A Link to the Past
et Mario animé. Pour ce dernier, le fil principal consacre en moyenne
4,20 ms à la machine avec capture, et la clôture ajoute 1,00 ms d’attente
murale. La sonde synchronise chaque trame pour attribuer les timestamps.
Ces observations dépendent de la machine hôte et de sa charge.

Reproduction depuis memscan avec `MAP` exporté vers le fichier absolu
`map.code` de M1. Utiliser un répertoire neuf et laisser la fenêtre à
sa taille initiale. Les sondes de `v5.py` modifient seulement les exports
jetables. Le script regroupe les commandes de mesure et réutilise le même
export interprété pour les trois ROM.

```sh
set -e
P=$PWD/tools/gba_profile
D=$(mktemp -d)
export ROM_DIR=$(realpath ../m0boy/roms/gba)
git -C ../m0boy archive 4c71848e | tar -x -C "$D"
cd "$D"
for v in 1 2 3 4 5; do git apply "$P/v$v.patch"; done
cmake -S . -B build -G Ninja -DBUILD_GUI=OFF -DBUILD_LTO=OFF -DBUILD_TESTS=OFF
ninja -C build -j6 m0recomp
export GEN=$D/build/bin/m0recomp
export VK_DRIVER_FILES=/usr/share/vulkan/icd.d/radeon_icd.json
mkdir mesures && cd mesures
bash "$P/v5.sh"
for s in trace pcm iwram; do cmp "soft.$s" "$(dirname "$MAP")/ref.$s"; done
```

<a id="v6"></a>
## V6 — Mode 3 affine à 2× hors écran, 27 décembre 2026

memscan `fc81ea15` avec les fichiers locaux de profilage. m0boy local
`b4c4baf2` laissé intact. Essai sur archive `4c71848e` avec V1 à V6.
Le patch `tools/gba_profile/v6.patch` ajoute une variante de test du shader.
Deux rangées de 480 échantillons partagent chaque état de ligne et sa
version de VRAM. Pour la colonne X et la sous-ligne d (0 ou 1), les
coordonnées source sont les parties entières inférieures de
`(2·ox + X·PA + d·PB)/512` et `(2·oy + X·PC + d·PD)/512`.
La référence CPU lit la mémoire vive avant HBlank et contrôle aussi les
positions paires sur le rendu logiciel natif. La scène synthétique change
le premier texel à chaque HBlank et exerce les pas signés et le découpage.
BG2 seul, sans mosaïque, objets, fenêtres, effets ni échange du vert.

AMD Radeon Graphics (RADV REMBRANDT), sept tests natifs réussis, puis
`gba_mode3_2x` réussi. Aucun écart sur 153 600 couleurs BGR555 et 38 400
ancrages natifs. Réapplication V1 à V6 vérifiée sur une seconde archive.

| Grille | Médiane (µs) | p95 (µs) |
|---|---:|---:|
| V5 à 240 × 160 | 1 904,63 | 3 836,25 |
| V6 à 480 × 320 | 5 618,38 | 6 276,00 |

Même scène, 160 plages, 20 trames de chauffe puis 100 mesures par grille.
Médiane des rangs 50 et 51, p95 au rang 95. Surcoût médian de 3,71 ms
(×2,95) pour la composition et la relecture synchronisée, hors capture,
référence CPU et présentation. La relecture passe de 153 600 à 614 400
octets. Ces durées murales ne permettent pas d’isoler le temps GPU.
Aucun changement du rendu par défaut.

```sh
set -e
P=$PWD/tools/gba_profile
D=$(mktemp -d)
git -C ../m0boy archive 4c71848e targets/common targets/gba targets/consoles/pc | tar -x -C "$D"
cd "$D"
for v in 1 2 3 4 5 6; do git apply "$P/v$v.patch"; done
printf '%s\n' 'cmake_minimum_required(VERSION 3.16)' 'project(v6 C)' 'enable_testing()' \
  'set(BUILD_TESTS ON)' 'add_subdirectory(targets/common/video)' \
  'add_subdirectory(targets/gba/runtime)' > CMakeLists.txt
cmake -S . -B build -G Ninja
ninja -C build -j6
cd build
export VK_DRIVER_FILES=/usr/share/vulkan/icd.d/radeon_icd.json
ctest -V
for scale in 1x 2x; do
  targets/gba/runtime/test_gba_mode3 "$scale" bench > "$scale.log"
  tail -n +2 "$scale.log" | sort -n | sed -n '50p;51p;95p'
done
```

<a id="v7"></a>
## V7 — Composition et relecture hors écran, 27 décembre 2026

memscan `fc81ea15` avec profilage local, m0boy `b4c4baf2` intact.
Archive m0boy `4c71848e` avec V1 à V7, réapplication vérifiée sur archive neuve.
Le patch `tools/gba_profile/v7.patch` active les requêtes uniquement en mode
`bench`. Deux paires d’horodatages Vulkan encadrent les commandes de chaque
soumission, du début à la fin du pipeline. La composition inclut les mises
à jour de VRAM et les 160 dispatchs. La copie inclut les barrières.
Les durées murales sont séparées par une attente de fin de composition.
La relecture inclut le tampon temporaire, la soumission, l’attente et le
memcpy. Les requêtes sont lues après le contrôle des couleurs.

Premier écart dans le bac à sable sans GPU accessible, destruction du pool
avec périphérique invalide. Correction en limitant la destruction au pool créé.
Sur AMD Radeon Graphics (RADV REMBRANDT), 8/8 tests réussis. Même scène
synthétique mode 3 que V6, 20 chauffes et 100 mesures à chaque résolution.
Aucun écart sur les 38 400 ou 153 600 couleurs de chaque trame.

| Durée (µs) | Médiane 1× | p95 1× | Médiane 2× | p95 2× |
|---|---:|---:|---:|---:|
| Total mural | 2 032,38 | 3 912,00 | 6 182,50 | 6 820,25 |
| Composition murale | 1 105,12 | 2 914,75 | 2 557,25 | 3 073,25 |
| Relecture murale | 875,25 | 1 114,00 | 3 520,50 | 4 093,00 |
| Composition GPU | 840,76 | 2 542,99 | 2 177,86 | 2 668,51 |
| Copie GPU | 11,64 | 20,28 | 31,42 | 36,68 |

À 2×, la relecture dépasse la composition en durée murale médiane.
La copie GPU seule explique moins de 1 % de cette relecture en rapport
des médianes. Il reste à localiser le coût côté hôte. Les quantiles sont
indépendants. Ces résultats instrumentés excluent capture et présentation
et ne permettent aucune conclusion sur les exports présentés. SDL reste par défaut.

Reprendre les commandes V6 en ajoutant 7 après 6 dans la boucle des patchs.
Après les deux exécutions `bench`, calculer les statistiques dans `build`
dans l’ordre du tableau avec la commande suivante.

```sh
python3 - <<'PY'
for path in ('1x.log','2x.log'):
    rows = [list(map(float, s.split())) for s in open(path).readlines()[1:]]
    assert len(rows)==100 and all(len(r)==5 and min(r)>0 for r in rows)
    for col in zip(*rows):
        v=sorted(col)
        print(round((v[49]+v[50])/2,2),v[94])
PY
```

<a id="v8"></a>
## V8 — Coût de la relecture côté hôte, 27 décembre 2026

memscan `fc81ea15` avec profilage local, m0boy `b4c4baf2` intact.
Archive m0boy `4c71848e` avec V1 à V8. Réapplication sur archive neuve et
comparaison octet par octet des trois fichiers modifiés réussies.
Le patch Linux `tools/gba_profile/v8.patch` utilise CLOCK_MONOTONIC pour
les durées murales et conserve les horodatages GPU de V7.
Sur AMD Radeon Graphics (RADV REMBRANDT), 8/8 tests réussis. Même scène
synthétique mode 3 que V6, 20 trames de chauffe puis 100 mesures par grille.
Aucun écart sur les 38 400 ou 153 600 couleurs de chaque trame.

| Durée (µs) | Médiane 1× | p95 1× | Médiane 2× | p95 2× |
|---|---:|---:|---:|---:|
| Total mural | 3 997,83 | 5 518,92 | 6 265,82 | 8 443,92 |
| Composition murale | 2 790,54 | 4 277,73 | 2 593,42 | 3 221,24 |
| Relecture murale | 1 187,32 | 1 603,62 | 3 454,89 | 5 820,77 |
| Composition GPU | 2 276,96 | 2 619,64 | 2 133,07 | 2 712,23 |
| Copie GPU | 12,74 | 18,16 | 31,66 | 36,60 |
| Allocation et mappage | 114,80 | 169,92 | 105,59 | 142,10 |
| Enregistrement des commandes | 32,24 | 45,78 | 30,81 | 35,82 |
| Fin des commandes et soumission | 65,46 | 113,32 | 61,72 | 95,43 |
| Attente après soumission | 59,97 | 100,36 | 88,36 | 227,52 |
| memcpy | 809,50 | 997,00 | 3 022,74 | 4 234,82 |
| Test de conversion (inactive) | 0,09 | 0,23 | 0,26 | 0,51 |
| Libération | 68,27 | 115,09 | 99,97 | 141,15 |

La médiane des rapports par trame memcpy / relecture atteint 69,3 % à 1×
et 88,1 % à 2×. La somme des sept phases diffère de la relecture murale
de 22,40 µs au plus à 1× et 31,81 µs à 2×, contrôle initial de la clôture
et appels de mesure compris. Les quantiles sont calculés séparément.
La composition à 1× varie fortement face à V7. Ces séries successives
ne permettent pas d’attribuer cet écart à l’instrumentation ni de prédire
le coût des exports présentés. Le choix du tampon exige HOST_VISIBLE et
HOST_COHERENT. Le rôle du cache reste à tester.

Reprendre les commandes V6 sous Linux en appliquant les patchs de 1 à 8.
Dans `build`, après les deux exécutions `bench`, les colonnes suivent
l’ordre du tableau.

```sh
python3 - <<'PY'
from statistics import median
for path in ('1x.log','2x.log'):
    rows = [list(map(float, s.split())) for s in open(path).readlines()[1:]]
    assert len(rows)==100 and all(len(r)==12 and min(r)>=0 for r in rows)
    print(max(abs(r[2]-sum(r[5:])) for r in rows))
    for col in zip(*rows):
        print("%.2f %.2f"%(median(col),sorted(col)[94]))
    print(median(r[9]/r[2] for r in rows))
PY
```

<a id="v9"></a>
## V9 — Mémoire de relecture avec cache, 27 décembre 2026

memscan `fc81ea15` avec profilage local, m0boy `b4c4baf2` intact.
Archive m0boy `4c71848e` avec V1 à V9. Réapplication sur archive neuve et
comparaison de m0_vk.c réussies. Le patch `tools/gba_profile/v9.patch`
limite le choix au tampon temporaire de m0_vk_read. Les deux modes cherchent
le premier type compatible visible et cohérent et celui qui possède aussi
HOST_CACHED. Seul `M0_VK_READ_CACHED=1` préfère ce dernier, avec repli sur
le premier en son absence.

Sur AMD Radeon Graphics (RADV REMBRANDT), le choix initial est le type 2
(0x6), le choix avec cache le type 5 (0xe), tous deux sur le tas 0 aux deux
résolutions. Le cas sans type avec cache reste à tester. Les huit tests
passent dans chaque mode. Aucun écart sur les 38 400 ou 153 600 couleurs
par trame de la scène V6, chauffe comprise.

Deux séries en ordre inversé, chacune avec 20 trames de chauffe puis 100
mesures par mode et grille. Médiane des rangs 100 et 101 et p95 au rang 190
pour les 200 mesures réunies par configuration. Durées en µs.

| Grille | Type | memcpy méd. | p95 | Relecture méd. | p95 | Total mural méd. | p95 |
|---|---|---:|---:|---:|---:|---:|---:|
| 1× | 2 | 652,17 | 834,65 | 938,74 | 1 324,16 | 2 136,31 | 5 199,38 |
| 1× | 5 | 29,87 | 57,26 | 168,48 | 331,19 | 1 136,42 | 2 952,23 |
| 2× | 2 | 2 780,01 | 5 732,74 | 3 131,36 | 6 321,86 | 5 688,10 | 9 590,52 |
| 2× | 5 | 190,23 | 242,24 | 554,78 | 809,65 | 3 328,16 | 4 294,07 |

La relecture médiane baisse de 82 % aux deux résolutions. À 2× avec cache,
l’allocation et le mappage prennent 134,02 µs en médiane et la libération
64,69 µs. Tester la réutilisation à type constant. La composition varie aussi
entre séries. Le total inclut la relecture synchronisée hors écran et ne
préjuge pas du gain sur les exports présentés. SDL reste le choix par défaut.

Reprendre la construction Linux de V6 en appliquant les patchs de 1 à 9.
Depuis le répertoire `build`, les indices suivent les colonnes de V8 à partir de zéro.

```sh
set -e
export VK_DRIVER_FILES=/usr/share/vulkan/icd.d/radeon_icd.json
for mode in 0 1; do M0_VK_READ_CACHED=$mode ctest --output-on-failure; done
for pair in a0 a1 b1 b0; do
  for scale in 1x 2x; do
    M0_VK_READ_CACHED=${pair#?} targets/gba/runtime/test_gba_mode3 "$scale" bench > "$pair-$scale.log"
  done
done
python3 - <<'PY'
from statistics import median
for scale in ('1x','2x'):
    for mode in ('0','1'):
        rows = []
        for series in 'ab':
            lines = open(f'{series}{mode}-{scale}.log').readlines()
            assert len(lines)==101
            rows.extend(list(map(float,s.split())) for s in lines[1:])
        assert all(len(r)==12 and min(r)>=0 for r in rows)
        for k in (9,2,0,1,5,11):
            v = sorted(r[k] for r in rows)
            print(scale, mode, k, round(median(v),2), v[189])
PY
```

<a id="v10"></a>
## V10 — Réutilisation du tampon de relecture, 27 décembre 2026

memscan `fc81ea15` avec profilage local, m0boy `b4c4baf2` intact.
Archive m0boy `4c71848e` avec V1 à V10. Réapplication sur archive neuve et
comparaison des quatre fichiers modifiés réussies. Le patch
`tools/gba_profile/v10.patch` conserve le tampon mappé par instance avec
`M0_VK_READ_REUSE=1`. Après attente de la clôture, il le remplace si la
capacité est insuffisante ou si la préférence mémoire change. La fermeture
le libère après attente du périphérique. Par défaut, libération à chaque trame.

AMD Radeon Graphics (RADV REMBRANDT), type 5 (0xe, tas 0) dans toutes les
séries. Les huit tests existants passent dans les deux modes. Le neuvième,
`gba_read_resize`, force la réutilisation et alterne 1×, 2×, 1×, 2× dans
une instance. Il vérifie les motifs relus, la sentinelle après la petite
image et la capacité de 153 600 puis 614 400 octets conservée au retour
à 1×. Aucun diagnostic de la couche de validation Vulkan sur ce parcours,
fermeture comprise. Aucun écart de couleur pendant les mesures de la scène V6.

Même protocole que V9, deux séries en ordre inversé, chacune avec 20 trames
de chauffe et 100 mesures par configuration. Durées en µs sur 200 mesures.

| Grille | Tampon | memcpy méd. | Relecture méd. | p95 relecture | Total méd. | p95 total |
|---|---|---:|---:|---:|---:|---:|
| 1× | Par trame | 28,56 | 166,39 | 488,62 | 1 132,07 | 1 640,87 |
| 1× | Réutilisé | 7,86 | 75,29 | 174,68 | 1 022,72 | 2 341,48 |
| 2× | Par trame | 192,55 | 525,70 | 748,21 | 3 008,34 | 3 503,64 |
| 2× | Réutilisé | 50,28 | 186,14 | 537,50 | 2 591,72 | 3 354,39 |

La relecture médiane baisse de 55 % à 1× et de 65 % à 2×. À 1×,
le p95 total augmente de 43 % et celui de la composition murale passe
de 1 269 à 2 261 µs. Ces quantiles séparés ne permettent pas d’attribuer
la hausse à une phase précise. Vérifier sa reproductibilité et les phases
des trames lentes avant de généraliser. Aucune extrapolation à la présentation.

Reprendre la construction Linux de V6 en appliquant les patchs de 1 à 10.
Dans `build`, exécuter les commandes suivantes puis le bloc Python de V9.
Le mode 0 alloue par trame et le mode 1 réutilise le tampon.

```sh
set -e
export VK_DRIVER_FILES=/usr/share/vulkan/icd.d/radeon_icd.json
export M0_VK_READ_CACHED=1
VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation M0_VK_READ_REUSE=1 targets/gba/runtime/test_gba_mode3 resize
for mode in 0 1; do M0_VK_READ_REUSE=$mode ctest --output-on-failure; done
for pair in a0 a1 b1 b0; do
  for scale in 1x 2x; do
    M0_VK_READ_REUSE=${pair#?} targets/gba/runtime/test_gba_mode3 "$scale" bench > "$pair-$scale.log"
  done
done
```

<a id="v11"></a>
## V11 — Variabilité du p95 à 1×, 27 décembre 2026

memscan `fc81ea15` avec profilage local, m0boy local `b4c4baf2` intact.
Construction Linux V6 sur archive neuve `4c71848e`, boucle de patchs
`for v in {1..10}`. AMD Radeon Graphics (RADV REMBRANDT), type 5
(0xe, tas 0) dans les vingt séries. Les neuf tests passent dans chaque
mode. Aucun écart BGR555 sur 38 400 couleurs par trame, y compris les
20 trames de chauffe précédant les 100 mesures de chaque série (2 400
trames au total). Scène affine mode 3 hors écran.

Depuis le répertoire de construction, avec P défini comme en V6, sous Bash.

```sh
set -e
export VK_DRIVER_FILES=/usr/share/vulkan/icd.d/radeon_icd.json M0_VK_READ_CACHED=1
for mode in 0 1; do M0_VK_READ_REUSE=$mode ctest --output-on-failure; done
for i in {1..10}; do
  for mode in $(((i-1)%2)) $((i%2)); do
    M0_VK_READ_REUSE=$mode targets/gba/runtime/test_gba_mode3 1x bench > "$i-$mode.log"
  done
done
python3 "$P/v11.py" .
```

p95 du total mural en µs au rang 95 par série. Mode 0 en premier
pour les paires impaires, mode 1 en premier pour les paires paires.

| Paire | Allocation par trame (0) | Réutilisation (1) |
|---:|---:|---:|
| 1 | 1 564,3 | 2 653,0 |
| 2 | 1 914,4 | 1 404,0 |
| 3 | 1 308,1 | 1 217,1 |
| 4 | 2 906,3 | 1 135,1 |
| 5 | 1 431,7 | 1 218,2 |
| 6 | 1 250,2 | 1 290,7 |
| 7 | 1 360,1 | 1 170,1 |
| 8 | 1 345,0 | 2 684,3 |
| 9 | 1 550,1 | 1 504,6 |
| 10 | 1 472,4 | 1 193,3 |

La hausse de V10 se reproduit dans 3 paires sur 10. Médiane des écarts
appariés (1 moins 0) de −140,5 µs, soit −91,0 µs quand 0 commence et
−279,1 µs quand 1 commence. Les fortes variations dans les deux sens
empêchent de conclure à un gain stable.

Pour chaque série, conserver les rangs 96 à 100 du total mural avec
leurs phases associées. La composition murale dépasse la relecture sur
les 50 trames de chaque mode. Médianes en µs sur ces mêmes trames.

| Mode | Total | Composition murale | Dont GPU | Relecture murale |
|---|---:|---:|---:|---:|
| 0 | 2 689,1 | 2 410,7 | 2 230,6 | 237,9 |
| 1 | 2 523,2 | 2 427,5 | 2 209,8 | 114,9 |

Ces médianes ne sont pas additives. La part dominante ne suffit pas à
expliquer la variabilité. Comparer ensuite aux autres trames de chaque
série. Journaux bruts conservés localement dans `output/gba-v11/`.
Aucun changement des options par défaut ni mesure de présentation.

<a id="v12"></a>
## V12 — Temps GPU des trames lentes, 27 décembre 2026

memscan `fc81ea15` avec outils locaux, m0boy `b4c4baf2` intact.
Analyse des journaux [V11](#v11) issus de m0boy `4c71848e` avec V1 à V10,
Radeon Graphics (RADV REMBRANDT), mode 3 hors écran à 1×, mémoire type 5.
Aucune nouvelle exécution Vulkan. Depuis memscan, si les journaux locaux
manquent, rejouer V11 et utiliser son répertoire de mesures.

```sh
python3 -B tools/gba_profile/v11.py output/gba-v11
python3 -B tools/gba_profile/v12.py output/gba-v11
```

Les résultats V11 concordent. Les 2 000 mesures après chauffe vérifient
total = composition + relecture à 0,002 µs près. Aucune égalité entre
les rangs 95 et 96. Dans chaque série, classer par total mural croissant.
Calculer le résidu sur chaque trame en retranchant la durée GPU de la
composition murale. Pour chaque grandeur, soustraire la médiane des rangs
1 à 95 de celle des rangs 96 à 100. Écarts en µs, arrondis après calcul.

| Paire | GPU par trame (0) | Résidu (0) | GPU réutilisation (1) | Résidu (1) |
|---|---:|---:|---:|---:|
| 1 | 492,3 | 40,2 | 1 637,0 | 46,5 |
| 2 | 1 603,0 | 64,4 | 421,0 | 5,9 |
| 3 | 1 328,2 | 30,1 | 301,0 | 28,1 |
| 4 | 1 698,1 | 111,5 | 40,7 | 137,9 |
| 5 | 458,4 | 81,8 | 369,2 | 70,9 |
| 6 | 1 453,1 | 2,9 | 1 586,1 | 91,3 |
| 7 | 428,6 | 23,0 | 196,5 | 9,5 |
| 8 | 1 437,3 | 21,1 | 1 609,6 | 77,3 |
| 9 | 437,3 | 19,0 | 1 570,8 | 63,3 |
| 10 | 1 605,4 | 10,7 | 198,2 | 36,8 |
| **Médiane** | **1 382,8** | **26,6** | **395,1** | **54,9** |

La hausse du temps GPU dépasse celle du résidu dans 19 séries sur 20.
Seule exception, la paire 4 avec réutilisation. Le résidu inclut notamment
les attentes hors intervalle GPU et ne mesure pas directement le travail CPU.
Cette comparaison interne à chaque série ne permet pas d’attribuer les
trois hausses du p95 entre modes. Examiner pour cela les trames de rang 95,
exclues du groupe des cinq plus lentes.

<a id="v13"></a>
## V13 — Décomposition des écarts de p95, 27 décembre 2026

memscan `fc81ea15` avec outils locaux, m0boy `b4c4baf2` intact.
Réanalyse des vingt séries [V11](#v11) sur m0boy `4c71848e` avec V1 à V10,
Radeon Graphics (RADV REMBRANDT), mode 3 hors écran à 1×, mémoire type 5.
Aucune nouvelle exécution Vulkan. Les résultats V12 concordent.

```sh
python3 -B tools/gba_profile/v12.py output/gba-v11
python3 -B tools/gba_profile/v13.py output/gba-v11
```

Dans chaque série de 100 mesures, sélectionner la trame au rang 95 du
total mural croissant. Aucun ex æquo à ce rang. Conserver ses durées GPU
de composition, de composition murale et de relecture murale. Le résidu
est la composition murale moins sa durée GPU. Les écarts ci-dessous sont
en µs, réutilisation moins allocation par trame. La somme des trois
composantes restitue le total pour chaque paire à la précision des
journaux (0,001 µs). Un contrôle synthétique a aussi vérifié le rejet
des égalités aux rangs voisins et d’une somme incohérente.

| Paire | Total | GPU | Résidu | Relecture |
|---|---:|---:|---:|---:|
| 1 | +1 088,758 | +1 110,160 | +20,286 | −41,688 |
| 2 | −510,400 | +387,440 | −20,430 | −877,410 |
| 3 | −91,021 | −10,480 | −6,040 | −74,501 |
| 4 | −1 771,160 | −1 536,370 | −27,099 | −207,691 |
| 5 | −213,561 | −149,880 | −1,164 | −62,517 |
| 6 | +40,516 | +137,840 | +63,508 | −160,832 |
| 7 | −189,958 | −237,440 | −42,908 | +90,390 |
| 8 | +1 339,328 | +1 563,310 | −172,776 | −51,206 |
| 9 | −45,505 | +4,880 | −5,450 | −44,935 |
| 10 | −279,105 | −178,440 | +30,622 | −131,287 |

Dans les paires 1, 6 et 8, la durée GPU de composition apporte la plus
forte contribution positive à la hausse du p95. La relecture la compense
en partie, surtout dans la paire 6. Les trames comparées occupent le même
rang dans deux séries distinctes. Cette décomposition ne démontre aucun
lien causal entre réutilisation et ralentissement GPU. Vérifier ensuite
si le constat tient aux rangs voisins.

<a id="v14"></a>
## V14 — Sensibilité aux rangs voisins du p95, 27 décembre 2026

memscan `fc81ea15` avec outils locaux, m0boy `b4c4baf2` intact.
Même corpus [V11](#v11) sur m0boy `4c71848e` avec V1 à V10, mode 3
hors écran à 1× sur Radeon Graphics (RADV REMBRANDT), type 5.
Analyse des journaux existants sans nouvelle exécution Vulkan.

```sh
python3 -B tools/gba_profile/v13.py output/gba-v11
python3 -B tools/gba_profile/v14.py output/gba-v11
```

Pour chaque rang du total mural croissant, appliquer la décomposition
[V13](#v13) en soustrayant le mode 0 du mode 1. Compter une hausse si
l’écart total est strictement positif. Le GPU domine si sa contribution
positive dépasse strictement chacune des deux autres. Aucun ex æquo
observé. Les 50 sommes concordent à 0,001 µs près et les dix lignes du
rang 95 reproduisent V13. Un test synthétique vérifie le traitement
d’une égalité entre GPU et relecture et celui d’une baisse.

| Paire | Rangs en hausse | Hausses sur 5 | Dont GPU dominant |
|---|---|---:|---:|
| 1 | 94 à 97 | 4 | 4 |
| 2 | aucun | 0 | 0 |
| 3 | aucun | 0 | 0 |
| 4 | aucun | 0 | 0 |
| 5 | aucun | 0 | 0 |
| 6 | 93 à 97 | 5 | 3 |
| 7 | aucun | 0 | 0 |
| 8 | 93 à 97 | 5 | 5 |
| 9 | 93, 94 et 97 | 3 | 3 |
| 10 | aucun | 0 | 0 |
| **Total** | | **17** | **15** |

La paire 1 perd la hausse au rang 93. Dans la paire 6, la relecture
domine au rang 93 (+59,422 µs pour +26,841 µs au total), puis le résidu
au rang 94 (+70,930 µs contre +67,480 µs côté GPU). La paire 9 présente
trois hausses que le seul p95 ne montre pas. Les cinq rangs de chaque
paire proviennent des mêmes séries et ne sont pas indépendants.

L’intervalle GPU V7 inclut les barrières de composition. Pour préciser
où se concentre la variation, instrumenter ensuite la frontière avant
le premier dispatch. Contrôler le coût de cet horodatage supplémentaire.

<a id="v15"></a>
## V15 — Horodatage avant le premier dispatch, 27 décembre 2026

memscan `fc81ea15` avec profilage local, m0boy `b4c4baf2` intact.
Construction Linux V6 depuis m0boy `4c71848e` avec la boucle de patchs
`for v in {1..10} 15; do git apply "$P/v$v.patch"; done`. Réapplication
sur une seconde archive et comparaison des trois fichiers réussies.

`tools/gba_profile/v15.patch` conserve les quatre requêtes V7 et les douze
colonnes V10 par défaut. Dans le banc, `M0_VK_SPLIT=1` ajoute une requête
BOTTOM_OF_PIPE avant le premier vkCmdDispatch, après les premières copies.
Les deux dernières colonnes donnent les intervalles en µs. La somme est
contrôlée à chaque trame en ticks, avec le masque des bits valides du
compteur. L’intervalle global garde ses deux marques V7. Le second
intervalle inclut les dispatchs, les copies ultérieures et les barrières
jusqu’à la synchronisation finale. Il ne mesure pas le shader seul.

Depuis build avec P défini comme en V6, sous Bash, dans un répertoire
sans ancien device.log.

```sh
set -e
export VK_DRIVER_FILES=/usr/share/vulkan/icd.d/radeon_icd.json M0_VK_READ_CACHED=1
exe=targets/gba/runtime/test_gba_mode3
VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation M0_VK_SPLIT=1 M0_VK_READ_REUSE=1 "$exe" 1x bench > validation.log
for r in 0 1; do M0_VK_READ_REUSE=$r ctest --output-on-failure > tests$r.log; done
for i in {1..10}; do
  for r in $(((i-1)%2)) $((i%2)); do
    for s in $((((i-1)/2+r)%2)) $(((1+(i-1)/2+r)%2)); do
      M0_VK_READ_REUSE=$r M0_VK_SPLIT=$s "$exe" 1x bench > "$i-$r-$s.log" 2>> device.log
    done
  done
done
python3 -B "$P/v15.py" .
```

AMD Radeon Graphics (RADV REMBRANDT), type 5 (0xe, tas 0) partout.
Neuf tests réussis dans chaque mode. Aucun diagnostic de validation.
Aucun écart sur les 38 400 couleurs par trame des 41 séries de 120 trames,
chauffe comprise (4 920 trames). Aucun écart de somme en ticks sur les
2 520 trames instrumentées. Les journaux sont dans `output/gba-v15/`.

Coût observé en µs hors validation et hors 20 trames de chauffe par série.
Pour chaque mode, dix paires de séries avec et sans marque supplémentaire.
Médianes des valeurs témoins et des écarts appariés (avec moins sans).
Le p95 est le rang 95 sur 100. L’ordre de passage varie, avec six départs
sans marque pour le mode 0 et quatre pour le mode 1.

| Tampon | Total médian témoin | Δ médiane totale | Δ p95 total | Δ médiane GPU |
|---|---:|---:|---:|---:|
| Par trame | 1 165,33 | −6,04 | +40,96 | +0,01 |
| Réutilisé | 1 055,57 | +11,87 | −85,10 | +13,36 |

Les écarts de médiane totale vont de −26,79 à +47,28 µs et de −21,27
à +24,09 µs respectivement. Ces variations ne permettent pas de fixer un
coût constant à la marque. Conserver l’option désactivée par défaut.

Séries instrumentées, trames classées par total mural croissant. Médiane
des dix médianes de groupe en µs par mode.

| Tampon | Avant, rangs 1–95 | Avant, 96–100 | Après, 1–95 | Après, 96–100 |
|---|---:|---:|---:|---:|
| Par trame | 7,00 | 11,20 | 794,02 | 2 316,06 |
| Réutilisé | 6,88 | 7,82 | 791,20 | 2 270,20 |

Dans chacune des vingt séries, la hausse de médiane après la marque
dépasse celle d’avant. La scène écrit en VRAM à chaque HBlank. Tester
ensuite plusieurs cadences pour mesurer le rôle du découpage par ligne.

<a id="v16"></a>
## V16 — Cadence des écritures VRAM en mode 3 à 1×, 27 décembre 2026

memscan `fc81ea15` avec profilage local, m0boy `b4c4baf2` intact.
Construction Linux V6 depuis l’archive m0boy `4c71848e` avec
`for v in {1..10} 15 16; do git apply "$P/v$v.patch"; done`.
Réapplication sur une seconde archive et comparaison des trois fichiers réussies.
Depuis build, P désignant le chemin absolu de tools/gba_profile et O celui
de memscan/output/gba-v16 à créer, avec accès au GPU.

```sh
bash "$P/v16.sh" "$O"
python3 -B "$P/v16.py" "$O"
```

Le quatrième argument de `test_gba_mode3 1x bench` sélectionne une écriture
du premier texel après chaque ligne (1), après chaque groupe de huit (8)
ou aucune après initialisation (0). Sans cet argument, le contrôle d’au
moins 160 plages et les colonnes V15 restent inchangés. Le compteur est
remis à zéro par composition chronométrée et incrémenté à chaque
`vkCmdDispatch`. Le banc vérifie sa valeur même pendant la chauffe.

Neuf tests réussis. Aucun diagnostic Vulkan dans les trois séries de
validation. Aucun écart sur les 38 400 couleurs par trame face au rendu
logiciel de la même cadence, ni sur les dispatchs ou la somme des deux
intervalles en ticks, sur 4 680 trames (39 séries de 120, chauffe comprise).
AMD Radeon Graphics (RADV REMBRANDT), tampon réutilisé, type 5 (0xe, tas 0).

En µs, médiane des douze médianes de série ou des douze p95 (rang 95).
Chaque ordre des trois cadences passe deux fois. Hors validation et hors
20 trames de chauffe par série. La marque V15 précède le premier dispatch.

| Cadence | Dispatchs/trame | Total mural | p95 mural | GPU avant | GPU après |
|---|---:|---:|---:|---:|---:|
| Chaque ligne | 160 | 3 018,12 | 3 996,21 | 16,32 | 2 342,69 |
| Toutes les huit lignes | 20 | 801,57 | 1 982,94 | 16,40 | 350,74 |
| Aucune | 1 | 453,16 | 1 913,76 | 16,24 | 43,34 |

Dans cette campagne, seul le second intervalle GPU varie fortement avec
la cadence. Il comprend aussi les copies ultérieures et les barrières.
Le témoin à 160 dispatchs est plus lent qu’en V15. Comparer les cadences
au sein de V16 uniquement. Sans écriture, les cinq trames les plus lentes
par série donnent 43,60 µs après la marque contre 43,30 pour les 95 autres.
Le p95 mural élevé subsiste donc même avec un seul dispatch. Pour isoler
le coût du découpage, conserver la VRAM fixe et forcer les mêmes tailles
de groupes dans le banc.

<a id="v17"></a>
## V17 — Découpage à VRAM fixe en mode 3 à 1×, 27 décembre 2026

memscan `fc81ea15` avec profilage local, m0boy `b4c4baf2` intact.
Construction V6 sur archive `4c71848e` avec
`for v in {1..10} 15 16 17; do git apply "$P/v$v.patch"; done`.
Les trois fichiers reconstruits sur une seconde archive sont identiques.
Depuis build avec P comme en V16 et O pointant vers output/gba-v17.

```sh
bash "$P/v16.sh" "$O" fixed
python3 -B "$P/v16.py" "$O" fixed
```

Avec `fixed`, les codes 1, 8 et 0 sélectionnent des groupes de 1, 8 et
160 lignes. Le banc exige une seule capture mémoire en ligne 0. Le patch
borne la fin du groupe après le traitement des copies. Entre groupes,
seuls les paramètres de ligne et les dispatchs sont enregistrés.
Sans cette option, V16 reste disponible.

Même protocole statistique que V16 sur AMD Radeon Graphics (RADV REMBRANDT),
tampon réutilisé de type 5 (0xe, tas 0). Neuf tests réussis, aucun diagnostic
de validation. Sur 4 680 trames, chauffe et validation comprises, aucun
écart sur la capture initiale, les dispatchs, les sommes en ticks ou les
38 400 couleurs par trame face au logiciel. Durées en µs.

| Lignes par groupe | Dispatchs | Total mural | p95 mural | GPU avant | GPU après |
|---|---:|---:|---:|---:|---:|
| 1 | 160 | 353,24 | 2 843,84 | 8,91 | 16,99 |
| 8 | 20 | 343,37 | 3 024,36 | 9,63 | 17,36 |
| 160 | 1 | 302,89 | 3 080,07 | 8,28 | 15,75 |

Après la marque, par rapport à un dispatch dans le même tour, la médiane
des douze écarts vaut +0,21 µs pour 160 dispatchs (−20,555 à +14,060)
et +0,17 µs pour 20 (−25,72 à +28,88). Le découpage seul ne reproduit
pas la hausse de V16. Le témoin commun passe de 43,34 à 15,75 µs entre
campagnes. Pour quantifier l’effet combiné des mises à jour et barrières,
alterner les deux cas dans une même série à découpage identique.

<a id="v18"></a>
## V18 — Trames appariées à découpage identique, 27 décembre 2026

memscan `fc81ea15` avec profilage local, m0boy `b4c4baf2` intact.
Construction Linux V6 sur archive `4c71848e` avec
`for v in {1..10} {15..18}; do git apply "$P/v$v.patch"; done`.
Réapplication sur une seconde archive et comparaison du fichier V18 réussies.
Depuis build avec P comme en V16 et O pointant vers output/gba-v18.

```sh
bash "$P/v18.sh" "$O"
python3 -B "$P/v18.py" "$O"
```

Le banc mode 3 à 1× alterne les trames V16 et V17 dans le même processus
avec le même tampon de relecture réutilisé. Chaque série commence par
20 paires de chauffe puis mesure 100 paires. Le mode `pair` commence
par V16, `reverse` par V17. Les deux dernières colonnes indiquent le mode
fixe (0 ou 1) et la cadence effective. Le témoin à un dispatch conserve
la VRAM fixe dans les deux cas.

AMD Radeon Graphics (RADV REMBRANDT), type 5 (0xe, tas 0). Neuf tests
réussis et aucun diagnostic Vulkan sur les trois séries de validation.
Sur les 9 360 trames des 39 séries, chauffe comprise, aucun écart sur les
38 400 couleurs face au logiciel de chaque trame, les dispatchs ou la
somme des intervalles en ticks. Ordre et cadence des lignes de mesure vérifiés.

Écarts V16 moins V17 en µs entre trames adjacentes. Médiane des médianes
de douze séries par découpage, hors validation. Les deux dernières colonnes
séparent les six séries de chaque ordre pour le second intervalle GPU.

| Dispatchs | GPU avant | GPU après | Total mural | Après, V16 d’abord | Après, V17 d’abord |
|---|---:|---:|---:|---:|---:|
| 160 | +0,04 | +770,02 | +835,39 | +771,43 | +767,72 |
| 20 | −0,04 | +89,10 | +95,20 | +88,94 | +89,10 |
| 1 | 0,00 | 0,00 | −0,66 | 0,00 | +0,01 |

Les douze médianes après la marque vont de +758,58 à +782,32 µs pour
159 mises à jour intermédiaires, de +87,66 à +89,76 pour 19 et de −0,08
à +0,04 pour le témoin. La hausse persiste dans les deux ordres. Elle
inclut les copies et leurs deux barrières par mise à jour. Pour estimer
la contribution des barrières seules, les rejouer à VRAM fixe dans le banc.

<a id="v19"></a>
## V19 — Barrières seules à VRAM fixe, 27 décembre 2026

memscan `fc81ea15` avec profilage local, m0boy `b4c4baf2` intact.
Construction Linux V6 sur archive `4c71848e` avec
`for v in {1..10} {15..19}; do git apply "$P/v$v.patch"; done`.
Réapplication sur une seconde archive et comparaison des trois fichiers
réussies. Depuis build avec P comme en V16 et O pointant vers output/gba-v19.

```sh
bash "$P/v19.sh" "$O"
python3 -B "$P/v18.py" "$O" barriers
```

En mode 3 à 1×, les deux trames de chaque paire partagent le même découpage
et gardent la VRAM fixe. V19 appelle `record_patches` sur une plage vide
entre groupes pour enregistrer les deux barrières sans copie. V17 omet
cet appel. Les modes `barriers` et `barriers-reverse` commencent respectivement
par V19 et V17. Les deux dernières colonnes comptent les barrières et les
commandes de copie de `record_patches`, capture initiale comprise. Une seule
copie par trame, deux barrières pour V17 et 320, 40 ou 2 pour V19.

AMD Radeon Graphics (RADV REMBRANDT), tampon réutilisé de type 5 (0xe,
tas 0). Neuf tests réussis, aucun diagnostic de validation. Sur 9 360
trames, chauffe et validation comprises, aucun écart sur les compteurs,
les sommes en ticks ni les 38 400 couleurs par trame face au logiciel.
L’analyse des journaux V18 reproduit aussi les médianes précédentes.

Écarts V19 moins V17 en µs, même protocole que V18. Douze séries de
100 paires mesurées par découpage, six par ordre de départ. Les deux
dernières colonnes détaillent le second intervalle GPU par ordre.

| Dispatchs | GPU avant | GPU après | Total mural | Après, V19 d’abord | Après, V17 d’abord |
|---|---:|---:|---:|---:|---:|
| 160 | +0,03 | +522,83 | +569,19 | +523,64 | +522,83 |
| 20 | 0,00 | +49,67 | +56,62 | +49,68 | +49,64 |
| 1 | 0,00 | −0,01 | +0,69 | −0,01 | −0,02 |

Les médianes de série après la marque s’étendent de +519,10 à +855,005 µs
pour 160 dispatchs, de +48,56 à +144,785 pour 20 et de −0,14 à +0,18
pour le témoin. Les barrières seules ont donc un coût mesurable dans les
deux ordres sur ce banc. La dispersion entre séries et les interactions
possibles avec les transferts empêchent de déduire le coût des copies
par soustraction des campagnes V18 et V19. Apparier directement V16 et V19.

<a id="v20"></a>
## V20 — Mises à jour VRAM à barrières égales, 27 décembre 2026

memscan `fc81ea15` avec profilage local, m0boy local `b4c4baf2` inchangé.
Construction Linux V6 sur archive m0boy `4c71848e` avec
`for v in {1..10} {15..20}; do git apply "$P/v$v.patch"; done`.
Réapplication sur une seconde archive et comparaison de test_gba_mode3.c
réussies. Depuis build, P désigne tools/gba_profile et O output/gba-v20
en chemins absolus.

```sh
bash "$P/v19.sh" "$O" updates
python3 -B "$P/v18.py" "$O" updates
```

Mode 3 hors écran à 1× sur AMD Radeon Graphics (RADV REMBRANDT), tampon
réutilisé de type 5 (0xe, tas 0). V16 écrit un demi-mot à 0x06000000
chaque ligne ou toutes les huit lignes. V19 conserve la VRAM initiale.
Pour 160, 20 et 1 dispatchs, chaque membre de la paire enregistre 320,
40 et 2 barrières de record_patches. V16 émet respectivement 160, 20 et
1 commandes de copie, V19 une seule, capture initiale comprise.
À un dispatch les deux parcours sont sans écriture intermédiaire.

Neuf tests réussis, aucun diagnostic de validation. Sur 9 360 trames
avec chauffe et validation, aucun écart de compteur, de somme en ticks
ou de couleur parmi les 38 400 pixels de chaque trame face à son oracle
logiciel. Les journaux V18 et V19 restent lisibles avec les mêmes médianes.

Écarts V16 moins V19 en µs. Médiane des douze médianes de 100 paires
par découpage, six séries par ordre de départ (updates puis updates-reverse
en alternance). Les deux dernières colonnes isolent le second intervalle GPU.

| Dispatchs | GPU avant | GPU après | Total mural | Après, V16 d’abord | Après, V19 d’abord |
|---|---:|---:|---:|---:|---:|
| 160 | +0,04 | +256,82 | +279,33 | +257,87 | +252,07 |
| 20 | 0,00 | +39,37 | +45,18 | +39,39 | +39,37 |
| 1 | 0,00 | −0,01 | +0,04 | −0,02 | 0,00 |

Après la marque, les médianes de série vont de +245,92 à +662,44 µs
à 160 dispatchs, de +39,00 à +96,78 à 20 et de −0,20 à +0,42 à un.
Le surcoût persiste dans les deux ordres sur ce banc. Il inclut les
transferts et leurs interactions avec le calcul et la synchronisation.
Pour distinguer l’effet des valeurs écrites, garder les mêmes copies
et réécrire la valeur initiale dans le témoin.

<a id="v21"></a>
## V21 — Valeurs variables ou constantes à copies identiques, 27 décembre 2026

memscan `fc81ea15` avec profilage local, m0boy local `b4c4baf2` inchangé.
Construction Linux V6 sur archive m0boy `4c71848e` avec
`for v in {1..10} {15..21}; do git apply "$P/v$v.patch"; done`.
Réapplication sur une seconde archive et comparaison de test_gba_mode3.c
réussies. Depuis build, P désigne tools/gba_profile et O output/gba-v21
en chemins absolus.

```sh
bash "$P/v19.sh" "$O" values
python3 -B "$P/v18.py" "$O" values
```

Mode 3 hors écran à 1× sur AMD Radeon Graphics (RADV REMBRANDT), tampon
réutilisé de type 5 (0xe, tas 0). Le témoin réécrit le demi-mot initial à
0x06000000 aux mêmes lignes que V16. La capture conserve chaque bloc marqué
même si sa valeur reste identique. Le banc vérifie la capture initiale,
puis pour chaque copie la ligne, les décalages source et destination,
la taille de 256 octets, le demi-mot attendu et les 254 octets inchangés.
Dans les deux parcours, 160, 20 ou 1 dispatchs donnent autant de commandes
de copie et 320, 40 ou 2 barrières. À un dispatch, aucune écriture.

Neuf tests réussis, aucun diagnostic de validation. Sur 9 360 trames
avec chauffe et validation, aucun écart de plage, de contenu transféré,
de compteur, de somme en ticks ou de couleur face aux 38 400 pixels de
l’oracle logiciel de chaque trame. L’analyse reproduit la médiane V20
à 160 dispatchs.

Écarts V16 moins témoin constant en µs, médiane des douze médianes de
100 paires par découpage. Six séries par ordre de départ (values et
values-reverse). Les dernières colonnes détaillent le second intervalle GPU.

| Dispatchs | GPU avant | GPU après | Total mural | Après, V16 d’abord | Après, témoin d’abord |
|---|---:|---:|---:|---:|---:|
| 160 | 0,00 | +1,20 | −0,889 | +1,562 | +0,510 |
| 20 | +0,01 | +0,01 | +0,027 | +0,010 | −0,030 |
| 1 | −0,01 | +0,03 | +0,278 | +0,010 | +0,040 |

Après la marque, les médianes de série vont de −51,26 à +25,15 µs
à 160 dispatchs, de −4,78 à +7,86 à 20 et de −0,34 à +0,44 à un.
Le signe varie entre séries. Ce banc ne montre pas de surcoût stable
lié aux valeurs. Il reste à mesurer le gain et le coût CPU d’un filtrage
des blocs marqués dont les octets sont inchangés.

<a id="v22"></a>
## V22 — Filtrer les blocs VRAM inchangés, 27 décembre 2026

memscan `fc81ea15` avec profilage local, m0boy local `b4c4baf2` inchangé.
Construction Linux V6 sur archive m0boy `4c71848e` avec
`for v in {1..10} {15..22}; do git apply "$P/v$v.patch"; done`.
Réapplication sur une seconde archive et comparaison des trois fichiers
réussies. Depuis build, P désigne tools/gba_profile et O output/gba-v22
en chemins absolus.

```sh
set -e
mkdir "$O"
for mode in same vary; do bash "$P/v19.sh" "$O/$mode" "$mode"; done
python3 -B "$P/v22.py" "$O"
```

Le banc active `filter_first_region` après invalidation sur une trame
sur deux. La capture complète initialise une copie des 96 Kio de VRAM
(région à l’adresse zéro). Ensuite `m0_vc_compare` compare chaque bloc
marqué de 256 octets et actualise cette copie en cas de changement.
Le reset désactive l’option. La rotation des tampons entre trames ne
garantit pas la continuité de cette copie. Limiter cet essai aux trames
avec capture initiale complète. Palette et OAM inchangées dans le code.

Mode 3 à 1× hors écran, AMD Radeon Graphics (RADV REMBRANDT), tampon
réutilisé de type 5 (0xe, tas 0). Deux passages des neuf tests réussis,
aucun diagnostic de validation. Sur 18 720 trames avec chauffe et validation,
aucun écart de plage, de contenu, de compteur, de somme en ticks ni de
couleur face aux 38 400 pixels de chaque oracle logiciel. Avec les valeurs
constantes (same), les 160 ou 20 copies et dispatchs tombent à un seul
de chaque, les 320 ou 40 barrières à deux. Avec les valeurs variables
(vary), tous les comptes restent identiques. Sans écriture, une copie,
un dispatch et deux barrières dans les deux campagnes.

Écarts en µs par trame, filtre actif moins inactif. Médianes des douze
médianes de 100 paires. Six séries par ordre, suffixe -reverse pour le
filtre inactif en premier. Capture = somme des 160 durées murales CPU
autour du hook de ligne (CLOCK_MONOTONIC, instrumentation comprise).
Cumul = capture + composition avec attente et relecture, calculé par
trame avant les médianes. Les intervalles GPU sont inclus dans la
composition. Les deux dernières colonnes donnent le cumul par ordre.

| Écriture | Période (lignes) | Capture | GPU avant | GPU après | Cumul | Actif d’abord | Inactif d’abord |
|---|---:|---:|---:|---:|---:|---:|---:|
| Constante | 1 | +2,91 | 0,00 | −781,00 | −866,01 | −864,52 | −870,02 |
| Constante | 8 | +2,85 | +0,02 | −89,03 | −96,24 | −94,33 | −100,95 |
| Aucune (same) | — | +2,73 | +0,02 | +0,01 | +2,39 | +0,79 | +3,46 |
| Variable | 1 | +7,29 | +0,03 | −0,26 | +7,69 | +7,69 | +10,23 |
| Variable | 8 | +4,49 | 0,00 | −0,06 | +5,09 | +5,63 | +3,89 |
| Aucune (vary) | — | +3,38 | +0,02 | −0,01 | +5,57 | +5,20 | +6,01 |

À valeur constante, toutes les séries gagnent sur le cumul (846,70 à
881,28 µs chaque ligne, 91,35 à 105,05 toutes les huit lignes). À valeur
variable, les écarts cumulés changent de signe entre séries. La capture
coûte davantage même sans écriture. Garder le filtre expérimental et
tester la comparaison directe avec les données déjà capturées.

<a id="v23"></a>
## V23 — Référencer les blocs déjà capturés, 27 décembre 2026

memscan `fc81ea15` avec profilage local, m0boy local `b4c4baf2` inchangé.
Construction Linux V6 sur archive m0boy `4c71848e` avec
`for v in {1..10} {15..23}; do git apply "$P/v$v.patch"; done`.
Réapplication sur une seconde archive et comparaison des quatre fichiers
réussies. Depuis build, P désigne tools/gba_profile et O output/gba-v23
en chemins absolus.

```sh
set -e
mkdir "$O"
for mode in same vary; do M0_VK_OFFSETS=1 bash "$P/v19.sh" "$O/$mode" "$mode"; done
python3 -B "$P/v22.py" "$O" offsets
# Depuis la racine de la seconde archive avec le CMakeLists.txt de V6
cmake -S . -B san -G Ninja -DCMAKE_C_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer"
ninja -C san test_gba_capture
ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1 san/targets/gba/runtime/test_gba_capture
```

V23 utilise les 1 536 premiers octets de shadow pour 384 décalages de
32 bits dans data. Chaque bloc marqué est comparé aux 256 octets de sa
dernière capture. Un changement met à jour le décalage après ajout réussi.
Cela évite de recopier 96 Kio dans shadow à chaque capture complète.
L’allocation commune reste inchangée. Comme en V22, le filtre est désactivé
au reset et suppose une capture initiale complète.

Le test de capture réécrit tous les blocs, force le déplacement du tampon
après croissance, vérifie la suppression des doublons puis modifie le
dernier octet. Il répète le scénario après invalidation avec un autre
contenu initial. Réussite sous ASan et UBSan, détection des fuites désactivée.

Même banc et agrégation que V22, mode 3 hors écran à 1× sur AMD Radeon
Graphics (RADV REMBRANDT), tampon réutilisé de type 5 (0xe, tas 0).
Deux passages des neuf tests réussis, aucun diagnostic de validation.
Sur 18 720 trames avec chauffe et validation, aucun écart de plage,
de contenu, de compteur, de somme en ticks ni de couleur sur les 38 400
pixels de chaque oracle. Les deux filtres produisent une copie, deux
barrières et un dispatch à valeur constante ou sans écriture. À valeur
variable, 160 ou 20 copies, 320 ou 40 barrières et 160 ou 20 dispatchs.

Écarts V23 moins V22 en µs. Cumul = capture et composition avec relecture.
Les deux dernières colonnes isolent le temps de capture par ordre de départ.

| Écriture | Période (lignes) | Capture | GPU avant | GPU après | Cumul | V23 d’abord | V22 d’abord |
|---|---:|---:|---:|---:|---:|---:|---:|
| Constante | 1 | −3,354 | +0,032 | +0,040 | −3,380 | −3,501 | −3,270 |
| Constante | 8 | −1,910 | −0,030 | 0,000 | −1,469 | −1,876 | −1,967 |
| Aucune (same) | — | −2,035 | −0,010 | 0,000 | −2,186 | −2,095 | −2,035 |
| Variable | 1 | −4,419 | +0,010 | +0,620 | −6,716 | −4,747 | −4,287 |
| Variable | 8 | −2,099 | +0,020 | −0,040 | −1,834 | −1,945 | −2,184 |
| Aucune (vary) | — | −1,906 | 0,000 | +0,020 | −1,444 | −1,837 | −1,932 |

Le temps médian de capture baisse dans les deux ordres pour chaque cas.
Le cumul change de signe entre séries dans les six cas. Par exemple,
à valeur variable chaque ligne, il va de −11,912 à +5,750 µs. Comparer
directement V23 au parcours sans filtre pour mesurer le coût résiduel.

<a id="v24"></a>
## V24 — V23 face au parcours sans filtre, 27 décembre 2026

memscan `fc81ea15` avec profilage local, m0boy local `b4c4baf2` inchangé.
Archive m0boy `4c71848e`, construction Linux de V6 en remplaçant la boucle
des patchs par celle ci-dessous. P désigne tools/gba_profile et O
output/gba-v24/isolated en chemins absolus.

```sh
set -e
for v in {1..10} {15..24}; do git apply "$P/v$v.patch"; done
# Après construction, depuis build
mkdir -p "$O"
for mode in same vary; do M0_VK_OFFSETS=direct bash "$P/v19.sh" "$O/$mode" "$mode"; done
python3 -B "$P/v22.py" "$O" direct
```

Le patch V24 ne change que le banc. Le mode direct alterne les filtres
2 et 0 à écritures identiques. Les modes antérieurs restent disponibles
et les journaux V22 et V23 ont été relus avec succès. Seule la série
Radeon isolée est retenue, après arrêt du banc logiciel llvmpipe.

Mode 3 hors écran à 1× sur AMD Radeon Graphics (RADV REMBRANDT).
Écarts V23 moins sans filtre en µs, médiane des douze médianes de
100 paires par cas. Le cumul additionne capture et composition avec
relecture avant calcul des écarts. Les deux dernières colonnes donnent
le cumul par ordre de départ, six séries chacune.

| Écriture | Période (lignes) | Capture | GPU avant | GPU après | Cumul | V23 d’abord | Sans filtre d’abord |
|---|---:|---:|---:|---:|---:|---:|---:|
| Constante | 1 | -4,948 | -1,290 | -1359,200 | -1646,109 | -1563,689 | -1943,068 |
| Constante | 8 | +0,926 | -0,140 | -311,350 | -321,859 | -327,907 | -319,832 |
| Aucune (same) | — | +0,770 | +0,050 | -0,030 | +2,593 | +2,593 | +2,065 |
| Variable | 1 | +3,289 | +0,050 | +4,918 | +19,802 | -0,251 | +27,940 |
| Variable | 8 | +1,820 | -0,060 | -0,440 | +1,311 | -0,405 | +5,956 |
| Aucune (vary) | — | +1,469 | -0,040 | -0,047 | +0,020 | +0,721 | -1,264 |

Les neuf tests passent deux fois. Aucun diagnostic de validation Vulkan.
Sur 18 720 trames, chauffe et validation comprises, aucun écart de couleur
sur les 38 400 pixels par trame ni de compteur ou de somme des intervalles.
À valeur constante, V23 ramène 160 ou 20 copies et dispatchs à un de chaque,
et 320 ou 40 barrières à deux. À valeur variable les compteurs restent
identiques entre parcours. Sans écriture, chacun effectue une copie, deux
barrières et un dispatch.

Le gain cumulé à valeur constante se retrouve dans les douze séries malgré
une forte dispersion (855 à 2 379 µs chaque ligne). À valeur variable,
le surcoût de capture persiste dans les deux ordres, mais le cumul change
de signe selon l’ordre. Sans écriture, les séries couvrent les deux signes.
Garder le filtre expérimental et mesurer ensuite des écritures mixtes.

<a id="v25"></a>
## V25 — Écritures mixtes sur un bloc VRAM, 27 décembre 2026

memscan `fc81ea15` avec profilage local, m0boy local `b4c4baf2` inchangé.
Archive m0boy `4c71848e`, construction Linux de V6 avec la boucle suivante.
P désigne tools/gba_profile et O output/gba-v25/verified en chemins absolus.

```sh
set -e
for v in {1..10} {15..25}; do git apply "$P/v$v.patch"; done
# Après construction, depuis build
mkdir -p "$O"
M0_VK_OFFSETS=direct bash "$P/v19.sh" "$O/mixed" mixed
python3 -B "$P/v22.py" "$O" mixed
```

Le banc réécrit le premier demi-mot de VRAM à l’identique puis le modifie,
en alternance. La dernière modification suit la dernière ligne visible.
Le premier essai divisait par zéro dans le calcul de la valeur attendue
sans écriture. Après correction, reprise complète et réapplication des
patchs sur une seconde archive avec source de test identique. Les journaux
V24 se relisent toujours en mode direct.

Mode 3 hors écran à 1× sur AMD Radeon Graphics (RADV REMBRANDT).
Écarts V23 moins sans filtre en µs, médiane des douze médianes de
100 paires. Cumul de capture et composition avec relecture calculé par
trame. Les deux dernières colonnes donnent ce cumul par ordre de départ.

| Période (lignes) | Capture | GPU avant | GPU après | Cumul | V23 d’abord | Sans filtre d’abord |
|---|---:|---:|---:|---:|---:|---:|
| 1 | +2,082 | 0,000 | −384,330 | −419,468 | −423,208 | −416,324 |
| 8 | +1,174 | 0,000 | −54,430 | −59,995 | −60,029 | −59,882 |
| Sans écriture | +0,687 | 0,000 | +0,020 | +1,176 | +0,746 | +1,650 |

Neuf tests réussis, aucun diagnostic de validation Vulkan. Sur 9 360 trames
avec chauffe et validation, aucun écart de plage, contenu, compteur ou
couleur sur les 38 400 pixels par trame. Les sommes des intervalles GPU
concordent à l’arrondi près. À période 1, copies et dispatchs passent
chacun de 160 à 80 et les barrières de 320 à 160. À période 8, ils passent
de 20 à 10 et les barrières de 40 à 20. Sans écriture, chaque parcours
produit une copie, un dispatch et deux barrières.

Malgré le surcoût de capture, les douze séries gagnent en cumul aux deux
périodes. Sans écriture, les écarts vont de −3,517 à +8,592 µs.
Cette scène synthétique à 50 % de redondance ne situe pas encore le seuil
de rentabilité du filtre.

<a id="v26"></a>
## V26 — Une écriture redondante sur quatre ou sur dix, 27 décembre 2026

memscan `fc81ea15` avec profilage local, m0boy local `b4c4baf2` inchangé.
Archive m0boy `4c71848e`, construction Linux de V6 avec la boucle suivante.
P désigne tools/gba_profile et O output/gba-v26 en chemins absolus.

```sh
set -e
for v in {1..10} {15..26}; do git apply "$P/v$v.patch"; done
# Après construction, depuis build
mkdir -p "$O"
for mode in quarter tenth; do M0_VK_OFFSETS=direct bash "$P/v19.sh" "$O/$mode" "$mode"; done
python3 -B "$P/v22.py" "$O" rates
```

Le banc réécrit à l’identique le premier demi-mot de VRAM au début de
chaque groupe de quatre ou dix écritures. Les autres écritures le modifient.
La dernière suit la dernière ligne visible. Le contrôle des plages tient
compte des intervalles irréguliers entre modifications. Réapplication sur
une seconde archive avec source de test identique et relecture des journaux
V22 à V25 réussies.

Mode 3 hors écran à 1× sur AMD Radeon Graphics (RADV REMBRANDT).
Écarts V23 moins sans filtre en µs, médiane des douze médianes de
100 paires. Cumul de capture et composition avec relecture calculé par
trame. Les deux dernières colonnes donnent ce cumul par ordre de départ.

| Série | Période (lignes) | Capture | GPU avant | GPU après | Cumul | V23 d’abord | Sans filtre d’abord |
|---|---:|---:|---:|---:|---:|---:|---:|
| 25 % | 1 | +1,989 | −0,030 | −202,640 | −217,839 | −217,573 | −217,839 |
| 25 % | 8 | +1,054 | +0,040 | −34,240 | −38,038 | −36,576 | −38,855 |
| 25 % | Sans écriture | +0,744 | 0,000 | −0,010 | +0,786 | +0,006 | +1,290 |
| 10 % | 1 | +4,753 | −0,010 | −96,540 | −102,023 | −97,273 | −102,174 |
| 10 % | 8 | +1,134 | −0,030 | −16,700 | −17,132 | −20,162 | −16,080 |
| 10 % | Sans écriture | +0,712 | −0,020 | −0,010 | +0,581 | +0,422 | +0,581 |

Les neuf tests passent deux fois. Aucun diagnostic de validation Vulkan.
Sur 18 720 trames avec chauffe et validation, aucun écart de plage,
contenu, compteur ou couleur sur les 38 400 pixels par trame. Les sommes
des intervalles GPU concordent à l’arrondi près. À période 1, copies et
dispatchs passent chacun de 160 à 120 ou 144 selon le taux (25 ou 10 %).
À période 8, ils passent de 20 à 15 ou 18. Deux barrières par copie,
une seule copie sans écriture.

Les douze séries gagnent en cumul dans les quatre cas avec écritures.
À 10 % chaque ligne, le surcoût médian de capture dépend fortement de
l’ordre (+10,748 µs V23 en premier, +1,972 µs en second). Le cumul reste
favorable dans les deux ordres. Sans écriture, les écarts changent de signe
entre séries. Le seuil reste à préciser sur cette scène synthétique.

<a id="v27"></a>
## V27 — Zéro ou une écriture redondante par trame, 27 décembre 2026

memscan `fc81ea15` avec profilage local, m0boy local `b4c4baf2` inchangé.
Archive m0boy `4c71848e`, construction Linux de V6 avec la boucle suivante.
P désigne tools/gba_profile et O output/gba-v27 en chemins absolus.

```sh
set -e
for v in {1..10} {15..27}; do git apply "$P/v$v.patch"; done
# Après construction, depuis build
mkdir -p "$O"
for mode in vary single; do M0_VK_OFFSETS=direct bash "$P/v19.sh" "$O/$mode" "$mode"; done
python3 -B "$P/v22.py" "$O" single
```

Le patch V27 ajoute le mode `single` au banc. La première écriture de
chaque trame réécrit à l’identique le premier demi-mot de VRAM, sur le
même bloc que les écritures suivantes ; toutes les autres modifient la
valeur. Le mode `vary` conserve zéro écriture redondante. Le filtre V23
supprime une copie par trame en mode `single`, aux périodes 1 et 8. Le
script `v22.py` reconnaît le motif `-1` et relit toujours V22 à V26.
Réapplication sur une seconde archive avec source de test identique.

Mode 3 hors écran à 1× sur AMD Radeon Graphics (RADV REMBRANDT).
Écarts V23 moins sans filtre en µs, médiane des douze médianes de
100 paires. Cumul de capture et composition avec relecture calculé par
trame. Les deux dernières colonnes donnent ce cumul par ordre de départ.

| Écriture | Période (lignes) | Capture | GPU avant | GPU après | Cumul | V23 d’abord | Sans filtre d’abord |
|---|---:|---:|---:|---:|---:|---:|---:|
| Aucune (`vary`) | 1 | +1,750 | −0,010 | −0,190 | +5,563 | +3,121 | +6,934 |
| Aucune (`vary`) | 8 | +0,991 | 0,000 | +0,010 | +1,464 | +2,568 | −3,056 |
| Aucune, sans écriture | — | +0,732 | 0,000 | +0,030 | +1,050 | +2,049 | +0,080 |
| Une (`single`) | 1 | +4,466 | 0,000 | −16,760 | −12,766 | −5,800 | −16,520 |
| Une (`single`) | 8 | +0,956 | 0,000 | −12,410 | −11,305 | −9,003 | −12,096 |
| Une, sans écriture | — | +0,780 | −0,040 | −0,040 | +1,140 | +2,531 | −0,607 |

Les neuf tests passent deux fois. Aucun diagnostic de validation Vulkan.
Sur 18 720 trames avec chauffe et validation, aucun écart de plage,
contenu, compteur ou couleur sur les 38 400 pixels par trame. Les sommes
des intervalles GPU concordent à l’arrondi près. Au mode `single` à
période 1, copies et dispatchs passent chacun de 160 à 159 et les
barrières de 320 à 318. À période 8, ils passent de 20 à 19 et les
barrières de 40 à 38. Au mode `vary` ou sans écriture, les compteurs
restent identiques entre parcours ; sans écriture, une copie, un dispatch
et deux barrières pour chacun.

Sans écriture redondante, la capture alourdit le cumul (+5,563 µs à
période 1, +1,464 µs à période 8) et le signe varie selon l’ordre sans
écriture. Avec une seule écriture redondante par trame, les douze séries
gagnent en cumul aux deux périodes (bornes −22,307 à −0,569 µs à période 1
et −16,309 à −5,099 µs à période 8). À période 1, le surcoût de capture
dépend fortement de l’ordre (+10,087 µs V23 en premier, +1,686 µs en
second), mais la disparition d’une copie, d’un dispatch et de deux
barrières réduit le GPU après de 16,760 µs en médiane. Le seuil de
rentabilité du filtre est donc inférieur à une écriture redondante par
trame sur cette scène synthétique, aux deux périodes. Garder SDL par
défaut et le filtrage expérimental jusqu’à la mesure sur scènes réelles.

<a id="v28"></a>
## V28 — Filtrage sur les scènes réelles du profil V5, 27 décembre 2026

memscan `fc81ea15` avec profilage local, m0boy `4c71848e` extrait à part
mais dépôt de travail laissé à `b4c4baf2`. Construction complète de
`m0recomp` avec V1 à V10 puis V15 à V28, puis trois exports PC du profil V5
(`--target pc`) avec `M0_GBA_VULKAN=ON` par défaut. Le patch
[V28](../../../tools/gba_profile/v28.patch) ajoute l’option expérimentale
`M0_GBA_FILTER=shadow` à `gba_play.c` : elle réarme à chaque trame le
filtre ombre V22, dont la copie de référence persiste entre trames. Le
filtre par décalages V23 du banc ne convient pas ici sans invalidation,
car ses décalages pointent dans `data`, remis à zéro après chaque
composition.

Le banc [v28.py](../../../tools/gba_profile/v28.py) instrumente une copie
jetable de chaque projet exporté : durée du hook de capture côté CPU,
temps machine, composition et présentation, intervalles GPU avant/après
le premier dispatch, octets, plages, copies, barrières et dispatchs.
L’ordre alterne les modes inactif et actif ; chaque série dure 900 trames,
60 de chauffe écartées.

```sh
set -e
P=$PWD/tools/gba_profile
D=$(mktemp -d)
git -C ../m0boy archive 4c71848e | tar -x -C "$D"
cd "$D"
for v in {1..10} {15..28}; do git apply "$P/v$v.patch"; done
cmake -S . -B build -G Ninja -DBUILD_GUI=OFF -DBUILD_LTO=OFF -DBUILD_TESTS=OFF
ninja -C build -j6 m0recomp
# Trois exports --target pc, puis pour chacun :
python3 -B "$P/v28.py" instrument "$projet"
cmake -G Ninja -S "$projet" -B "$projet/build" -DCMAKE_C_COMPILER=clang
ninja -C "$projet/build" -j6
# CHECK=1 compare les pixels logiciels, les registres, pas, IRQ, DMA,
# audio et pixels ; M0_GBA_FILTER=shadow active le filtre.
```

Mode hors écran à 1× sur AMD Radeon Graphics (RADV REMBRANDT), trois
scènes du profil V5 : Super Mario Advance 2, A Link to the Past et
Fushigi no Boushi. Écarts filtre actif moins inactif en µs par trame,
médianes des quatre paires de 840 trames mesurées. Cumul = murale de la
trame et attente de présentation.

| Scène | Capture | GPU avant | GPU après | Cumul | Actif en premier | Inactif en premier |
|---|---:|---:|---:|---:|---:|---:|
| Super Mario Advance 2 | +0,405 | −0,860 | −0,030 | −10,713 | −1,641 | −46,029 |
| A Link to the Past | −0,254 | 0,000 | −0,040 | +3,644 | +9,126 | −0,478 |
| Fushigi no Boushi | −0,247 | 0,000 | +0,020 | +0,659 | −5,012 | +6,370 |

Les contrôles `CHECK=1` sur 900 trames par scène et par mode sont
identiques octet pour octet entre filtre inactif et actif, y compris la
comparaison de chaque image GPU aux 38 400 pixels logiciels. Aucun écart
de registres, pas, IRQ, DMA, audio ou pixels ; aucune sortie de
validation Vulkan. Les intervalles GPU avant et après restent au niveau
du bruit. Sur les scènes réelles, aucune copie, barrière ou dispatch
n’est supprimé : le filtre ne retire qu’une plage de 256 octets sur
Super Mario Advance 2 en médiane, et rien sur les deux autres scènes.

La capture mesurée ne baisse pas de façon stable, et le cumul change de
signe sauf sur Super Mario Advance 2 où son écart est dominé par la
dispersion d’ordre (−46,029 à −1,641 µs). Le filtrage n’est donc pas
activé pour la lecture réelle : il reste une option expérimentale du banc
synthétique. SDL reste le défaut. Le gain V27 venait de la suppression de
copies et de dispatchs dans une scène synthétique où chaque bloc réécrit
la même valeur ; les jeux du profil V5 écrivent des valeurs qui changent
ou ne touchent presque pas le même bloc.

<a id="v29"></a>
## V29 — Conversion de `gba_play.c` et durée par trame, 27 décembre 2026

memscan `fc81ea15` avec profilage local, m0boy `4c71848e` extrait à part.
Projet PC généré avec V1 à V10 puis V15 à V28, Super Mario Advance 2,
rendu logiciel SDL sans Vulkan (`M0_GBA_VULKAN=OFF`), sortie sans écran
(`SDL_VIDEODRIVER=dummy`), 600 trames, 60 de chauffe écartées. Le script
[v29.py](../../../tools/gba_profile/v29.py) instrumente une copie jetable
de `gba_play.c` autour de la conversion BGR555 vers XRGB1555, de la
présentation et de la trame complète. Une copie normale reçoit seulement
`pc.fast = 1` après la même boucle d’événements pour ne pas être rythmée
par l’attente 60 Hz.

```sh
set -e
O=$PWD/output/gba-v29
cp -r output/gba-v28/projects/e0 "$O/normal"
cp -r output/gba-v28/projects/e0 "$O/probe"
python3 -B "$P/v29.py" instrument "$O/probe"
# pc.fast = 1 dans la copie normale, puis deux constructions :
cmake -G Ninja -S "$projet" -B "$projet/build" -DCMAKE_C_COMPILER=clang \
    -DCMAKE_BUILD_TYPE=Release -DM0_GBA_VULKAN=OFF
ninja -C "$projet/build" -j6
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy ./probe/build/m0_gba \
    probe/app/game.gba --play --video sdl --frames 600 --save /tmp/v29.sav \
    --ppm probe.ppm > probe.log
```

Médianes par trame en µs sur les 540 trames mesurées :

| Poste | Médiane |
|---|---:|
| Conversion BGR555 → XRGB1555 | 4,008 |
| Présentation SDL | 0,952 |
| CPU de la trame | 2 662,498 |
| Durée murale de la trame | 2 680,092 |

La conversion représente 0,15 % de la trame murale et la présentation
0,04 % ; le rendu logiciel et l’exécution de la machine dominent. La
comparaison à la copie normale donne des sorties identiques au pixel près
sur l’image PPM finale et la même ligne d’état (`steps=48 002 233`,
`state=164873d74be7e456`, images et son identiques). `perf stat -r 5 -e
instructions:u` sur 600 trames donne 19 082 811 853 instructions pour la
copie normale et 19 087 743 963 pour la copie instrumentée, soit
+4 932 110 instructions (+0,026 %), sondes d’horloge et impressions
comprises. Aucun poste vidéo logiciel ne justifie une nouvelle optimisation
sur ce corpus : la conversion et la présentation sont négligeables, et le
reste est le PPU et la machine.

<a id="v30"></a>
## V30 — Listes de sprites, cache de tuiles et SIMD, 27 décembre 2026

memscan `fc81ea15` avec profilage local, m0boy `4c71848e` extrait à part.
Le patch [V30](../../../tools/gba_profile/v30.patch) ajoute trois variantes
compile-time à `gba_ppu.c` et les crochets de version dans `gba_bus.c` :
`GBA_PPU_ACTIVE_LIST` construit une liste de sprites couvrant chaque ligne
à partir de l’OAM, invalidée sur écriture OAM ; `GBA_PPU_TILE_CACHE` garde
1024 rangées de tuiles décodées avec version par bloc VRAM et palette ;
`GBA_PPU_SIMD` vectorise les recouvrements de `cover` en SSE2. Le banc
`gba_video_bench` signale les écritures directes de son OAM, de sa VRAM et
de sa palette. Les trois variantes sont compilées avec Clang 23.1.1
Release, `-O3 -march=x86-64-v3`, sur les 600 trames de la scène riche du
banc ; `check` vaut 2 157 124 992 sur les quatre constructions, ce qui
vérifie les 38 400 pixels de chaque trame sans divergence.

```sh
set -e
cd "$D"   # archive 4c71848e avec V1 à V10, V15 à V28 puis v30.patch
for var in BASE ACTIVE_LIST TILE_CACHE SIMD; do
  flags=()
  [ "$var" = BASE ] || flags=(-DCMAKE_C_FLAGS="-DGBA_PPU_$var")
  cmake -S . -B "build-$(echo "$var" | tr A-Z a-z)" -G Ninja \
    -DBUILD_GUI=OFF -DBUILD_LTO=OFF -DBUILD_TESTS=OFF \
    -DCMAKE_C_COMPILER=clang -DCMAKE_BUILD_TYPE=Release "${flags[@]}"
  ninja -C "build-$(echo "$var" | tr A-Z a-z)" -j6 gba_video_bench
  LC_ALL=C perf stat -r 3 -e instructions:u -x, \
    "build-$(echo "$var" | tr A-Z a-z)/bin/gba_video_bench" soft 600
done
```

| Variante | Instructions utilisateur (600 trames) | Écart vs base | Départ par trame |
|---|---:|---:|---:|
| Base | 4 546 991 829 | — | 7 578 320 |
| Listes de sprites actives | 4 544 787 170 | −2 204 659 (−0,048 %) | 7 574 645 |
| Cache de rangées de tuiles | 5 780 445 269 | +1 233 453 440 (+27,13 %) | 9 634 075 |
| Recouvrement SIMD SSE2 | 4 503 753 547 | −43 238 282 (−0,951 %) | 7 506 256 |

Les listes actives ne gagnent que 0,048 % sur ce corpus et ajoutent deux
crochets par écriture vidéo ; elles restent disponibles sous macro, pas
en défaut. Le cache de rangées de tuiles augmente le coût de 27 % quand
la scène anime tuiles et palette : chaque défaut de cache relit et
recalcule plus qu’il n’économise ; il est rejeté. Le recouvrement SIMD
réduit le coût de 0,951 % avec un résultat identique ; il reste sous
macro expérimentale car il ne concerne que l’architecture x86-64 et
n’est pas activé par défaut. Aucune variante n’est retenue dans le
chemin par défaut sans mesure sur les scènes réelles.

<a id="v31"></a>
## V31 — File circulaire de trames dans le backend Vulkan, 27 décembre 2026

memscan `fc81ea15` avec profilage local, m0boy `4c71848e` extrait à part.
Le patch [V31](../../../tools/gba_profile/v31.patch) remplace l’unique
jeu de ressources du backend commun par deux emplacements (`M0_VK_RING =
2`). Chaque emplacement possède son tampon de registres, son tampon de
transfert, son ensemble de descripteurs, sa commande et sa clôture ; la
VRAM et l’image restent partagées. Une sémaphore binaire par emplacement
ordonne les soumissions GPU successives (la suivante attend la
précédente avant de toucher la VRAM partagée), tandis que le CPU n’attend
que pour recycler un emplacement, acquérir une image de swapchain ou
relire une image. Chaque trame reste une soumission unique avec les
barrières explicites transfert → calcul → présentation ; la commande
auxiliaire de relecture et de téléversement ne partage plus la clôture
des trames. Un test `gba_ring` soumet sept trames sans attente puis
compare les 38 400 pixels de la dernière ; les dix tests passent.

```sh
set -e
# Archive 4c71848e avec V1 à V10, V15 à V28, v30.patch puis v31.patch
ninja -C build -j6
ctest --test-dir build --output-on-failure
# Export PC Super Mario Advance 2 régénéré avec ce runtime
cmake -G Ninja -S e0 -B e0/build -DCMAKE_C_COMPILER=clang
ninja -C e0/build -j6
SDL_VIDEODRIVER=dummy e0/build/m0_gba e0/app/game.gba --play \
    --video vulkan --frames 300 --save /tmp/v31.sav --ppm vk.ppm
SDL_VIDEODRIVER=dummy e0/build/m0_gba e0/app/game.gba --play \
    --video sdl --frames 300 --save /tmp/sdl.sav --ppm sdl.ppm
cmp vk.ppm sdl.ppm
```

Sur AMD Radeon Graphics (RADV REMBRANDT), les dix tests passent et la
couche de validation Vulkan ne signale rien sur le test de file, le test
vidéo à 1× et le mode 3 à 2×. Les 300 trames de l’export Super Mario
Advance 2 donnent la même image PPM entre Vulkan et SDL, les mêmes
22 670 535 pas, le même état `76b4d337a2fb7d72` et les mêmes images et
son que M1 ; aucun diagnostic de validation sur ces 300 trames. Le CPU
ne fait qu’une soumission par trame sans attente GPU par ligne ; la
synchronisation GPU reste sérialisée pour préserver la VRAM incrémentale
partagée. L’attente de clôture reste possible pour les tests et la
relecture, jamais dans la lecture normale.

<a id="v32"></a>
## V32 — Choix logiciel, Vulkan et comparaison dans deepeel, 27 décembre 2026

memscan `fc81ea15` avec profilage local, m0boy `4c71848e` extrait à part.
Le dépôt m0boy local reste à `b4c4baf2` ; les sources vidéo GBA patchees
(V1 à V10, V15 à V28, V30, V31 et [V32](../../../tools/gba_profile/v32.patch))
sont copiées dans `src/mach/gba_video/` pour que deepeel compile son
runtime GBA avec `GBA_VIDEO_CAPTURE=1` et le compositeur commun. Le patch
V32 ajoute le compteur de lignes logicielles, le crochet de fin avec le
bus et l’attachement de capture par bus (plusieurs machines/workers).
CMake expose `BUILD_GBA_VULKAN` (actif par défaut si Vulkan et
`glslangValidator` sont trouvés) et précompile `m0_present` et
`gba_ppu.comp` ; sans Vulkan le projet compile toujours le runtime GBA
logiciel.

`deepeel gba explore` accepte `--video soft|vulkan|compare` (ou
`DEEPEEL_GBA_VIDEO`), avec `soft` par défaut. Le rapport ajoute :

```text
gba: video soft, 0 GPU frames, 1600 software compositor lines, 0 mismatches, 0 dropped, 0 invalidations
gba: video vulkan, 10 GPU frames, 0 software compositor lines, 0 mismatches, 0 dropped, 1 invalidations
gba: video compare, 10 GPU frames, 1600 software compositor lines, 0 mismatches, 0 dropped, 1 invalidations
```

Le mode `vulkan` seul ne compte aucune ligne du compositeur logiciel ; le
mode `compare` dessine le logiciel en parallèle et compare les 38 400
pixels relus. Sur `fix_gba_video.gba` et le film `idle.bk2` (24 trames)
en `--replay-only`, les trames 5 et 10 donnent un PPM identique au pixel
près entre les trois modes, et la carte de code (`map.txt`) est identique.
Avec un pilote Vulkan forcé absent, deepeel écrit `gba: video Vulkan
unavailable (no usable compositor device); using software`, revient au
logiciel et le rapport indique `video soft`. Le lecteur PC m0boy garde
déjà `--video sdl|vulkan` et SDL par défaut (V5). La capture est
suspendue pendant les sondes d’événement transitoires ; une exploration
sans `--replay-only` peut donc ne pas produire de trame GPU complète tant
qu’une trame complète du chemin courant n’est pas disponible.

<a id="v33"></a>
## V33 — Ressources vidéo hors état et reprise de fork, 27 décembre 2026

Les ressources du pilote (`M0VCapture`, `M0Vk`, génération, compteurs,
trame pleine en attente) vivent dans `Gba`, hors du `GbaBus` sauvegardé,
des identifiants de pages et des hachages de couverture. `gba_restore`
et les reprises de fourche appellent `video_invalidate` : la génération
augmente, les soumissions en vol sont attendues, la file de captures et
les images de l’ancien chemin sont écartées, et `video_need_full` impose
une capture complète à la ligne 0 de la première trame complète. Le
crochet de ligne force l’invalidation de la capture si une sonde a laissé
`full=0`, et `gba_render` renvoie 0 tant que `video_need_full` est actif,
ce qui évite de présenter le préfixe ou l’image de l’ancien chemin. Les
sondes d’événement internes (`video_probe`) suspendent la capture et
n’invalident pas le chemin courant. Le test `gba_video_choice` vérifie
que les en-têtes d’instantanés `s5.state`/`s10.state` et les
resauvegardes `--from-state --resave` restent identiques entre
logiciel, Vulkan et comparaison, hors pointeurs d’hôte (ASLR) et table
de pages locale. Le renommage du hachage statique de `ws_machine.c`
(`ws_machine_state_hash`) évite une collision de compilation avec le
déclencheur m0boy courant, sans changement fonctionnel. `ctest` passe :
`core_gba`, `gba_video_choice`, `gba_regs_parity`, `gba_native_check` et
`gba_live_native` (5 sur 5).

<a id="v34"></a>
## V34 — Corpus synthétique et diagnostics, 27 décembre 2026

`tests/fixtures/gba.py` génère `fix_gba_video.gba` dans le répertoire de
construction : image mode 3 copiée par DMA3, gestionnaire IRQ HBlank qui
réécrit VRAM[0] et la palette à chaque ligne, et boucle dépendant du
pavé pour les fourches et reprises. Les tests m0boy V1 à V31 couvrent
aussi les modes 0 à 5, changements de page, écritures HBlank, DMA,
fenêtres croisées, mélange, limites de sprites et reprise de fourche. Le
test [gba_video_choice.py](../../../tests/gba_video_choice.py) rejoue le
film de 24 trames sur cette fixture en `soft`, `vulkan` et `compare` :
zéro écart de pixel à 1×, PPM et carte de code identiques, en-têtes
d’instantanés identiques, `resave` identique, repli explicite sans GPU.
En cas d’écart, le mode `compare` écrit la trame, la ligne, x, les
couleurs logicielle et Vulkan, les 40 mots de registres de la ligne, le
nombre d’octets et les plages `[line=… dst=… size=…]` appliquées jusqu’à
cette ligne. Un test d’injection (`DEEPEEL_GBA_VIDEO_INJECT=1`) vérifie
ce format sans masquer le comportement normal.

```sh
python3 -B tests/gba_video_choice.py build/deepeel build/tests
ctest --test-dir build -R '^(core_gba|gba_video_choice|gba_regs_parity|gba_native_check|gba_live_native)$' --output-on-failure
```

<a id="v35"></a>
## V35 — Décision du défaut vidéo, 27 décembre 2026

Décision : **garder SDL par défaut et Vulkan explicite** dans le lecteur
PC (`--video sdl|vulkan`) et dans deepeel (`--video soft` par défaut,
`vulkan` et `compare` explicites). V5 a mesuré un p95 présenté dégradé
sur deux scènes face au logiciel présenté, et V13 à V15 attribuent la
hausse au temps GPU après le premier dispatch. Les mesures V28 à V31 ne
montrent pas de gain suffisant pour renverser ce choix : le filtre réel
ne retire aucune copie/barrière/dispatch (V28), la conversion et la
présentation pèsent moins de 0,2 % de la trame (V29), le cache de
tuiles est rejeté (+27 %) et le SIMD ne gagne que 0,95 % (V30). Le coût
dominant reste la composition GPU et l’attente de présentation sur les
trames lentes ; le portage Vulkan reste donc une option validée et non
le défaut. Tous les jalons V1 à V35 du plan GBA sont démontrés.

<a id="audit-27-12"></a>
## Audit GBA/GP32 et plan permanent, 27 décembre 2026

Audit complet de l'état GBA/GP32 (dépôts, code, tests, limites) et mise en
place du [contexte permanent commun](../gp32/PLAN.fr.md#contexte-permanent),
avec les preuves détaillées dans le
[journal GP32](../gp32/JOURNAL.fr.md#audit-gbagp32-et-contexte-permanent-27-décembre-2026).

- Les jalons V1–V35 sont démontrés localement mais restent non commités dans
  l'arbre de travail memscan (`master` `6679269b`, 8 commits d'avance et 102
  de retard sur `origin/master` `83103eea`). Le checkout m0boy reste à
  `b4c4baf2` (202 commits de retard sur `origin/main`), sans les corrections
  GP32 j58–j59 ni la vidéo GBA amont V1–V5.
- Contrôles du jour : 9/9 tests GBA/GP32/ARM (`arm_isa`, `core_gp32`,
  `core_gba`, `gba_video_choice`, `gp32_regs_parity`, `gba_regs_parity`,
  `arm_poll`, `gba_native_check`, `gba_live_native`) et `core_outputs` ;
  `gp32_direct`/`gp32_waits` 2/2 contre `m0boy b4c4baf2`.
- Limites : capture GPU GBA mono-machine (`--jobs 1`) ; `gba_regs_parity`
  compare encore au `gba_bus.c` de m0boy et non à `src/mach/gba_video/` ;
  runtime GBA dédoublonné à replier dans m0boy.
- Prochaine action : réconcilier les dépôts (étape A du contexte permanent),
  puis étape 3 du portage ARM.

<a id="etapes-ab-port-arm"></a>
## Étapes A et B — réconciliation et mode port ARM, 27 décembre 2026

- Réconciliation (`cf1dd374`, `f82b56de`) : `origin/master` fusionné, m0boy
  `main` à jour sur `origin/main` `c4716c7e`, patches V1–V32 dans m0boy
  (`59752549`, `699d0433`), copie vendoriée supprimée ; `gba_regs_parity`
  compare désormais le vrai `gba_bus.c`. Détail partagé dans le
  [journal GP32](../gp32/JOURNAL.fr.md#étapes-a-et-b--réconciliation-et-premier-mode-port-arm-27-décembre-2026).
- Mode port `M0_ARM_PORT` (`--gba-port`) : C généré sans `gba_idle`, sans
  avance de fetch, sans `gba_rom_run` ; attentes Thumb invariantes avancées
  au prochain événement (`gba_port_wait`), soupape `gba_port_backedge` à 4096
  retours. `test_gba_waits.py` vérifie les modes ARM et Thumb portés (images
  et son identiques au fidèle, état/pas différents) ; les 11 tests GBA m0boy
  et les 10 tests ciblés deepeel passent. Limites : attentes ARM/itérées et
  synchronisation HBlank/VBlank par défaut restant à porter.

<a id="etape-3-port-arm"></a>
## Étape 3 — attentes ARM/itérées portées et validation (27 décembre 2026)

- m0boy `3becc9b7` : le C GBA généré en `--gba-port` / `M0_ARM_PORT` porte
  les attentes ARM (`arm_poll` demi-mot/mot/octet) et les boucles itérées
  Thumb/ARM en C sans fetch, avec `gba_port_wait`/`gba_port_sample` et une
  soupape `gba_port_backedge` (4096 retours sans horloge) partagée par
  bus/temps entre boucles imbriquées.
- memscan `be93c3e5` : `test_gba_waits.py` vérifie les modes ARM et Thumb
  portés, l'absence de débit de cycles (`gba_idle`, `g->now +=`,
  `gba_advance`, `gba_rom_run`) et la présence des appels portés ; images et
  son restent identiques au fidèle. Rejeu : rc=0 ; les 11 tests GBA m0boy et
  les 10 tests ciblés deepeel passent. Détail GP32 et limites de la
  coalescence d'IRQ (j59 diverge à la trame 1810) dans le
  [journal GP32](../gp32/JOURNAL.fr.md#étape-3--attentes-portées-et-validations-longues-27-décembre-2026).
- Limites GBA restantes : attentes en RAM sur le chemin traduit ordinaire ;
  synchronisation HBlank/VBlank par le prochain événement matériel, sans
  ordonnanceur de ligne dédié. Prochaine action : étape 4 du portage ARM
  (adresses constantes, périphériques et DMA directs).


<a id="etape-4-port-arm"></a>
## Étape 4 — adresses constantes et périphériques directs (27 décembre 2026)

- m0boy `197205c1` : en `--gba-port`/`M0_ARM_PORT`, propagation des constantes
  ARM/Thumb (littéraux PC dans l'image compris) et spécialisation des accès
  simples à adresse constante par `gba_fixed_access` : EWRAM/IWRAM directs,
  `gba_io_access` pour les registres IO (mêmes effets de lecture et DMA
  immédiat/différé/fin/IRQ), `gba_video_access` pour palette/VRAM/OAM
  (miroirs, trous bitmap, marques de capture) ; ROM, sauvegardes et cas
  dynamiques reviennent au bus fidèle. Garde sur le registre de base et
  repli générique si la valeur a changé. Le mode fidèle par défaut est
  inchangé (aucun chemin direct émis).
- memscan `55342087` : `test_gba_waits.py` vérifie le C généré (ARM
  VCOUNT/WAITCNT et Thumb IWRAM) et les images/son portés ; nouveau test
  m0boy `gba_fixed` pour largeurs, alignement, miroirs, effets de lecture et
  DMA immédiat/HBlank/VBlank/IRQ. Rejeu : 20/20 tests m0boy ciblés (dont 12
  GBA), 10/10 tests memscan ciblés, scripts rc=0. Détail GP32 et limites dans
  le [journal GP32](../gp32/JOURNAL.fr.md#étape-4--adresses-constantes-périphériques-directs-et-dma-27-décembre-2026).
- Limites : propagation linéaire, pas de spécialisation LDM/STM, accès directs
  seulement en mode port et pour des transferts simples alignés. Prochaine
  action : étape 5 du portage ARM (fonctions C, registres locaux, appels
  directs).


<a id="etape-5-port-arm"></a>
## Étape 5 — fonctions C, registres locaux et appels directs (27 décembre 2026)

- m0boy `c7896789` : en `--gba-port`, les cibles de `BL` ARM et de paires `BL`
  Thumb deviennent des fonctions C feuilles (`m0_gba_func_arm/thumb_*`) à
  registres locaux, matérialisés aux retours/événements/exceptions ; les sites
  d'appel émettent un appel C direct gardé par les mots de code (ROM ou
  RAM/BIOS GBA) et l'état (T, attention), avec repli sur l'aiguilleur résiduel
  si le code ou la garde change. Les fonctions non feuilles (appels internes,
  boucles, indirects, `LDM/STM`, MUL, SWI, coprocesseur) restent à l'aiguilleur.
- memscan `780982d2` : fixtures GBA `func.gba` (BL ARM), `tfunc.gba` (BL Thumb)
  et `guard.gba` (fonction IWRAM copiée, rappelée après modification du premier
  mot : garde rejetée, variante exécutée par l'aiguilleur), comparaison des
  IWRAM fidèle/port ; `test_waits.py`/`port_exits.c` couvrent ARM/Thumb GP32,
  garde et repli. Résultats : 20/20 tests m0boy ciblés, 10/10 memscan,
  `test_gba_waits.py` et `test_waits.py` rc=0. Détail GP32 et limites :
  [journal GP32](../gp32/JOURNAL.fr.md#étape-5--fonctions-c-registres-locaux-et-appels-directs-27-décembre-2026).
- Prochaine action : étape 6 du portage ARM (validation élargie, mesures et
  limites restantes).


<a id="etape-6-port-arm"></a>
## Étape 6 — validation complète et coût hôte (27 décembre 2026)

- Fixtures port GBA : `test_waits.py` et `test_gba_waits.py` rc=0 ; `func`,
  `tfunc`, `guard` (IWRAM modifié) gardent des IWRAM identiques au fidèle et
  les sorties images/son concordent ; `gba_video_choice.py` : `gba video
  choice: ok` (soft/Vulkan/compare sans écart), `gba_fixed` couvre DMA et
  périphériques directs. Fixture vidéo `fix_gba_video.gba` (en-tête temporaire
  pour `m0_gba`) rejouée 24 trames en `--gba-port` : son identique, trames PPM
  2–24 identiques, seule la trame 1 diffère de 33 octets (11 pixels),
  `585 299` pas port contre `338 202` fidèle, `interpreted=0` ; coût hôte
  `243 234 483` instructions en `0,0218 s` contre `153 176 591` en
  `0,0169 s` (`perf stat -e instructions:u`).
- GP32 (j58/j59 + `Dyhard` + `Dungeon and Guarder`, mesures et limites) :
  voir le [journal GP32](../gp32/JOURNAL.fr.md#étape-6--validation-complète-et-coût-hôte-27-décembre-2026).
- Limites restantes : pas de fixture GBA d'écriture de sauvegarde persistante
  en port ; trame d'amorçage de la fixture vidéo ; réduction du coût ARM
  restante ; backlog vidéo V23/HD/capture GPU inchangé.


<a id="etape-7-port-arm"></a>
## Étape 7 — fonctions étendues, fixtures et mesures (27 décembre 2026)

- m0boy `86d78b47` : en `--gba-port`/`M0_ARM_PORT`, les fonctions formées
  ARM/Thumb acceptent désormais les appels directs internes, les boucles
  rétroactives bornées, les multiplications, les `LDM/STM`, les retours par
  `POP {…,pc}` et les transferts conditionnels ; les appels internes gardent
  code et état et retombent sur l'aiguilleur en cas de garde/budget en échec.
  Les formes non modélisées restent sur l'aiguilleur.
- memscan `530c41ff` : `test_gba_waits.py` ajoute `multi.gba` (fonctions ARM
  et Thumb avec appels internes, boucles, `MUL`/`LDM/STM`, `POP PC`) et compare
  les dumps IWRAM, images et son au fidèle ; `test_waits.py`/`port_exits.c`
  couvrent les mêmes formes côté GP32, dont `STM` avec `PC` et les transferts
  conditionnels.
- Résultats : `test_gba_waits.py` rc=0 (fixtures ARM, Thumb, `multi`, garde
  IWRAM modifiée et mode port), `ctest` ciblé m0boy **21/21**, memscan
  **10/10** ; la fixture vidéo et les mesures GBA de l'étape 6 n'ont pas été
  rejouées dans cette session. Limites GBA inchangées : pas de fixture
  d'écriture persistante de sauvegarde en port, capture GPU mono-machine,
  backlog V23/HD.


<a id="etape-9-sram"></a>
## Étape 9 — sauvegarde SRAM persistante (28 décembre 2026)

- `tests/fixtures/gba.py` produit `fix_gba_sram.gba` : la cartouche recopie en IWRAM les 256 premiers octets de la
  SRAM et son dernier octet, puis, seulement si la SRAM est vierge, écrit le motif (`i*37+11`, `0x5A` en `0x7fff`).
- `tests/gba_sram.py` (test CTest `gba_sram_save`) recompile la cartouche en fidèle et en port, avec un fichier
  `--save` par variante : premier processus, écriture du motif ; second processus avec ce seul fichier, sans état,
  motif relu et fichier non réécrit ; `interpreted=0` des deux côtés.
- Résultat : motif relu, fichiers de 32 Kio identiques en fidèle et port ; avec une sauvegarde vide, le contrôle de
  relecture échoue, comme exigé. Aucun écart à traquer avec `deepeel desync`.
- Commande : `ctest --test-dir build -R '^gba_sram_save$'`.
- Non couvert : Flash et EEPROM en port, sauvegarde par DMA, mode fenêtré (`--play`).


<a id="mesures-communes-30-decembre"></a>
## Mesures communes et blocage du port sur SMW (30 décembre 2026)

- m0boy `dba761ec` : le raccourci d'adresse constante du port prenait `LDRSB` (ARM et Thumb, GBA et GP32) pour un
  accès de 16 bits. Effet : Super Mario World restait sur « Nintendo Presents » indéfiniment en port.
- Isolement : rendu correct avec `--interp` dans le même exécutable, puis neutralisation des familles d'émission
  du code généré (fonctions C, attentes, adresses constantes). `deepeel desync` n'a pas servi : le port n'a pas
  d'horloge commune avec une référence. À ajouter : un test différentiel des formes d'accès mémoire émises en port.
- m0boy `921ce1c5` : le lecteur GBA accepte `--interp` et `--coverage` (alias de `--code`), comme les autres
  plateformes. Couverture : `M0_COVERAGE` sur la construction recompilée.
- Observation (`perf stat -e instructions:u`, `smw.gba`, 1 800 trames, outil seulement) : interprété
  50 431 156 592, précis 9 387 117 192, port 9 000 542 773. Port : `interpreted=7897` sur 68 215 337 pas, images
  visuellement proches du précis avec un décalage de phase ; précis et interprété ont les mêmes hachages.
- Prochaine action : test différentiel des accès émis en port.

<a id="film-port-30-decembre"></a>
## Film Minish Cap en portage : DMA et lag (30 décembre 2026)

Film TASVideos 6214M, 36 000 premières trames, couverture du même passage, `--bios`, `--mgba-prefetch 1`,
`--eeprom-cycles 115000`. m0boy `281bde28` et `4472c170`.

- Constat : décors noirs à partir de la trame 3 900 en port. Cause : sans cycles de lecture d'instruction, le délai
  de deux cycles d'un DMA immédiat ne s'écoulait pas et le programme reprogrammait le canal avant le transfert.
  Corrigé (`281bde28`, test `gba_port`, vérifié rouge sans le correctif).
- Ensuite : film décroché dans la maison de Link, le port n'ayant presque plus de trames de lag (34 973 trames sur
  36 000 lisent les touches en fidèle). `--polls-out` / `--polls` (`4472c170`) indexent le film sur ces lectures : le port
  atteint alors le premier donjon (contrôle visuel d'une image toutes les 600 trames ; pas de parité d'image, le port
  avance plus vite). Au-delà de 36 000 trames : non essayé.
- Fidèle inchangé : même hachage d'état `ef4dfd868339094d`, `interpreted=0`.
- `deepeel desync` n'a pas localisé le défaut : le port n'a pas d'horloge commune avec la référence. L'isolement a
  demandé un relevé à la main (registres, VRAM, puis surveillance d'un mot mémoire). À ajouter à desync : comparer
  deux passages sur l'horloge des lectures de touches et remonter la première écriture vidéo manquante.

| 36 000 trames | Fidèle | Portage |
|---|---:|---:|
| Pas invités | 1 741 068 659 | 1 814 165 625 |
| Instructions hôte, avec rendu | 299,4 G | 234,7 G |
| Instructions hôte, sans rendu (`--no-pixels 1`) | 177,6 G | 112,0 G |
| x86 par instruction, avec / sans rendu | 172 / 102 | 129 / 62 |
| Sorties vers l'aiguilleur | 36,1 M | 18,5 M |
| Pas interprétés | 0 | 0,02 % |

Observations de l'outil (`perf stat -e instructions:u`, une série), sans LTO ni PGO.

<a id="film-entier-port-30-decembre"></a>
## Film Minish Cap entier en portage (30 décembre 2026)

Même montage, 286 444 trames. Le port atteint le générique de fin puis suit la même partie que le fidèle après le
générique (contrôle visuel d'une image toutes les 4 800 trames ; aucune parité d'image, le port avance plus vite).

| Avec rendu | Fidèle | Portage |
|---|---:|---:|
| Pas invités | 13 891 746 710 | 14 380 623 067 |
| Temps hôte | 287,9 s (995 images/s) | 212,8 s (1 346 images/s) |

Une série, machine non isolée. La couverture ne porte que sur les 36 000 premières trames : au-delà, les sites
inconnus sont interprétés. Le critère « film rejoué en fidèle et en port sans le réadapter » de l'étape 16 est tenu
pour la GBA avec `--polls`.

### La traque DMA rejouée par `desync` (30 décembre 2026)

Le lecteur généré écrit les écritures vidéo (palette, VRAM, OAM, DMA compris) avec `--evlog F`
(`--evlog-polls A:B` pour une fenêtre), datées par le nombre de lectures de touches. Correctif DMA retiré exprès du
port, film Minish Cap, 4 300 trames :

```sh
m0_gba ... --polls-out p.bin --evlog precise.ev      # fidèle
m0_gba ... --polls p.bin --evlog port.ev             # portage
deepeel desync evdiff precise.ev port.ev --counts --persist 8
```

Premier écart durable : lecture 3876, palette `0x05000000`, sans relevé manuel. Sans `--persist`, le premier écart
(lecture 552) n’est qu’une écriture passée d’une lecture à la suivante.

## Rejeu sans lag dans la fenêtre (30 décembre 2026)

`--polls` s'applique aussi à `--play`. Film Minish Cap, 6 000 trames : fenêtre et sans fenêtre donnent le même état
(`fdf3cc28bd83c6cb`) et la même image en 5 bits par composante. Défaut trouvé au passage : un rejeu en fenêtre sans
`--save` chargeait puis réécrivait le `.sav` du joueur ; il part maintenant d'une sauvegarde vierge et écrit dans
`.replay.sav`.

## 2026-12-31 — Natif de l'exploration : écrire sous `TMPDIR`

`gba_native.cpp` écrivait ses sources dans `/tmp` en dur, sans vérifier l'écriture. Avec `/tmp` au quota
(tmpfs), la source était coupée au milieu d'une instruction, puis les 541 unités du lot étaient recompilées
une à une : 0,2 M pas/s au lieu de 1,5. Le répertoire suit maintenant `TMPDIR`, et une écriture ratée est
signalée et abandonne le lot.

Les blocs sont désormais compilés en `-O1` : sur 1 M pas (un jeu, `--jobs 1`), 45,7 s en `-O2`, 35,2 s en
`-O1`, 43,5 s en `-O0`, couverture identique (naturels 5054, forcés 2880). La compilation C prenait 66 % des
cycles en `-O2`.

## 2026-12-31 — l'exploration n'attend plus le compilateur natif

Sur un passage court, le natif coûtait plus qu'il ne rapportait : 33 s contre 7,5 s avec `DP_GBA_NO_NATIVE=1`
(`--jobs 1 --max-total 2000000`, une ROM d'essai). Deux causes : un site passé 1 024 fois attendait la fin de toute la file
de compilation, et la fermeture compilait encore toute la file. L'attente est retirée (le cœur continue jusqu'à l'arrivée du
code ; `settle` reste pour le banc de comparaison), la file restante est abandonnée et le compilateur en cours interrompu
(groupe de processus à part, `SIGTERM`). Même passage : 7,8 s. Les 8 tests GBA passent. Le gain du natif sur une longue
campagne reste à mesurer.

Passage long (`--max-total 30000000`, même ROM) : natif 95 s et 160 s de CPU, sans natif 101 s et 100 s de CPU. Le natif
rapporte environ 5 % de temps réel avec un cœur libre et coûte 60 % de CPU en plus : quand tous les cœurs sont occupés par
une campagne, `DP_GBA_NO_NATIVE=1` est probablement préférable (non mesuré). À revoir : compiler moins (seuls les blocs
chauds) ou réutiliser les modules d'un processus à l'autre.

### 2026-12-31 — Ne compiler que ce qui est chaud

Un site inconnu du compilateur n'est plus demandé à sa première exécution mais à la 256e (`ASK_AFTER`,
`DP_GBA_ASK_AFTER` pour le régler). Mesures sur la même ROM : 2 millions de pas en 6,5 s au lieu de 7,8 s ;
30 millions en 81 s au lieu de 95 s (101 s sans natif), pour 114 s de CPU au lieu de 160 s. Seuils essayés : 8, 32, 64,
256, 4 096, 100 000 ; 8 à 256 se valent en temps, au-delà le gain disparaît.

`test_arm_poll` suit l'interface d'attente ARM issue de l'étape E7 de m0boy (boucle complète fournie à l'analyseur
commun) ; `deepeel` ne compilait plus ses tests avec le m0boy courant.
