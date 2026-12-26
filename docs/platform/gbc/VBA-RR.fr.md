# GB/GBC : référence VBA-RR

Cette page documente la deuxième référence indépendante des rejeux TAS Game Boy
et Game Boy Color, en plus de Gambatte et GBHawk. Elle sert à séparer deux
choses : ce qui relève de la **fidélité matérielle** (à corriger dans m0boy) et
ce qui relève des **conventions propres à VBA-RR** (à garder dans le patch de
l'oracle, jamais dans le cœur).

## Pourquoi VBA-RR

Les films `.vbm` de TASVideos ont été enregistrés sur VBA-RR. m0boy possède
déjà un profil de synchronisation pour ces films (`src/explore/tas.c`,
`src/mach/gb_machine.c`) : motif de WRAM à l'allumage, HRAM `$FF`, horloge de
trame LCD éteinte, décalage de lecture de DIV. Ce profil a été construit par
observations ; il n'existait pas d'oracle VBA-RR exécutable dans la chaîne
désync. Le pilote ci-dessous le fournit : même film, mêmes entrées, un DSY2
par trame, comparable avec `deepeel desync`.

## Construction

Le code VBA-RR n'est pas dans ce dépôt. Le patch dédié est
[`tools/vba_rr_dsy.patch`](../../../tools/vba_rr_dsy.patch) ; le script
[`tools/vba_rr_build.sh`](../../../tools/vba_rr_build.sh) l'applique et construit un
binaire sans SDL.

```sh
git clone https://github.com/TASEmulators/vba-rerecording ~/dev/vba-rerecording
VBA_RR_DIR=~/dev/vba-rerecording tools/vba_rr_build.sh
# -> build/vba_dsy
```

Le patch contient uniquement :

- des correctifs de compilation (GCC 16 : sauts au-dessus d'initialisations,
  `INVALID_SOCKET`, `dbgSignal`, `gb.h`/`GB.h`, `namespace std` du parseur,
  `theApp` hors Windows) ;
- `src/sdl/dsy_main.cpp` et `src/sdl/dsy_capture.cpp` : un frontal sans
  fenêtre ni son qui charge la ROM, applique une entrée par trame et écrit un
  DSY2.

Aucune modification du cœur GB (V8) n'est faite : le pilote lit son état après
chaque trame, il ne change pas son comportement.

## Protocole

Les masques d'entrée sont ceux de `deepeel desync masks`, dans la disposition
« référence » `Up Down Left Right B A Select Start` (bits 0 à 7). Le pilote les
convertit vers la disposition VBA (`A=1 B=2 Select=4 Start=8 Right=16 Left=32
Up=64 Down=128`) avant `systemSetJoypad`.

```sh
# 1. le film, une entrée par trame
deepeel desync masks film.vbm /tmp/film.masks

# 2. la référence VBA-RR (limite de trames optionnelle)
build/vba_dsy rom.gb /tmp/film.masks /tmp/vba.dsy 2483

# 3. m0boy sur le même film
deepeel explore rom.gb --tas film.vbm --replay-only --jobs 1 \
  --no-event-probes --no-pointer-scan --no-closure --max-total 0 \
  --dsy /tmp/m0boy.dsy

# 4. comparaison
deepeel desync /tmp/m0boy.dsy /tmp/vba.dsy --show 6
deepeel desync timeline /tmp/m0boy.dsy /tmp/vba.dsy --domain wram --persistent
```

Le DSY2 VBA exporte `regs`, `ie`, `wram`, `wram_banks`, `vram`, `oam`, `hram`,
`sram`. Les blocs `wram_banks` et `vram` font toujours 32 Kio et 16 Kio (la
machine deepeel est une construction couleur), les banques inutilisées d'une
ROM DMG restant à zéro des deux côtés.

## Conventions d'allumage observées

Sur le pilote, à la première trame et sans intervention du jeu :

| domaine | VBA-RR V8 | m0boy avant | état |
|---|---|---|---|
| WRAM | motif `$FF`/`$0F` par blocs de 8 octets | même motif (profil VBA) | conforme |
| HRAM | `$FF` | `$FF` | conforme |
| OAM | `$FF` | `$00` | corrigé dans `gb_machine.c` |
| SRAM | `$FF` | `$00` | corrigé dans `gb_machine.c` |
| VRAM | `$00` | `$00` | conforme |

Ces motifs ne sont pas de la fidélité matérielle (la RAM n'a pas de valeur
définie à l'allumage) : ce sont les conventions du film, donc du profil de
synchronisation. Ils restent dans m0boy, comme les motifs WRAM/HRAM déjà
présents.

## Résultats

### DMG : Super Mario Land 2, film 2651M

Film `muggmasterjunv1-supermarioland2.vbm` (2 482 trames, VBA-RR V8), ROM
`Super Mario Land 2 - 6 Golden Coins (USA, Europe).gb`, 2 483 trames capturées.

- **Trame 1** : tous les domaines identiques après les deux correctifs
  d'allumage (`wram=0 wram_banks=0 vram=0 oam=0 hram=0 regs=0 ie=0 sram=0`).
- **Trames 2–3** : seules des trames de boucle de nettoyage diffèrent
  (`$D4D5`, puis `$896C`), la phase se résorbe à la trame 4.
- **Trame 79** : première divergence réelle, sur des variables de travail en
  HRAM : `$FF80/$FF81 = 08/00`, `$FF9B = 19/01`, avec `A/C = 08/00` dans
  `regs`. C'est aussi la trame où le film presse Start. En retirant cette
  pression du film, la divergence se déplace à la pression Start suivante
  (trame 132) avec exactement les mêmes valeurs : elle est déclenchée par
  Start, pas par la trame.
- VBA-RR écrit `$00` en `$FF80/$FF81` à chaque trame par le petit helper
  `$2000` (`xor c ; and c ; ldh ($ff81),a ; ld a,c ; ldh ($ff80),a`) : la
  valeur `C` y vaut `00` côté VBA et `08` côté m0boy à la trame 79. Le
  contrôleur lit bien Start dans les masques, mais le calcul de `C` en amont
  (probablement le gestionnaire d'interruption joypad) reste à instruire.
- **Trame 80** : la SRAM diverge (`$24E = 0C/05`, `$2D0 = 08/00`,
  `$8F7 = 08/00`), puis la valeur se propage.
- **Trame 293** : la WRAM diverge durablement (bloc de 787 octets à `$C000`,
  `$61` côté m0boy contre `$00` côté VBA), conséquence de l'état SRAM/HRAM
  divergent. Aucune correction n'est encore appliquée pour ce point.

Conclusion DMG : le profil VBA V8 est exact jusqu'à la trame 78 incluse ; la
première divergence est un compteur de travail en HRAM à la trame 79, pas une
valeur de jeu indépendante. C'est la prochaine cible d'instruction (timing
d'interruption ou de scrutation du pad).

### GBC : Link's Awakening DX, film 3102S

Film de 233 trames, ROM `Legend of Zelda, The - Link's Awakening DX (U) (V1.0)`.

- **Trame 1** : la WRAM diffère déjà (m0boy `$0F`/`$FF` sur les banques basses,
  VBA `$00`) et `A = 8F/90`. Le profil VBA V8 actuel applique à la CGB le
  motif DMG et l'état post-boot DMG ; VBA-RR, sans BIOS CGB, part d'un autre
  état.
- La divergence reste ensuite sur WRAM, puis VRAM (trame 4), OAM (trame 28),
  HRAM (trame 76) et `regs`/`ie` (trame 82).

Conclusion GBC : la synchronisation VBA-RR CGB n'est pas encore établie. Il
faut relever l'état d'allumage et l'état post-boot de VBA-RR en mode couleur
puis les modéliser dans le profil VBA de m0boy, ou documenter qu'un film VBA
CGB exige le BIOS CGB (ce qui n'est pas le cas de ce film).

## Frontière fidélité / patch

- Un écart reproductible entre VBA-RR et m0boy sur une valeur **matérielle**
  (timing CPU/PPU, comportement MBC, interruption) se corrige dans m0boy.
- Un écart dû à une **convention d'émulateur non matérielle** (motif de RAM à
  l'allumage, arrondi de trame LCD éteinte, latence de lecture de DIV) se
  modélise dans le profil de synchronisation de m0boy s'il est nécessaire au
  rejeu du film, ou se corrige dans `tools/vba_rr_dsy.patch` si c'est l'oracle
  qui s'écarte du matériel.
- Le patch ne doit jamais contenir de correction de jeu : il ne change pas le
  cœur, seulement le frontal de capture.

## Reproduction des artefacts

Les captures de cette page sont dans `/tmp/opencode/sml2/` sur la machine de
développement (non versionnées) :

- `m0_2651b.dsy`, `vba2651.dsy` (DMG) ;
- `m0_ladx3102.dsy`, `vba_ladx3102.dsy` (GBC).

Le binaire construit à partir du patch est reproductible : le script a été
validé sur un clone propre et le DSY2 produit est identique octet pour octet.
