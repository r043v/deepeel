# SNES — référence matérielle et runtime de deepeel

Ce que m0boy et deepeel modélisent de la machine SNES, et ce qui a été
vérifié. Extrait et mis à jour depuis `../m0boy/docs/platform/snes/README.fr.md`, les sources
`../m0boy/targets/snes/runtime/` et `src/mach/snes_machine.c`. Pour l'état
des cartouches et coprocesseurs, voir [MAPPERS.fr.md](MAPPERS.fr.md) ; pour
les particularités du profil Snes9x 1.43, [SNES9X-143.fr.md](SNES9X-143.fr.md) ;
pour la synchronisation des films, [SYNC.fr.md](SYNC.fr.md).

Les nombres sur ROM réelle sont des observations de l'outil (machine concrète,
RAM à zéro, registres événementiels statiques), pas des mesures de matériel.
Le cœur matériel et le profil de compatibilité `snes9x` sont distincts : les
écarts du profil sont isolés dans `s9x_idle_skip`/`mdma_bulk` et décrits
dans [SNES9X-143.fr.md](SNES9X-143.fr.md).

## Lancer et tester

```sh
cmake -G Ninja -B build . -DBUILD_TESTS=ON && ninja -C build
build/bin/snes_host chemin/vers/cartouche.sfc --frames 120 --capture logs/snes.ppm --wav logs/snes.wav
./build-nolto/bin/test_snes_runtime   # ou ctest --test-dir build -R snes_runtime_bus_interrupt
```

La capture du harnais est une image PPM 256 × 224, le son un WAV 32000 Hz
stéréo. Les ROMs restent hors du dépôt.

## La machine

- **65C816** : les 256 opcodes interprétés (la matrice WDC : pénalités de
  page, de largeur et de page directe ; le mode décimal dans les deux
  largeurs, la même formule BCD des deux chemins ; l'émulation) et
  recompilés — l'émetteur pose le MDR du fetch à chaque instruction, si bien
  que les lectures en bus ouvert donnent la même valeur des deux chemins.
  Les vecteurs suivent le mode du processeur (BRK/COP/NMI/IRQ prennent la
  table native $FFE4-$FFEE ou celle d'émulation $FFF4-$FFFE). Les JMP
  indirects (abs) ($6C) et [abs] ($DC) lisent leur pointeur dans le banc 0
  (avec le repli de page $xxFF pour (abs)), tandis que (abs,X) ($7C) le lit
  dans le banc programme K ; aucun ne passe par DBR. Ce point est couvert
  par `cpu_indirect_bank_test` (Star Ocean utilise `JMP ($001E)` pour
  aiguiller vers une table en WRAM).
- Les lectures, écritures et opérations ALU à adressage direct (sans index)
  prennent trois cycles S-CPU de base. Les modes indexés, les accès à
  16 bits et une page directe désalignée gardent leurs cycles supplémentaires.
- **Unité de multiplication/division** ($4202-$4217) : WRMPYA (8×8 non signé →
  produit $4216/7, le multiplicateur restant dans $4214) et WRDIV (16/8 non
  signé → quotient $4214/5, reste dans $4216/7 ; division par zéro = $FFFF et
  le dividende). Le résultat est disponible dès l'écriture (les cycles de
  calcul de la puce ne sont pas modélisés).
  Le port WRAM et la SRAM sont mappés ; les modes de cartouche (LoROM, HiROM,
  ExHiROM), la SRAM et les coprocesseurs sont détaillés dans
  [MAPPERS.fr.md](MAPPERS.fr.md).
- **PPU** : VRAM/CGRAM/OAM et leurs ports (lecture VRAM avec son
  préchargement, adresse OAM rechargée à l'entrée en VBlank), le DMA général
  (modes 0-7) et le HDMA (tables directes et indirectes, une unité par ligne
  affichée pendant le HBlank), les timers d'IRQ H/V ($4207-$420B, le niveau de
  TIMEUP), les compteurs H/V verrouillés par $2137 ou $4201 (le point H est
  déduit des cycles de la ligne) et le produit du mode 7 ($2134-$2136).
- **Rendu**, une ligne à la fois (la ligne d'écran y est la ligne PPU y+1) :
  les modes 0 à 7 — offset-per-tile (2, 4, 6), direct color, hires 5/6, mode 7
  avec EXBG, scroll et centre sur 13 bits —, le pseudo-hires, la mosaïque, les
  objets (32 sprites et 34 tuiles par ligne, rotation de priorité, retournement
  par moitiés des sprites rectangulaires, entrelacement), les deux fenêtres et
  leur logique (TMW/TSW masquent la couche dans la zone), le sous-écran et la
  math de couleur ($2130-$2132), l'overscan (VBlank à la ligne 240, lignes
  8-231 affichées). La sortie reste 256 × 224 : une paire hires est moyennée,
  l'entrelacement n'affiche qu'une trame. Les lignes gardent les registres tels
  que le code les a laissés : une écriture dans une ligne atteint la suivante.
- **APU** : le SPC700 interprété (les 256 opcodes avec leurs cycles, +2 par
  branche prise ; les timers à 8/64 kHz, un compteur 8 bits comparé à la
  cible, 0 valant 256, remis à zéro quand le bit de marche monte ; sorties
  $FD-$FF sur quatre bits, effacées à la lecture), la RAM A de 64 Kio et l'amorce IPL
  simulée en C avec la durée de chaque instruction SPC700 de l'amorce.
  Le DSP rend l'écho (le tampon dans la RAM A, le FIR à huit prises, le
  feedback, le EDL et les EVOL, les écritures coupées par ECEN), le bruit
  ($4E, le LFSR de $6C), la modulation de pitch (PMON) et l'interpolation
  gaussienne — les algorithmes du noyau bsnes ; l'échantillon stéréo sort
  tous les 32 cycles SPC (1024000/32000), le rythme du ring est celui
  d'une SNS et le WAV du harnais est à 32000 Hz.
  À la remise à zéro, le S-SMP efface la plage `$01–$EF`, puis publie
  `$AA/$BB` sur les ports 0 et 1. Le S-CPU place la destination dans
  `$2142/3`, le type de commande sur le port 1, puis `$CC` sur le port 0.
  Le type de commande sélectionne un transfert ou un saut à la destination.
  Pour chaque octet, le S-SMP lit la donnée, renvoie le compteur du port 0,
  puis écrit l'octet en ARAM. Les accès aux ports `$2140–$217F` et les
  tranches de trame synchronisent les deux processeurs. La simulation
  avance à la granularité de l'instruction SPC700. Le runtime accepte une
  fréquence SPC700 de substitution pour les replays de référence.
  Le S-DSP rend huit voix BRR
  (filtres, bouclage, drapeaux de fin) avec ADSR ou GAIN, le pitch compteur
  et les volumes, dans un anneau que le harness et la fenêtre drainent à
  32000 Hz.
- **Pad** : un contrôleur en lecture série ($4016) et automatique ($4218,
  temps approximé à trois lignes).
- **Cartouches et coprocesseurs** : la détection et l'état de support de
  LoROM/HiROM/ExHiROM, SRAM, DSP-1, DSP-2/3/4, SuperFX/GSU, SA-1, S-DD1,
  SPC7110(+RTC), OBC1, CX4, ST010/ST011 et S-RTC, ainsi que les puces non
  émulées (DSP-3, ST018, BS-X, Sufami Turbo), sont dans
  [MAPPERS.fr.md](MAPPERS.fr.md). Les observateurs `snes_sinks` (`SNES_TRACE`)
  couvrent les lectures ROM (index physique SPC7110 compris), la RAM de
  cartouche, les registres et fenêtres des puces, le DMA/HDMA et les
  transferts GSU/SA-1 ; `snes_sa1_sinks` expose en plus les accès et
  transferts SA-1.
- **Timing du bus** : le DMA général et le HDMA volent leur temps de bus au
  CPU, compté en cycles maîtres (DMA : 18 de démarrage, 8 par canal, 8 par
  octet ; HDMA : 18 par ligne, 8 par canal, 8 par octet, 16 par pointeur
  indirect) et payé en cycles CPU de six, le reste reporté. La tranche
  d'atterrissage d'un DMA lancé en plein milieu est approximative (le total
  sur la trame est exact). Le budget du CPU compte des cycles de six cycles
  maîtres ; chaque accès plus lent ajoute son supplément (lecture des octets
  de l'instruction comprise) : 8 pour la WRAM, la zone cartouche basse et la
  ROM lente, 12 pour $4000-$41FF (les ports manette série), 6 pour les
  registres et, quand MEMSEL ($420D) bit 0 est levé, pour la ROM des banques
  $80-$FF. Le rafraîchissement de la WRAM retient le CPU 40 cycles maîtres par
  ligne ; le reste sous six cycles est reporté. Les cycles internes restent à
  6. Le SA-1, sur ses propres bus, n'est pas concerné. Testé par `speed_test`.
  Le S-SMP et le S-DSP gardent le temps complet de leur ligne. Le H-IRQ en
  dessous du dot 256 coupe la partie visible à son dot ; au-delà, il reste sur
  la frontière après le HDMA. Éteindre les deux timers ($4200) retire
  TIMEUP.

### Région et manettes

Le code de destination de l'en-tête choisit la région : une cartouche PAL
tourne sur 312 lignes par trame (70 928 cycles CPU, horloge CPU 3 546 895 Hz
face au S-SMP) au lieu de 262 (59 562 cycles, 3 579 545 Hz), et $213F bit 4 le
signale. La seconde manette est absente par défaut (données à 0) ; l'option
`--input2 fichier` de l'hôte la branche, avec le même format de script que
`--input` : lecture série par $4017 et lecture automatique dans $421A/B. Ni
multitap ni souris.

### Ce qui n'est pas modélisé

Le délai de cinq échantillons du KON, les entrées EXTL/EXTR, les tables ADSR
prises une à une (les formes et les périodes documentées sont celles du code) ;
les changements de registres PPU au milieu d'une ligne, la trame impaire de
l'entrelacement, la largeur 512 en sortie ; la tranche où atterrit un DMA lancé
en plein milieu d'une tranche (le total sur la trame est exact) ; le HTIME
au-delà du dot 256 (la comparaison tombe sur la frontière après le HDMA) ; la
table de cycles du SPC700 et son DIV en dépassement n'ont pas été comparés à
une machine ; le temps de lecture automatique exact ; la ligne courte et la ligne longue des
trames impaires (NTSC et PAL entrelacé). Les jeux dont les régions recompilées s'étendent
au-delà d'une frontière de ligne s'arrêtent à l'instruction suivante du mode
rapide : le contrat native == interpréteur est celui du mode précis.

## Le recompilateur 65C816 → C

Comme le HuC6280 de la PCE : une instance d'instruction est une adresse
24 bits sous un contexte (K, DBR, page directe, drapeaux M/X/E), la marche
statique part du vecteur de reset et suit ce qu'elle prouve — chaque
instruction porte le contexte *résultant* de ce qui la suit (un SEP, un
XCE ou un TCD le change) et les régions n'enchaînent que l'instance qui
porte ce contexte-là —, et le
dispatcher n'entre dans une région que si le contexte de la machine
correspond encore. Les régions se construisent contexte puis adresse (le
tri (pc, contexte) du map entrelace les instances d'un même span sous ses
plusieurs contextes et les éclate, comme sur la PCE — même correction,
même jour). Le mode précis vérifie le budget après chaque
instruction et sort avant toute accès possible à l'I/O ; le mode rapide ne
vérifie qu'aux étiquettes — c'est lui qui exécute les formes longues et
les lectures en bus ouvert à l'intérieur d'une région.

```sh
build/bin/m0recomp --system snes cart.sfc --target desktop -o projet --meta-precise
host/build/cart_host --interp --coverage cov.txt   # le profil, 120 images de jeu
build/bin/m0recomp --system snes cart.sfc --target desktop -o projet --meta-precise --coverage cov.txt
```

`--snes-sweep` ajoute au parcours les cibles des JSR, JMP, JSL et JML
trouvés dans toute la cartouche (`m0boy/sweep.h`) : chacune sous les deux
contextes les plus fréquents du parcours dans la même tranche de 32 Kio
(64 Kio en HiROM) du fichier, aucune dans une tranche où rien n'a été
atteint. Ces instances spéculatives ne s'exécutent que si la machine arrive
à cette adresse sous ce contexte ; elles prennent ce que `--meta-code-budget`
laisse, 16 384 sans budget, et grossissent le projet (Dr. Mario avec son
profil exploré : 13 466 à 27 012 instructions, construction deux fois plus
longue, empreintes natives et interpréteur égales à 120, 900 et 3 000
trames). Le budget retire désormais les instances au-delà de la limite, les
dernières atteintes d'abord ; avant, il était sans effet sur SNES.

La couverture est celle du S-CPU (le SA-1, SPC700 et le GSU, jamais
recompilés, n'y entrent pas) et chaque contexte est lu dans les registres au
moment de l'instruction. Les profils produits avant cette lecture portaient le
contexte du début de la tranche : à régénérer. La lecture des profils associe
désormais `(PC, contexte)` sans collision de bits (le PC est en bits 35–58) :
plusieurs contextes d'une même adresse ne s'écrasent plus.

La recompilation totale du 65C816 est vérifiée par
`tests/test_snes_recomp.py` (`snes_recompilation_total`) : les 256 opcodes
sont générés sous 8 contextes (K $00/$80, DBR $00/$7E, page directe $0000/$0040,
M/X 8/16 bits et émulation), puis exécutés une instruction à la fois en natif
et en interpréteur ; registres, drapeaux, cycles, mémoire, MDR de bus ouvert et
PC concordent sur les 2 048 cas. Le test a révélé et verrouille trois
corrections : les deux formes longues de `SBC` ($EF/$FF) manquaient à la
table, `WDM` ne lisait pas son octet réservé dans l'interpréteur, et `JSR abs`
laisse le MDR sur l'octet haut après les deux écritures de pile.

Sans joueur ni script, `--explore TRAMES --random GRAINE` (avec
`--coverage`) fait jouer la cartouche à l'explorateur commun
(`targets/common/host/m0_explore.h`) : des segments de 8 à 40 s repartant du
début ou d'une copie de la machine prise là où du code inédit a été atteint ;
les deux boutons de l'explorateur changent de paire à chaque segment (B/Y,
A/X, B/A, L/R, Select/Y). L'exploration tourne sur l'interpréteur, sans son
conservé. Observations à 30 000 trames, graine 1, contre 3 000 trames sans
entrée (adresses couvertes) : Dr. Mario 4 787 contre 1 354, Yoshi's Island
5 108 contre 1 880, Bucket 4 240 contre 3 892, Illusion of Gaia 3 572 contre
3 556 (le jeu reste bloqué).

`--rom-trace-out TRACE` (suffixe `.gz` : compressée) consigne dans l'ordre
les accès à la ROM et à la RAM de cartouche d'une exécution, au format commun
de `targets/common/host/m0_rom_trace.h`, lu par `build/bin/m0romsim ROM
TRACE`. L'exécution passe par l'interpréteur, avec les mêmes empreintes. Les
octets d'instruction du S-CPU sont des « fetches » ; ses données, les
vecteurs, le DMA, le HDMA, le SuperFX et le SA-1 des lectures de données.
Les coûts simulés par `m0romsim` sont ceux du firmware Game Gear : ils ne
disent rien d'un portage SNES.

Un hôte compilé avec `SNES_TRACE` peut aussi poser les observateurs de
`snes_sinks` (`snes.h`) : chaque octet de ROM lu avec son usage (donnée,
fetch, DMA, GSU, SA-1), la RAM de cartouche (SRAM, RAM du SuperFX, BW-RAM vue
du S-CPU), les registres de la page d'E/S et des coprocesseurs, et chaque
transfert DMA ou unité HDMA (canal, adresse du bus A, registre du bus B,
octets). La BW-RAM est observée sur les deux bus et lors des transferts
internes.

La recherche de profil commune enchaîne ces parties et fusionne leurs
couvertures (adresses, contextes, compteurs) :

```sh
python3 tools/profile/m0search.py run --system snes --harness build/bin/snes_host \
    --rom cart.sfc -o output/snes-search --frames 1500 --sessions 4 --seed 7
build/bin/m0recomp --system snes cart.sfc --target desktop -o projet --meta-precise \
    --coverage output/snes-search/coverage.merged
```

La session `explore` est celle de `--explore` (trames × sessions), suivie de
la session sans touches et des rejeux `--input` ; `--no-explore` les remplace
par des scripts tirés au hasard. `compile.sh` et `play.sh`, liés aux
firmwares de console, ne s'appliquent pas au SNES.

Le balayage de la collection (`tools/snes_sweep.py`) enchaîne les deux pour
chaque `.sfc`/`.smc` d'un répertoire : le harnais interpréteur joue les
trames (le profil), le convertisseur repasse avec, et l'hôte du projet
construit doit imprimer le run_hash et les cycles de son `--interp` —
`python3 tools/snes_sweep.py roms/snes --frames 300`, le bilan va dans
`logs/snes_sweep.txt`. Un répertoire sans ROM se déclare et sort à zéro.

## Ce qui a été vérifié

- Les tests C de runtime (`test_snes_runtime`, cible `snes_runtime_bus_interrupt`) :
  le bus et ses miroirs, la SRAM, les en-têtes (`header_test`), le S-DD1
  (`sdd1_test`, incluant la détection et le DMA décompressé), les nouvelles
  puces (`extra_mappers_test`, `spc7110_stream_test`, `cx4_test`, `upd_test` : OBC1, S-RTC, SPC7110, CX4, DSP-2/3/4,
  ST010/ST011),
  les interruptions (les deux voies, l'émulation et le natif), les appels
  longs, WAI/STP, le DMA et le HDMA (table qui peint la CGRAM), les timers
  d'IRQ (H chaque ligne, V une ligne, le niveau sans lecture de $4211), le
  DMA vidéo, les ports OAM/CGRAM, les limites d'objets, les modes 2/3/5/7,
  l'amorce APU complète (un programme uploadé par le protocole IPL réel arme
  une voix, l'échantillon attendu arrive dans le ring ; la signature $AA/$BB
  de la remise à zéro vérifiée), l'écho du DSP (les écritures dans le
  tampon, stoppées par ECEN) et le bruit (le LFSR sème et alterne les
  signes), la multiplication et la division ($4202-
  $4217, division par zéro comprise), les fenêtres (les deux fenêtres, leurs
  inversions, la logique par couche, TMW/TSW), la math de couleur
  ($2130-$2132 : le clip noir, la prévention, l'addend fixe ou sous-écran,
  l'addition et la soustraction, le half), la mosaïque et les périodes des
  timers SPC700.
- **Star Ocean (Japan)** (S-DD1, 6 Mio/48 Mbit hors dépôt) et le film
  `fuzi2-starocean.smv` (TASVideos 493M, Snes9x 1.43 improvement7) : profil
  `snes9x`, S-DD1 et profil d'horloge APU 15. Le watch visible du film entier
  se termine sur `TAS movie played to its end (407606 frames)` sans divergence
  d'écran (seuil 5 %) ; les fenêtres mémoire ciblées et le journal des
  correctifs sont dans [SYNC.fr.md](SYNC.fr.md). La VRAM à la trame 1800
  diffère de la référence bsnes de 53 octets sur 65 536.
- Le e2e (`snes_native_end_to_end`) : un ROM synthétique dont la queue
  charge par LDA long,X, stocke en STA long et lit un bus ouvert — le
  projet `--meta-precise` imprime le run_hash de son `--interp` (marche
  statique puis profil), la capture est le fond rouge attendu, et la même
  égalité tient en mode rapide, seul mode où ces instructions restent dans
  une région. Le profil seul ajoute une cible hors marche statique, et le
  budget de code coupe les instances au-delà de la limite.
- `snes_recompilation_total` : 256 opcodes × 8 contextes, natif = interpréteur
  (état complet, MDR compris) ; `snes_machine_dsy4` (deepeel) : la carte DSY4
  déclare les domaines de chaque puce attachée.
- **Dr. Mario (Japan)** (LoROM rapide, 512 Kio, hors dépôt) démarre : écran
  titre, menu d'options puis partie avec un input scripté (Start au titre,
  Start pour lancer). Sans input, à 900 images : `run_hash=d53fed3b
  image_hash=aed1066f audio_hash=82f41d3f` (cycles 52300858). Le jeu sert son
  programme APU par le protocole IPL et se sert de l'unité de
  multiplication/division.
- **Bucket** (homebrew, 256 Kio LoROM) démarre : après 120 images l'écran
  montre son fond pointillé animé et le seau — les sprites du bas — suit la
  croix ; `run_hash=331736b3 image_hash=fb247078 audio_hash=80e25805`. Bucket
  ne boote pas le S-SMP (A-RAM vide, pas de poignée de main) : son silence est
  le silence du jeu, pas un manque du cœur. Après la simulation cadencée de
  l’IPL, le condensat d’état à 120 trames est `3dc9f92e`. Une mesure avant
  et après ce changement donne les mêmes condensats d’image (`fb247078`)
  et d’audio (`88eeaef5`).
- Les cartouches de diagnostic locales (`output/snes/`, hors dépôt), à 120
  images : CPUADC `run_hash=61edca5d image_hash=193109ab`, CPUMOV
  `run_hash=c1a11f96 image_hash=1fdcbf5f`, CPUMSC `run_hash=fda384b0
  image_hash=b8365ff3`.
- **Yoshi's Island (Europe)** (SuperFX, hors dépôt) affiche « Nintendo
  Presents », la sélection de langue et l'écran titre avec son île en 3D ;
  avec des appuis sur Start il enchaîne sur l'introduction racontée (suivie
  jusqu'à 6 000 images). À 300 images : `run_hash=3793bb48 image_hash=b622aac1
  audio_hash=fe83d0ef`. Avec des appuis scriptés sur Start, A et B, le jeu
  passe le prologue et ouvre son premier niveau : Yoshi y marche, les panneaux
  d'aide s'affichent, bébé Mario se fait éjecter et le compte à rebours
  tourne (comparé à l'œil à snes9x jusqu'à 9 500 images ; ensuite les deux
  parties divergent, la même suite d'appuis ne produisant plus le même jeu).
  Le niveau n'a pas été terminé. Trois
  défauts bloquaient le jeu : HTIME/VTIME composés comme une paire à verrou
  (les IRQ de découpage d'écran manquaient), le DMA facturé 8 cycles CPU par
  octet au lieu de 8 cycles maîtres (la routine de VBlank débordait), et
  l'amorce APU qui prenait l'octet de commande d'une fin de bloc pour le
  premier octet du bloc suivant (programme son décalé, S-SMP planté). La
  multiplication $4202/$4203, signée par erreur, découpait le bas du logo.
  Le film TASVideos 2751M (`masterjunv3-yoshisisland-glitched.lsmv`, 4 660
  trames) est enregistré sur la ROM USA V1.0 (`CB472164C5A71CCD3739963390EC6A50`,
  SHA-256 `9b495746…`), présente hors dépôt ; le rejeu de 4 660 trames
  concorde avec bsnes v085 sur la mémoire (voir
  [SYNC.fr.md](SYNC.fr.md)), à quelques octets transitoires de frontière de
  capture près. La ROM Europe locale ne résout pas le film dans
  `deepeel tasdb`.
- **Illusion of Gaia (USA)** (HiROM, 2 Mio, hors dépôt) affiche « Nintendo
  PRESENTS », le logo Enix, la Terre, l'écran titre « PUSH START BUTTON »
  (`run_hash=d2f69205 image_hash=ffee92d9 audio_hash=34fbfc8f` à 1 800 images)
  puis, sans entrée, sa démonstration (les bateaux en mode 7, les statues et
  leur texte, suivie jusqu'à 7 200 images). Avec des appuis scriptés sur Start
  puis A, il ouvre une partie et arrive dans la salle de classe, avec son
  bandeau d'état (comparée à l'œil à snes9x jusqu'à 12 000 images ; la suite du
  jeu n'est pas vérifiée). Deux blocages précédents : `TAX`/`TAY` suivaient la largeur de A
  au lieu de celle des index (`STP` à `$83:E087`), et le S-SMP démarrait une
  instruction avant d'en avoir les cycles (écran noir à `$82:8BAC`).

Pour chacune de ces ROMs, le projet `--meta-precise` imprime le résultat de son
`--interp`.

**Images comparées à snes9x** (cœur libretro), à la précision des cinq bits
par canal : sans entrée, Illusion of Gaia (image 1 800) et Bucket (image 120,
égale à l'image 116 de snes9x) coïncident au pixel près avec une image de
snes9x ; Dr. Mario (900) en diffère de 30 pixels au plus près. La démonstration d'Illusion of Gaia et
l'introduction de Yoshi's Island ont été comparées à l'œil : mêmes scènes, des
écarts de phase d'animation, et un fond plus blanc sur l'introduction de
Yoshi's Island. Ce sont des comparaisons à un émulateur, pas à une console.

En mode natif, l'horloge du CPU est tenue à jour avant chaque accès à l'I/O
d'une région recompilée, et `BRK`/`COP` prennent le vecteur du mode courant
(le recompilateur les inversait : Illusion of Gaia, qui appelle son système
par `COP`, divergeait de l'interpréteur).

## La cible PC

`--target pc` écrit le projet SDL2 : la fenêtre joue à la résolution native
256 × 224, le son est le ring du DSP à 32000 Hz, la cartouche est embarquée.
Clavier : flèches, Z = B, X = A, A = Y, S = X, Q/E = L/R, Entrée = Start,
Maj = Select, Échap quitte ; la manette mappe A/B/X/Y et ses épaules.
L'empreinte vient de `snes_hash.h`, partagé avec le harness : une session
jouée dans la fenêtre imprime le `run_hash` et l'`audio_hash` du harness —
`tests/test_pc_target.py` le vérifie avec un script rejoué des deux côtés,
et la fenêtre tourne tête-bêche sur la CI (SDL2 requis).

## Chantiers suivants

Le multitap et la souris, le timing et la contention du DMA du SA-1, la
recompilation du SA-1/SPC700/GSU, les puces de cartouche non émulées listées
dans [MAPPERS.fr.md](MAPPERS.fr.md), la validation des nouvelles puces sur ROM
réelle, et — si un jour les budgets de RAM le permettent — le streaming des
ROMs pour les consoles.
