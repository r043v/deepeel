# Comparaison d’état et synchronisation des TAS


Le format DSY4, les comparateurs et leurs décodeurs vivent dans le dossier **`desync/`** (autonome, ou `-DDESYNC_DIR=`), que
deepeel compile et lie. `deepeel desync …` garde toutes ses commandes ; l'outil `desync` compare des captures sans deepeel.
Restent ici le pilotage des machines (`run`, `watch`, `masks`, `gb-boot`, `saturn-video`, `*-reference`) et la capture depuis
`DpMachine` (`src/core/dsy_capture.c`). Ce document décrit les commandes de ce dépôt.

Par plateforme : [Saturn](platform/saturn/SYNC.fr.md), [SNES](platform/snes/DESYNC.fr.md), [GBA](platform/gba/SYNC.fr.md),
[DOS](platform/dos/COUVERTURE.fr.md).

## Format DSY standard (DSY4)

Le format n'a qu'un producteur de référence (`dp_dsy_frame`, `src/dsy4/writer.c` du dépôt desync) et un lecteur (`dsy_next`,
`src/dsy4/reader.c`) ; tous les cœurs écrivent par `dp_dsy_capture`, qui lit les crochets génériques de
`DpMachine` :

- `domains` : la liste des zones mémoire de la machine (nom, pointeur, longueur), un bloc DSY chacune ;
- `events` : les événements de la trame (IRQ prise, DMA, changement de banque, écriture de registre), écrits
  comme bloc `events` de 16 octets par événement (horloge, type | argument << 16, pc, valeur) ;
- `dump_dsy` : réservé aux machines dont les blocs sont recomposés (GB, SNES, DOS).

Une nouvelle plateforme n'a qu'à déclarer ses `domains` (et `events`) : aucun code DSY à écrire.

DSY4 est le seul format (DSY1, DSY2 et DSY3 sont retirés) ; sa disposition est dans `desync/docs/DSY4.fr.md`. Un octet « aligné » distingue
la capture sur les trames du film (`--dsy FILE`) de la capture libre (`--dsy-free FILE`) ; tous les `interval` enregistrements
(`DEEPEEL_DSY_SNAP`, défaut 240) chaque bloc est complet, entre deux ce sont des pages XOR de 256 octets ; `DEEPEEL_DSY_SNAP=1` écrit
un enregistrement complet à chaque trame. Le lecteur reconstruit toujours les blocs complets : comparateurs et inspecteurs ne voient
pas la différence.

`deepeel desync pack ENTRÉE SORTIE [--snap N] [--aligned]` re-découpe une capture DSY4 (autre intervalle d'instantané).
Une référence externe (hook Lua, patch d'émulateur, petit outil) écrit un flux **DRP1** (`refpipe.h`, `dsy4/drp_out.h`) ;
`deepeel desync ingest FLUX OUT.dsy --aligned` le convertit (le FLUX peut être un tube ou un fichier ordinaire).

`--raw NOM:TAILLE` accepte à la place un dump sans en-tête : des trames de taille fixe d'un seul bloc, numérotées depuis 0
(passer `--first 0`). C'est la sortie de `DEEPEEL_TAS_WRAM` (rejeu `explore --replay-only`, 8 Kio par trame) ou d'un script
d'émulateur. Comparer ensuite avec la référence décalée de S trames :

```sh
deepeel desync ingest gens.bin gens.dsy --raw wram:8192 --first 0 --aligned
deepeel desync ingest deepeel.bin deepeel.dsy --raw wram:8192 --first 0 --aligned
deepeel desync timeline gens.dsy deepeel.dsy --domain wram --shift -2 --sustain 30 --min-diffs 300
```

La plus longue série de différences donne la trame de rupture (bruit de pile écarté par `--min-diffs`).

## Programmes recompilés : natif contre `--interp`

Les jeux générés par m0boy sont des producteurs DRP1 : avec `DEEPEEL_REF_PIPE` (tube ou fichier ordinaire), l'hôte écrit
un enregistrement par trame terminée. Le format est écrit une seule fois, dans `m0boy/targets/common/runtime/m0_desync.h`,
qui empaquette aussi les registres 68000 et Z80 dans les dispositions des domaines `m68k_regs` et `z80_regs` de la machine
Neo Geo de deepeel. Une nouvelle plateforme n'a qu'à nommer ses blocs et appeler `m0_desync_frame`.

| Hôte | Blocs |
|---|---|
| Game Boy (`gb_main.cpp`) | ceux de la machine GB |
| Mega Drive PC (`md_pc`) | `wram`, `vram`, `vsram`, `cram`, `zram`, `sram`, `vdp_regs`, `m68k_regs` (sans le dernier opcode), `z80_regs`, `board`, `clocks` |
| Mega Drive, profil compact (`md_host`) | `wram`, `vram`, `cram`, `vdp_regs`, `cpu` |
| Neo Geo (`neogeo_host`, mesure et `--play`) | `wram`, `sram`, `zram`, `vram`, `palette`, `m68k_regs`, `z80_regs`, `board`, `clocks` |

```sh
DEEPEEL_REF_PIPE=interp.drp build/neogeo_host cart.zip --frames 600 --interp
DEEPEEL_REF_PIPE=native.drp build/neogeo_host cart.zip --frames 600
deepeel desync ingest interp.drp interp.dsy --aligned
deepeel desync ingest native.drp native.dsy --aligned
deepeel desync interp.dsy native.dsy
```

La comparaison nomme la première trame, le bloc et les octets qui diffèrent. La précision est la trame : une région
recompilée garde ses registres en variables C, il n'y a pas d'état à comparer au milieu. `explore` (`md_pc --explore`) ne
trace pas. `tests/drp_desync.py` enchaîne ces commandes pour les tests `ng_banks_chain`, `md_ssf2_chain` et
`md_wram_chain`.

## Clignotements et variations d'écran (`desync blink`)

`deepeel desync blink` (ou `desync blink`) remonte seul les clignotements et variations d'écran qu'on cherchait avec des scripts : alternance une image sur deux, disparition brève, fondu ou disparition lente périodique d'une zone.

- **Images de jeu, pas trames** : les trames qui répètent l'image précédente sont regroupées avant l'analyse, sans quoi un jeu à 30 images par seconde n'alterne jamais d'une trame à la suivante (cas NiGHTS, écran « Dreams »). Les durées et périodes sont en images, les débuts et fins en numéros de trame ; `--every-frame` garde les répétitions.
- **Entrée** : images PPM numérotées (`P6`) désignées par un motif contenant `%u` et une plage `DEBUT-FIN[:PAS]` (`desync blink 'frames/%u.ppm' 1-120`), ou le domaine `image` d'une capture DSY4 (`desync blink capture.dsy [DEBUT-FIN[:PAS]] [--size LxH]`, `320x224` par défaut, `--block NOM` pour un autre domaine).
- **Référence facultative** de même forme (`--ref 'ref/%u.ppm' 1-120` ou `--ref ref.dsy`) : les numéros de trames peuvent différer ; les zones sont appariées par type, recouvrement de boîte et fréquence, pas trame à trame. Le bilan affiche `reference: same behaviour` ou `reference: different behaviour`, et chaque zone dit si la référence fait la même chose.
- **Détections par pixel**, regroupées en zones connexes :
  - alternance une trame sur deux : au moins `A B A B` (fréquence 0,500 cycle/trame, période 2 trames) ;
  - disparition brève : un pixel quitte sa valeur puis revient à l'identique en au plus N trames (`--brief N`, défaut 8) ; un épisode plus long n'est pas retenu ;
  - fondu ou disparition lente périodique : variation monotone de luminance sur au moins trois pas et 24 niveaux, regroupée en cycles quand le sens s'inverse.
- **Rapport** : pour chaque zone, trames, durée, boîte englobante, nombre de pixels et part de l'écran, fréquence/période, et mesures propres à la catégorie (transitions, excursion maximale, cycles, amplitude). `--tol N` accepte un écart par canal (défaut 0).
- **Image des zones** : `--ppm SORTIE.ppm` (alias `--mark`) écrit une petite image PPM de même résolution, rouge pour l'alternance, jaune pour les disparitions brèves, cyan pour les fondus.

## Journaux ordonnés, `--ranges` et `--baseline`

- **Domaine journal** : un bloc de 16 octets d'en-tête (`u32` total au début) suivi
  d'un anneau d'entrées de 16 octets, la plus ancienne d'abord. Saturn l'utilise
  pour le bloc CD (`cdlog` : commande CR1-CR4 puis réponse CR1-CR4 ; octets 4..15
  de l'en-tête = HIRQ, masque, CR1-CR4 courants). `deepeel desync log A B`
  compare la séquence, sans dépendre des trames : plus longue suite commune
  (le BIOS HLE et le BIOS réel n'écrivent pas le même préfixe), puis la première
  différence avec les trames des deux côtés (`*` sur les mots différents).
- Options de `desync log` : `--domain NAME` (autre domaine journal), `--list N` (liste les N premières entrées de chaque côté,
  utile pour apparier des blocs hors de l'outil), `--ignore-word W` (met à zéro le mot 16 bits W de chaque entrée des deux
  journaux : horloge, numérotation de source…), `--mask-op HH=w,w` (idem, limité aux entrées dont la commande est HH).
  `--live-a` et `--live-b` lisent les trames complètes d’une capture en cours d’écriture. `--from-a TRAME` et `--from-b TRAME`
  écartent les entrées antérieures à la trame indiquée dans chaque capture, par exemple pour partir de la première commande du jeu.
  Après avoir ancré le début des deux journaux, `--prefix` compare leurs premières entrées dans l’ordre et signale
  le premier écart, même si une séquence commune plus longue reprend plus tard. Le contexte de cet écart
  affiche les deux journaux par paires, avec les valeurs d’origine et les différences prises en compte par la comparaison.
  `--skip-op HH` retire un opcode CD de la comparaison, par exemple `--skip-op 51` si une seule capture
  journalise les sondages Get Sector Number. `--only-op HH` garde uniquement les opcodes CD demandés,
  y compris avec `--list`. Les deux options peuvent être répétées. Les pertes du journal
  sont signalées avant prise en compte du filtre. `--filter-byte N` choisit l’octet sur lequel
  s’appliquent ces filtres. Par exemple, `--domain irqlog --filter-byte 8 --only-op 4d`
  isole les interruptions de fin de dessin VDP1.
  Les deux premiers mots du journal `irqlog` donnent l’horodatage 32 bits,
  mot faible en premier. Saturnus donne les cycles SH‑2 depuis le début de la
  trame BizHawk et m0boy donne les cycles depuis son démarrage.
  `--report-word W` compte les différences du mot d’origine W dans les entrées alignées et affiche la
  première et la dernière paire concernées. On peut ainsi suivre le FAD (`--report-word 7`) tout en
  alignant uniquement les commandes (`--ignore-word 4 --ignore-word 5 --ignore-word 6 --ignore-word 7`).
  `--saturn-cd` annote les entrées du journal Saturn standard. Il affiche la plage de
  `Play Disc` (FAD, LBA, nombre de secteurs quand la plage est explicite), les sélecteurs,
  offsets et tailles des demandes au tampon, et le compte de secteurs des sondages
  `$51` présents dans la capture. Pour repérer les lectures, utiliser par exemple
  `deepeel desync log A B --saturn-cd --only-op 10 --only-op 11 --only-op 61 --list 500`.
  La trame d’un `Get Sector Data` avec DTREQ borne la date de disponibilité du secteur.
  Le FAD de sa réponse est celui du lecteur et peut différer du FAD du secteur dans le tampon.
  `--frame-alignment` affiche les trames de début et de fin de la séquence commune et la plage de décalage entre ses événements.
  Dans le contexte de la divergence, il indique aussi les intervalles en trames entre deux événements consécutifs lorsque les captures diffèrent sur cet intervalle.
- `deepeel desync sectors CAPTURE.dsy PISTE.bin DÉBUT FIN [--domain NOM]`
  recherche les nouveaux secteurs complets de 2 048 octets dans le domaine
  choisi, bornes incluses. Par défaut, il examine `wram`. Sur Saturn,
  `--domain lram` examine la WRAM basse. Pour les secteurs XA MODE2/2352
  Form 1, l’indice BIN inclut le préintervalle du fichier. Plusieurs secteurs
  de contenu identique peuvent correspondre au même emplacement.
- Sur Saturn, `DEEPEEL_SAT_CHECKPOINTS=06004BDE,060056E0,0600572C`
  indique de un à huit PC hexadécimaux du SH-2 maître. Pendant le rejeu,
  le premier passage par adresse et par appel à l’avancement d’une trame
  écrit sur stderr le compteur de trames de la machine augmenté de 1,
  PC, PR, R0, SP et jusqu’à 32 mots de 32 bits à partir de SP en WRAM
  haute, avant exécution. Les mots de pile peuvent contenir des données.
  Une instruction en créneau de retard exécutée dans le pas de la branche
  ne déclenche pas de relevé distinct.
- **Domaine vidéo `image`** : un bloc RGB888 (Saturn : 320x224) par trame. `deepeel desync image A.dsy TRAME SORTIE.ppm
  [--width W --height H]` extrait une trame ; `TRAME` peut être une plage `DEBUT-FIN[:PAS]` et `SORTIE` un motif contenant un `%u`
  (`deepeel desync image a.dsy 700-4500:2 'dir/%u.ppm'`, 1150 trames en 2 s). Les deux exécutions ne sont pas à la même trame
  (le BIOS HLE saute le démarrage) : on extrait une plage de chaque côté et on apparie chaque trame à la plus proche de
  l'autre capture pour mesurer le décalage local et sa dérive.

- `deepeel desync A B --ranges` liste les octets différents en plages fusionnées
  (écart ≤ 16) au lieu d'un octet par ligne.
- `--baseline` ignore les octets déjà différents à la première trame comparée :
  la première divergence *nouvelle*, utile quand les deux démarrages diffèrent
  (HLE contre BIOS réel). Avec `--offset-b` pour aligner les trames.

## Inventaire actuel

La couverture en direct exécute plusieurs films sur une machine par worker.
La comparaison différentielle cherche la première divergence entre plusieurs
cœurs rejouant **le même film**. Pour enquêter sur cette divergence, il faut
pouvoir comparer leurs champs matériels et restaurer chaque cœur à son
propre point de reprise. L’inventaire distingue ces deux capacités.

| Outil | État disponible et alignement |
|---|---|
| DSY4 et `deepeel desync` (dépôt desync, `src/desync/compare.c`) | Compare deux flux de blocs nommés, octet par octet. Apparie les enregistrements par position après des décalages manuels, signale le premier écart et peut écrire l’historique local des captures avec `--ring`. Un bloc absent d’un côté ne déclenche pas à lui seul de divergence. |
| [`desync run`, `desync inspect DIR`](../src/core/desync_run.c) | Exécutables seuls, sans Python : sessions isolées (manifest, rapport, états, auto-trace). Les pilotes de référence sont les sous-commandes `desync snes-reference` (lsnes natif, lsnes/BizHawk sous Wine, Snes9x) et `desync gambatte-reference` ([desync_ref.c](../src/core/desync_ref.c)). Les comparateurs `first`, `timeline`, `timing`, `explain` sont en C aussi (desync_trace.c). |
| [Producteur `explore --dsy`](../src/explore/core.c) | Capture par trame. [GB/GBC](../src/mach/gb_machine.c) fournit CPU, WRAM et banques, VRAM, OAM, HRAM, SRAM et une partie des E/S. L’export par défaut se limite à 64 Kio de WRAM, y compris sur SNES qui dispose de 128 Kio. |
| [`gb_sync_check.py`](../tools/gb_sync_check.py), [`desync gambatte-reference`](../src/core/desync_ref.c) | Orchestrent m0boy et Gambatte pour un BK2. Empreintes par banque, reprise du diagnostic sur une fenêtre détaillée, première trame divergente par bloc et adresses significatives. Les filtres et la lecture des champs sont spécifiques à la GB/GBC. |
| [`vba_rr_dsy.patch`](../tools/vba_rr_dsy.patch), [`vba_rr_build.sh`](../tools/vba_rr_build.sh) | Deuxième référence GB/GBC : VBA-RR sans SDL, piloté par les masques de `desync masks`, écrit un DSY2 comparable. Contexte, conventions d'allumage et résultats dans [GB-VBARR.fr.md](platform/gbc/VBA-RR.fr.md). |
| [`bizhawk_dsy`](../tools/bizhawk_dsy/Program.cs) | Exporte des domaines mémoire depuis GPGX, SMSHawk, NesHawk, TurboNyma, PCEHawk et NeoPop. Rejoue des masques de manette. La SNES et l’export des états natifs restent à raccorder. |
| `lr_dsy` (dépôt desync), [`lr play`](../src/mach/lr_cmd.c), [adaptateur libretro](../src/mach/lr_machine.c) | Producteur de domaines RAM et, séparément, pilote de trame avec sauvegarde et restauration de l’état opaque lorsque le cœur les expose. `lr play` vérifie la reproductibilité. Les masques de `lr_dsy` couvrent huit boutons et ne représentent pas les resets intra-trame. |
| [`--watch`](../src/gui/fbwatch.c), flux de référence et [campagne live](../src/explore/auto.c) | Cadencent l’affichage sur les numéros de trame et gèrent les instantanés des workers. Producteurs vidéo : [BizHawk](../tools/bizhawk_dsy/Program.cs), les cœurs libretro via `deepeel desync lr-feed` (Gambatte, Genesis Plus GX…), [GBHawk](../tools/gbhawk_ref/Live.cs) et [ClownMDEmu](../tools/md_ref_live.c). |
| `desync trace-cmp` (dépôt desync), `desync first --unit cpu` | `trace-cmp` compare deux traces textuelles `I pc k=v` après alignement sur une suite d’instructions commune, replie les boucles d’attente avec `--collapse` et affiche le contexte et les derniers accès registres de chaque côté. `first --unit cpu --drift` joue le même rôle sur les TSV de timing. |
| Sondes `*_compare_reference` | [GG/SMS](../tools/gg_compare_reference.c) contre Genesis Plus GX, [Mega Drive](../tools/md_compare_reference.c) contre ClownMDEmu, [MSX](../tools/msx_compare_reference.c) contre fMSX, [NES](../tools/nes_compare_reference.c) contre Nestopia et [PCE](../tools/pce_compare_reference.c) contre Beetle PCE. Rejouent les mêmes entrées et comparent la RAM, parfois avec une empreinte d’image. Leurs différences de frontière de trame et de démarrage sont utiles à l’adaptation. |
| Producteurs et diagnostics spécialisés | [`gbhawk_ref`](../tools/gbhawk_ref), [`smshawk_dump`](../tools/smshawk_dump), [`gens_dsy.lua`](../tools/gens_dsy.lua), [`gens_dsy_vint.lua`](../tools/gens_dsy_vint.lua), [`nes_dsy`](../tools/nes_dsy.c), [`pce_dsy`](../tools/pce_dsy.c), [`pce_bridge_dsy`](../tools/pce_bridge_dsy.c), `dsy_cmp.py` (retiré) et [`md_cpu_diff`](../tools/md_cpu_diff.c). Comparaisons de mémoires, registres, vidéo, écritures, écarts durables ou instructions isolées. |
| [`tasdb`](../src/core/tasdb.c), [`tasmeta.py`](../tools/tasmeta.py), [patch TAS GB/GBC](../cmake/m0boy-tas-compat.patch) | TASVideos résout la version de l’émulateur source. Le patch GB/GBC fournit un précédent pour les comportements propres à un profil de rejeu. |


## Traiter un écart

La correction suit le diagnostic. Un écart confirmé par un test matériel ou une référence de fidélité se corrige dans
m0boy ; une particularité de l'émulateur qui a enregistré le film devient un profil TAS ciblé. Le même film sert à
vérifier le correctif et le maintien du comportement par défaut.

## Premiers flux synchronisés

Le moteur de rejeu commun écrit les captures avec `--dsy FILE`. Le repère
est le nombre de trames terminées du film, numérotées à partir de 1. La
capture intervient avant l'application des entrées de la trame suivante.
Les commandes de plateforme qui passent par `DpMachine` et chargent un
TAS empruntent ce chemin. Le pilote fournit sa RAM de travail déclarée et
peut exporter des domaines supplémentaires. GB/GBC conservent leurs
domaines existants. La SNES expose les 128 Kio de WRAM, la VRAM, l'A-RAM,
l'OAM, la palette, les registres S-CPU, SMP, PPU, DSP et DMA, les ports APU
et, selon la cartouche, la SRAM, l'I-RAM et la BW-RAM du SA-1.

Pour brancher un nouveau cœur ou vérifier son déterminisme sans film,
`--dsy-boot N FILE` capture N trames au neutre par défaut. Avec
`--from-state FICHIER`, la trame 1 est la première trame terminée après chargement.
`DEEPEEL_BOOT_PAD=1-4:1c` applique le masque hexadécimal des boutons
`DP_IN_*` dès la première instruction et jusqu’à la fin de la quatrième trame.
Séparer les plages par des virgules. Les masques superposés se combinent par OU.
Cette
commande utilise les primitives de trame et d'exécution de `DpMachine`
et le même export de domaines. En mode TAS, `--dsy` vérifie que
`tasdb` peut identifier l'émulateur source avant le rejeu.

```sh
DEEPEEL_DSY_FRAMES=180 deepeel snes explore jeu.sfc --tas film.lsmv \
  --replay-only --dsy candidat.dsy
deepeel desync inspect --json temoin.dsy candidat.dsy autre.dsy
deepeel nes explore jeu.nes --dsy-boot 10 boot.dsy
```

Sur SNES, `desync run --boot` compare l'attract depuis la mise sous
tension, avec les deux manettes au neutre. Compiler le harnais
`tools/snes9x_ref/build_snes9x_ref.sh` pour la référence Snes9x 1.43 rr.
Le profil Snes9x est utilisé par défaut. `--compat native` garde la
temporisation native de m0boy au même repère de capture. `--image` est
répétable et sauvegarde le rendu des deux cœurs aux trames demandées,
indépendamment du pas d'échantillonnage DSY2.

```sh
deepeel desync run --boot --platform snes --rom jeu.sfc \
  --reference /chemin/snes9x-capture --out attract --frames 12000 \
  --sample-every 100 --image 9000 --image 10000
```

`DEEPEEL_DSY_FROM` et `DEEPEEL_DSY_FRAMES` bornent la fenêtre de capture.
Un flux externe DRP1 (hook, patch d'émulateur) se convertit avec `desync ingest`.
Pour produire un flux externe, le pilote doit capturer au même bord
de trame, avec les mêmes noms, tailles et dispositions de domaines.
`inspect` compare chaque candidat au premier flux et s'arrête à son
premier écart. Les flux doivent commencer au même repère et employer une
suite de repères consécutifs. Le code de sortie est 0 si les domaines
capturés concordent, 1 si des octets diffèrent, 2 si la comparaison est
incomplète ou invalide. Avec `--json`, les numéros de flux sont les indices
d'arguments à partir de zéro, et le repère 0 indique une capture absente.
Seules les captures DSY4 sont lues : `deepeel desync A.dsy B.dsy`.

Les options existantes `--save-frames` et `--save-dir` permettent de
capturer les états natifs m0boy au même point du rejeu. Le calage
automatique des émulateurs externes et la reprise appariée relèvent des
jalons suivants.

### Rejeu GBC sur deux cœurs

```sh
deepeel desync run --rom crystal.gbc --movie mrwint-pokemoncrystal.bk2 \
  --bios cgb.bin --reference /chemin/bizhawk-2.3.2/libgambatte.so \
  --core m0boy --core source --from-frame 400 --frames 500 \
  --out output/crystal-desync
```

Cette commande lance m0boy et la bibliothèque Gambatte de BizHawk dans
des processus distincts. Les ABI BizHawk 2.3 et 2.3.2 sont prises en
charge. La version vient de TASVideos. Le film doit démarrer à
l'allumage avec des trames rythmées par le VBlank. Les deux processus
vérifient l'identité de la ROM et du BIOS. Les domaines DSY2 GBC communs
sont les registres CPU, IE, la WRAM visible, les banques WRAM, VRAM, OAM,
HRAM et SRAM si présente. Le bloc historique `io_raw` est propre à DSY1.

Le répertoire de sortie doit être neuf. Il contient le manifeste avec
les empreintes SHA-256 des entrées et des binaires, les commandes, les
captures, les journaux, `report.json` et `report.txt`. On peut rouvrir
la session avec `deepeel desync inspect output/crystal-desync` pour
recalculer ces rapports à partir des captures enregistrées. Chaque flux
est vérifié sur toute la fenêtre demandée avant comparaison. `--from-frame` décale le
début de la capture sans sauter les entrées du film. On peut répéter `--checkpoint N` pour capturer les états natifs des deux
pilotes au bord de la même trame. Le manifeste enregistre leur empreinte
et le curseur des entrées. Gambatte vérifie sur place qu'un état chargé
peut être resérialisé à l'identique. La reprise orchestrée depuis une
paire de fichiers reste à brancher.

### Rejeu SNES

Les profils de compatibilité SNES (`bsnes-v087-randomized`, `lsnes-v085`,
`lsnes-v085-wram`), les pilotes lsnes/BizHawk/Snes9x et l'historique des
mesures sont dans [docs/platform/snes/DESYNC.fr.md](platform/snes/DESYNC.fr.md),
avec [SYNC.fr.md](platform/snes/SYNC.fr.md) et
[SNES9X-143.fr.md](platform/snes/SNES9X-143.fr.md).

### Watch : `deepeel desync run --watch` (ou `desync watch`)

Le watch est un sous-mode de l'exécutable : aucun script Python ou shell. m0boy
et la référence rejouent le même film ; la fenêtre commune montre les deux
écrans côte à côte (flux `DpMdRefFeed`, `DEEPEEL_REF_FEED`). Le compteur du
replay m0boy cadence la référence (`leader` du flux : deux trames d'avance au
plus). Fermer la fenêtre arrête les deux côtés ; Ctrl-C aussi.

```sh
# autres plateformes : cœur BizHawk piloté par les entrées du film (mono)
deepeel desync watch --platform md  --rom ROM.md  --movie FILM.bk2
deepeel desync watch --platform pce --rom ROM.pce --movie FILM.bk2 --third   # l'autre cœur PCE en 3e volet
BIZHAWK_SAT_BIOS=BIOS.bin deepeel desync watch --platform saturn --rom DISQUE.cue --movie FILM.bk2
```

Options : `--fps N` (0 = sans limite ; défaut `DP_WATCH_FPS` ou 60), `--frames N`,
`--reference-producer COMMANDE` (producteur natif à la place de BizHawk),
`--mapwin` (carte de couverture ROM en direct), `--flight-dir`, `--flight-mb`,
`--flight-disk-every`, `--diverge-pct`, `--stop-on-diverge` (enregistreur de vol
et analyseur de divergence, voir plus bas), `--dump-on-input MASQUE` (dump complet
à chaque appui d'un bit de manette du masque, p. ex. `0x80` pour Start sur Saturn :
lit ce que fait le jeu autour d'un appui, film ou manette en direct ; transmis au candidat par
`DEEPEEL_DUMP_ON_INPUT`, raison `input-press-MASQUE`), `--dump-on-event RÈGLES`.

Déclencheurs de dump (le candidat enregistre un bundle complet dès qu'une condition est vraie) :

| Condition | Option | Raison dans `summary.json` |
|---|---|---|
| écart d'image au-delà d'un seuil | `--diverge-pct P` | `diverge` |
| appui d'un bit de manette | `--dump-on-input MASQUE` | `input-press-MASQUE` |
| événement du journal (Saturn : `irq`, `exc`, `dma`, `cdcmd`, `regw`, `regr`, `memw`) | `--dump-on-event RÈGLES` (`DEEPEEL_EVLOG_DUMP`) | `event-KIND-fTRAME-pcPC-aA` |
| à la demande | touche `D` du watch, SIGUSR1 | `manual-hotkey` |

Règles d'événement, séparées par des virgules : `KIND` (tout événement de ce genre), `KIND@LO-HI` (mot `a` :
adresse, vecteur ou source, dans une plage hexadécimale), `KIND=V` (mot `v` égal à V). Exemples : `dma`
(démarrage d'un DMA SCU), `regw@25f00000-25f0ffff` (écriture dans les registres VDP1), `regr@fffffe80-fffffe80`,
`cdcmd`. Une écriture mémoire se déclare par `memw` avec `DEEPEEL_EVLOG_MEM=ADDR:LONG` ; les lectures de RAM
ordinaire ne sont pas journalisées (trop coûteuses), seules les lectures de registres le sont (`regr`) : c'est la
limite actuelle. `DEEPEEL_EVLOG_DUMP_MAX` borne le nombre de dumps déclenchés (défaut 3), `DEEPEEL_EVLOG_FRAMES`
les trames surveillées. Les règles fonctionnent sans journal : `DEEPEEL_EVLOG` n'est pas nécessaire.

Pour Saturn, les deux manettes du BK2 alimentent le cœur Saturnus. Le BIOS
fourni par `BIZHAWK_SAT_BIOS` sert à la référence. Le HLE m0boy publie ses
images avec les numéros du film, en ajoutant le nombre de trames de démarrage
qu'il signale pour ce disque et ce film. Le watch par défaut utilise le wrapper
Saturnus de BizHawk 2.11 ; pour rejouer avec le cœur 2.2.1 qui a enregistré le
film, passer `--reference-producer COMMANDE` : le producteur reçoit
`DEEPEEL_REF_FEED`, `DEEPEEL_SAT_MASKS` (en-tête SAT1 et entrées du film),
`DEEPEEL_SAT_ROM` (le .cue), `DEEPEEL_SAT_FRAMES` et `BIZHAWK_SAT_BIOS`, et
publie les images dans le flux. Le watch le lance sous `deepeel desync ingest`
(`dsy4/refpipe.h`) : le producteur envoie ses zones mémoire dans le tube
`DEEPEEL_REF_PIPE` (il lui suffit de compiler `src/core/refout.c`), et
l'écrivain commun produit `watch_saturn.satref.dsy` en DSY3 compressé et
incrémental. `satref` envoie `wram`, `lram`, `vram`, `cram`, `vdp1` et `sound`,
sous les noms et dans l'ordre des octets de la machine m0boy.

```sh
# Saturnus 2.2.1 (harnais sat221) comme producteur du watch ; TMPDIR fixe
# l'emplacement de la capture. DEEPEEL_SAT_NO_DSY=1 la désactive.
TMPDIR=/chemin/captures BIZHAWK_SAT_BIOS=BIOS.bin \
deepeel desync watch --platform saturn --rom DISQUE.cue --movie FILM.bk2 \
  --reference-producer ./satref
# puis capturer m0boy sur les mêmes domaines et comparer
DEEPEEL_DSY_DOMAINS=wram,lram,vram,cram,vdp1,sound deepeel saturn explore DISQUE.cue \
  --bios BIOS.bin --tas FILM.bk2 --dsy m0.dsy --dsy-no-image --dsy-frames 1500
deepeel desync /chemin/captures/watch_saturn.satref.dsy m0.dsy --baseline
```

- **SNES** : voir [docs/platform/snes/DESYNC.fr.md](platform/snes/DESYNC.fr.md)
  (profils, pilotes et producteur d'écran).
- **Autres plateformes** (`md pce nes sms ngp`) : `deepeel desync masks FILM OUT`
  (équivalent en C de l'ancien `tas_masks.py`, `.bk2`/`.fm2`/`.gmv`) fournit les
  entrées à `bizhawk_dsy` sous `mono`. Variables : `BIZHAWK_DIR` (défaut
  `~/dev/BizHawk`), `BIZHAWK_DSY` (chemin de `bizhawk_dsy.exe`), `PCE_REF_CORE`
  (`pce`|`pcehawk`, sinon lu dans l'en-tête du film). La 3e tuile MD
  (ClownMDEmu) de l'ancien script n'est pas reportée.
- **Cœur libretro** : `--reference CORE.so` remplace BizHawk comme référence (n'importe quelle plateforme, GB incluse) ; le
  producteur d'écran est `deepeel desync lr-feed CORE.so ROM FILM FEED` (en C, cadencé par le compteur du replay).
- La couverture en direct est `--mapwin` ; la campagne automatique reste
  `deepeel auto`.

Les nombres affichés par la fenêtre sont des observations de l'outil, pas des
mesures de matériel.

### Références hors SNES/GB dans `desync run`

`deepeel desync run --platform md|nes|pce|sms|ngp|gb|gbc --movie FILM --rom ROM` compare m0boy à une référence image par
image sur le bloc `wram` (le seul que tous les producteurs partagent ; `--domain` en ajoute d'autres) :

- `desync bizhawk-reference SYSTEM ROM FILM OUT.dsy [--frames N] [--from-frame N] [--core NAME]` : `bizhawk_dsy` sous `mono`
  (même résolution de BizHawk que le watch : `BIZHAWK_DIR`, `BIZHAWK_DSY`, `PCE_REF_CORE`), les masques d'entrée venant de
  `desync masks`. Choisi automatiquement quand TASVideos dit « BizHawk … ».
- `desync lr-reference CORE.so ROM FILM OUT.dsy [--frames N] [--from-frame N]` : tout cœur libretro (`wram`, `vram`, `sram`
  s'il les expose). Choisi par `--reference CORE.so`.

Trace d'instructions (`--timing-trace`, et `--auto-trace` par défaut à la première divergence) : MD, NES, PCE et SMS
écrivent `source.timing.tsv` (BizHawk, via son interface `ITraceable`) et `m0boy.timing.tsv` (une ligne `cpu` par
instruction : trame, `pc`) ; `desync first --unit cpu` les compare. Seul le PC est comparable (pas d'horloge ni de
registres hors SNES). Observation de l'outil sur Sonic 1 (MD, 300 trames) : les deux traces existent, mais les boucles d'attente
(`$29AC/$29B0`) sont jouées en entier par BizHawk (≈ 11 000 instructions par trame) et abrégées par m0boy (≈ 650) ; la
comparaison ne s'aligne donc qu'une fois sortie de ces boucles (choisir `--first-frame` sur la trame du premier écart DSY).
Avec `--timing-watch all`, les écritures de bus sont tracées en plus (lignes `write`, adresse en colonne `pc`, valeur en
colonne `a`) : BizHawk par ses rappels mémoire (`BIZHAWK_TRACE_WRITES`), m0boy par ses observateurs. Observation de l'outil
sur Sonic 1 : les granularités ne sont pas encore normalisées (m0boy trace chaque octet y compris le VDP ; le rappel
BizHawk de GPGX ne livre que la RAM 68000, un accès par mot), donc la comparaison événement par événement ne convient pas sur MD. `--addr-range LO:HI` restreint à une fenêtre de bus
(`ff0000:ffffff` : RAM 68000) et `--final-words` compare, trame par trame, les octets finalement écrits (une valeur
de référence ≤ `$ff` à adresse paire est ambiguë, octet ou mot `$00vv` : les deux lectures sont acceptées si le
candidat correspond). Observation de l'outil sur Sonic 1 (120 trames) : les trames 10 à 51 ont le même état final
d'écritures ; la trame 52 diverge parce que la référence n'y a aucune écriture alors que m0boy en a 921, un décalage de
frontière de trame entre les deux côtés et pas encore une cause établie. Le début (trames 1-9, boucle d'effacement de
la RAM) ne s'aligne pas non plus : la boucle n'en est pas au même point à la frontière de trame.
Les cœurs sans `ITraceable` (NGP, TurboNyma) et libretro n'ont pas de trace.

**WonderSwan, BizHawk avant 2.5** (`desync cygne-reference ROM FILM OUT.dsy`) : le cœur Cygne de ces versions n'est pas
celui des versions actuelles. Le pilote [`cygne_ref`](../tools/cygne_ref/cygne_ref.cpp) est construit à la première
utilisation depuis les sources de la version exacte (checkout BizHawk `DEEPEEL_BIZHAWK_SRC`, défaut `~/dev/BizHawk` ;
sortie sous `DEEPEEL_CYGNE_DIR`, défaut `~/.cache/deepeel`) et choisi automatiquement par `desync run` pour un film
BizHawk. Il rejoue toutes les colonnes du film (deuxième manette et `Rotate` comprises), écrit `wram`, `sram` et l'image
(redressée quand la console est tenue à la verticale) et produit les traces `cpu` et `write` (`--timing-trace`,
`--timing-watch all`).

Un émulateur qui n'abrège pas les attentes exécute leurs boucles un nombre de fois différent du candidat, ou coupe la
trame à un autre tour de boucle : `desync first --loops REF.tsv CAND.tsv --unit cpu --unit write` replie les blocs
répétés, saute les tours déjà exécutés et ne signale que la première différence de code ou de valeur écrite hors des
boucles d'attente. Avec `--drift N`, il affiche aussi les `N` premiers endroits où l'écart d'horloge entre les deux
traces change hors des boucles repliées (d'au moins `--drift-min` cycles, 2 par défaut) : un coût d'instruction,
de tranche ou d'interruption faux apparaît à sa première occurrence, bien avant que les valeurs divergent. La
WonderSwan fournit pour cela la colonne de cycles dans la trame, des deux côtés.

**Entrées du film perdues.** Quel que soit le mode (rejeu, résumé, campagne), un bouton tenu par le film que la machine
n'a jamais reçu (colonne inconnue, manette non branchée) déclenche `WARNING: movie inputs not replayed` et le verdict
`DESYNC: INPUTS NOT REPLAYED`. Un rejeu qui atteint la dernière trame sans référence n'affiche plus `OK` mais
`END REACHED, SYNC NOT VERIFIED` : atteindre la fin ne prouve pas la synchronisation.

Limites : pas de reprise native, de lot ni de profil de compatibilité pour ces plateformes (cela suppose une
instrumentation propre à chaque cœur de référence).

**Tube de trames de référence** (`dsy4/refpipe.h`) : tout producteur (hook BizHawk, script Lua, cœur en processus, script Python) écrit ses trames dans un tube nommé au format `DRP1` (en-tête, puis par trame `u32 trame`, `u32 taille`, blocs nommés). `deepeel desync ingest TUBE SORTIE.dsy [--first N] [--last N] [--feed FEED]` le lit en C et fait le travail commun : enregistrement DSY3 (deltas, instantanés, LZ4, thread d'écriture), tuile live du watch avec calage sur le compteur du candidat. Aucun fichier par trame n'est écrit ; un lecteur plus lent que le producteur le bloque au lieu d'accumuler des fichiers (la saturation de `/dev/shm` qui figeait la référence). `ingest ... -- PRODUCTEUR` lance et supervise le producteur (blocs réservés `@screen` pour l'image, écrite en `.scr` et en tuile live, et `@feed` pour le pacing ; `--aligned`, `--screen-as NOM`). Producteurs : Neo Geo (`tools/neogeo_bizhawk_hook.cs`) et `bizhawk_dsy` (tous les cœurs BizHawk, lancé par `bizhawk-reference` et le watch via `ingest`).

**Manettes** : toutes les manettes du film (jusqu'à 4) sont rejouées — `lr-reference`/`lr-feed` pilotent les ports libretro 0 à 3, BizHawk reçoit la deuxième manette par `BIZHAWK_MASKS_P2` (fichier `.p2` écrit à côté des masques). `desync masks FILM OUT [--port N]` extrait la manette N ; un port sans aucun appui est refusé (« idle »). La reprise d'une couverture interrompue est la norme : `deepeel ROM` relit `<rom>.deepeel/state` et continue la pile.

### Profil snes9x 1.43 (859M)

Le profil, ses écarts de timing et son journal sont dans
[docs/platform/snes/SNES9X-143.fr.md](platform/snes/SNES9X-143.fr.md) et
[docs/platform/snes/SYNC.fr.md](platform/snes/SYNC.fr.md).

### Alignement automatique de deux captures

Deux captures d'un même film n'ont pas forcément la même origine de numérotation (une référence qui
commence à la trame 4400, un candidat qui part de sa propre trame 1). `deepeel desync align REF.dsy
CAND.dsy --domain wram` cherche le décalage sur le contenu : trois empreintes de trame consécutives
forment une signature, chaque trame candidate vote pour la trame de référence qui porte la même
signature, et le décalage le plus voté gagne. Une égalité est refusée (données périodiques ou
stationnaires) plutôt que devinée. `deepeel desync timeline REF.dsy CAND.dsy --domain wram --align wram`
applique ce décalage puis compare le run commun trame par trame.

**Critère d'état TAS officiel.** Un état de jeu n'inclut ni la pile grattée au-dessus du pointeur de pile,
ni le fichier de registres au point exact d'une frontière de trame : une instruction de plus ou de moins
change PC/HL/A sans changer le jeu. La règle est explicite dans la commande, pas cachée dans un seuil :

```sh
deepeel desync phase REF.dsy CAND.dsy \
  --domain wram --domain wram_banks --domain vram --domain oam --domain sram --domain hram --domain ie --domain regs \
  --ignore-range wram:1f00:1fff --ignore-range wram_banks:1f00:1fff --ignore-range regs:0:b
```

Sur le TAS LADX complet (230 990 trames), cette règle donne **zéro écart persistant** :
`identical over 230990 frame(s) up to the frame boundary`. Les domaines mémoire sont comparés
octet par octet ; seuls la page de pile et les registres de frontière sont exclus.

`deepeel desync phase REF.dsy CAND.dsy --domain NAME` compare bloc par bloc en acceptant un octet
qui vaut, sur l'autre flux, la trame précédente ou suivante : une écriture à cheval sur la frontière
de trame n'est pas une divergence. Le rapport sépare ces passes de frontière des écarts persistants.
Sur le TAS LADX complet (230 990 trames détaillées), les passes de frontière expliquent la trame 5
et l'essentiel des écarts de registres. Le profil `profiles/compat/gambatte.compat` fixe l'horloge
LCD-off du libgambatte courant à 3 (au lieu de 4 pour le cœur 2.3.2) : VRAM, OAM, SRAM, HRAM et IE
deviennent identiques sur les 230 990 trames, et la fenêtre WRAM `$C22F` disparaît. Restent des
valeurs transitoires de pile à `$DFFD` (29 trames d'un octet) et des PC à la frontière de trame.

`deepeel desync timeline REF.dsy CAND.dsy --domain NAME --persistent` classe les écarts en
transitoires (rejoints plus loin) et persistants (encore présents à la dernière trame commune) :
un écart qui se résorbe n'est pas une désynchronisation de l'état final. Sur le TAS LADX complet
contre Gambatte (230 990 trames, CRC de chaque banque WRAM/VRAM, OAM, SRAM, HRAM, IE, registres),
aucun domaine ne garde d'écart : la divergence de jeu documentée à la trame 220130 a disparu avec
l'état de puissance CGB, et les écarts restants sont des passes transitoires d'un octet.

## Enregistreur de vol générique et détecteur de divergence écran (`flightrec`)

`src/explore/flightrec.h` / `flightrec.c` équipe désormais le noyau générique
(`src/explore/core.c`) pour **toutes les plateformes et tous les cœurs**,
**avec ou sans fenêtre `--watch`** :

- **Quota RAM automatique (`--flight-mb N` / `DEEPEEL_FLIGHT_MB`, défaut 128 Mio en mode interactif, 32 Mio en headless, 0 = désactivé)** :
  - ~50 % alloués à un anneau circulaire lock-free d'événements **opcode par opcode + matériel** (`STEP`, `IOR`/`IOW` MMIO et ports, `DMA`/`HDMA`, `FRAME`, `DIVERGE`, 24 octets/entrée).
  - ~40 % alloués à un anneau de **snapshots d'état complets en RAM** (`m->save`, dimensionné sur `m->state_bytes`, `--flight-ram-every N`, défaut 1 trame).
  - ~10 % alloués à un anneau **DSY2 matériel en RAM** (16 dernières trames via `dp_dsy_capture` / `open_memstream` : WRAM, VRAM, A-RAM, OAM, CGRAM, registres CPU/APU/PPU/DSP/DMA, cycles) et à un anneau de 16 écrans candidats.
- **Snapshots de saut périodiques sur disque (`--flight-disk-every N` / `DEEPEEL_FLIGHT_DISK_EVERY`, défaut 1 000 trames)** : écrits de façon atomique sous `<flight-dir>/jump/f<N>.state` + `index.tsv`, directement rechargeables par `--from-state`.
- **Analyseur double-écran en temps réel (`--diverge-pct`, défaut `5.0 %`, `--diverge-tol`, défaut `16/255`, `--diverge-frames`, défaut `1`)** : compare chaque image reçue d'une référence (`DpMdRefFeed` / `DEEPEEL_REF_FEED`) contre l'écran candidat de la **même trame exacte** (`ref_vframe`), affiche `diff X.X%` / `DIVERGE!` dans la fenêtre watch, et déclenche un dump complet (également déclenchable manuellement par touche `D` ou `SIGUSR1`) sous `<flight-dir>/diverge-f<N>/` :
  - `summary.json`, `summary.txt` (incluant la commande `--from-state` prête à relancer) ;
  - `timeline.tsv`, `events.bin`, `events.tsv`, `hw_log.tsv` ;
  - `state.dsy` (flux DSY2 standard), `snapshots/f*.state`, `screens/{ours,ref,diff}-f<N>.ppm`.
- Côté SNES (`src/mach/snes_machine.c`, `src/deepeel.c`) : les puits `snes_sinks.dma` (MDMA + HDMA) et `bus_io` sont branchés sur les observateurs génériques, et `cmd_snes` sélectionne automatiquement le profil `snes9x` pour les films `Snes9x` (y compris en campagne autonome `deepeel ROM` / fenêtre `live coverage`).



### Autopsie automatique d'une divergence d'écran (`watch`)

Quand le watch remonte une divergence d'écran, le dump de l'enregistreur de vol contient déjà les 16 dernières
trames du candidat **en entier** (`state.dsy`, tous les domaines), un snapshot d'état par trame et le journal
d'évènements. Le verdict du watch lance maintenant, pour la première divergence, la comparaison de ce
`state.dsy` avec le DSY3 de la référence sur les mêmes trames (`--persist 3 --ranges` : seuls les écarts qui
survivent aux trames suivantes, pas le bruit de phase de capture). Le rapport est affiché et écrit dans
`<bundle>/autopsy.txt`, avec la marche à suivre pour descendre au cycle : rejouer depuis `snapshots/` avec
`DEEPEEL_SAT_WATCHW` (candidat) et `REF_WATCHW` (référence) sur la première adresse qui diffère.

- `DEEPEEL_AUTOPSY_LAG=N` : la trame N du candidat est appariée à la trame N−lag de la référence.
- `DEEPEEL_AUTOPSY_ARGS="--ignore wram:1c00-2900"` : options du comparateur (masques de bruit connu).
- Pour capturer la console entière sur une plage : `desync run … --capture "*@8500-8620"`.
- Limite : la granularité d'un DSY est la trame ; le cycle passe par les sondes cyclées ci-dessus.

### Trace d'instructions au cycle et `desync cyclediff` (Saturn)

`DEEPEEL_SAT_CYCLETRACE=DE:A` (m0boy) et `REF_CYCLETRACE=DE:A` (Saturnus) écrivent une ligne `ct` par instruction du
maître sur ces trames, au même format des deux côtés : trame, pc avant/après, cycles dépensés, r0-r15, sr, pr, gbr,
vbr, mac avant l'instruction. `…_OUT=chemin` envoie la trace dans un fichier ou une FIFO.
`deepeel desync cyclediff A B` les compare en flux et donne la première divergence : flot de contrôle, registre
(l'instruction précédente ou une IRQ l'a modifié) ou temps (même instruction, autre coût). Limite constatée : les deux
cœurs ne démarrent pas au même point (m0boy à `0x20000200` après le BIOS, Saturnus au vecteur de reset) et les trames
ne commencent pas à la même instruction ; la comparaison instruction par instruction demande donc un point de
départ commun. Le journal d'évènements (tick exact, périphériques, IRQ) sert à le trouver.

Sans point commun (un cœur est en retard, ou attend dans une boucle que l'autre a quittée), `cyclediff A B --costs
[--top N]` compare le **coût moyen par adresse d'instruction** sur toute la fenêtre : il cherche d'abord le décalage de PC
entre les deux cœurs (pipeline : Saturnus affiche le PC +4) puis classe les adresses par cycles dépensés en trop par A.
Une lecture à 9-11 cycles contre 1-3 désigne un cache coupé ou manqué (Saturn Bomberman : `mov.w` sur CCR).

### Chronologie des instructions et des accès MMIO

`deepeel desync run --timing-trace` ajoute un fichier `*.timing.tsv` par
cœur sur la fenêtre `--from-frame` à `--frames`. Le pilote SNES m0boy et
le harnais i386 Snes9x rr émettent la trame, la ligne, l'horloge S-CPU,
le PC et les registres de l'instruction, les sorties des quatre ports
audio et, pour le SPC700, son horloge. Les lignes `read` et `write`
placent l'adresse MMIO dans la colonne `pc` et la valeur dans `a`.
L'opcode vaut `-1` pour les accès MMIO et pour l'IPL simulé. Le
compteur auxiliaire du SPC700 correspond au crédit en ticks hors profil
Snes9x. Les horloges MMIO reflètent le point de facturation propre à
chaque cœur.

Reconstruire le harnais de référence avec
`tools/snes9x_ref/build_snes9x_ref.sh SOURCE BINAIRE`. Le script ajoute
les hooks au moment de la compilation. Avec ce binaire instrumenté,
passer `--reference BINAIRE --allow-unpinned-reference`. La comparaison
reste une observation entre m0boy et le harnais rr i386. L’identifiant du film vient
de la publication TASVideos.

```sh
deepeel desync timing output/session/source.timing.tsv \
  output/session/m0boy.timing.tsv --unit read --address 0x4210
```

Le comparateur affiche les décalages en cycles maîtres par trame et les
sauts de phase entre événements consécutifs appariés. Lorsque le
nombre d'occurrences d'un même événement diffère, il l'exclut de
l'appariement et les totaux de la trame exposent la différence.
Les options `--first-line` et `--last-line` ciblent des lignes vidéo.
`--unit` et `--address` sont répétables pour comparer plusieurs types
d'événements et plusieurs adresses dans l'ordre de la capture.
`--events` affiche directement les événements retenus pour chaque cœur,
avec les valeurs lues ou écrites. Quand la capture fournit la colonne
`state`, elle expose aussi les champs propres au cœur. Les traces
Snes9x et m0boy y consignent le compteur et la marque d'attente du CPU
ainsi que les interruptions en attente.
Les événements SPC700 indiquent le stade et la sortie des trois
minuteries, leur masque d'activation et le compteur d'attente.
`--sequence FIELD` compare par rang au sein de chaque trame et affiche
le premier écart ainsi que l'événement de référence qui le précède. Un champ
de la colonne `state` se sélectionne avec `--sequence state.CLE`, par
exemple `--sequence state.wait_counter`.
Répéter l'option pour comparer plusieurs colonnes, par exemple
`--sequence pc --sequence a`. La comparaison conserve les répétitions
et signale aussi la fin du flux quand un cœur produit moins d'événements.

Pour un rejeu d'état SNES, `--batch` avance directement entre les
frontières du film. Le rendu des pixels est omis en l'absence de
`--checkpoint`. Les effets des sprites sur les registres de statut
sont calculés. `--sample-every N` espace les écritures DSY2, avec une
capture finale systématique. Les entrées du film sont toutes rejouées.
L'option `deepeel desync inspect --sampled` accepte deux flux échantillonnés
aux mêmes trames. La chronologie ci-dessous rapproche aussi deux
fenêtres partiellement communes et affiche les octets qui diffèrent
dans chaque domaine.

```sh
deepeel desync timeline output/session/source.dsy \
  output/session/m0boy.dsy --domain wram --domain vram
```

`--range DOMAIN:START:STOP` limite la comparaison aux octets de
l'intervalle dans le domaine indiqué. `STOP` est exclu. Les adresses
affichées restent relatives au début du domaine. L'option accepte un
intervalle par domaine et s'utilise avec les mêmes arguments `--domain`.

```sh
deepeel desync timeline output/session/source.dsy \
  output/session/m0boy.dsy --domain aram --range aram:0x51:0x52
```

`--sustain N` ajoute un résumé : première trame différente, première
divergence *soutenue* (au moins N trames consécutives qui diffèrent) et les
huit plus longues séries. `--min-diffs M` ne compte une trame comme
différente qu’au-delà de M octets, ce qui écarte le bruit (pile, octet
volatil). `--shift S` apparie la trame f du candidat à la trame f+S de la
référence. `--frame N` limite la comparaison à la trame N de la référence et à
la trame N−S du candidat avec `--shift S`. Cette comparaison ponctuelle accepte aussi
les captures sans alignement sur un film. `--extract OFFSET` imprime, trame par trame, l’octet des deux
côtés au décalage donné du premier domaine, pour suivre une ancre.

```sh
deepeel desync timeline pont.dsy ref.dsy --domain wram \
  --range wram:0x200:0x2000 --shift 1 --sustain 20 --min-diffs 40
```

`deepeel desync trace-cmp A.txt B.txt` compare deux traces d’instructions
textuelles (`I pc a=.. x=..`) et indique la première divergence avec son
contexte. `--cycle-deltas` compare aussi l’écart entre les champs `t=`
de deux entrées alignées consécutives. Les horloges sont en hexadécimal
et doivent être monotones sur le segment comparé. Les origines peuvent
différer. Pour un point de surveillance dont l’horloge revient à zéro
à chaque trame, comparer une seule trame ou convertir en horloge continue.

### Couverture pendant l’analyse d’un rejeu

`desync run --coverage` conserve le relevé de couverture de m0boy dans
`m0boy.coverage/coverage.bin` (un dossier par flux m0boy). Il utilise
les observateurs habituels de lectures ROM, d’exécution, de registres
et de copies, depuis l’allumage jusqu’à `--frames`. On peut y joindre
les traces de timing et d’APU quand le pilote les fournit.
`--batch` reste dédié à la capture d’état sans ces observateurs.

Les PC du SPC700 pointent dans l’A-RAM ou l’IPL. Les traces audio,
horloges et dumps de mémoire servent à localiser les divergences.
Les lectures de cartouche qui alimentent un transfert audio sont
déjà relevées par l’observateur ROM. Les dumps ne permettent pas
d’attribuer un octet d’A-RAM à son adresse de provenance en ROM.

`--batch --sample-every N` fonctionne aussi avec les pilotes lsnes et
BizHawk. Le rejeu passe par chaque trame et l’outil écrit la première,
tous les repères espacés de N trames, et la dernière. Un état natif
peut être demandé entre deux repères.

### Reprise des TAS d’Illusion of Gaia

Les profils lsnes v085/BizHawk, la reprise des TAS et les mesures Gaia sont
dans [docs/platform/snes/SYNC.fr.md](platform/snes/SYNC.fr.md) et
[docs/platform/snes/DESYNC.fr.md](platform/snes/DESYNC.fr.md).

### Zones inutilisées de la ROM

`tools/rom_unused.py coverage.bin ROM [taille_min] [taille_banque]` lit un
`coverage.bin` (en-tête `COV1`) et classe chaque octet : couvert (un des
drapeaux exécution, forcé, copié, compressé, donnée, fermeture statique),
bourrage (plage uniforme `00`/`FF` non couverte) ou inutilisé (aucun
drapeau). Sur la couverture des films 360M et 859M d’*Illusion of Gaia*
(`output/gaia-1.43-two-films-livecoverage`) : 54,5 % des octets couverts,
8 264 de bourrage, 945 683 (45,1 %) sans preuve d’usage, dont 131 plages de
1 Ko ou plus (par exemple la banque `0f` entière, 32 Ko). C’est une
observation de l’outil sur deux parcours de jeu, pas une preuve que ces
octets sont morts : ils peuvent être des données jamais lues par ces films
(autres mondes, musiques, textes).

Vérification Snes9x après ces changements : le lanceur refuse le binaire
`snes9x-1.43-v9/snes9x.exe` (empreinte différente de la référence épinglée) ;
la capture instrumentée `snes9x-state-capture` passe avec
`--allow-unpinned-reference`. Le premier écart de `desync run` (trame 5,
`scpu_regs` octet 0, `0xb7`/`0xb8`) est du bruit de registre. Par domaine, sur
les 600 premières trames de 859M : VRAM, OAM et CGRAM identiques ; WRAM
différente sur 9 trames (7 à 19, octets `$72`, `$74`, `$3e`, `$1e9`), puis
identique ; A-RAM différente sur 592 trames, presque toujours `$00F3`
(la référence y expose `0xff`, artefact de capture déjà noté) et les ports
`$F4–$F7`. Résultats identiques avec et sans les changements de cette série
(observations de l’outil).

## Registre des plateformes

Tout ce que les outils savent d'une plateforme par son nom (commande d'exploration, systèmes TASVideos, extensions de ROM,
cœur BizHawk, adresse de la RAM de travail et son miroir, capacités de `desync run`), ses réglages d'exploration
et sa carte matérielle sont dans un seul fichier par console, sous [`src/profiles/`](../src/profiles) ;
[`src/core/platforms.c`](../src/core/platforms.c) n'en tient que la liste. Ajouter une console au lot, à
`desync run`, au watch ou à `desync explain` = un fichier et son nom dans la liste ; la machine
(`src/mach/*_machine.c`) et l'ISA restent à écrire.

## Différences persistantes (`--persist`)

`deepeel desync A.dsy B.dsy --persist N` ne retient que les octets qui restent
différents sur N trames comparées de suite : les tampons de flux et les copies
prises à mi-chemin sont traversés. Avec `--until TRAME`, la comparaison va
jusqu'à cette trame puis liste les différences encore vivantes, classées par la
trame où elles sont apparues (les plus anciennes d'abord).

## Capturer certains domaines seulement, par plage de trames (2026-12-19)

`deepeel desync run … --capture RÈGLES` (ou `DEEPEEL_DSY_DOMAINS=RÈGLES` pour les autres commandes de capture)
choisit les blocs écrits dans le DSY3, trame par trame. Une règle est `NOM`, `NOM@DE-A` ou `*@DE-A` (`*` : tous les
blocs ; `DE`/`A` inclus et omissibles : `@8500-`, `@-100`, `@42`). Un bloc est écrit à une trame si une règle le désigne et
que sa plage, s'il y en a une, contient la trame. Exemple : `--capture "wram,vram,*@8500-8620"` écrit wram et vram
partout, et toute la console seulement pour les trames 8500 à 8620 (la plage du boss de NiGHTS). Les blocs absents
d'une trame sont simplement omis ; l'enregistrement suivant les réécrit entiers (le format de différences l'impose).
`desync A.dsy B.dsy --domain NOM` compare déjà un domaine seul. Il n'y a pas de comparaison au cycle : la
granularité d'un DSY3 est la trame ; à l'intérieur d'une trame, on utilise les journaux d'évènements horodatés en
cycles (`cdlog`, `hwtrace_diff`, sondes d'écriture) des deux côtés.

## Journal d'événements estampillé et `desync evdiff` (2026-12-19)

Le journal d'événements est le fil commun de deux cœurs qui n'exécutent pas les mêmes instructions aux mêmes instants : au lieu
de comparer l'état (domaines) ou chaque instruction (`cyclediff`), il compare **ce que fait la machine** — interruption prise,
exception, DMA lancé, commande CD, écriture ou lecture d'un registre matériel, écriture dans une zone choisie — avec le tick
exact depuis le démarrage, le CPU et le **PC de l'instruction** pour chaque événement.

**Déclaration générique** (comme les domaines) : une plateforme déclare ses types d'événements dans un tableau
`DpEvKind {nom, sens de a, sens de b, sens de v, lourd}` (`src/core/evlog.h`, Saturn : `src/core/evlog_saturn.h`, partagé
tel quel entre deepeel et le harnais de référence). L'écriture (`src/core/evlog.c`, en C pur, sans dépendance) imprime l'en-tête
`#kind nom a=… b=… v=…` puis une ligne par événement :
`ev f=<trame> t=<tick> x=<cpu> k=<type> pc=<pc> a=<a> b=<b> v=<v>`. Une autre plateforme ajoute sa table et ses points
d'émission, `evdiff` n'a rien à savoir d'elle.

Activation, du côté deepeel (`DEEPEEL_`) comme du côté référence (`REF_`) :

| Variable | Rôle |
|---|---|
| `…EVLOG=chemin` | active le journal (`-` = stderr, FIFO possible) |
| `…EVLOG_FRAMES=DE:A` | trames journalisées (incluses) |
| `…EVLOG_KINDS=a,b` | types journalisés (défaut : tous sauf les types « lourds » `regr`, `memw`) |
| `…EVLOG_MEM=ADDR:LONG,…` | zones mémoire dont les écritures sont journalisées (`memw`) |
| `…EVLOG_DUMP=RÈGLES` | événements qui déclenchent un dump complet (`KIND`, `KIND@LO-HI`, `KIND=V`) ; `…EVLOG_DUMP_MAX` : nombre maximal (défaut 3) |

Types Saturn : `irq` (vecteur ; pc = instruction interrompue), `exc` (TRAPA/exception), `dma` (SCU : source, destination, compte),
`cdcmd` (CR1CR2, CR3CR4), `regw`/`regr` (adresse, largeur, valeur : SMPC, SCU, CD, SCSP, VDP, on-chip), `memw`. Côté
Saturnus (`satref`), seuls le maître et les accès du bus externe sont émis (pas de CPU esclave) : comparer avec `--cpu 0`.
L'horloge de deepeel est `cycles` depuis le démarrage, celle de Saturnus `ref_abs_base + timestamp` ; si les bases diffèrent,
`--tshift` les recale.

```
deepeel desync evdiff ours.ev ref.ev [--cpu 0] [--tol TICKS] [--tshift T] [--lag N] [--kinds irq,dma,…]
                      [--from TRAME] [--no-pc] [--context K] [--dsy ours.dsy:ref.dsy]
```

`evdiff` apparie les événements dans l'ordre et rapporte : la première différence de **contenu** (type, CPU, pc ou arguments),
avec les K événements identiques qui la précèdent ; la première différence de **temps** au-delà de `--tol` ; les comptes ; puis,
avec `--dsy`, lance la comparaison complète des domaines à la trame trouvée. Pour la suite, rejouer la fenêtre avec un
`…EVLOG_FRAMES` étroit, `regr`/`memw` activés, puis `cyclediff` sur ce point de départ commun.

### Sélecteur commun : classes et niveaux de pertinence (2026-12-19)

Domaines capturés, types d'événements journalisés et domaines comparés hors ligne partagent **un seul sélecteur**
(`src/core/select.h`) et **une seule déclaration par plateforme** : chaque domaine (table `DpDmTag` / `dp_dm_tag`) et chaque
type d'événement (`DpEvKind`) porte des **classes** (`cd`, `video`, `irq`, `dma`, `sound`, `cpu`, `mem`, `io`, `reg`, `log`,
`time`) et un **niveau de pertinence**, comme la sévérité d'un logueur : `trace` < `debug` < `info` < `notice` < `warn` < `error`
(plus il est haut, plus une différence à cet endroit dit quelque chose). Saturn : `wram`/`lram` = `warn`, `vram`/`cram`/`vdp1`/
registres vidéo/`scu`/`cdreg`/journaux = `notice`, `sound`/`smpc`/`onchip` = `info`, `framebuf`/`satclock`/`backup` = `debug`,
`image`/`satstate` = `trace`.

| Terme | Sélectionne |
|---|---|
| `NOM` | cet élément |
| `.classe` | tous les éléments de cette classe (`.video`, `.cd`) |
| `#niveau` | tous les éléments de ce niveau **ou plus** (`#notice`, `#info` ; chiffres 0-5 acceptés) |
| `*` | tout |
| `-TERME` | exclut ce que TERME sélectionne (appliqué après les inclusions) |
| `TERME@DE-A` | n'agit que pour ces trames (`@8500-`, `@-100`, `@8523`) |

Exemples : `--capture "#notice,-.sound"` (tout ce qui compte sauf le son), `--capture "wram,.video@8500-8620"`,
`DEEPEEL_EVLOG_KINDS=".irq,.cd,regr"`, `desync evdiff A B --kinds "#notice,-.cd"`. Une liste vide ou absente sélectionne tout ;
une liste d'exclusions seules part de tout. Les types d'événements par défaut : `#debug` (tout sauf les `trace` : `regr`, `memw`).

Hors ligne, les étiquettes voyagent avec la capture (lignes `#tag` du `.map`) : `desync A.dsy B.dsy --select ".video"` compare les
domaines vidéo sans les nommer (un domaine sélectionné mais absent de la capture est ignoré). Les en-têtes des journaux
d'événements portent `class=` et `level=` pour que `evdiff` filtre de la même façon.

## DSY4 (2026-12-19) — référence complète : `desync/docs/DSY4.fr.md`

DSY4 est le seul format (DSY1, DSY2 et DSY3 sont retirés du lecteur, de l'écrivain et des outils ; `desync pack` re-découpe une capture DSY4 : `--snap N --aligned`).
Options de capture unifiées : `--dsy FILE` (aligné sur les trames du film ; sur `saturn explore`, capture machine, ancien `--dsy-run`), `--dsy-free FILE` (frontière libre, ancien `--dsy` nu), `--dsy-boot FRAMES FILE`. `--dsy2` et `--dsy-run` n'existent plus.

| Faiblesse de DSY3 | Réponse DSY4 |
|---|---|
| Trouver où deux captures divergent oblige à tout décoder | **Hash 64 bits de chaque bloc dans le flux** ; `desync hashdiff A B` ne lit que les en-têtes de blocs et donne, par domaine, les plages de trames qui diffèrent (puis `desync A B --from F` zoome) |
| Index de saut seulement dans le pied de page : une capture tuée n'est pas navigable | Chaque enregistrement porte un drapeau « instantané » ; l'index est **reconstruit par balayage des en-têtes** (`dsy_rebuild_index`) quand le pied de page manque |
| Corruption silencieuse | `desync info FILE --verify` décode tout et compare chaque bloc à son hash |
| Différences en plages d'octets (8 octets d'en-tête par plage) + LZ4 | **Pages de 256 octets** (bitmap + pages XOR contre l'image) + **zstd** (`DEEPEEL_DSY_ZSTD`, défaut 3) ; bloc **inchangé** = en-tête seul |
| Capture non auto-descriptive (`.map` à part) | En-tête : `producer=` + carte des domaines avec classes/niveaux (`#tag`), lu dans `DsyReader.meta` ; le `.map` reste écrit |
| Granularité trame uniquement | **tick** par enregistrement (`DpDsyWriter.tick`, 0 = frontière de trame), prêt pour les captures intra-trame |

Disposition : `DSY4`, u8 aligné, u32 intervalle, u32 longueur du méta, méta ; enregistrement : u32 trame, u16 blocs, u8 drapeaux (bit 0 =
instantané), u64 tick ; bloc : u8 longueur du nom, nom, u8 type (0 complet, 1 pages, 2 inchangé), u8 codec (0 brut, 1 zstd), u32 longueur,
u64 hash, puis pour 0/1 : u32 taille de charge, [u32 taille compressée], octets.

`desync info` : format, méta, trames, instantanés, et par domaine octets stockés / logiques, part inchangée, part en pages.

**Mesure (505 trames Saturnus, intervalle 240)** : DSY3 5,50 Mo, DSY4 5,12 Mo (zstd 3), 4,91 Mo (zstd 15). Le gain de taille est modeste : la
WRAM et la RAM son changent réellement (90 % des trames modifient des pages de WRAM). Le XOR avant zstd gagne 0,6 %. Un flux zstd continu par
domaine gagnerait encore 25-35 % (WRAM 2,45 → 1,78 Mo) mais interdit de sauter un domaine non demandé sans le décoder : non retenu. Les
vrais leviers de place sont la sélection (`--capture`, classes, niveaux, plages) ; celui de la recherche est `hashdiff`.

**Limites connues / suite** : les registres sont des blobs d'octets sans adresse absolue, sans bits nommés ni sémantique d'accès (volatil,
W1C) ; la memory map Saturn (`~/dev/sega.saturn.memory.map`) est une déclaration plus riche — piste : générer la table de domaines depuis
elle (adresse, largeur, bits, accès, niveau par champ), afficher `vdp2reg.TVMR.DISP` dans les diffs et les événements `regw`.

## Contenus typés des domaines (2026-12-19)

Un domaine reste des octets ; on peut maintenant dire **ce que sont** ces octets, sans jamais déclarer le domaine entier comme une union C
(les octets non typés restent anonymes : pas de champs « junk » pour sauter l'inutile). `dsy4/typemap.h` : quatre sortes de lignes de texte,
les mêmes dans le `.map`, dans l'en-tête DSY4 (la capture se décrit elle-même) et dans l'en-tête d'un journal d'événements :

| ligne | sens |
|---|---|
| `#base DOM ADRESSE` | adresse de bus du premier octet du domaine |
| `#type NOM TAILLE` | un enregistrement (structure ou registre), mots en ordre bus (grand-boutiste) |
| `#f CHAMP OCTET TAILLE_MOT BIT LARGEUR [niveau]` | champ de bits d'un mot de l'enregistrement ; niveau `trace..error` |
| `#at DOM OFFSET NOM TYPE N PAS ACCÈS` | N enregistrements du type, espacés de PAS octets (0 : jointifs) ; accès `cfg`, `vol` (volatil), `w1c`, `ro` |

Effets : `desync A B` affiche `(TVMD.HRESO 0->1, DISP 0->1)` au lieu de `(regs+14)` ; un tableau répété s'affiche `CMD[12].CMDSRCA` ; un registre
volatil porte `[volatile]` (bruit probable) ; `desync evdiff` ajoute `[vdp2reg.TVMD]` aux événements `regw`/`regr` (table de la plateforme lue
dans `#evlog ... platform=`, ou lignes déclarées dans le journal). Une machine passe son texte à `dp_dm_types(map, texte)`.

Génération depuis la memory map : `tools/memmap2regs.py HEADER.h tools/regs/saturn-vdp2.map --domain vdp2reg --base 0x25f80000 --extra
tools/regs/saturn-extra.txt --c g_sat_regs_txt > src/core/regs_saturn.h`. Le script lit les unions bitfield (`union ... { r16 reg; struct { u16 f : n; ... }; }`,
champs depuis le bit 0) ; le fichier `.map` dit quelle union est quel registre à quel offset ; les unions non résolues sont signalées, jamais devinées.
SCU/SMPC/VDP1 sont tenus à la main (`saturn-extra.txt`, offsets des manuels Sega et du runtime m0boy). `src/core/platform_types.c` donne la table d'une
plateforme à partir de son nom. Limite : `explain_vdp2` (noms de registres codés en dur) n'est pas encore branché sur cette table.

## États machine à la divergence

Le flight recorder garde un anneau d'états machine complets en RAM (un par trame, borné par `--flight-mb`) et un état disque tous les
`--flight-disk-every` trames (1000 par défaut) ; à la première divergence d'écran le paquet `diverge-f<N>/snapshots/f<M>.state` contient tout l'anneau.
L'autopsie affiche maintenant la ligne `reload:` (plage des états, écart avant la divergence, commande `--from-state`) : le rejeu part de la trame M, pas de 0.

## Niveaux de capture, bloc `image` et hook Saturnus (2026-12-19)

- Les registres et CPU Saturn (`vdp2reg`, `vdp1reg`, `scu`, `cdreg`, `sh2`, `sh2s`) sont au niveau **debug** : une session `desync run` Saturn sans `--capture`
  ne capture que le tier général (`#notice` : wram, lram, vram, cram, vdp1). Un dump de divergence (bundle du flight recorder) garde tous les domaines.
- Le bloc `image` (215 Ko par trame, 60 % d'une capture NiGHTS) double l'enregistrement d'écran `.scr` : il n'est écrit que si une règle `--capture` le nomme ou `*`.
- `desync ingest --platform NOM` écrit dans l'en-tête DSY4 la plateforme et la table de types (le watch la passe) ; `desync hashdiff --domain a,b` accepte les listes.
- L'oracle Saturnus local (`output/nights/satref.cpp`, non suivi) émet maintenant `vdp2reg` (accesseur `ref_vdp2_rawregs` dans `vdp2.cpp`, registres tels
  qu'écrits en dernier ; TVSTAT/HCNT/VCNT y sont figés : les ignorer avec `--ignore vdp2reg:4-b`). SCU, SMPC et VDP1reg restent à brancher.
- Première mesure : NiGHTS, trame 491, Saturnus a `TVMD.DISP=1` et `BGON` bit 0 une trame avant nous (l'affichage s'allume une trame plus tôt) : origine du pic de 495.

### Cas mesuré : NiGHTS trames 480-495 (journaux d'événements des deux côtés, 2026-12-19)

`DEEPEEL_EVLOG=… DEEPEEL_EVLOG_FRAMES=480:495` et `REF_EVLOG=… REF_EVLOG_FRAMES=480:495` dans un même `desync run --watch`, puis
`desync evdiff ours.ev ref.ev --cpu 0 --no-pc --kinds "irq,dma,cdcmd" --tshift 464888 --tol 3000` (l'horloge Saturnus est décalée de 464 888 ticks à 480).
Résultat (corrigé : une première lecture, avec un `--tshift` de signe inverse, concluait à tort « une VBlank-IN plus tôt chez nous ») : sur 20-480 les
séquences d'IRQ du maître sont **identiques** (847 IRQ appariées, mêmes vecteurs, mêmes pc de boucle) avec un décalage d'horloge **constant** de 15 675 ticks
(≈ 8 lignes) ; la phase de la frontière de trame par rapport à la VBlank-IN est la même (384 300 ticks). Les étiquettes de trame du journal de Saturnus
sont décalées d'une unité (`f` de Saturnus = `f`+1 chez nous au même instant) : le bon `--tshift` est +15 675 et l'appariement se fait par événement, jamais
par numéro de trame. L'écriture `TVMD=8101` tombe dans la même trame (relative) des deux côtés (10 020 ticks après le début de trame chez nous, 17 047 chez
Saturnus) : ce pic de 495 n'est pas un compte de VBlank différent ; les numéros de trame des DSY de Saturnus (appariement du watch) ne sont pas ceux
de ses événements. À éclaircir : le décalage de 7 000 ticks dans le code qui écrit `TVMD` et la numérotation des trames du DSY de référence.

## Points de synchronisation

`desync syncpoints REF CAND` cherche le premier point du candidat absent du déroulé de référence. Quand les deux
traces impriment la ligne d'état qui suit un point commun, elle est comparée aussi : même horloge, même PC, registres
différents.

Les journaux viennent de `--sync-log` sur les hôtes SNES et PC Engine générés. Une ligne d’état après un point (les registres, côté PCE) est comparée aux points communs : un écart de données sur un chemin identique est désigné aussi.

### Portage contre référence : les écritures matérielles (SNES)

Un portage n'a ni les cycles ni les tours d'attente de la référence : `--sync-log` ne s'y applique pas. L'hôte SNES
écrit avec `--io-log FICHIER` les écritures de registres du processeur principal, sans temps, dans le même format :

```sh
s_host --frames 600 --io-log port.io
s_host --frames 600 --interp --io-log ref.io
deepeel desync syncpoints ref.io port.io --context 6
```

Le point divergent se lit `RRRRVV` (registre, valeur).
