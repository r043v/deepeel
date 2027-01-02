# GB/GBC — boot ROM simulé en haut niveau (HLE)

Document de travail et de reprise. Objectif, oracles, ce que les boot ROM
font vraiment (relevé), conception retenue, plan, questions ouvertes.
Tout ce qui suit est **observation de l'outil** sauf mention contraire.

## Objectif

Remplacer les boot ROM par du code natif pour que **plus aucun fichier boot
ROM ne soit nécessaire**, dans deepeel **et dans les cibles de m0boy**
(firmwares META, Pokitto, PC : un jeu recompilé démarre sans boot ROM).

Cahier des charges (propriétaire, 14/12) :

1. toutes les variantes : DMG Rev 0/1, MGB, CGB Rev 0/1, AGB, chacun en
   mode CGB et en mode DMG ;
2. variante détectée automatiquement d'après la ROM ou le TAS ;
3. **aucun état gelé** : ce n'est pas un dump de fin de boot rejoué
   (c'est ce que fait encore `neogeo_bios_boot.h` ; Saturn est passé aux
   services générés `saturn_hle_*`), c'est le
   **programme** du boot ROM, réécrit ;
4. **tout** ce que fait le boot ROM est fonctionnel : état de passation,
   cas d'échec (somme de contrôle, logo), pauses et trames consommées,
   lecture du clavier pendant le boot (choix de palette), mémoire laissée ;
5. un maximum est **shunté vers le natif** : le boot ne compte plus des
   millions d'instructions interprétées, il pose son résultat et avance
   l'horloge au cycle exact.

Contrat de fidélité : à la première instruction de la cartouche, la machine
HLE est **identique octet pour octet** à la machine qui a exécuté le vrai
boot ROM (registres, VRAM, OAM, HRAM, WRAM, E/S, palette, état interne de
l'APU, compteur de cycles, numéro de trame).

## Oracles (développement seulement — jamais dans le dépôt)

| fichier | variante |
|---|---|
| `~/dev/m0boy/roms/gb/[BIOS] Nintendo Game Boy Boot ROM (World) (Rev 1).gb` | DMG Rev 1 |
| `~/dev/m0boy/roms/cgb/[BIOS] Nintendo Game Boy Color Boot ROM (World) (Rev 1).gbc` | CGB Rev 1 |
| `~/dev/BizHawk/src/BizHawk.Emulation.Cores/Resources/{dmg,cgb,agb}_boot.rom.zst` (`zstd -d`) | DMG sans animation, CGB sans animation, AGB |
| `…/Resources/sameboy_{dmg,cgb,agb}_boot.rom.zst` | boot ROM libres de SameBoy |

Cartouches : `~/dev/m0boy/roms/gb`, `~/dev/m0boy/roms/cgb`. Sources
indépendantes pour trancher : Pandocs (*Boot ROM state*, *CGB boot ROM
palettes*), le désassemblage public du boot ROM CGB, SameBoy, Gambatte,
VBA-rr (`docs/platform/gbc/VBA-RR.fr.md`).

## Protocole d'oracle (`deepeel desync gb-boot`)

Le comparateur est en place (14/12, `src/core/desync_gbboot.c`) :

```
deepeel desync gb-boot ROM... [--bios F] [--bios-b F | --hle [VARIANTE]]
                              [--dmg-mode] [--gba-cgb] [--buttons LISTE]
                              [--max-frames N] [--out DIR] [--log F] [--itrace]
```

- côté A : une image de boot ROM (`--bios` ; par défaut la Rev 1 Nintendo du
  modèle de la cartouche, cherchée dans `~/dev/m0boy/roms/{gb,cgb}`) ;
- côté B : le HLE quand un build le lie (`--hle`, variante déduite de
  l'en-tête sinon), sinon `--bios-b` ;
- la variante d'une image est identifiée par son SHA-1 (`dmg1`, `cgb1`,
  `dmg-noanim`, `cgb-noanim`, `agb`, `sameboy-*`) ;
- à la passation (première instruction à `$0100`) : un enregistrement DSY
  par côté, domaines `regs`, `clock`, `io`, `ie`, `vram0`, `vram1`, `oam`,
  `hram`, `wram` et `state` (l'état sérialisé complet, qui rattrape ce que
  les domaines nommés oublient) ; `dp_dsy_compare` nomme le premier domaine
  et le premier octet divergents ; sortie dans `output/gb-boot/<cartouche>/`
  (`boot.dsy`, `hle.dsy` ou `boot-b.dsy`, et leur `.map`) ;
- `GBL_BOOT_HLE_TRACE=F` : la trace du HLE, `<cycle> <pc>` par instruction,
  à comparer à `DEEPEEL_TAS_INSTR=F` (même format, colonnes en plus) ;
  `DEEPEEL_GBBOOT_DUMP=DIR` : chaque domaine en brut à côté de l'enregistrement ;
- `--log F` : la trace du côté A dans le format du traceur temporaire
  (`W cycle pc adresse valeur`, `R …` pour `$0000-$0FFF` et `$8000-$FFFF`,
  ligne `HANDOFF`) ;
- `--dmg-mode` force `$143=$00` (boot CGB sur une cartouche DMG) ;
  `--gba-cgb` applique les 13 octets du patch Gambatte 2.3 ; `--buttons`
  les boutons tenus pendant le boot ;
- un boot qui se verrouille n'atteint jamais `$0100` : les deux côtés sont
  alors comparés à la trame du budget (`--max-frames`). Le HLE doit
  verrouiller **dans le même état**, pas seulement refuser la passation.
- le bloc `state` est découpé en champs nommés par le runtime (`gbl_state_describe`, et les champs que le patch
  TAS ajoute) ; `vram*` et `wram` sont comparés à la taille de l'instance (2 banques VRAM, 8 banques WRAM) ;
- `--itrace` : trace des instructions des deux côtés (`boot.itrace`, `hle.itrace`) ; la comparaison donne la
  première instruction où le chemin (horloge, pc) s'écarte et, à part, la première où les registres diffèrent et
  sur combien d'instructions ;
- avec une image CGB, la console boote en mode couleur même pour une cartouche DMG (auparavant la référence
  tournait en mode DMG et ignorait VBK, les DMA VRAM et les palettes) ; le mode de la cartouche revient à la
  passation, le runtime n'ayant pas de mode de compatibilité `KEY0` ;
- code de sortie : 0 identique, 1 divergé, 2 erreur. Test `ctest -R gb_boot`
  (chemin d'échec sur une fixture sans en-tête de boot ; ignoré sans oracle).

Vérifié le 14/12 : DMG Rev 1 contre elle-même et CGB Rev 1 contre elle-même
sont identiques sur tous les domaines, y compris `state`. Les chiffres du
relevé sont reproduits (DMG : `A=01 F=30 BC=0013 DE=00D8 HL=014D`, cycle
23 524 740, trame 335 ; CGB : `A=11 F=00 BC=0000 DE=FF56 HL=000D`, cycle
13 053 560, trame 186).

Principe du traceur temporaire (C, hors dépôt), repris tel quel : ouvrir la machine
(`dp_mach_open`, `dp_mach_set_rom`, `dp_mach_reset`), lancer le boot ROM
(`dp_mach_start_cgb_bios` pour la CGB ; pour la DMG, copier les 256 octets
dans la page basse de la ROM, registres à zéro, `Z=1`, et rendre la page
basse à la cartouche dès que pc atteint `$0100`), attacher les crochets
`dp_mach_attach` et consigner :

- chaque écriture CPU : `cycle, pc, adresse, valeur` ;
- chaque lecture dans `$0000-$0FFF`, `$8000-$FFFF` ;
- la première exécution avec `pc = $0100` : registres, cycle, trame, nombre
  d'instructions, puis coupe (`DP_CUT_QUIT`) ;
- l'ensemble des `pc` exécutés (pour ne lister que le code réellement
  parcouru) ;
- les images finales : VRAM (banque 0 et 1), OAM, HRAM, E/S, IE, WRAM.

Le listing du code exécuté se fait avec le désassembleur SM83 de deepeel
(`dp_isa_sm83()->disasm` et `length`), restreint aux `pc` consignés.

Douze traces prises le 14/12 (DMG Rev 1 ×2 cartouches, DMG BizHawk ×2,
CGB Rev 1 mode CGB ×2, CGB Rev 1 mode DMG ×1, CGB BizHawk ×2, AGB ×2) :
résultats dans [MATERIEL.fr.md](MATERIEL.fr.md) §État à la passation.

Observations ajoutées par le comparateur (observations de l'outil) :

- CGB BizHawk sans animation (`cgb-noanim`, 2 304 octets) passe la main en
  1 trame à 71 188 cycles avec `DE=$0008 HL=$007C` — les valeurs notées
  « AGB » au relevé, et non celles du boot CGB complet ;
- **le patch Gambatte 2.3 (`--gba-cgb`, 13 octets à `$00F3`) ne saute pas
  l'animation dans notre machine** : le boot dure toujours 186 trames et
  1 145 768 instructions. Il change la passation en `BC=$0100`, `F=$80`,
  +4 cycles, et un octet de HRAM (`$FFFC`). L'affirmation de
  [SYNC.fr.md](SYNC.fr.md) (« le boot saute l'animation, comme l'AGB ») est
  donc à revoir : soit le delta est incomplet, soit il agit ailleurs.

## Ce que font les boot ROM (relevé)

### DMG Rev 1 (256 octets, tout le programme)

Séquence, du désassemblage exécuté :

1. `SP=$FFFE`, `A=0` (`F=$10`), BC=DE=HL=0 ; VRAM `$9FFF→$8000` à zéro
   (écrit via l'écho `$9FFF`…, 5 285 écritures, cycles 32→229 380).
2. Audio : `NR52=$80`, `NR11=$80`, `NR12=$F3`, `NR25=$F3`, `NR24=$77` ;
   `BGP=$FC`.
3. Logo : pour chacun des 48 octets de `$0104-$0133`, deux rangées de tuile
   sont écrites en `$8010+4n` et `$8010+4n+2` (plan bas, plan haut nul).
   La transformation passe par `rl c`/`rla` enroulés (`$0095-$00A7`) :
   **un octet sur quatre donne zéro, l'ordre des nibbles n'est pas
   l'ordre naïf** (tuile 0 = `F0 F0 FC FC FC FC 00 00` pour `CE ED 66 66`).
   À recopier de l'algorithme, pas à deviner : question ouverte n° 1.
4. Tuile « ® » : 8 octets **internes au boot ROM** (`$00D8-$00DF`, dans le
   désassemblage `ce 66 66 cc 0b 03 73 00…` sont les données logo) écrits
   en plan haut `$8010+…` — en fait `$8190-$819E`. Ces octets sont une
   donnée du boot ROM, pas de la cartouche : le HLE les porte
   (8 octets de glyphe, même statut que le logo déjà présent dans
   l'en-tête).
5. Carte : tuiles `$19` en `$9910`, puis `$18`…`$01` en `$990F→$9901`,
   `$00` en `$9900` ; `SCY=$64`, `LCDC=$91`.
6. Défilement : `SCY` passe de `$64` à `$00` en 100 pas, puis revient en
   32 pas de `$20` → 132 pas au total. **Pas de longueur 140 7xx ou
   210 4xx cycles (2 ou 3 trames)**. Les deux notes du « ding » sont
   écrites au milieu (`NR13/NR14 = $83/$87` puis `$C1/$87`).
   Attente : scrutation de `LY` (`$FF44`) jusqu'à `$90`, boucles `E=2`,
   `C=$0C`. 724 864 lectures de `LY` au total.
7. Contrôle : logo de l'en-tête comparé à la copie du boot ROM
   (`$00E0-$00EF`), somme de contrôle `$134-$14C` ; à la passation
   `A=01, F=Z, BC=$0013, DE=$00D8, HL=$014D` ; `$FF50=$01`.

Questions ouvertes sur le DMG :

1. algorithme exact des rangées de tuile (point 3) ;
2. **chronologie des 132 pas** : la boucle `C=$0C` (12 tours à 40 cycles =
   480 cycles) ne tient pas dans une ligne de `LY=$90` (456 cycles), et
   pourtant un pas dure 2 à 3 trames pour `E=2` itérations. Le modèle de
   coût à écrire doit reproduire l'alternance 2/3 trames observée ;
3. les deux phases (100 pas, puis 32) ont-elles le même pas ?

### DMG sans animation (BizHawk `dmg_boot.bin`)

Même initialisation (VRAM, audio, `BGP`), `LCDC=$91` très tôt, attente
`LY=$98` puis `LY=$00`, `A=0…$10`, pas de défilement, pas de ding ;
passation en 1 trame à 70 704 cycles.

### CGB Rev 1 (2304 octets), mode CGB — chronologie relevée (Crystal)

| cycles | phase |
|---|---|
| 44–624 | `SVBK=$02`, `BGP=$FC`, audio (idem DMG) + WAVE `00 FF`×4 |
| 704–608 112 | VRAM banque 1 `$8000-$9FFF` à zéro (20 480 écritures) |
| 344 852–348 668 | OAM `$FE00-$FE9F` à zéro |
| 348 716–377 676 | logo `$0104-$0133` comparé à la copie du boot ROM, résultat en HRAM `$FF80-$FFAF` |
| 378 316–378 652 | tuile « ® » : 4 rangées en plan haut `$8190-$819E` |
| 639 068–608 112… | zone de travail WRAM `$D800-$DB7F` remplie (attributs BG, palettes) |
| 641 052–… | palettes : `BCPS=$80`, 6 848 écrits `BCPD` ; `OCPS=$80` |
| 698 840 | `VBK=1`, `LCDC=$91` : écran allumé |
| 698 976–~12 915 000 | **attente longue** : 486 135 scrutations de `IF` (`$FF0F`), palettes (`BCPS/BCPD`) réécrites 107 fois : le fondu ; stack du logo animé ( `$FFF2-$FFFD`) |
| ~10 244 924 | seconde lecture du logo ; contrôle de l'image (`$D840+`) |
| ~10 258 000… | animation du logo (pile `$0334-$0353`) ; lectures d'en-tête `$0134-$014D` |
| 12 985 000 | checksum d'en-tête (`$0134-$014D`) |
| 12 987 820–13 053 888 | lectures clavier (`P1` = `$30/$20/$10`) pour le choix de palette ; passe en mode DMG éventuel ; `$FF70=$00` ; `$FF50=$11` |

Le découpage fin de la zone 698 976–12 915 000 reste à faire (question
ouverte n° 4). À la passation : `A=11, F=$00, BC=$0000, DE=$FF56,
HL=$000D`.

### CGB Rev 1, mode DMG (cartouche DMG)

Même boot que le mode CGB jusqu'à la phase de palette ; la passe du boot
en mode DMG lit la palette en VRAM banque 1 (`$98B2`, 1 395 lectures),
attributs et palette construits depuis l'en-tête (hash du titre
`$0134-$0143`) ; passation avec `BC=$4600`, `DE=$0008`, `HL=$007C`.

### AGB (mode GB de la GBA)

Boot court : `BC=$0100` (mode CGB), `BC=$0000` (mode DMG), `DE=$0008`,
`HL=$007C`, pas de son, 1 trame.

### Lectures du clavier pendant le boot CGB

Trois lectures de `P1` (`$30`, `$20`, `$10`) sont faites en fin de boot
CGB Rev 1. Elles décident du choix de palette (combinaisons de boutons
pour les jeux DMG) et du mode « palettes d'objets » (haut ou A tenu).
Le HLE doit échantillonner le film **à ces cycles-là**.

### Cas d'échec

Somme de contrôle fausse : boucle `jr nz,$00EC` éternelle (CGB Rev 1).
Le HLE doit se comporter de même (jamais de passation) et le signaler.

## Conception retenue

### Forme

Le HLE est **un module de la runtime m0boy**, comme ceux des autres
consoles (`neogeo_bios_hle.c`, `gp32_hle.c`) : il agit sur la machine GB
par son API (`gbl_wr`, VRAM, WRAM, E/S, HRAM, `gbl_cpu_t`), donc sert à la
fois deepeel et les firmwares. deepeel l'appelle depuis
`src/mach/gb_machine.c` par l'API `DpMach`. Décision du propriétaire
(14/12) : oui, le HLE tourne aussi dans les firmwares.

```c
/* m0boy: targets/meta/runtime/gbl_boot_hle.[ch] */
typedef enum { GB_BOOT_DMG0, GB_BOOT_DMG1, GB_BOOT_MGB,
               GB_BOOT_CGB0, GB_BOOT_CGB1, GB_BOOT_AGB,
               GB_BOOT_COUNT } GbBoot;
/* identification : SHA-1 d'une image (BK2, fichier), en-tête de ROM */
int gb_boot_from_sha1(const uint8_t sha1[20]);
int gb_boot_from_header(const uint8_t *rom, size_t size);
/* le programme du boot ROM, exécuté nativement jusqu'à la passation
   (ou au verrouillage) ; 0 = passation, 1 = verrouillé, < 0 = impossible */
int gb_boot_hle(GbBoot variant, const uint8_t *rom, size_t size,
                const GbBootInput *in, GbBootInfo *out);

```c
typedef enum { DP_GB_BOOT_DMG0, DP_GB_BOOT_DMG1, DP_GB_BOOT_MGB,
               DP_GB_BOOT_CGB0, DP_GB_BOOT_CGB1, DP_GB_BOOT_AGB,
               DP_GB_BOOT_COUNT } DpGbBoot;
/* identification : SHA-1 d'une image (BK2, fichier), en-tête de ROM */
int  dp_gb_boot_from_sha1(const uint8_t sha1[20]);
int  dp_gb_boot_from_header(const uint8_t *rom, size_t size);
/* le programme du boot ROM, exécuté nativement jusqu'à la passation
   (ou au verrouillage) ; 0 = passation, 1 = verrouillé, <0 = impossible */
int  dp_gb_boot_hle(DpMach *m, int variant, const uint8_t *rom, size_t size,
                    const DpGbBootInput *in, DpGbBootInfo *out);
```

### Principes

1. **Un script natif à horodatage.** Le boot est une suite d'actions
   (écrire un registre, remplir une zone, poser des tuiles, jouer une
   note, échantillonner le clavier) portant chacune un **cycle**. Le HLE
   exécute les actions dans l'ordre en posant `cpu->cyc` à l'horodatage
   avant chaque effet, pour que les organes à base de temps (APU, timer,
   PPU) avancent comme dans le vrai boot.
2. **Les horodatages se calculent**, ils ne se tabulent pas : coût fixe
   par instruction pour les boucles de copie, formules pour les attentes
   (première scrutation qui voit `LY=valeur` ou `IF & bit`), le tout
   calé sur les traces. Les cas où une formule dépend de la ROM (durée du
   boot CGB) sont couverts par un balayage de toutes les cartouches.
3. **Les données viennent de la cartouche** (logo de l'en-tête, titre,
   somme de contrôle, drapeau CGB) ou sont de **petites constantes
   recalculées** (le glyphe « ® », 8 octets). Les **tables de palette
   intégrée et d'attributs** ne sont pas recopiées du boot ROM : elles se
   **recalculent** depuis ce que le boot fait (hash du titre → index), ou,
   quand le recalcul n'aboutit pas, restent **en dur par plateforme**.
   Décision du propriétaire (14/12) : oui au recalcul ; à défaut tables en
   dur suivant la plateforme, **chaque plateforme décide de son HLE**. Le
   partage se fait par une option de compilation de la runtime
   (`GBL_BOOT_HLE_RECALC` / table par cible), jamais par une table
   unique imposée.
4. **Échecs fonctionnels** : logo ou somme invalide → même verrouillage
   que la console, signalé, jamais de passation silencieuse.
5. **Rendu et trames** : le boot consomme ses trames (335 en DMG, 186 en
   CGB) pour que le film reste aligné (les entrées des trames de boot
   sont lues aux mêmes cycles). L'animation (défilement, fondu) peut être
   produite nativement à la demande (écran de la trame N calculé depuis
   la chronologie) sans émuler une seule instruction : c'est le
   « shunt vers le natif ».

### Pourquoi pas un état figé

Les HLE existants (`neogeo_bios_boot.h`, ancien `saturn_hle_seed` figé)
figeaient l'état de fin de boot : ils ne suivent pas une ROM, un modèle ou
un bouton pressé. Saturn calcule maintenant sa zone de travail par services
(`saturn_hle_*`) ; sur Game Boy, l'état dépend en plus de la cartouche
(logo, titre, sommes, drapeau CGB), de la variante et des entrées : il doit
être **calculé**.

## Branchement du HLE (28/12, étape H1 du plan SM83)

- `gbl_reset()` = `gbl_power_on()` puis `gbl_boot_reset()`. Une cartouche DMG exécute le programme DMG Rev 1 en natif
  (23 524 216 cycles, aucun fichier) ; l'écran n'est pas rendu et les trames du boot ne sont ni comptées ni livrées à
  la plateforme : le démarrage est silencieux et immédiat à l'image. L'animation reste à produire.
- Une cartouche CGB passe encore par `gbl_skip_boot()` (registres de passation posés) : le programme CGB1 avec
  animation n'est pas écrit (H2).
- Phase du diviseur à la mise sous tension choisie pour que la passation donne le mot `$ABCC` du matériel.
- Logo ou somme invalide : la machine reste verrouillée (`gbl_boot_locked`), comme la console.
- `gbl_skip_boot()` rend exactement l'ancien état : les films TAS, enregistrés avec cet état de départ, l'emploient.
  Les films CGB de Gambatte exécutent toujours le vrai boot ROM (fichier requis) jusqu'à H2.

### Palettes de compatibilité CGB

Voir « Tables de palettes » dans [RECOMPILATION-SM83.fr.md](../RECOMPILATION-SM83.fr.md). La table
`gbl_cgb_palettes.h` est relevée sur le vrai boot ROM exécuté par notre machine ; elle remplace la transcription de
SameBoy, fausse pour dix sommes de titre.

## État du HLE CGB Rev 1 avec animation (28/12) — observations de l'outil

`boot_cgb` (`gbl_boot_hle.c`, variante `GBL_BOOT_CGB1`, `--hle cgb1`) est le programme du boot CGB Rev 1,
instruction par instruction, registres réels dans `gbr`. Il ne force aucune synchronisation : les périphériques
avancent à la frontière d'instruction quand un évènement est dû et les accès tombent au cycle de `gbl_acc_last`,
comme dans l'interpréteur ; le DMA VRAM compte son arrêt du CPU. Les artifices de gel des programmes DMG et AGB
ne sont pas nécessaires. `gbl_reset` l'exécute pour une cartouche CGB (PC et deepeel ; les firmwares META et
Pokitto n'ont pas de mode CGB, décision du propriétaire).

Données : logo et en-tête de la cartouche, tuile « ® » (la même que DMG), et les tables de couleurs
`gbl_cgb_boot_data.h` (`$0012-$0041`, `$06C7-$08FB` : couleurs de l'animation, sommes de titres et 4es lettres,
combinaisons et palettes, touches), produites par `cgb_boot_palettes BOOT.gbc --tables`. Le dessin « GAME BOY »
du boot ROM (`$0607-$06C6`) n'est pas une palette : il n'est pas repris, ses octets de VRAM sont écrits à zéro.
Le programme les efface avant la passation ; seuls l'animation (non rendue) et un boot verrouillé les montreraient.

Vérifications :

- `cgb_boot_palettes BOOT.gbc --hle` (CTest `cgb_boot_hle`, runtime amont) : 563 démarrages synthétiques, état
  sérialisé complet identique au vrai boot ROM — `$143` = `$80/$C0/$84/$88`, les 256 sommes de titre, les 26
  exceptions de 4e lettre, les 256 ensembles de touches tenues, sans éditeur, éditeur tiers, logo faux, somme
  fausse, seconde moitié du logo altérée (la console la démarre). Pour les deux verrouillages, la plage VRAM du
  dessin est masquée.
- `deepeel desync gb-boot --hle cgb1 --itrace` (runtime patché TAS), cartouches CGB `$80`, `$C0`, titre long, DMG
  avec et sans titre connu : identiques, état compris ; 1,14 million d'instructions sur le même chemin ; l'accu
  diffère des instructions 66 014 à 67 509 (il porte la donnée du dessin).
- Passations relevées : CGB `AF=1180 BC=0000 DE=FF56 HL=000D`, cycle 13 042 320 (titre `SYNTH`), 13 046 648
  (titre de 15 lettres) ; DMG `DE=0008 HL=007C`, `B` = somme du titre quand l'éditeur est Nintendo.

**Animation (2 janvier 2027).** L'hôte `_play` accepte `--boot-animation` : les trames du boot sont rendues et
présentées dans la fenêtre commune (`gbl_boot_show`, crochet `gbl_platform_boot_vblank`), et les touches tenues
pendant ce temps atteignent le programme de boot. La bande d'enregistrement commence toujours à la première trame de
la cartouche. Sur une fixture DMG : état après 60 trames identique avec et sans l'option, 5,6 s de plus à l'écran,
bandes identiques. Image non comparée à la console ni au vrai boot ROM ; pas d'essai CGB. Les grandes lettres
« GAME BOY » du boot CGB restent absentes (données du boot ROM non reprises).

Non fait : CGB0 ; films TAS CGB (le vrai boot ROM reste requis dans deepeel, `dp_tas_find_cgb_bios`).

**Films TAS CGB sans fichier : essayé le 2 janvier 2027, non retenu** (observations de l'outil, film Crystal
BizHawk 2.3.2). Le boot simulé est identique au vrai boot à la passation hors film (`desync gb-boot --hle` :
mêmes registres, même cycle, 186 trames). Sous le profil de synchronisation du film, en retirant 184 trames
d'entrées, la RAM de travail comparée au rejeu avec fichier concorde à deux octets près jusqu'à la trame 600,
puis diverge (19 octets à 800, 84 à 1000, plus de 2 000 à 10 000). Le vrai boot tourne avec les réglages
d'horloge du film (`sync_vba_off_clock` = 4, trames découpées pendant LCD éteint) ; le boot simulé placé après
ces réglages ne rend pas la main (la coupure de trame part de l'intérieur de `boot_hle`). Pour le faire : que
`boot_hle` supporte la coupure de trame (ou rende la phase de cette horloge à la passation), puis chercher la
première trame divergente avec `desync`.

## Plan

1. ~~**Outil** `deepeel desync gb-boot`~~ **fait** (voir §Protocole d'oracle).
   Le HLE s'y branche par le symbole faible `dp_gb_boot_hle(DpMach *, int
   variante)` : 0 = passation, 1 = verrouillé, < 0 = impossible.
2. ~~**Squelette dans la runtime**~~ **fait (14/12)** : `gbl_boot_hle.[ch]`
   compilé par instance avec la runtime (`cmake/gb_variants*.cmake`), pont
   deepeel `dp_gb_boot_hle` (`src/mach/m0boy.c`, champ `boot_hle` de
   `DpGblApi`). L'appel au reset sans boot ROM (exploration, rejeu) n'est
   pas branché : seul `gb-boot` l'utilise.
3. ~~**DMG Rev 1 / MGB**~~ **fait (14/12)** — toutes les cartouches DMG de
   `~/dev/m0boy/roms/gb` identiques sur tous les domaines, `state` compris
   (§État du HLE DMG).
4. **Variantes en 1 trame** (DMG BizHawk, CGB BizHawk, AGB) : **fait
   (14/12)** — **AGB** : les 17 cartouches de
   `~/dev/m0boy/roms/{gb,cgb}` identiques au boot AGB réel en mode CGB
   **et** en mode DMG (`--hle agb --dmg-mode`), `state` compris (§État du
   HLE AGB) ; **DMG sans animation** (`--hle dmg-noanim`) : les 17
   identiques ; **CGB sans animation** (`--hle cgb-noanim`) : **identique
   sur 287 cartouches**, les deux branches de `$0143` (CGB **et** DMG — le
   sondage LY de `$007d` restitué, voir §Variantes sans animation).
5. **CGB Rev 1** mode CGB puis mode DMG ; fondu, palette, clavier.
   **Ampleur mesurée (14/12 nuit)** : le boot CGB complet sur Crystal fait
   **1 143 516 instructions, 13 046 680 cycles, 186 trames, ~541 000 accès
   bus** (l'écriture du logo en VRAM attribute map + fondu des palettes
   LCD + échantillonnage du clavier) — deux ordres de grandeur au-dessus des
   quatre variantes en une trame ; l'entrée seule (mode CGB : `$FF70=2`,
   `BGP=$FC`, pointeur HRAM, canaux audio avec forme d'onde `FF30-3F`) est
   déjà relevée dans `--log`. À attaquer par phases : (a) l'entrée, (b) la
   boucle d'écriture du logo (des `ldh (c),a` en rafale à cadence fixe),
   (c) le fondu (écritures `FF68/FF69` par trame), (d) le clavier
   (`FF00` rangée par rangée), (e) la branche DMG.
7. **CGB Rev 0 / DMG Rev 0** : sans oracle sur cette machine — relever
   dès qu'une image est disponible ; en attendant la variante est
   reconnue par empreinte et refuse proprelement.
8. **Détection** : `dp_tas` (SHA-1 `GBC_Firmware_World` du BK2, drapeau
   `GBACGB`) ; sans film, d'après l'en-tête (`$143`) : DMG-only → DMG,
   compatible CGB → CGB, et un choix explicite `--bios-hle VARIANTE`.
9. **Branchement** : `gb_tas_tune` (`src/mach/gb_machine.c`) appelle le
   HLE au lieu de `dp_mach_start_cgb_bios` ; la recherche de fichier
   (`dp_tas_find_cgb_bios`) devient inutile ; l'exploration et le rejeu
   démarrent à la passation ; `--bios` garde le vrai boot ROM comme
   référence (différentiel).
10. **Balayage** : toutes les cartouches de `~/dev/m0boy/roms/{gb,cgb}` ×
   variantes disponibles, zéro divergence ; test `ctest` (`test_gb_boot_hle`)
   qui s'inactive quand les oracles sont absents.
11. **Portage architecture** (§ ci-dessous), version, historique, mise à
   jour de ces fichiers.

## État du HLE DMG (14/12, fin de journée) — observations de l'outil

Le programme du boot DMG Rev 1 est écrit nativement (`gbl_boot_hle.c`,
`boot_dmg`), **instruction par instruction** : chaque instruction du vrai
programme est un pas de coût pris dans la table `gbl_cycles.h`, et chacun de
ses accès bus est joué au cycle où le CPU le fait, **sur le bus de la machine**
(`gbl_wr` / `gbl_rd`). Rien n'est écrit directement dans la VRAM : une
écriture tombe en VRAM sauf si le PPU la bloque, comme pour le vrai boot.

Résultat (`deepeel desync gb-boot ROM.gb`, DMG Rev 1 contre `hle-dmg1`, six
cartouches DMG de `~/dev/m0boy/roms`) : **identique** sur `regs`, `clock`,
`io`, `ie`, `vram0`, `vram1`, `oam`, `hram`, `wram` (mêmes registres, même
cycle 23 524 216, même trame 335). Il reste **10 octets dans `state`** (voir
plus bas). La trace du HLE (`GBL_BOOT_HLE_TRACE=<fichier>`, une ligne
`cycle pc` par instruction) est **identique ligne à ligne** à la trace
d'instructions du vrai boot (`DEEPEEL_TAS_INSTR`) sur les 2 213 110
instructions du boot.

Ce que le travail a établi (remplace les questions ouvertes 1 et 2) :

- **Modèle d'accès de la machine** (mesuré sur la trace d'instructions
  alignée sur le `--log`) : une instruction à un seul accès (`ld (rp),a`,
  `ldh a,(n)`, `ld (nn),a`, `cp (hl)`, `add a,(hl)`…) accède à
  `début + coût − 4` (son dernier M-cycle) ; `push`, `pop`, `call`, `ret`
  accèdent à `début + coût`, tous leurs octets à la fois, l'octet haut d'un
  `push` le premier. L'ancienne note « la lecture voit le registre 4 cycles
  avant la fin » ne valait que pour le premier cas. Coûts de la table :
  `ld (ff00+c),a` 12, `call` 24, `push` 16, `pop` 12, `ret` 16.
- **L'écran est allumé pendant tout le boot DMG** : `LCDC=$91` à la mise
  sous tension, le boot ROM ne l'écrit qu'en `$005D`. Les écritures VRAM en
  mode 3 sont bloquées (`GBL_ACCESS_BLOCK`), pour le vrai boot comme pour le
  HLE : c'est pour ça que le vidage VRAM et les rangées de tuiles laissent
  des trous **au même endroit** des deux côtés. Les « écritures perdues »
  de la note du 14/12 soir n'étaient pas une perte : elles étaient bloquées
  par le mode 3. Le HLE doit donc écrire **au cycle exact**, par le bus.
- **Algorithme des rangées** (`$0095-$00A7`) : la retenue entre dans la
  routine (premier `rl c`), sort à la fin, passe d'un appel à l'autre ; elle
  vient du `cp $34` (1 sauf pour le dernier octet) et vaut 0 pour le premier
  octet (`xor a`). BC est poussé avant la première paire et dépilé avant la
  seconde : **C revient à sa valeur d'entrée** pour le second `rl c`, et
  l'état de BC doit suivre à chaque tour (le `push` suivant pousse le C
  courant). Les rangées vont à `HL` et `HL+2` (`ld (hl+),a ; inc hl` deux
  fois), quatre par octet à `$8010+8n`.
- **Chronologie du défilement** : un pas attend la ligne `$90` **deux fois**
  (E=2), chaque attente étant 12 scrutations (C, rechargé à chaque passage
  de E) ; la première scrutation attend la ligne, les autres tombent dedans.
  132 pas, 335 trames au total. Les deux phases (100 pas, 32 pas) ont le
  même pas ; H compte les pas **sur les deux phases** (les notes sont à
  H=$62 et H=$64, dans la première).
- **Somme de contrôle** : `A = $19 + Σ($0134-$014C) + ($014D)`, le `ld a,b`
  du premier tour compte ; les drapeaux de la passation sont ceux du dernier
  `add a,(hl)` (Z, N, H, C calculés). Un écart de logo verrouille en `$00E9`
  (`jr` sur lui-même), une somme fausse en `$00FA`. Le HLE verrouille au
  même endroit, même registres, et tourne sur place jusqu'à la trame de
  budget (`GblBootInput.lock_frame`, passé par `dp_gb_boot_hle`).

Outils ajoutés à `gb-boot` pour ce travail : `DEEPEEL_GBBOOT_DUMP=DIR` écrit
chaque domaine en brut (`<fiche>.<domaine>`) ; `DEEPEEL_GBBOOT_NOWATCH=1`
enlève les crochets de lecture/écriture du côté réel (la trace
d'instructions reste).

### Résolu (14/12 au soir) : `state` identique, `regs` à `wram` compris

La divergence de 10 octets est levée ; `deepeel desync gb-boot` rend 0 sur
toutes les cartouches DMG disponibles. Trois causes, toutes générales (elles
serviront au CGB) :

1. **Le gel après le dernier accès.** Après la dernière scrutation
   `LY=$90`, les instructions restantes du vrai boot (contrôle du logo,
   somme de contrôle, écriture `$FF50`) ne réveillent aucun dispositif :
   le prochain événement prévu est au-delà de la passation, la vue du PPU
   et du timer reste où la dernière lecture l'a laissée (ligne 144,
   `moved=0`). Le HLE, lui, resynchronisait le bus à chaque accès. D'où
   `b.frozen` : à partir de la fin de la dernière attente de la dernière
   étape, les effets de bus ne passent plus par `at()`/`gbl_sync()` ; la
   passation ne synchronise pas, elle pose `gbr.cyc` et `gbl_insn_cyc`.
2. **La vue du timer à la passation.** La dernière sync complète de la
   machine réelle est le basculement `LY=144` (le début de ligne emporte la
   housekeeping de trame, le timer avec lui) : `tima_sync` = le
   `line_start` de cette ligne. Le HLE le pose à la passation
   (`handoff_timer_view`). Ce n'est pas une triche : c'est la sémantique du
   flip, et la valeur suit toute variation de la chronologie.
3. **`gbl_insn_cyc` à chaque instruction simulée.** Les détails de
   synchronisation de la runtime s'ancrent sur le début de l'instruction
   qui écrit (l'ancre d'allumage LCD `on_at` façon VBA, le retard de `LY`
   des lectures `FF44`…) ; le HLE pose `gbl_insn_cyc` = début de son pas à
   chaque `st`/`ld`/`cart`/`push`/`pop` et lecture de scrutation. C'est ce
   qui alignait aussi les sauts de `poll()` (le saut repose sur
   `gbl_ppu_stable_until`, la prochaine transition de *mode* : sans
   `gbl_insn_cyc`, la lecture se comporte comme celle d'une autre
   instruction et sort une ligne trop tôt).

Détail de coût relevé au passage : `ld (hl),a` = 8, `ld (nn),a` = 16 (accès
au dernier M-cycle, soit `début+12`), `ldh (c),a` = 12, `pop` = 12 (les deux
octets lus en même temps, `début+12`), `push` = 16, `ld a,(rp)` = 8.

## Variantes sans animation (14/12 nuit) — observations de l'outil

Les images « sans animation » de BizHawk sont les mêmes programmes que les
 Nintendo, amputés des attentes :

- **DMG sans animation** (`dmg-noanim`, 256 octets) : plus de logo dessiné,
  de défilement ni de vérification — course directe de `LCDC=$91` (écrit à
  512, comme l'entrée de l'AGB) à une attente `$0075` de la ligne `$98`
  (gagnant 69 324), puis `$007B` de l'enroulement en trame 1 (gagnant
  69 800), puis la fin du son (`$FF25/$FF12=$F3` à 70 324/70 344) et
  `$FF50=$01` (70 700) ; passation 70 704, `A=$01`, drapeaux ZHC, `BC=$0013
  DE=$00D8 HL=$014D`. Les registres de la passation sont ce que le programme
  raccourci laisse : la vérification sautée n'écrit rien sur le bus.
  **Identique sur les 17 cartouches** (la boucle d'événements en attente
  dispatche au cycle propre de l'événement — ici la passation réelle
  dispatche à l'événement même, sans les deux points de l'AGB).
- **CGB sans animation** (`cgb-noanim`, 2 304 octets) : le programme du mode
  CGB de l'AGB (mêmes cycles : drapeau lu à 66 244, `KEY0` 66 296, pop
  66 316, fin du son 70 804/70 824, `$FF70` 71 068, `$FF50` 71 184,
  passation 71 188). `BC=$0000` à la passation (l'AGB laisse `$0100`).
  **Identique sur toutes les cartouches** (MBC0/3/3+RTC/5). La clé : la
  seconde attente n'est pas une temporisation mais un sondage — `$007d`
  lit `$FF44` (LY) toutes les 32 cycles jusqu'à lire `$00`, et la lecture
  gagnante (70 292) est un accès device qui sync le PPU exactement au
  crossing de la ligne 152, là où l'horodatage LY=153 (`q153`, `state+…-4`)
  est pris — un simple rejeu de temporisation le laissait 444 cycles trop
  tard (`q153` 0 au lieu de 14, l'octet qui manquait). Après le sondage :
  les seize tours de la boucle `inc a` de `$0083`, les 26 nops jusqu'au
  `ld a,$f3` de `$00A2`, puis la boucle d'événements en attente jusqu'à la
  passation.
  **La branche DMG aussi** : la routine de `$0200` fait son propre calcul
  (`xor $3f ; and $c4 ; bit 7,a`) et saute à `$0210` sur cartouche DMG —
  les palettes d'attributs par `$FF6A/$FF6B` (seize octets, vingt cycles
  chacun), la palette BG par `$FF68/$FF69` (huit octets), puis `$FF4C=$04`,
  et retrouve **le même sondage d'enroulement et la même passation**, douze
  cycles plus tard (71 200 ; l'horodatage `q153` y vaut 26 — la lecture
  gagnante tombe à 70 304, la maille de 32 cycles du sondage n'y coupe pas
  pareil). Le bloc de décision mesure 40 cycles de la lecture du drapeau au
  premier `ld a,$80` (quatre de plus que la table des opcodes, mesuré à
  l'oracle). La valeur du verrou `KEY0` est celle de l'arithmétique de la
  routine, pas `flag & $c0` : l'en-tête dégénéré `$FF` d'une cartouche
  tricheuse l'a montré. **Identique sur 287 cartouches** : 285 DMG par la
  nouvelle branche, les CGB par le chemin existant (MBC0/1/2/3/3+RTC/5).

Outil : le variant `GBL_BOOT_DMG_NOANIM`/`GBL_BOOT_CGB_NOANIM` est reconnu
par `--hle dmg-noanim` / `--hle cgb-noanim` (numérotation de `DpGbBoot` :
6 et 7 ; sameboy 8-10 reconnus et refusés proprement).

## Questions ouvertes

1. ~~Algorithme exact des rangées de tuile du logo~~ **établi et reproduit**
   (VRAM identique, §État du HLE DMG).
2. ~~Chronologie des 132 pas du défilement DMG~~ **établie** (§État du HLE
   DMG) ; reproduite à l'instruction près.
3. Découpage exact de l'attente CGB (698 976 → ~12 915 000) : 486 135
   scrutations de `IF`, 107 réécritures de palettes ; quelles boucles
   attendent quoi, et d'où vient l'écart de 328 cycles entre deux ROM.
4. Cartouches à sommes ou logo invalides : quel état laisse le boot CGB
   avant de verrouiller ? (relever).
5. Tables de données du boot ROM CGB : **décidé** (recalcul, sinon table
   en dur par plateforme). Reste à savoir si le recalcul couvre toutes les
   entrées ; le balayage des cartouches le dira.
6. DMG Rev 0 et CGB Rev 0 : aucun oracle disponible sur la machine.
7. Correspondance exacte du nom `GBC_Firmware_World` (BizHawk) avec une
   des images ci-dessus (la table de fermetures de BizHawk n'a pas été
   trouvée sur cette machine).
8. ~~Le HLE doit-il aussi tourner dans les firmwares m0boy ?~~ **Oui**
   (décision du 14/12). Conséquence à chiffrer : coût flash et RAM du
   module sur SAMD21 et LPC11U68 (`m0bench`), version de firmware à
   incrémenter (`targets/meta/VERSION`, `targets/consoles/pokitto/VERSION`).

## Architecture : ce qui n'est pas mainline en GB/GBC

Mainline (Saturn, Neo Geo, GP32, MSX, NES…) : la machine vit dans
m0boy `targets/<console>/runtime/`, son pont dans deepeel
`src/mach/<console>_machine.c`, son profil dans `src/profiles/<console>.c`,
ses réglages de compatibilité **dans l'arbre** (`SAT_COMPAT_PROFILE`), le
HLE de BIOS dans la runtime m0boy (`neogeo_bios_hle.c`, `gp32_hle.c`).

| écart GB/GBC | état actuel | portage |
|---|---|---|
| réglages de synchronisation | patch de construction `cmake/m0boy-tas-compat.patch` (73 hunks) appliqué à une **copie** du runtime | porter les hunks dans l'arbre m0boy, retirer `PATCH` |
| boot ROM CGB | échange de pages `memcpy` dans `dp_mach_map_cgb_bios` (`src/mach/m0boy.c`), image portée par `DpTas` ; aucun HLE dans la runtime | HLE `gbl_boot_hle.c` **dans la runtime m0boy** (comme Neo Geo et GP32) ; le vrai boot ROM seulement comme référence |
| HLE de boot | seul DOS le porte côté deepeel (`dp_machine_dos_hle`) ; Saturn/Neo Geo figent un état | GB/GBC : programme natif dans la runtime, pas d'état figé |
| recherche du boot ROM | `dp_tas_find_cgb_bios` fouille `DP_FIRMWARE_DIR` | supprimée avec le HLE |
| commande | `deepeel ROM` générique, pas de `deepeel gb …` | à évaluer (les autres consoles ont `deepeel <console> play/explore`) |
| runtime | `targets/meta/runtime/gbl_*` (nommée d'après la META, partagée avec Pokitto) | inchangé : c'est la maison historique et partagée de la machine GB |

Attention : `../m0boy/CMakeLists.txt` et `targets/{neogeo,saturn}` sont
modifiés (non commités) par une autre session au moment de ce relevé ;
`src/core/desync_run.c` et `desync_watch.*` aussi dans deepeel (toujours
vrai le 14/12 après-midi : `gb-boot` ne passe pas par ces fichiers).

## État du HLE AGB (14/12 au soir) — observations de l'outil

`boot_agb` est écrit (m0boy `gbl_boot_hle.c`, variante `GBL_BOOT_AGB`,
`--hle agb`) : le boot AGB n'efface pas la VRAM, il attend la ligne 144 de
la trame 0, lit le drapeau CGB de la cartouche (`$0143`) pour choisir son
mode (CGB : `KEY0` = les deux bits hauts de `$0143` ; DMG : les palettes
de compatibilité de l'AGB,
`KEY0=$04`), attend l'enroulement en trame 1 (`LY=0`), puis `NR25/NR12=$F3`,
`$FF70=0`, `$FF50=$11`. Chronologie calée sur les traces `--log` de Crystal
(mode CGB) et Super Mario Land (mode DMG) : passation à 71 188 / 71 200
cycles, trame 1, `A=11 F=Z BC=$0100 DE=$0008 HL=$007C`.

Deux points d'entrée relevés :

- les quatre premiers octets HRAM (`$FFFA-$FFFD` = `39 01 2E 00`) sont
  écrits par des `ld (nn),a` (accès `début+12`) ;
- **les pokes de mise sous tension d'une image de 2 304 octets** : côté
  réel, `dp_mach_start_cgb_bios` écrit `DIV=0`, `LCDC=0` (l'écran démarre
  éteint, la première ligne est allongée par l'allumage à 512) et force
  `IF=0`. Le HLE les reproduit à l'entrée pour CGB0/CGB1/AGB (le boot DMG
  de 256 octets n'en a pas : l'écran est allumée dès la mise sous tension).

Résultat (14/12 au soir) : **identique sur tout le balayage** — les 17
cartouches de `~/dev/m0boy/roms/{gb,cgb}` × {mode CGB, mode DMG
(`--hle agb --dmg-mode`)} rendent « identical over 1 frame(s) », état
sérialisé compris (le mode DMG passe à 71 200 cycles comme le réel, le
mode CGB à 71 188) ; DMG Rev 1 et `ctest gb_boot` inchangés. Les trois
divergences restantes du soir ont toutes été levées dans la passation :

1. **`KEY0` n'est pas une constante** : le boot écrit dans `$FF4C` les
   **deux bits hauts de `$0143`** — Crystal ($C0) reçoit `$C0`, une
   cartouche compatible CGB au bit 6 nul (Link's Awakening DX, `$80`)
   reçoit `$80`. Le HLE écrivait `$C0` fixe : 1 octet d'`io` divergent.
2. **Les derniers syncs complets du boot sont les événements en attente,
   pas les écritures** (watchpoints gdb sur `rtc.cycle_anchor`, adresse
   repérée par valeurs, trace de `rtc_sync` : le chemin d'écriture de
   l'interpréteur réel ne fait **jamais** `gbl_sync` sur ces écritures).
   Après la boucle d'attente gagnante, les événements de périphérique
   restants (le retournement de ligne 0→1 de la trame 1, entre autres)
   sont dispatched par l'interpréteur **au cycle propre de l'événement**
   (première frontière d'instruction, deux points après) — c'est le
   dernier sync complet du boot (ancrage RTC = ce cycle, 70 736). Le HLE
   dispatche maintenant chaque événement tombant avant la passation
   (`at(gbr.next_evt + 2)` en boucle) puis gèle la queue — ce qui pose
   aussi `tima_sync`, l'état de ligne PPU et l'ancrage RTC (`cycle_anchor`
   = 70 736, `subsecond` = 2×, l'écart de 256 résiduel n'était qu'une
   erreur de lecture d'adresse : le champ visé était `days`).
3. **La chronologie de la branche DMG** : la région `$0213` fait **36**
   cycles et la région `$025b` **192** (et non 64/172) ; relevés côte à
   côte `--log` côté réel / `GBL_BOOT_HLE_TRACE` côté HLE, l'écart de +8
   se décomposait en +28 (région `$0213`) et −20 (région `$025b`).

Outil : `--log` trace maintenant aussi le côté B (HLE) du `desync gb-boot`.

Le coûts de la table (`gbl_cycles.h`) à retenir pour ce boot : `ld (nn),a`
16 (accès `début+12`), `ldh (n),a` 12 (accès `début+8`), `ld (hl),a` 8,
`ldh (c),a` 12 (accès `début+8`), `pop` 12 (les deux octets à `début+12`),
`push` 16 (à `début+16`), `jr nz` non pris 8 / pris 12 — le `jr` de
l'itération gagnante d'une boucle d'attente **n'est pas pris** : `poll()`
renvoie le début de l'itération, il faut consommer `ldh`+`cp`+`jr` (28
cycles) avant la suite, la lecture du `ldh` étant celle que `poll()` vient
de faire.
