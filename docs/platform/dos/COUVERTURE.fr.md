# DOS : couverture, exploration et recompilation

## Ce qui existe

`deepeel PROGRAM.EXE` explore un programme DOS avec la machine commune
(MZ/COM en mode réel, ou LE/DPMI plat avec `dos explore-hle`) puis publie
`<nom>-pc-release/` :

- `<nom>_host`, l'hôte **traduit** par `m0recomp` avec la couverture de la campagne (mode réel MZ/COM et LE),
  le programme embarqué ;
- `run.sh`, qui ouvre la fenêtre commune.

Le code absent de la couverture reste interprété. Si la construction échoue, deepeel le dit et publie l'hôte
interprété `dos_native_host`. Le test de bout en bout construit et lance les deux formes, puis compare leurs
captures avec `desync` :

```sh
tests/dos_native_chain.sh build/deepeel build/tests/fix_dos.exe
# steps=6 ... status=1
```

Pour les images **LE/DPMI plates**, `m0recomp --system dos` produit en plus un
projet desktop recompilé par régions x86, avec `--interp` comme oracle et
`M0_COVERAGE=FICHIER` pour signaler les têtes restées à l'interpréteur au
format v1 commun. Le générateur n'accepte encore que les objets LE plats ;
MZ/COM réels restent à l'hôte interprété de deepeel.

## Exploration LE et couverture

`deepeel dos explore-hle PROGRAM.EXE --cov program.cov` charge les objets LE
avec le runtime m0boy (bases déclarées, relogements internes 32 bits, piles),
initialise l'interpréteur x86 plat et active la clôture statique du noyau :
celle-ci part de l'entrée LE et marque les octets de code atteints par les
branchements et appels directs, y compris ceux qu'aucun chemin n'exécute.
Les appels `INT` ne sont pas suivis dans le désassemblage statique au-delà du
service. La couverture écrite est la v1 commune :

```text
# deepeel dos-hle coverage v1 (generic kernel): bank offset flags(...) hits
00 0300 21 1
00 0301 1 1
...
```

Les octets atteints seulement par la clôture statique sortent avec les
drapeaux 4 ou 20 et le drapeau 32 (`kStart`) sur chaque tête d'instruction ;
les têtes naturelles ou forcées portent aussi `kStart`. `m0recomp` lit
directement ce fichier avec `m0boy/deepeel_cov.h` et ne compile que les lignes
`kStart` : aucune analyse statique, aucun repli borné. Un ancien rapport sans
`kStart` ou à deux colonnes n'est plus accepté. `tests/core_dos.py`
vérifie l'exploration et le format ; `tests/dos_native_chain.sh` vérifie la
publication native ; `m0boy/tests/test_dos_e2e.py` exige zéro instruction
traduite sans profil et les mêmes empreintes.

Le pont HLE maintient le PSP, les fichiers voisins en lecture seule, les
services DOS/DPMI, le mode VGA 13h et le compteur d'horloge du BIOS. Les états
d'exploration incluent l'état du CPU et des services. Le profil VGA mode 13h
utilise 262 144 pas CPU par trame à une cadence virtuelle de 70,086 Hz. Le
compteur BIOS et le HLE DiamondWare Sound ToolKit suivent cette même horloge.
Les effets PCM DWD et la musique DWM sont mixés à 48 kHz dans le frontal SDL2.
La synthèse FM approxime le rendu OPL. Sur Ganja Farmer, le chargement effectue
5 486 relogements et fixe `EIP=00022fe8`, `ESP=00066660` ; le profil deepeel
conserve une fenêtre de 1 Mio pour borner la taille des états. La capture DSY2
documentée ci-dessous concerne le profil DOS réel.

## Coût mesuré

Sur la fixture LE synthétique de `m0boy/tests/dos_fixture.py` (boucle de
6 instructions, sans attente, charges `loop_count=500000` et `1000000`),
`perf stat -e instructions:u` par différence donne 19,29 instructions hôte par
instruction invitée pour l'hôte recompilé avec la couverture deepeel, contre
337,13 pour son `--interp` (observations d'outil, pas mesure matérielle ; détail
et commande dans `m0boy/docs/platform/dos/RECOMPILATION.fr.md`). Le 28 décembre,
les ticks locaux, les segments plats résolus par région et les drapeaux
arithmétiques paresseux font passer le coût de 36,24 à 19,29 (sans LTO de
38,53 à 22,29 ; interpréteur inchangé). L'ancien 86,3/354,0 divisait un total
incluant le coût fixe de démarrage.

## Couverture et désync

L'exploration, la couverture, les captures DSY et `desync run --platform dos`
utilisent la même machine et le même noyau que les autres consoles. Le rejeu
reste donc alignable et comparable ; seule la dernière étape (binaire
recompilé) est remplacée par l'hôte pour le MZ/COM réel.

## DOS x86 en mode réel

Le profil DOS démarre au point d’entrée d’un programme COM ou de l’image
MZ relogée, avec un PSP et un environnement déterministes. Il tourne dans
la machine commune de deepeel, avec fourches et états reprenables. Les offsets
de couverture désignent les octets du fichier original, y compris les mots
relogés. Les services DOS sont émulés par le pont. Le volume C: minimal expose
le programme et, si présent à côté, `DOS4GW.EXE`, en lecture seule. La machine
s’arrête sur un appel DOS inconnu ou sur le lancement d’un processus enfant.
Ce profil ne modélise ni le mode protégé ni les périphériques du PC.

```bash
deepeel dos explore PROGRAM.EXE --cov dos.cov
deepeel desync run --platform dos --rom PROGRAM.EXE --boot --frames 200 --core m0boy --out output/dos
```

Pour DOS, `--frames` et `--from-frame` désignent des numéros
d’instructions exécutées, depuis la première instruction du programme. Une
instruction REP entière compte pour une unité. Le bloc DSY2 `cpu` contient
14 mots little-endian suivant l’instruction. Leur ordre est AX, CX, DX, BX,
SP, BP, SI, DI, IP, CS, DS, ES, SS, FLAGS (masque `0x0fd7`). Le pilote
oracle doit partir du même état au point d’entrée et utiliser le même
découpage. Pour comparer, remplacer `--core m0boy` par `--reference PILOTE`.
L’exécutable est appelé sous la forme
`PILOTE PROGRAM.EXE --boot OUT.dsy FIRST LAST` et suit
`DEEPEEL_DSY_STRIDE` pour l’échantillonnage, en incluant le dernier point.
