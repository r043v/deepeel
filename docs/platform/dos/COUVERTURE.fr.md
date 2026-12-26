# DOS : chaîne native et limite de recompilation

## Ce qui existe

`deepeel PROGRAM.EXE` explore un programme DOS avec la machine commune
(MZ/COM en mode réel, ou LE/DPMI plat via `-hle`) puis publie
`<nom>-pc-release/` :

- `dos_native_host`, binaire natif qui embarque la machine DOS de deepeel ;
- le programme DOS copié à côté ;
- `run.sh`, qui lance l'hôte sur ce programme.

C'est un **hôte natif interprété**, pas un binaire recompilé : le programme
DOS est exécuté par l'interpréteur x86 de la machine, comme le fait
`dos_host` de m0boy pour les images LE. Le test de bout en bout génère une
fixture DOS, construit cette publication et la lance :

```sh
tests/dos_native_chain.sh build/deepeel build/tests/fix_dos.exe
# steps=6 stopped=1
```

## Pourquoi pas de recompilation DOS

m0boy fournit un runtime DOS (`targets/dos/runtime`) et un interpréteur
16/32 bits, mais **aucun émetteur x86** : son recompilateur ne couvre pas
cette ISA. Écrire un traducteur x86 réel (décodage complet, segments réels,
relogements MZ/COM, services DOS/DPMI, chaînes REP, x87) est un projet
distinct ; ce n'est pas une simple configuration de plateforme.

C'est donc une **limite technique acceptée**, consignée ici plutôt que
présentée comme une recompilation. Toutes les autres plateformes de campagne
passent par `m0recomp_build` ; DOS est la seule exception, avec
`native_system = NULL` dans `src/profiles/dos.c`.

## Couverture et désync

L'exploration, la couverture, les captures DSY et `desync run --platform dos`
utilisent la même machine et le même noyau que les autres consoles. Le rejeu
reste donc alignable et comparable ; seule la dernière étape (binaire
recompilé) est remplacée par l'hôte.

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

### Entrée LE en mode protégé par chargement HLE

`deepeel dos explore-hle PROGRAM.EXE --cov program.cov` passe par le
même moteur d’exploration que le profil DOS réel. Le runtime natif de m0boy
charge les objets LE aux bases déclarées par l’exécutable, applique les
relogements internes 32 bits et initialise l’interpréteur x86 en mode plat.
Les octets mappés gardent leur position dans le fichier, y compris les octets
relogés. Les zones ajoutées par remplissage à zéro n’ont pas de source.

Le cœur natif exécute les familles entières utilisées au démarrage
(adressage ModR/M et SIB, opérations arithmétiques, pile, appels et branchements),
les chaînes avec REP, et une partie du x87. Les opérations x87 utilisent le
`long double` de l’hôte, avec une précision qui peut varier selon la plateforme.
Le pont HLE maintient le PSP, les fichiers de données voisins en lecture seule,
les services DOS/DPMI, le mode VGA 13h et le compteur d’horloge du BIOS. Les
états d’exploration incluent l’état du CPU et des services. Le profil VGA
mode 13h utilise 262 144 pas CPU par trame à une cadence virtuelle de
70,086 Hz. Le compteur BIOS et le HLE DiamondWare Sound ToolKit suivent
cette même horloge. Les effets PCM DWD et la musique DWM sont mixés à
48 kHz dans le frontal SDL2. La synthèse FM approxime le rendu OPL.

Sur Ganja Farmer, le chargement effectue 5 486 relogements et fixe
`EIP=00022fe8`, `ESP=00066660`. Avec 16 Mio de RAM, le frontal SDL2 de m0boy
affiche le menu principal. Le profil deepeel conserve une fenêtre de 1 Mio pour
borner la taille des états. La capture DSY2 documentée ci-dessus concerne le
profil DOS réel. Le jeu d’instructions x86 et les périphériques PC restent
partiels.
