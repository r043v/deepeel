# deepeel

![Couverture en direct](deepeel.live.coverage.png)

Outil générique de découverte de la **memory map** des ROMs, plateforme par
plateforme : GB/GBC, SNES, NES, PCE, Mega Drive, SG/SMS/GG, MSX, Neo Geo
Pocket, WonderSwan, GP32, [Neo Geo MVS](docs/NEOGEO.fr.md),
[Saturn](docs/SATURN.fr.md), DOS. Il contient le registre matériel complet de
chaque console (registres IO, fenêtres de mapper, IRQ), il exécute la ROM dans
la machine correspondante du dépôt **m0boy** (interpréteurs embarqués comme
dépendance `M0BOY_DIR`) et consigne **tout** : chaque octet exécuté, chaque
lecture de donnée ROM, chaque accès registre, chaque copie ROM→VRAM/RAM,
chaque changement de banque.

La recherche est **autonome** : à chaque branchement conditionnel les deux
issues sont testées (fork), à chaque point d'interruption activée un fork
d'IRQ est tenté. L'éviction interdit les ré-exploitations inutiles :

- dédup exact : un état (PC + registres + banques + RAM hachée par pages)
  déjà exploré n'est jamais ré-engendré ;
- éviction « même contexte » : une ré-entrée dans une section dont l'état
  d'entrée ne diffère que par des composantes que la section ne lit jamais
  (masse de liveness apprise pendant l'exécution) est évincée ;
- anti-boucles : budget de pas par chemin, compteur par arrière-branche,
  budget global de pas, budget de forks par site — la saturation est
  rapportée, jamais cachée.

Toute l'exploration vit dans un **arbre commun** (`src/explore/tree.c`) :
chaque graine, chaque fourche de branche/IRQ, chaque dépôt de session est un
choix relié à son parent ; quand un chemin se termine son choix se ferme avec
une issue (`done`, `merged` — retombe sur du connu sans issue, le cas
gameover —, `dead` — opcode indéfini —, `reset`, `budget`, `capped`). Après
les sessions, une **recherche totale DFS** draine la frontière en profondeur
(`tree.bin` la persiste, `--resume` la reprend).

Des **stats de nécessité par section** sont tenues pendant l'exploration
(hits, flux naturel vs forcé, contextes, côtés de conditionnels couverts,
registres touchés, copies produites) et chaque section reçoit un verdict :
`required` (atteint par le flux de boot, gère une IRQ, ou produit des
copies), `forced` (uniquement atteint par exploration forcée — candidat
donnée-avec-code) ou `speculative`.

La fenêtre **SDL2** montre la carte de la ROM en temps réel pendant
l'exploration (une tuile par banque, 16×16 blocs de 64 octets, zoom/pan,
clic = détail de section avec désassemblage) et l'écran échantillonné de la
machine (`--watch`). La capture ci-dessus montre une campagne SNES : carte
vivante à gauche, films rejoués en parallèle (TAS `.smv` + films random) à
droite.

## Construction

```bash
cmake -G Ninja -B build . -DBUILD_TESTS=ON
ninja -C build
ctest --test-dir build --output-on-failure
```

SDL2 est optionnel (`-DBUILD_GUI=OFF` pour s'en passer).

## Usage

Le cas courant : donner la ROM, rien d'autre.

```bash
deepeel jeu.gb         # ou .gbc .sfc .smc .nes .pce .md .gen .sms .gg .sg
                       # .mx1 .ngp .ws .wsc .fxe .cue : le système vient du fichier
```

Le système est détecté par l'extension puis par l'en-tête (logo Nintendo,
`SEGA`, `TMR SEGA`, `AB` MSX, en-tête NGP, ZIP par CRC pour Neo Geo). Les
sorties vont dans `<nom>.deepeel/` (`--out DIR` pour un autre emplacement) :
carte PNG, `.txt`, `.json`, `.cov` et `state/`. Si `state/` contient déjà une
analyse, elle est reprise toute seule ; relancer la même commande continue
donc là où le run précédent s'est arrêté (SIGINT compris). Les workers suivent
les cœurs libres et la RAM disponible (limite cgroup comprise), et la file
d'états en mémoire est bornée à ce que la RAM libre porte (40 % au lancement) ;
le reste passe sur le disque (`spool.bin`). Pas de mur de pas : le run
s'arrête à l'épuisement, sur SIGINT, ou après 15 minutes sans nouvel octet de
ROM. Toute option donnée explicitement après la ROM prime sur ces défauts.

Formes explicites :

```bash
deepeel explore rom.gb [--text report.txt] [--summary run.json] [--cov out.cov] [--map out.png]
deepeel explore rom.gb --max-total 50000000 --entry 2:4000   # mur global de pas ; graine banque 2, $4000
deepeel explore rom.gb --unbounded --state-dir s             # sans plafond ; le surplus va sur disque
deepeel explore rom.gb --resume --state-dir s                # reprend l'exploration sauvegardée
deepeel explore rom.gb --tas film.bk2                        # rejoue un film (vmv/vbm/bk2/gbm/fm2/gmv/log,
                                                             #  .smv pour SNES, .bkm pour Saturn)
deepeel explore rom.gb --tas-dir ~/tas                       # films appariés par ressemblance de titre
deepeel explore rom.gb --watch 10 --mapwin 2                 # fenêtres SDL2 : écran échantillonné, carte vivante
deepeel map rom.gb                           # carte statique seule (pointeurs, padding)
deepeel regs gb                              # dump du registre matériel GB
deepeel dis rom.gb 2:4000 12                 # désassemblage banque 2, $4000
```

Machines externes :

```bash
deepeel lr explore core_libretro.so rom.sfc  # tout cœur libretro comme machine
deepeel saturn explore jeu.cue --bios-hle us-1.00a   # SH-2, BIOS HLE/handoff, rejeu .bkm
```

La **provenance statique** prouve sans machine les cibles des sauts
indirects (chargements immédiats, tables parcourues pointeur en main) et les
octets de données qu'elles consultent — nouvelle classe `donnée statique` sur
la carte, compteurs `prov_*` dans le rapport.

Avec un `--state-dir`, le **spool disque** rend l'exploration arrêtable et
repreneuse à volonté : les états débordant de la file RAM attendent dans
`spool.bin` et un `--resume` relit tout (file + dedup `exact.bin`), même après
un kill. `deepeel maprender rom.gb in.map out.map.png` re-rend l'image de
couverture depuis un `.map` sauvegardé, sans re-scan.

L'export `--cov` écrit le format de couverture de m0boy (`bank addr flags
count`) — pont optionnel vers le convertisseur. `--map x` écrit par défaut la
carte PNG (1 pixel par octet + chaleur d'usage joué, chunks zTXt : carte,
`.cov` joué, profil ROM, usage par zone) ; `--map x.map` écrit le texte.

Les **métadonnées d'un film TAS** (émulateur et version de
publication/soumission, nombre de trames…) viennent de l'API TASVideos :
`deepeel tasdb emu ROM TRAMES` (base locale `deepeel tasdb sync`), via
`tools/tasmeta.py` pour les outils Python.

### Campagne multi-ROMs

`tools/scan_all.py` applique la recette générique à tout un répertoire de
ROMs, puis agrège les profils :

```bash
# scan borné : 30 min de jeu par ROM (mur horloce gracieux), films TAS minés
# localement par ressemblance de titre (assignation exclusive, les suites ne
# polluent pas l'original), RAM plafonnée ; sorties dans
# output/batch/<titre>/{<titre>.summary.json, .txt, .map.png, .log, state/}
python3 tools/scan_all.py scan
# une ROM à fond (pas de mur horloge), en reprenant son pool sauvegardé
python3 tools/scan_all.py scan --only zelda --full --resume
# agrégation : couverture par ROM, anatomie du résidu, murs et saturations
python3 tools/scan_all.py digest            # -> output/batch/REPORT.md

# z80 : même principe pour SG-1000 / Master System / Game Gear / MSX1
python3 tools/scan_all.py scan-z80 --system sms --roms ~/roms/sms
python3 tools/scan_all.py digest-z80 --out output/batch-z80/sms
```

## Plateformes

La norme visée pour toutes les plateformes (techniques de couverture
exigées, typage et sources par octet, frontière différée, mutualisation,
libretro, PNG adaptatif) et sa feuille de route sont décrites dans
[docs/COUVERTURE.fr.md](docs/COUVERTURE.fr.md). Le bilan des techniques
essayées, gardées ou abandonnées avec leurs mesures, est tenu dans
[docs/CATALOGUE.fr.md](docs/CATALOGUE.fr.md) ; le tableau comparatif des
campagnes par plateforme est [docs/COMPARATIF.fr.md](docs/COMPARATIF.fr.md)
(régénéré par `deepeel compat compare`) ; l'interface de consommation
par m0boy (`.cov`, PNG, `.map`, code en RAM) est documentée dans
[docs/m0boy-consommation.fr.md](docs/m0boy-consommation.fr.md). Les nombres
produits sur ROMs réelles sont des observations de l'outil, pas des mesures
de matériel.

Toutes les plateformes partagent le même noyau d'exploration à fourches
(`src/explore/core.c`), les mêmes sorties (carte, rapport texte/JSON, `.cov`)
et les mêmes fenêtres SDL2 ; ce qui change est la machine (CPU + registre
matériel) et les techniques propres à son matériel (copies DMA, banques,
slots…).

- **Game Boy / GBC** : machine m0boy (MBC0/1/2/3/5, PPU/APU/timer réels, CPU
  interprété) — 17 variantes MBC×RAM compilées au build, un thread = une
  instance préfixée. Voir `docs/GB.fr.md` pour le registre matériel, l'arbre
  et les limites actuelles.
- **SNES** : exploration à fourches sur le runtime SNES de m0boy (PPU, APU,
  SA-1, SuperFX), rejeu de films `.smv` Snes9x natif plus modes compat
  `snes9x`, `lsnes-v085`, `bsnes-v087-randomized`. La campagne de couverture
  en direct charge plusieurs films (`--movie-id NNNM`, métadonnées TASVideos)
  et agrège leurs observations dans la même fenêtre. Voir
  [docs/DESYNC.fr.md](docs/DESYNC.fr.md) pour l'inventaire de comparaison
  d'états.
- **NES** : runtime NES de m0boy (NROM à mappers récents), exploration à
  fourches avec snapshots exacts pris au milieu d'une frame, rejeu TAS
  `.fm2`/`.bk2` et sessions jouées. Voir `docs/NES.fr.md`.
- **PC Engine** : HuC6280 du runtime m0boy, CD-ROM² via images `.pcecd`,
  IPL/System Card HLE. Voir `docs/PCE.fr.md`.
- **Mega Drive** : exploration à fourches sur le 68000 de m0boy (`MdFull`)
  — registre, désassembleur, deux issues des conditionnels, fork V-int,
  copies DMA ROM→VRAM. Voir `docs/MD.fr.md`.
- **Z80 / SG-1000 / Master System / Game Gear** : machines m0boy, exploration
  bornée à fourches, registres matériels, désassemblage et cartes texte ;
  mappers `sega|codemasters|korean150`. Voir `docs/Z80.fr.md`.
- **MSX1** : registre matériel et pont machine isolé (slots, mappers, PPI,
  AY, BIOS simulé), exploration dynamique bornée puis fermeture statique sur
  les vues de slots et de banques observées. Voir `docs/MSX.fr.md`.
- **Neo Geo Pocket** : TLCS-900 du runtime m0boy, défaut BizHawk NeoPop en
  replay-only.
- **WonderSwan** : V30MZ du runtime m0boy.
- **GP32** : runtime S3C2400/ARM920T de m0boy, firmware HLE ou BIOS réel,
  image prise après démarrage (applications auto-décompressées comprises),
  170 registres, instantanés PNG relançables. Voir
  [docs/GP32.fr.md](docs/GP32.fr.md).
- **Neo Geo MVS** : 68000 + Z80 + LSPC, BIOS `neogeo.zip`, boot-profile
  depuis les films TAS en live coverage. Voir
  [docs/NEOGEO.fr.md](docs/NEOGEO.fr.md).
- **Saturn** : les deux SH-2 du runtime m0boy, noyau d'exploration générique
  (copies ROM→WRAM, DMA SCU, IRQ V-Blank, SMPC). BIOS shunté par HLE par
  défaut, ou vrai BIOS (`--bios`), handoff avec cache de boot
  (`--bios-handoff`), profils HLE `jp-1.00`/`us-1.00a` ; rejeu de films
  `.bkm` BizHawk. Rendu vidéo optionnel Vulkan. Voir
  [docs/SATURN.fr.md](docs/SATURN.fr.md).
- **DOS** : programmes MZ `.exe`/`.com`, exploration HLE ou capture.
- **libretro / BizHawk** : tout cœur libretro peut servir de machine
  (`deepeel lr explore CORE ROM`) ; `deepeel bh` supervise BizHawk, et les
  oracles `tools/lr_dsy` complètent les films que le cœur interne ne lit pas.

## Layout

- `src/core/` — noyau mutualisé : cartouches, formats de films TAS (`.bk2`,
  `.smv`…), conteneur PNG, désync/comparaison d'états, profils de
  compatibilité émulateurs, base TASVideos.
- `src/cpu/` — décodeurs statiques : `sm83`, `z80` (+ provenance), `m6502`,
  `m68k`, `tlcs900`, `v30mz` ; les autres CPU (65816, SH-2, HuC6280, ARM920T)
  viennent des runtimes m0boy avec leur ISA dans `src/mach/`.
- `src/mach/` — le pont vers les machines m0boy embarquées (instances
  préfixées, hooks trace/lecture/écriture/vblank, images d'état, snapshots).
- `src/platform/<sys>/` — registre matériel par plateforme (registres, IRQ,
  régions, entrées), dont Saturn (BIOS HLE, shaders Vulkan) et SNES (films
  `.smv`).
- `src/explore/` — moteur à fourches, dédup à deux niveaux, frontière et
  spool disque, sections et stats de nécessité, suivi de copies, sessions
  jouées, fichiers TAS, arbre commun.
- `src/report/` — texte, `map.json`, export `.cov`, cartes PNG.
- `src/gui/` — fenêtres SDL2 temps réel (+ police 5×7 embarquée).
- `tools/` — campagnes (`scan_all.py`), métadonnées TASVideos
  (`tasmeta.py`), images CD PCE, oracles de comparaison, patches émulateurs.
- `profiles/` — profils de compatibilité émulateurs.
- `tests/` — fixtures synthétiques générées à la construction (aucune ROM
  dans le dépôt) + tests C via ctest.
- `docs/` — documentation utilisateur par plateforme, norme de couverture,
  catalogues et historiques.
