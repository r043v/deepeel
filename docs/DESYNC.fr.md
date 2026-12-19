# Comparaison d’état et synchronisation des TAS


## Comparer les couches Saturn à une image de référence

Pendant le rejeu, définir `DEEPEEL_SAT_DSY_VDP1_FB=1` et enregistrer avec
`--dsy capture.dsy`. On peut préciser `--dsy-no-image`. La commande
relit `vdp1display`, `vdp2reg`, `vram` et `cram` pour recomposer toute la
largeur vidéo, y compris les colonnes au-delà de 319. Elle utilise le
tampon publié, sans exécuter la liste de commandes suivante.

```sh
deepeel desync saturn-video capture.dsy 1688 1711 ref01700.ppm --crop-y 8 --align
```

Les bornes sont inclusives. Pour chaque trame présente, la commande mesure
la RMSE des composantes RGB sur 255, puis la recalcule sans fonds
(`no_bg`, octet bas de BGON à zéro) et sans sprites (`no_vdp1`, tampon
visible vidé). `bg_pixels` et `vdp1_pixels` comptent les pixels RGB que
chaque retrait modifie. Les effets de composition restent actifs.
Pour isoler le fondu, `no_bg_offset` donne la RMSE après désactivation
des décalages de couleur des plans (bits 0 à 4 de CLOFEN).
`offset_pixels` compte les pixels modifiés par cette opération seule.
Les sprites et la couleur de fond conservent leurs décalages. La sortie
indique les octets bas de CLOFEN et CLOFSL et les mots rouges COAR et
COBR des banques A et B, en hexadécimal.

`rgb_low3` et `ref_low3` comptent les composantes RGB non multiples
de huit dans le rendu complet et la référence recadrée. Une couleur
RGB555 brute donne zéro. Une palette RGB888, un mélange ou un décalage
peuvent légitimement produire des valeurs intermédiaires.

Pour tester un fondu de palette, `--cram-frame N` remplace toute la CRAM
de chaque trame comparée par celle de la trame N de la même capture.
N doit exister et précéder ou égaler la première trame demandée.
Les registres, la VRAM et le tampon VDP1 restent ceux de chaque trame.
Toutes les mesures portent alors sur la recomposition avec cette palette,
y compris pour les sprites indexés. Le fichier DSY reste intact.

La référence est un PPM binaire P6 à 255 sans commentaire. `--crop-y N`
retire N lignes en haut et en bas de la référence. Les dimensions doivent
ensuite correspondre exactement. Le moteur de composition est indiqué
au démarrage (Vulkan si disponible, sinon CPU).

`best_frame` est la première trame de RMSE minimale avant translation.
`--align` compare ensuite les masques de pixels non noirs de cette trame
et de la référence. Les rectangles sont inclusifs, depuis (0,0) en haut
à gauche. `dx` et `dy` déplacent le candidat vers la référence sans
rebouclage. `iou` est le rapport intersection/union maximal (1 pour deux
masques vides). Cette recherche exacte parcourt toutes les paires de
pixels non noirs. La réserver aux silhouettes sur fond noir.
La commande réussit si les mesures aboutissent, même en cas d’écart.

## Format DSY standard (DSY4)

Le format n'a qu'un producteur de référence (`dp_dsy_frame`, `src/core/desync.c`) et un lecteur (`dsy_next`,
`src/core/dsy_reader.c`) ; tous les cœurs écrivent par `dp_dsy_capture`, qui lit les crochets génériques de
`DpMachine` :

- `domains` : la liste des zones mémoire de la machine (nom, pointeur, longueur), un bloc DSY chacune ;
- `events` : les événements de la trame (IRQ prise, DMA, changement de banque, écriture de registre), écrits
  comme bloc `events` de 16 octets par événement (horloge, type | argument << 16, pc, valeur) ;
- `dump_dsy` : réservé aux machines dont les blocs sont recomposés (GB, SNES, DOS).

Une nouvelle plateforme n'a qu'à déclarer ses `domains` (et `events`) : aucun code DSY à écrire.

DSY4 est le seul format (DSY1, DSY2 et DSY3 sont retirés) ; sa disposition est dans `docs/DSY4.fr.md`. Un octet « aligné » distingue
la capture sur les trames du film (`--dsy FILE`) de la capture libre (`--dsy-free FILE`) ; tous les `interval` enregistrements
(`DEEPEEL_DSY_SNAP`, défaut 240) chaque bloc est complet, entre deux ce sont des pages XOR de 256 octets ; `DEEPEEL_DSY_SNAP=1` écrit
un enregistrement complet à chaque trame. Le lecteur reconstruit toujours les blocs complets : comparateurs et inspecteurs ne voient
pas la différence.

`deepeel desync pack ENTRÉE SORTIE [--snap N] [--aligned]` re-découpe une capture DSY4 (autre intervalle d'instantané).
Une référence externe (hook Lua, patch d'émulateur, petit outil) écrit un flux **DRP1** (`refpipe.h`, `tools/drp_out.h`) ;
`deepeel desync ingest FLUX OUT.dsy --aligned` le convertit (le FLUX peut être un tube ou un fichier ordinaire).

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
| [DSY1 et `deepeel desync`](../src/core/desync.c) | Compare deux flux de blocs nommés, octet par octet. Apparie les enregistrements par position après des décalages manuels, signale le premier écart et peut écrire l’historique local des captures avec `--ring`. Un bloc absent d’un côté ne déclenche pas à lui seul de divergence. |
| [`desync run`, `desync inspect DIR`](../src/core/desync_run.c) | Exécutables seuls, sans Python : sessions isolées (manifest, rapport, états, auto-trace). Les pilotes de référence sont les sous-commandes `desync snes-reference` (lsnes natif, lsnes/BizHawk sous Wine, Snes9x) et `desync gambatte-reference` ([desync_ref.c](../src/core/desync_ref.c)). Les comparateurs `first`, `timeline`, `timing`, `explain` sont en C aussi ([desync_trace.c](../src/core/desync_trace.c)). |
| [Producteur `explore --dsy`](../src/explore/core.c) | Capture par trame. [GB/GBC](../src/mach/gb_machine.c) fournit CPU, WRAM et banques, VRAM, OAM, HRAM, SRAM et une partie des E/S. L’export par défaut se limite à 64 Kio de WRAM, y compris sur SNES qui dispose de 128 Kio. |
| [`gb_sync_check.py`](../tools/gb_sync_check.py), [`desync gambatte-reference`](../src/core/desync_ref.c) | Orchestrent m0boy et Gambatte pour un BK2. Empreintes par banque, reprise du diagnostic sur une fenêtre détaillée, première trame divergente par bloc et adresses significatives. Les filtres et la lecture des champs sont spécifiques à la GB/GBC. |
| [`vba_rr_dsy.patch`](../tools/vba_rr_dsy.patch), [`vba_rr_build.sh`](../tools/vba_rr_build.sh) | Deuxième référence GB/GBC : VBA-RR sans SDL, piloté par les masques de `desync masks`, écrit un DSY2 comparable. Contexte, conventions d'allumage et résultats dans [GB-VBARR.fr.md](GB-VBARR.fr.md). |
| [`bizhawk_dsy`](../tools/bizhawk_dsy/Program.cs) | Exporte des domaines mémoire depuis GPGX, SMSHawk, NesHawk, TurboNyma, PCEHawk et NeoPop. Rejoue des masques de manette. La SNES et l’export des états natifs restent à raccorder. |
| [`lr_dsy`](../tools/lr_dsy.c), [`lr play`](../src/mach/lr_cmd.c), [adaptateur libretro](../src/mach/lr_machine.c) | Producteur de domaines RAM et, séparément, pilote de trame avec sauvegarde et restauration de l’état opaque lorsque le cœur les expose. `lr play` vérifie la reproductibilité. Les masques de `lr_dsy` couvrent huit boutons et ne représentent pas les resets intra-trame. |
| [`--watch`](../src/gui/fbwatch.c), [flux de référence](../src/explore/md_ref_feed.h) et [campagne live](../src/explore/auto.c) | Cadencent l’affichage sur les numéros de trame et gèrent les instantanés des workers. Producteurs vidéo : [BizHawk](../tools/bizhawk_dsy/Program.cs), les cœurs libretro via `deepeel desync lr-feed` (Gambatte, Genesis Plus GX…), [GBHawk](../tools/gbhawk_ref/Live.cs) et [ClownMDEmu](../tools/md_ref_live.c). |
| [`desync trace-cmp`](../src/core/desync_tracecmp.c), [`desync first --unit cpu`](../src/core/desync_trace.c) | `trace-cmp` compare deux traces textuelles `I pc k=v` après alignement sur une suite d’instructions commune, replie les boucles d’attente avec `--collapse` et affiche le contexte et les derniers accès registres de chaque côté. `first --unit cpu --drift` joue le même rôle sur les TSV de timing. |
| Sondes `*_compare_reference` | [GG/SMS](../tools/gg_compare_reference.c) contre Genesis Plus GX, [Mega Drive](../tools/md_compare_reference.c) contre ClownMDEmu, [MSX](../tools/msx_compare_reference.c) contre fMSX, [NES](../tools/nes_compare_reference.c) contre Nestopia et [PCE](../tools/pce_compare_reference.c) contre Beetle PCE. Rejouent les mêmes entrées et comparent la RAM, parfois avec une empreinte d’image. Leurs différences de frontière de trame et de démarrage sont utiles à l’adaptation. |
| Producteurs et diagnostics spécialisés | [`gbhawk_ref`](../tools/gbhawk_ref), [`smshawk_dump`](../tools/smshawk_dump), [`gens_dsy.lua`](../tools/gens_dsy.lua), [`gens_dsy_vint.lua`](../tools/gens_dsy_vint.lua), [`nes_dsy`](../tools/nes_dsy.c), [`pce_dsy`](../tools/pce_dsy.c), [`pce_bridge_dsy`](../tools/pce_bridge_dsy.c), [`dsy_cmp.py`](../tools/dsy_cmp.py) et [`md_cpu_diff`](../tools/md_cpu_diff.c). Comparaisons de mémoires, registres, vidéo, écritures, écarts durables ou instructions isolées. |
| [`tasdb`](../src/core/tasdb.c), [`tasmeta.py`](../tools/tasmeta.py), [patch TAS GB/GBC](../cmake/m0boy-tas-compat.patch) | TASVideos résout la version de l’émulateur source. Le patch GB/GBC fournit un précédent pour les comportements propres à un profil de rejeu. |

Dans **m0boy**, le runtime SNES expose `snes_step`, l’état machine et les
accès d’inspection dans `targets/snes/runtime/snes.h`. Le
[pont deepeel](../src/mach/snes_machine.c) sérialise l’état natif et les
entrées, délai de reset compris. Les slots GB (`m0_state`) et GP32
(`gp32_state`) restaurent leurs états natifs. Le mode GB `--differential`,
`tools/snes_sweep.py` et le test Vectrex vérifient des formes de parité
entre chemins d’exécution ou cœurs ciblés. Aucun de ces chemins ne pilote
une capture conjointe des émulateurs sources d’Illusion of Gaia.

## Plan proposé pour un seul outil

Faire de **`deepeel desync`** le point d’entrée commun et garder la
comparaison historique `deepeel desync A.dsy B.dsy`. Le nouveau mode
pilote deux cœurs ou davantage. Le superviseur de couverture peut appeler
la même bibliothèque et afficher sa progression via le flux de référence.

1. **Définir le contrat des pilotes.** Déclarer l’émulateur, sa version, le
   cœur, les réglages, les empreintes ROM/BIOS et les capacités. Exposer
   l’initialisation, l’injection d’événements d’entrée, l’avance jusqu’à
   un repère, l’inspection et, si possible, la sauvegarde et la
   restauration. Reprendre le transport et les appels de `DpMachine`,
   libretro et BizHawk. Tirer des `*_compare_reference` les conversions
   d’entrées, le chargement des BIOS, le calage du boot, les plans mémoire
   comparables et les empreintes vidéo. Garder ces règles dans les
   adaptateurs.
2. **Faire correspondre les événements, avec une précision déclarée.**
   Identifier un repère par la position dans le film et l’événement
   disponible sur les deux cœurs, par exemple un VBlank, un latch de
   manette ou un reset intra-trame. Conserver aussi trame locale, compteur
   et phase matérielle quand le pilote les expose. Appliquer un calibrage
   explicite avant comparaison. Signaler les repères manquants ou
   incompatibles. La version source vient de TASVideos. Préserver le
   démarrage depuis état ou SRAM, les entrées simultanées et les resets
   selon le film et les capacités du pilote.
3. **Capturer deux représentations au même arrêt.** Garder un état natif
   restaurable par cœur avec sa position dans le flux d’entrées. Exporter
   séparément des domaines nommés comparables, avec version de schéma et
   définitions propres à la plateforme. Étiqueter champs absents et tailles
   incompatibles. Garder DSY1 lisible et ajouter un format versionné pour
   les repères, capacités et références aux états natifs. La machine
   compare chaque référence au cœur choisi, avec des résultats distincts
   par paire.
4. **Localiser puis détailler.** Balayer par empreintes comme
   `gb_sync_check.py`, en conservant des points de reprise appariés.
   Au premier écart, restaurer le dernier point commun vérifié et avancer
   au repère suivant avec des captures détaillées. Resserrer jusqu’au bus,
   à l’IRQ ou à l’instruction lorsque les deux pilotes le permettent.
   Reprendre le contexte de `trace_cmp.py` et la fenêtre de `--ring`.
   Distinguer le premier écart brut du premier écart persistant. Une
   divergence transitoire peut disparaître, donc la recherche fine
   parcourt la fenêtre sans supposer des écarts monotones.
5. **Valider sur la GBC, puis sur la SNES.** Migrer d’abord le couple
   m0boy/Gambatte pour garder la valeur du diagnostic existant. Ajouter
   ensuite m0boy/lsnes rr2-β23 pour SmashManiac. Vérifier les repères avant
   le premier reset, puis les resets intra-trame. Brancher les versions
   Snes9x et BizHawk des autres publications, puis les sondes spécialisées
   au fil de leur migration. Les nouvelles plateformes ajoutent leur
   schéma et leurs pilotes au même comparateur.
6. **Transformer un écart en correction vérifiable.** Produire un rapport
   reproductible avec versions, réglages, film, repères, champs divergents
   et deux états de reprise si disponibles. Confirmer un défaut de
   fidélité contre le comportement matériel avant de corriger m0boy.
   Reproduire un comportement propre à l’émulateur source dans un profil
   explicitement associé à sa version. Rejouer ensuite le film entier et
   rapporter les écarts restants.

Les premiers critères d’acceptation sont la conservation des résultats
DSY1, la détection des captures absentes ou désalignées, la reproductibilité
après restauration et un diagnostic qui donne le dernier repère commun
puis le premier repère divergent pour SmashManiac.

Le [plan de réalisation détaillé](PLAN_DESYNC.fr.md) précise le contrat des
pilotes, les formats de capture et les critères de sortie de chaque jalon.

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
`--dsy-boot N FILE` capture N trames avec les commandes au neutre. Cette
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

### Pilote externe et rejeu SNES

Pour un BK2 BizHawk 2.5.2 enregistré avec Libsnes et l'état initial
aléatoire, `--compat bsnes-v087-randomized` sélectionne le profil de
rejeu correspondant. Le runtime remplit la WRAM puis l'A-RAM depuis
le même LFSR initialisé à zéro. Deepeel aligne le compteur du film
sur l'entrée en VBlank à la ligne 225. L'émulateur et sa version
restent résolus par TASVideos.

```sh
deepeel desync run --platform snes --rom plok.sfc --movie plok.bk2 \
  --movie-id 4365M --reference /chemin/bizhawk-2.5.2/EmuHawk.exe \
  --compat bsnes-v087-randomized --frames 16 --out output/plok-desync
```

Sur *Plok!* 4365M, ce profil ramène de 124 673 à 3 le nombre
d'octets différents en WRAM à la première capture et aligne les
16 premières captures d'A-RAM. La route diverge encore en jeu.

`--platform snes` sélectionne le cœur SNES de m0boy. Pour vérifier le
déterminisme de son rejeu de 4540M, on peut lancer deux instances isolées.

```sh
deepeel desync run --platform snes --rom gaia.sfc --movie film.lsmv \
  --movie-id 4540M --core m0boy --core m0boy --frames 10 \
  --checkpoint 5 --out output/gaia-desync
```

Pour comparer à l'émulateur source, fournir `--source-driver /chemin/pilote`
et choisir `--core m0boy --core source`. Le contrat vaut pour toutes les
plateformes que le superviseur accepte en option. Les compteurs de film
de cette commande prennent en charge BK2, LSMV et SMV. Le cœur doit
également savoir lire et rejouer le film choisi.

- Le pilote reçoit `--identify` et écrit un objet JSON sur sa sortie
  standard. Les clés sont `protocol` (entier 1), `emulator` (nom exact
  de TASVideos), `platforms` (liste de noms), `binary` (chemin absolu
  de l'émulateur) et `capabilities` (liste comprenant `frame` et, si
  demandé, `native-save`). Le superviseur enregistre les empreintes de
  l'émulateur et du pilote.
- Pour rejouer, le pilote reçoit `--manifest /chemin/manifest.json` et
  `--stream NOM.dsy`. Il trouve les entrées, les repères et son entrée
  dans `drivers` via ce nom. Son répertoire courant lui est réservé.
- Il écrit le DSY2 dans le répertoire du manifeste et, si demandés,
  les états natifs dans `NOM.states/fN.state`. Le flux contient un
  enregistrement par trame de `first_frame` à `last_frame` inclus.
  Le bord de capture est celui de `movie-frame-end`, avant d'appliquer
  les entrées suivantes. Le pilote doit terminer avec un code de
  sortie nul uniquement si les captures demandées sont complètes.
- Le comparateur exige les mêmes domaines de part et d'autre. Un
  pilote doit reproduire le schéma du cœur intégré pour la plateforme
  correspondante. Les repères intra-trame restent un jalon distinct.

Pilote fourni pour Game Boy : `tools/bizhawk_gb_driver.py`, adossé à un vrai
BizHawk (`tools/bizhawk_dsy`, cœur Gambatte, Gambatte avec boot ROM ou GBHawk
selon l'en-tête du film). Il faut exporter `DEEPEEL_SOURCE_EMU` au nom exact
TASVideos de l'émulateur du film. La trame 1 est un écart attendu (l'oracle
n'a pas de capture avant la première trame ; le pilote la remplace par la
première capture). Le décalage d'index et la révision réelle de BizHawk
(2.11.1) sont indiqués dans le journal du pilote.

Mesures par ce pilote (WRAM, BizHawk 2.11.1 en oracle) : SML 6596M (Gambatte)
80 trames sur 2 897 diffèrent ; SML2 3746M (GBHawk) 22 trames sur 2 297 ;
SML2 4042M (Gambatte avec boot ROM) 1 011 trames sur 2 400, divergence
massive à 2 314. Observations de l'outil, pas des mesures de matériel.

Le même pilote sert aussi PC Engine (PCEHawk, `BIZHAWK_PCE_CORE` pour TurboNyma, `BIZHAWK_PCE_SHIFT`, défaut 0, mesuré). Bonk III 4039M, 1 500 trames, WRAM : le décalage 0 donne 6 à 18 octets d'écart (contre 100 et plus aux autres décalages), mais aucune trame n'est identique : l'écart résiduel vient du profil de compatibilité PCEHawk, que ce pilote n'applique pas encore à m0boy. `tools/dsydiff.py A.dsy B.dsy [domaine]` compte les trames qui diffèrent.

Détail Bonk III : l'octet `$0082` diffère à chaque trame d'exactement 16 (bit 4, un indicateur stable), et la pile (`$01A0`-`$01FF`) porte des restes différents sous le pointeur ; 1 055 trames sur 1 395 diffèrent encore ailleurs : à instruire (bit 4 de `$0082`, puis le reste) avant de conclure que PCEHawk 2.11.1 et m0boy s'accordent.

Trace d'instructions de l'oracle : `bizhawk_dsy` l'écrit déjà (`BIZHAWK_TRACE=fichier`, `BIZHAWK_TRACE_WRITES=1`) pour les cœurs `ITraceable` (GBHawk, PCEHawk) ; le pilote de ce fichier ne la demande pas encore, et Gambatte n'en a pas (le film SML2 4042M, enregistré sur Gambatte, ne peut donc pas être tracé que sur GBHawk par approximation).

`desync run --ignore DOMAINE:LO-HI` (répétable, bornes en décimal ou `0x`) exclut des plages d'octets de la comparaison, comme `desync inspect --ignore` : octets non initialisés, pile, bit d'indicateur matériel. Exemple Bonk III : `--ignore wram:0x82-0x82 --ignore wram:0x1a0-0x1ff` ramène la trame 1 à « transitoire » ; la première différence soutenue est à la trame 4 (`$000C`, 5 contre 6), le résidu restant est instruit.

Le cœur SubGBHawk est traité comme GBHawk par le pilote. Les films Link's Awakening en cache (jeu 226, 4315M et 6911S) sont enregistrés sur la ROM japonaise, absente de m0boy : non mesurables.

Game Boy dans la voie intégrée : `desync run --platform gb` avec un film BizHawk lance directement `deepeel desync bizhawk-reference gb` (sans script Python). Le cœur est choisi par l'en-tête du film (GBHawk/SubGBHawk → `gbhawk`, `GB_Firmware_World` → Gambatte avec boot ROM `gbbios`, sinon `gb`) ; l'index de capture est décalé de −1 / +334 / +333 (mesuré, voir ci-dessus) et la WRAM est tronquée à 8 Kio. Mesure de l'outil : SML2 3746M, 22 trames sur 2297 diffèrent ; SML 6596M, 85 sur 3000 (le pilote Python en donnait 80).

Le superviseur compare le nom exact de l'émulateur attendu à celui
déclaré par le pilote externe.

Pour une référence qui expose un sous-ensemble de l'état machine, répéter
`--domain NOM` dans `desync run` ou `desync inspect`. Le comparateur exige
la présence et la même taille de chaque domaine demandé, à chaque trame
comparée. La sélection est inscrite dans le manifeste et réutilisée à la
réouverture de la session. Sans sélection explicite, le schéma complet reste
obligatoire.

### État machine de SmashManiac avec lsnes

Le pilote intégré accepte le `lsnes-bsnes.exe` rr2‑β23 officiel sous Wine.
Le binaire SNES a la même empreinte dans l'archive et dans l'installateur
SGB de [TASVideos](https://tasvideos.org/EmulatorResources/Lsnes). Le pilote
vérifie cette empreinte et celle de la ROM contenue dans le LSMV. lsnes
charge lui-même le film avec son cœur bsnes v085 Compatibility et rejoue
les entrées, y compris les resets.

```sh
deepeel desync run --platform snes --rom gaia.sfc --movie film.lsmv \
  --movie-id 4540M --reference /chemin/lsnes-bsnes.exe --frames 120 \
  --checkpoint 30 --checkpoint 120 --out output/gaia-4540M-desync
```

La comparaison porte par défaut sur WRAM, VRAM, A-RAM, OAM, CGRAM et
les registres architecturaux du S-CPU. Le pilote exporte aussi la SRAM
et l'IRAM SA-1 quand elles existent. Le snapshot natif de chaque
émulateur est conservé à chaque `--checkpoint`. Celui de lsnes contient
son état sérialisé, le film et ses compteurs de scrutation. Pour un
checkpoint après la trame N, lsnes inscrit N+1 dans `saveframe` et
synchronise les composants au moment de sérialiser. Le pilote vérifie
ce curseur dans l'archive. La reprise appariée reste à implémenter.

Le DSY2 rapproche les mêmes trames du film. Le relevé lsnes vient de
`on_frame_emulated` et le relevé m0boy de sa fin de trame. L'identité
du cycle matériel entre ces repères reste à établir, notamment pour
interpréter les registres et les resets intra-trame.

### Reproduction 4540M (120 trames, lsnes rr2‑β23)

```sh
deepeel desync run --platform snes --rom gaia.sfc \
  --movie build/tasdb/movies/211/4540M/smashmaniac-illusionofgaia-saveglitch.lsmv \
  --movie-id 4540M --reference lsnes-bsnes.exe --compat lsnes-v085 \
  --frames 120 --out output/gaia-4540M-repro
```
Le rejeu aligné donne : `scpu_regs` diverge à la trame 4 (PC `$…BC` vs `$…C1`),
puis les domaines vidéo restent identiques (`vram=0`, `oam=0`, `cgram=0`).
En WRAM, les premiers écarts sont des compteurs de phase : `$F1A` vaut
`58/5A/5D/5F/62` aux deux côtés mais diffère d'une unité sur les trames
impaires, et `$1E6/$1E1/$1F2` alternent de la même manière. Le premier « run
persistant » de `timeline --persistent` (f97+24) est ce compteur, pas un état
de jeu. Aucun domaine mémoire ne garde d'écart stable sur les 120 trames avec
la règle d'état TAS ; le PC de frontière reste le seul écart brut.

### État machine de LeHulk avec BizHawk

Le superviseur accepte également l'`EmuHawk.exe` du
[paquet BizHawk 2.5.2](https://github.com/TASEmulators/BizHawk/releases/tag/2.5.2)
sous Wine. Il vérifie l'empreinte de l'exécutable et du cœur Libsnes,
puis laisse BizHawk charger le film et ses réglages de synchronisation.

```sh
deepeel desync run --platform snes --rom gaia.sfc --movie film.bk2 \
  --movie-id 6212M --reference /chemin/EmuHawk.exe --frames 12 \
  --checkpoint 5 --checkpoint 12 --out output/gaia-6212M-desync
```

Le pilote capture WRAM, VRAM, A-RAM, OAM, CGRAM et la SRAM disponible.
Les états natifs incluent le blob Libsnes et le journal d'entrées de
BizHawk. Le pilote vérifie la version et la trame déclarées dans
chaque état. Les deux références SNES Lua utilisent le même encodeur
DSY2 et la même validation de session.

TASVideos identifie les films 360M et 859M respectivement comme Snes9x 1.43
et Snes9x 1.43 v9. Les deux versions peuvent être comparées avec le pilote
SMV et une référence instrumentée issue de Snes9x rr 1.43 v18.1. Le
manifeste conserve la version de publication et l'empreinte du binaire
utilisé. La capture est alignée sur la ligne 224 en NTSC.

Autour du premier reset de 4540M, lsnes peut franchir un bord vidéo
pendant la synchronisation interne de sa sauvegarde. Le pilote signale
alors l'échec du checkpoint, même si la trame inscrite dans le fichier
semble correcte. Une capture sans checkpoint permet d'observer ce passage
sans déclencher la procédure de sauvegarde.

### Point de comparaison SNES pour lsnes

Avec le pilote lsnes rr2-β23, le superviseur sélectionne le début de la ligne
241 comme frontière de replay et de capture pour m0boy. C'est la ligne où le
cœur bsnes v085 rend la main à lsnes. Le domaine `vcounter` contient le numéro
de ligne sur deux octets, en ordre little-endian. Il est accessible via
`--domain vcounter`. Le réglage de replay est consigné dans le manifeste.

m0boy s'arrête à la transition de ligne après avoir fini l'instruction en
cours. Le compteur vertical commun permet d'écarter un décalage de plusieurs
lignes. Le calage au cycle maître et à l'accès bus près reste à établir.

### Compatibilité WRAM de lsnes v085

L'option `--compat lsnes-v085-wram` initialise la WRAM de m0boy à
`0x55` à la mise sous tension du replay SNES. Le pilote exige une
publication SNES attribuée à lsnes rr2-β23 par TASVideos et consigne le
profil dans le manifeste. Le remplissage s'applique une fois au
démarrage. Les resets du film suivent le comportement du cœur.

Une sonde de lsnes avant l'exécution du code de la ROM a relevé
`0x55` dans les 128 Kio de WRAM. Pour SmashManiac (4540M), la
comparaison à la ligne 241 déplace le premier écart WRAM de
`0x0100` à `0x940a` à la première trame. Le film diverge encore.

### DMA de démarrage de SmashManiac

La trace de 4540M mène à `$82:9F2C`, où le jeu écrit dans
`$420B`. Le second transfert envoie `0xFF00` octets vers le
port WRAM `$2180`. Auparavant, m0boy écrivait tous les octets
dès le déclenchement. Il les transfère désormais au fil des créneaux
du bus, interrompt le transfert pour le rafraîchissement de la WRAM
et conserve sa position entre deux trames. Le S-CPU lit l'opcode
suivant avant de céder le bus et l'exécute à la reprise. Le SPC700
et le DSP gardent leur horloge pendant le transfert.

Le profil optionnel `--compat lsnes-v085` ajoute à
`lsnes-v085-wram` le délai de 186 cycles maître utilisé par le
cœur de référence à la mise sous tension et au reset. Le profil
historique `lsnes-v085-wram` applique le remplissage WRAM seul.

Avec `--compat lsnes-v085`, le rejeu des 120 premières trames
de 4540M donne à la ligne 241 les résultats suivants.

| Trame | État comparé |
| --- | --- |
| 1 | Les six domaines communs sélectionnés concordent. |
| 2 | Un octet WRAM diffère à `$7F:3D2D` (`00` dans m0boy, `55` dans lsnes). |
| 3 | Un octet WRAM diffère à `$7F:E68E`, avec les mêmes valeurs. |
| 4 | La WRAM concorde. Premier écart ARAM à `$0001` (`00` et `06`) et premier écart dans les registres S-CPU (PC `$82:91C2` et `$82:91C1`). |

Les compteurs de ligne concordent sur les 120 captures. Les états
natifs des trames 30 et 120 sont capturés dans les deux émulateurs.
Les résultats sont dans `output/gaia-4540M-dma-final/`.

### Amorce SPC700 de SmashManiac

m0boy exécute maintenant le protocole IPL à la cadence du SPC700. Les écritures
du S-CPU alimentent les ports d’entrée. Le SPC700 lit chaque commande, renvoie
le compteur et écrit l’octet en ARAM aux étapes correspondantes. La simulation
cadencée est active pour tous les replays SNES.

Le profil `--compat lsnes-v085` règle aussi l’horloge du SPC700 à
1 025 296 Hz. Le cœur bsnes v085 de la référence configure le S-SMP à
24 607 104 Hz, soit 24 cycles maître par cycle SPC700. Le runtime de m0boy
conserve sa fréquence nominale de 1 024 000 Hz par défaut.

Sur les 120 premières trames de 4540M, l’écart ARAM à la trame 4 passe de
446 octets à 2 avec l’IPL cadencée, puis à zéro avec l’horloge de référence.
L’ARAM concorde aux trames 1 à 6 et sur 50 des 120 captures, contre 22 avant
ces changements. Le premier écart ARAM est l’accusé du port 0 à la trame 7.
À la trame 4, le seul écart parmi les six domaines sélectionnés est l’octet
bas du PC S-CPU (`$82:91BC` et `$82:91C1`). Les écarts WRAM d’un octet
aux trames 2 et 3 subsistent. Les 120 compteurs de ligne concordent.

Les captures et les états natifs des trames 30 et 120 sont dans
`output/gaia-4540M-lsnes-apu-clock/`. La comparaison se fait à la ligne 241,
avec la granularité de l’instruction côté m0boy. Le film diverge encore.

Le profil `lsnes-v085` initialise aussi la SRAM de la cartouche à
`0xff`, comme le cœur bsnes v085. Le décodage commun du champ de taille
de l’en-tête donne 8 Kio de SRAM à Illusion of Gaia.

### Watch : `deepeel desync run --watch` (ou `desync watch`)

Le watch est un sous-mode de l'exécutable : aucun script Python ou shell. m0boy
et la référence rejouent le même film ; la fenêtre commune montre les deux
écrans côte à côte (flux `DpMdRefFeed`, `DEEPEEL_REF_FEED`). Le compteur du
replay m0boy cadence la référence (`leader` du flux : deux trames d'avance au
plus). Fermer la fenêtre arrête les deux côtés ; Ctrl-C aussi.

```sh
# SNES : l'émulateur du film (API TASVideos) choisit le producteur
deepeel desync run --watch --rom ROM.sfc --movie FILM.lsmv --compat lsnes-v085 \
  --reference lsnes-bsnes.exe --mapwin          # lsnes sous Wine + Xvfb
deepeel desync run --watch --rom ROM.sfc --movie FILM.smv --reference snes9x-state-capture \
  --allow-unpinned-reference                     # harnais Snes9x natif (--pace)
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
(`src/core/refpipe.h`) : le producteur envoie ses zones mémoire dans le tube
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

- **SNES** : identification du film par la base TASVideos locale, vérification
  du binaire de référence et du SHA-256 de la ROM (mêmes contrôles que `run`).
  Le décodeur PNG/PPM est interne (`src/core/dppng.c`) ; le script Lua d'lsnes
  est embarqué dans l'exécutable. Seules les références lsnes (exe Windows sous
  Wine) et Snes9x 1.43 v9 ont un producteur d'écran ; BizHawk 2.5.2 SNES et le
  harnais lsnes natif n'en ont pas (limite technique : pas de capture d'écran).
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

Limites : pas de reprise native, de lot ni de profil de compatibilité pour ces plateformes (cela suppose une
instrumentation propre à chaque cœur de référence).

**Tube de trames de référence** ([`refpipe.h`](../src/core/refpipe.h)) : tout producteur (hook BizHawk, script Lua, cœur en processus, script Python) écrit ses trames dans un tube nommé au format `DRP1` (en-tête, puis par trame `u32 trame`, `u32 taille`, blocs nommés). `deepeel desync ingest TUBE SORTIE.dsy [--first N] [--last N] [--feed FEED]` le lit en C et fait le travail commun : enregistrement DSY3 (deltas, instantanés, LZ4, thread d'écriture), tuile live du watch avec calage sur le compteur du candidat. Aucun fichier par trame n'est écrit ; un lecteur plus lent que le producteur le bloque au lieu d'accumuler des fichiers (la saturation de `/dev/shm` qui figeait la référence). `ingest ... -- PRODUCTEUR` lance et supervise le producteur (blocs réservés `@screen` pour l'image, écrite en `.scr` et en tuile live, et `@feed` pour le pacing ; `--aligned`, `--screen-as NOM`). Producteurs : Neo Geo (`tools/neogeo_bizhawk_hook.cs`) et `bizhawk_dsy` (tous les cœurs BizHawk, lancé par `bizhawk-reference` et le watch via `ingest`).

**Manettes** : toutes les manettes du film (jusqu'à 4) sont rejouées — `lr-reference`/`lr-feed` pilotent les ports libretro 0 à 3, BizHawk reçoit la deuxième manette par `BIZHAWK_MASKS_P2` (fichier `.p2` écrit à côté des masques). `desync masks FILM OUT [--port N]` extrait la manette N ; un port sans aucun appui est refusé (« idle »). La reprise d'une couverture interrompue est la norme : `deepeel ROM` relit `<rom>.deepeel/state` et continue la pile.

### Profil snes9x 1.43 (859M)

Le rejeu côte à côte avec la référence snes9x 1.43 (film 859M) révèle deux
écarts de timing au démarrage d'Illusion of Gaia, désormais corrigés :

- **Horloge du SPC700 « JG »** : snes9x 1.43 table l'horloge SPC sur 13
  cycles maître par cycle SPC au lieu des 21 par défaut pour les ROM dont
  l'identifiant étendu est `JG` — Illusion of Gaia et Gaia Gensouki
  (« APU timing hacks », `memmap.cpp`). Le test se fait sur le titre de la
  cartouche dans les emplacements d'en-tête usuels, car le `ROMId` de ce
  dump vit à `$FFB2` et non à `$7FC0`. Le runtime de m0boy règle alors
  `spc_clock_hz` à 2 147 7272/13 ≈ 1 652 097 Hz.
- **DMA générale en bloc** : snes9x 1.43 transfère un canal complet de DMA
  générale à l'écriture de `$420B` et ne charge le temps bus qu'une seule
  fois sur l'horloge S-CPU (`dma.cpp`, `S9xDoDMA`). L'option `mdma_bulk`
  du profil réplique ce comportement ; le mode par défaut reste le pacing
  octet par octet contre les fins de tranche.
- **Persistance `$F4`-`$F7` en ARAM** : les écritures du S-CPU à
  `$2140`-`$2143` sont réfléchies dans l'A-RAM dans tous les cas
  (`ppu.cpp`, `S9xSetPPU`). Les écritures des ports par le SPC700, elles,
  suivent le profil : snes9x les route vers `APU.OutPorts` seulement
  (l'A-RAM garde son octet de reset, `apumem.h`), tandis que le cœur
  bsnes de lsnes les garde en RAM — le profil `lsnes-v085` conserve donc
  le miroir, le profil snes9x ne l'applique pas. Une expérience intermédiaire qui prêtait des cycles SPC
  au S-CPU entre les deux écritures d'une paire a été abandonnée : elle
  corrompt le flux de l'upload IPL.

Avec `DEEPEEL_DSY_SNES_BOUNDARY=snes9x-compatibility`, la comparaison
trame par trame des 60 premières trames de 859M donne : WRAM, VRAM, CGRAM
et OAM concordent sur toutes les trames ; les flux de ports de l'upload
IPL sont identiques octet par octet. Il reste l'octet bas du PC S-CPU
(`0x30` contre `0x2f`) au repère de la ligne 224 — un écart de frontière
d'instruction — et quelques octets internes du SPC700 en ARAM
(`$01`, `$43`, `$51`, `$F2`/`$F3`, `$FD`/`$FE`), qui grandissent quand la
musique démarre vers la trame 58.

`deepeel desync A.dsy B.dsy` (ou `hashdiff`) compare deux captures DSY4 et liste
chaque trame divergente avec le décompte et le premier décalage par
domaine. Les sorties de référence sont dans `output/desync-859m-62/`.

### La dérive du menu 859M : le modèle de charge du 65816

La comparaison bornée à 1 800 trames (le menu après l'intro) diverge à
partir de la trame 3 : le churn WRAM ($3E-$7B, $1E8-$205, 300 à 600
octets par trame), puis la VRAM du menu à la trame 77 (tilemap `$A04E`)
et la CGRAM/OAM à la trame 82. Les séquences de ports restent identiques
octet pour octet ; ce sont les attentes entre deux écritures qui dérivent,
dès la trame 1 (l'outil `dsydiff.py` liste chaque trame, et
`DEEPEEL_SNES_APU_TRACE` trace les deux côtés de l'échange APU).

Cause localisée : **le modèle de charge des instructions du 65816**. Le
cœur ASM i386 de snes9x 1.43 charge chaque opcode de son `MemSpeed`
d'lecture (+`MemSpeedx2` pour les formes absolues, `MemorySpeed[bloc]`
par octet lu, lecture I/O gratuite) — environ 52 ticks maître pour la
boucle d'attente de l'upload (`LDA [dp],Y / INY / XCE / CMP $2140 /
BNE`, banque `$82:91B7`), soit 8,7 cycles CPU. L'interpréteur de m0boy
applique la matrice WDC complète (6+2+2+4+3 = 17 cycles, ~26 avec les
frais d'accès) — la même boucle coûte trois fois plus cher. La boucle
de polling s'exécute donc moins souvent côté m0boy et l'écart
s'accumule jusqu'à faire dévier le tilemap du menu.

Deux pièces du même complexe `CPU_SHUTDOWN`/`SPC700_SHUTDOWN` de
snes9x 1.43 sont répliquées sous le profil snes9x
(`machine.s9x_idle_skip`, réglé par `s9x_poweron` dans
`src/mach/snes_machine.c`) et nécessaires à la suite :

- **La détection d'inactivité** : une lecture RAM marque le PC de
  l'opcode (`cpu_wait_addr`), une lecture de port ou de compteur
  `$FD`-`$FF` du SPC700 marque son PC sur deux emplacements
  (`smp_wait_addr1/2`) ; les douze INC/DEC nourrissent le compteur de
  rotation, chaque front d'événement ligne nourrit celui du 65816, la
  lecture d'un port `$2140`-`$2143` réarme le SPC (`ppu.cpp`,
  `SPC700_SHUTDOWN`) ; une branche prise vers l'adresse marquée
  consomme le compteur et, à zéro, saute les deux horloges à la fin de
  la tranche (`cpuops.cpp` `CPUShutdown`, `spc700.cpp` `APUShutdown`,
  les six branchements conditionnels SPC armés, BVC/BVS nus).
- **L'opcode SPC `$DA`** coûte 4 cycles (table `S9xAPUCycleLengths`),
  pas 5.

Le mode de charge « snes9x 1.43 » du 65816 est maintenant implémenté
dans l'interpréteur quand `s9x_idle_skip` est actif : `s9x_memory_speed`
rejoue la table `MemorySpeed` de `memmap.cpp` (`ResetSpeedMap`/
`FixROMSpeed`, les régions fixes à 1 cycle, la ROM rapide du $420D) et
facture chaque octet lu ou écrit par le bus ; les tables `s9x_ms`/
`s9x_c6` portent la charge d'adressage de chaque opcode en unités
`MemSpeed` et cycles entiers — **régénérées mécaniquement depuis le cœur
ASM i386** (`cpuops.S` + `asmaddr.h` + `asmops.h`, en honnêtisant les
`#if 0`/`#ifdef` du build de capture) : la première extraction, prise
dans `cpuops.cpp`, avait raté les `ONE_CYCLE` embarqués dans les macros
(décalages, incréments, transferts, empilements) et quelques immédiats
(ADC/SBC #, SEP/REP, indirects dp). Le
fetch ajoute une unité `MemSpeed`, les immédiats A/X une de plus quand
le drapeau M/X dit deux octets, les branches prises leur cycle à l'endroit
de la prise, WAI/STP gardent le fetch seul (le chemin `Shutdown` saute
l'horloge), BRK/COP natifs leurs `TWO_CYCLES`, et un feu de `CPUShutdown`
jette le coût de l'opcode comme le `Cycles = NextEvent` de snes9x. La
mesure confirme la boucle d'attente de l'upload à 52 ticks maîtres par
tour, la cadence de polling du logo identique à la référence ; la dérive
restante est au tour près dans la phase CPU↔SPC de l'upload du démarrage
(un polling de plus par octet que la référence, la séquence
d'événements R/W/S ne diverge qu'au 33ᵉ événement : les trois premiers
octets du protocole sont identiques, le quatrième écho arrive un tour
de polling trop tard). Avec les tables régénérées, le churn cumulé des
1 800 trames passe de 4,98 à 3,60 Mo d'octets divergents (les trames 4,
6, 9 et 10 se rapprochent nettement) ; la séquence d'événements du
protocole reste identique jusqu'au 33ᵉ événement. Le résidu de trame 1
est l'octet bas du PC S-CPU au repère de la ligne 224 (`0x30` contre
`0x2f`) : une frontière d'instruction — l'ancre voit le PC de l'opcode
en cours côté référence, le suivant côté m0boy — et non une dérive de
charge ; c'est le prochain chantier.

Les coûts du handler IPL ($FFC0 de la ROM Nintendo, modélisé à la main
dans `smp_ipl_step`) sont calibrés sur le décodage réel des octets
`APUROM` (`globals.cpp`) avec la table `S9xAPUCycleLengths` : `BRA
$FFEF` (4), `MOV $00,Y` (4), `MOV Y,$F4` (3), `MOV $F4,A` (4) — les
valeurs codées en dur antérieures (5, 5, 5) faisaient arriver l'écho
huit cycles trop tard. L'octroi des instructions SPC est passé au tick
près (`smp_run_ticks` sans batch de 16) : l'écho-à-écho suit la
référence au cycle près (25 cycles, 325 ticks maîtres).

Deux répliques supplémentaires du côté SPC ont été explorées puis
**retirées** : le gel du S-SMP après un feu d'APUShutdown
(`IAPU.APUExecuting = FALSE`, réarmé par un accès $2140-$2143 — les
sémantiques ASM sont décodées dans `i386/spc700.S` `ApuOp10` et
voisins : au feu avec CPU en exécution, snes9x fait **seulement**
`APUExecuting = 0`, le saut d'horloge vers `NextEvent` n'arrive que si
le S-CPU est en WAI, et le compteur est borné à 1 au-dessus de
`> 1`) dégradait le premier octet (cinq polls au lieu de six), et le
réordonnancement écriture-port-puis-rafale accélérait l'écho.

## Trame ~3000 (30 nov) : synchronisation après le changement de scène

Quatre points, tous circonscrits au profil de compatibilité `snes9x`
(le cœur matériel garde ses timings officiels) :

- **Timers SPC700 WIP** (correction de l'analyse précédente) : l'octet
  SyncFlags de `halamantariel2-illugaia.smv` vaut `0x1e` et porte bien
  `MOVIE_SYNC_WIP1TIMING` (`0x02`), confirmé empiriquement côté référence
  (`UseWIPAPUTiming = 1` à chaque trame). Le cœur restaure donc en profil
  `snes9x` le bloc WIP de `i386/cpuexec.S .hblank_end` (T2 += 4/ligne,
  T0/T1 sur `V_Counter` impair post-incrément, compteurs 4 bits dans
  `smp.ram[0xFD..0xFF]` remis à zéro à la lecture et sur front montant
  de `$F1`), tandis que le report du dispatch NMI (`NMITriggerPoint = 4`
  et ré-ancrage sur `$4210`) reste en place.

- **Alignement d'une trame des entrées `.smv`** (`src/platform/snes/movie.c`,
  `src/deepeel.c`) : un fichier `.smv` contient `frames + 1` échantillons ;
  l'échantillon 0 est l'état initial chargé à l'ouverture avant la trame 1,
  et l'échantillon `f` (`f >= 1`) est verrouillé par `S9xMovieUpdate()` à
  la ligne 224 de la trame `f`, juste avant le VBlank (ligne 225). Sauter
  l'échantillon 0 décalait chaque bouton d'une trame en avance dès que la
  frontière est à la ligne 224 (`snes9x-compatibility`). Conserver
  l'échantillon 0 en `masks[0]` et appliquer par défaut la frontière 224
  aux films Snes9x aligne `$0656` sur chaque trame.

- **Absence de DRAM refresh dans snes9x 1.43** (`m0boy/targets/snes/runtime/snes.c`) :
  le matériel réel prélève 40 cycles maîtres par ligne pour le
  rafraîchissement DRAM, que snes9x 1.43 n'émule pas (toute la ligne
  `H_Max = 1368` va au S-CPU). Ces ~2,9 % faisaient perdre une trame
  complète pendant la décompression 65816 du changement de scène
  (f2833–f2852). Le DRAM refresh reste actif en mode matériel et est
  désactivé uniquement sous le profil `snes9x`.

- **Saut `CPUShutdown` en mode pas-à-pas** (`m0boy/targets/snes/runtime/snes.c`) :
  en mode `single_step` (utilisé par `deepeel`), `snes_run` recevait
  `until = cpu.cycles + 1` au lieu de `slice_end`. Au déclenchement de
  `snes_cpu_shutdown` (notamment la boucle `83:c6f6: PLY; BEQ $c6f6` à
  f2891), l'horloge CPU n'avançait que d'un cycle au lieu de sauter à
  `NextEvent` (`slice_end`). Compléter `cpu.cycles = slice_end` sur
  `machine.smp_idle` aligne la durée de cette boucle sur la référence
  (63 lignes).

Observations sur *Illusion of Gaia (USA)* / 859M après ces correctifs
(capture différentielle DSY2 contre le binaire `snes9x-capture` de
référence) : le changement de scène ~f2900–f3000 passe avec 3 octets
de différence en WRAM (au lieu de 25 674) et 0 octet de différence en
VRAM/OAM/CGRAM ; la synchronisation tient jusqu'à la trame 10 000
(2 à 16 octets de différence en WRAM aux jalons, 0 en VRAM/OAM/CGRAM,
écart WRAM maximal observé 583 octets sur f5000–f10000).

Les sondes différentielles utilisées pour dater tout cela sont
opt-in par variables d'environnement (`DEEPEEL_SNES_LINE_TRACE`,
`DEEPEEL_SNES_CPU_TRACE`, `DEEPEEL_SNES_WATCH_ADDR`,
`DEEPEEL_SNES_WIP_TRACE` côté cœur ; `DEEPEEL_REF_LINE_TRACE`,
`DEEPEEL_SNES_WIP_TRACE` côté harnais de référence) ; le suivi est
dans `output/watch/PLAN-CERTITUDES.fr.md`.

## Trame ~21k (1er déc) : upload SPC700, boucle `.apuloop` et DMA B→A

Le décrochage observé vers f21735–f22304 provenait d'un transfert audio
SPC700 (f21735–f21767) qui tournait ~10 % trop vite dans `m0boy` et
finissait 3 trames en avance (f21764 vs f21767), décalant ensuite la
transition de scène à f22304. L'analyse fine de cette boucle et du
passage sensible f5904–f5910 (fenêtre NMI désactivé de ~250 cycles) a
mis au jour plusieurs écarts exacts par rapport à Snes9x 1.43, tous
isolés dans le profil `snes9x` (sauf le `+2` de branchement SPC700 pris,
corrigé aussi côté matériel) :

- **Branchements SPC700 pris (`+2` cycles) et coût exact** (`snes_smp.c`) :
  `smp_run_ticks()` ignorait la valeur de retour de `smp_step()` (qui porte
  le `+2` de branchement pris, `IAPU.TwoCycles` dans `spc700.cpp`) et
  mutait `bill_acc` avant exécution à chaque tick d'attente.
- **Sémantique exacte de `.apuloop` et `APUShutdown()`** (`snes_smp.c`,
  `snes_cpu.c`, `snes.c`) : `APU_EXECUTE` tourne en tête d'instruction
  65816 dès que `credit >= 0` (`APU.Cycles <= CPU.Cycles`), sans revérifier
  `APUExecuting` avant la fin du rattrapage (`i386/cpuexec.S:98–127`) ;
  lorsque le 65816 n'est pas en `WAI`, `APUShutdown()` ne fait plus sauter
  `cpu.cycles` à `slice_end` ; en état gelé, le crédit accumule sur la
  scanline et est remis à `0` à `.hblank_end` juste avant les timers WIP
  (`sync_coprocessors(end)` avant `snes_smp_wip_line()`) ; `CBNE` (`$2E`,
  `$DE`) arme `APUShutdown()`.
- **Facturation 65816 Snes9x 1.43** (`snes_cpu.c`, `snes.c`) : ajout des
  immédiats 16 bits manquants `ADC #imm` (`$69`) et `SBC #imm` (`$E9`),
  `TRB` (`$14`/`$1C`, `+6`), `MVP`/`MVN` (`$44`/`$54`), SRAM `$6000–$7FFF`
  à `8` cycles, `S9xOpcode_NMI`/`IRQ` à `8` cycles/accès, parité `jp`
  dans `CPUShutdown` (`asmops.h:893`), et `HBlankStart = (256*1368)/340`.
- **DMA bulk multi-trames, DMA B→A gratuit et HDMA indirect** (`snes.c`,
  `snes_ppu.c`) : report du dépassement `cpu.cycles > frame_end` au
  changement de trame `FRAME_START` (corrigeant le clear WRAM de boot
  `$82:9F2C` de 253 scanlines et calant la sortie IPL à la scanline exacte
  `idx=1503, vc=193` ainsi que les timers WIP), suppression du prefetch
  matériel en `mdma_bulk`, DMA B→A gratuit en cycles (`dma.cpp:755–854`,
  qui évite 96 scanlines de retard à f21), et rechargement HDMA indirect à
  32 cycles (`dma.cpp:987`).

Résultat vérifié en DSY2 sur *Illusion of Gaia (USA)* / 859M :
- **f5904–f5910** : 0 octet de diff WRAM/VRAM/OAM/CGRAM à f5904, f5905,
  f5908, f5909 et f5910 (y compris le passage exact de la fenêtre NMI
  désactivé de f5910), timers WIP `$FD`/`$FE` identiques à l'unité près.
- **f18000–f22500** (4 501 trames consécutives) : **`max_vram = 0`,
  `max_oam = 0`, `max_cgram = 0`** sur toute la plage, `wram = 0` à
  f18000..f21735 et f21841..f22500 (`max_wram = 72` octets transitoires de
  pile pendant l'upload f21750, `a_noecho = 1` = uniquement `$00F3` DSP).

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

Les exécutables vérifiés par le lanceur sont
`output/desync-references/lsnes-rr2-beta23/lsnes-bsnes.exe` et
`output/desync-references/bizhawk-2.5.2/EmuHawk.exe`. Le premier est livré
avec `sources.tar`. Le dépôt local de BizHawk contient le tag `2.5.2`
et les sources de Libsnes.

Dans bsnes, `SMP::port_read` et `SMP::port_write` exposent la sortie
du SPC700 en A-RAM, tandis que `CPU::port_write` écrit dans le verrou
d’entrée séparé. m0boy appliquait le miroir Snes9x également aux écritures
du S-CPU du profil natif. Le miroir reste désormais propre à Snes9x.
Avec le profil lsnes v085, les captures d’A-RAM concordent aux trames
1 à 6. Il reste `$F4` à la trame 7 (`2a` côté lsnes, `2b` côté m0boy).
Avant le correctif, `$F5` et `$F7` divergeaient dès la trame 4.
Les écarts WRAM d’un octet aux trames 2 et 3 restent à isoler.

BizHawk 6212M, profil Libsnes v087 aléatoire et capture à la ligne 225,
présente dès la trame 1 un écart de 23 octets WRAM à partir de `$7E:89B2`.
L’A-RAM, la VRAM, l’OAM et la CGRAM concordent sur cette première capture.
Les trois premières trames présentent chacune des octets déjà mis à
zéro côté m0boy dans la zone progressivement effacée par la ROM.
Les captures initiales sont dans `output/gaia-next-sync/`.

Les pilotes lsnes et BizHawk acceptent `--timing-trace` et écrivent le
même TSV que m0boy. Les numéros de trame suivent la frontière du
film, y compris pour les instructions exécutées entre cette frontière
et la ligne zéro. lsnes fournit le compteur horizontal du S-CPU
en ticks et les instructions du S-SMP. Pour ces dernières, la
position est celle du S-CPU au moment du callback. BizHawk expose les
instructions du S-CPU et sa position horizontale en points. Le pilote
convertit les points en ticks par multiplication par quatre. Cette
valeur est arrondie et ne tient pas compte des deux points longs en
fin de ligne. Ces pilotes ne fournissent ni opcode brut, ni crédit
SPC700, ni état des ports dans cette trace.

Le premier opcode de 4540M part après 186 ticks dans lsnes. Celui de
6212M part à environ 186 ticks dans le binaire BizHawk. Le chemin
`snes/cpu/cpu.cpp` de Libsnes v087 ajoute explicitement ce délai.
On le reprend dans les deux profils bsnes. La trace confirme que
m0boy facturait aussi les 40 ticks de rafraîchissement WRAM dès le
début de ligne. Le cœur natif place désormais ce coût vers H=536,
avec la granularité actuelle du planificateur. Cette pause est
documentée par les [mesures d’Anomie](https://wiki.superfamicom.org/timing).
Le profil Snes9x 1.43 garde sa propre horloge.

Le nouveau relevé 6212M concorde sur les cinq mémoires aux trames 1
et 2. Deux octets d’effacement WRAM divergent à la trame 3, puis les
premières différences hors effacement apparaissent en A-RAM à la
trame 7. Pour 4540M, il reste un octet WRAM aux trames 2 et 3 et deux
octets WRAM à la trame 8. Les 240 premiers octets d’A-RAM concordent
sur les huit trames contrôlées. Les deux traces montrent encore un
écart de quelques ticks à la sortie du premier long DMA.

Après correction de l’horloge vidéo native de m0boy, les sept
premières captures de 4540M concordent sur WRAM, VRAM, OAM, CGRAM et
les 240 premiers octets d’A-RAM. Le balayage conserve sa fraction
de tick et la ligne NTSC courte alterne avec le champ. La correction
écarte les différences d’effacement des trames 2 et 3.

Libsnes v087 fixe aussi son oscillateur audio à 24 607 104 Hz dans
`snes/config/config.cpp`. Le profil BizHawk utilise donc la même
fréquence SPC700 que le profil lsnes, soit 1 025 296 Hz. Avec ce
réglage, les 240 premiers octets d’A-RAM de 6212M concordent sur les
douze trames contrôlées. Il reste un octet WRAM d’effacement à la
trame 2 et un écart WRAM à partir de la trame 9.

`desync run --timing-trace --timing-watch 0xADRESSE` ajoute les accès
aux adresses demandées dans le TSV. L’option peut être répétée.
Le pilote lsnes utilise l’espace BUS du S-CPU. BizHawk fournit
l’instant des accès, mais son API Lua de cette version ne transmet
pas leur valeur. m0boy fournit les adresses de bus de la WRAM et
les adresses courtes des registres MMIO. Pour examiner les accès,
utiliser `desync timing --unit read --unit write --address 0xADRESSE --events`.

La différence de 4540M à la trame 8 apparaît entre la lecture de
`$82:8D92` et le stockage en WRAM de `$82:8D96`. m0boy a déjà
atteint le stockage à la ligne 241. Les traces montrent deux tours
supplémentaires de la boucle de réponse audio `$82:91F9–91FC`
côté lsnes, soit 104 ticks, avant ce stockage. Le décalage se
retrouve également dans la trace de 6212M.

Le cœur natif exécute désormais les 64 octets de l’IPL avec le
SPC700. Pour `MOVW dp,YA`, le relevé matériel de Kris Bleakley
(table 6d) confirme cinq cycles, dont une lecture avant les deux
écritures. Le chemin `op_stw_dp` de Libsnes v087 réalise la même
séquence. Le profil Snes9x 1.43 conserve ses timings historiques.
Sur 4540M, la dernière lecture de la boucle audio passe à H=376
contre H=374 dans lsnes, et la capture de la trame 8 concorde sur
les cinq zones mémoire contrôlées. L’écart WRAM suivant apparaît
à la trame 9. Pour 6212M, l’octet d’effacement à la trame 2 et
les écarts WRAM à partir de la trame 9 subsistent.

`desync timing --cost-summary --min-change 2` classe par adresse
les écarts de coût récurrents. Le rapport compare les intervalles
entre événements consécutifs appariés sur la même ligne, puis
affiche l’écart médian et le nombre d’observations. Sur 4540M,
il fait ressortir un surcoût de six ticks pour chaque décalage
de l’accumulateur dans la boucle à `$82:832E–8334`, et un manque
de six ticks pour les `INC` mémoire en 16 bits. Le tableau 4-1
de la [fiche WDC](https://www.mouser.com/datasheet/2/436/w65c816s-1062580.pdf#page=24)
et les séquences du CPU de Libsnes v087 confirment les deux coûts.

Après correction des deux familles d’instructions, 4540M concorde
sur les mémoires contrôlées jusqu’à la trame 11. À la trame 12,
l’écriture de `$76` à cheval sur la limite de capture explique
l’octet différent. Les instructions appariées des lignes 200 à
241 ont généralement le même temps sur les deux cœurs, à deux
ticks près. Dans les 2 000 premières trames échantillonnées tous
les 20 pas, VRAM, OAM et CGRAM concordent aux 101 points. Des
écarts ponctuels subsistent en WRAM et dans les 240 octets d’A-RAM
comparés. Sur 6212M, la première différence durable en WRAM a
disparu de l’échantillon des 60 premières trames. Les différences
ponctuelles en WRAM et en A-RAM restent à expliquer.

Pour lire une capture DSY2 pendant sa production, passer
`--in-progress` à `desync timeline`. La comparaison s’arrête au
dernier enregistrement complet disponible à l’ouverture du fichier.
Une comparaison finale sans cette option exige un fichier complet.

À la trame 161 de 4540M, la première différence récurrente en
pile provient d’une lecture de RDNMI à `$82:804D`. L’instruction
commence à H=1342 sur la ligne 224 dans lsnes et l’accumulateur
contient `$82` au branchement suivant, à H=8 sur la ligne 225.
m0boy commence l’instruction à H=1352 et la lecture est effectuée
dans la tranche de la ligne 224. L’accumulateur reste à `$02` et
la pile conserve un N différent au passage du NMI. Cette trace
isole une lecture MMIO à cheval sur le VBlank. La modélisation
des accès à l’intérieur d’une instruction reste à corriger.

m0boy échantillonne désormais `$4210` au cycle de lecture pour
`LDA` absolu et absolu long. À la trame 161, la lecture donne
`$82` comme dans lsnes et les trois écarts de pile associés
disparaissent. Le test du cœur couvre une lecture de chaque côté
de la transition de VBlank et vérifie l’acquittement. Les autres
modes d’adressage utilisent encore le chemin générique du bus.

La capture lsnes désactive la cadence temps réel avec
`set-speed turbo`. Les 60 premières trames de 4540M donnent un
DSY2 identique octet pour octet avec et sans cette commande.

`desync run --timing-trace --timing-watch-only --timing-watch 0xADRESSE`
capture les accès au bus sans tracer toutes les instructions. Le
mode est disponible pour lsnes, BizHawk et m0boy. Un TSV contenant
uniquement son en-tête indique qu’aucun accès observé n’a eu lieu
dans la fenêtre demandée.

Après le changement de RDNMI, la zone `$0A50–$0AB5` de 4540M
concorde aux 51 relevés de la trame 12 751 à la trame 13 001.
Avant ce changement, `$0A50` et `$0AB4` différaient à 13 001.
À 14 251, les trois mémoires vidéo concordent avec ce changement
alors que la capture précédente divergeait sur chacune. Huit
octets WRAM diffèrent encore à ce point, dont `$32BC` et `$32FE`.
Sur 6212M, la première comparaison longue avant ce changement
localise la divergence vidéo entre les trames 25 001 et 27 501.

### Bits d’open bus de `$4210–$4212` et verrou NMI (profils bsnes)

Dans bsnes (`cpu/mmio/mmio.cpp`), `$4210` renvoie les bits 6–4 du MDR,
`$4211` les bits 6–0 et `$4212` les bits 5–1. m0boy renvoyait zéro. À la
trame 86 de 4540M, un `LDA $4212` sur 16 bits lisait `$ffc0` côté m0boy et
`$ffc2` côté lsnes, car l’octet précédent sur le bus était l’opérande `$42`.
Les trois registres reprennent maintenant le MDR hors profil Snes9x, qui
garde sa lecture historique.

Le verrou NMI des profils bsnes ne dépend plus de `frames & 7` : bsnes
arme `nmi_transition` un seul pas d’interrogation après le front. Le profil
Snes9x garde son ancienne phase. Sur les 1 000 premières trames de 4540M,
les trames dont la WRAM diffère passent de 583 à 572. Sur les 600 premières
de 6212M, elles passent de 182 à 162. Les autres domaines sont inchangés.

Limites relevées sur ces captures. L’écart suivant de 4540M vient de la
pause de rafraîchissement DRAM, que lsnes place dans l’instruction qui
franchit `530 + 8 - dma_counter` (H exact, vérifié après chaque cycle de
bus). m0boy la place après l’instruction qui franchit 536 sur la grille de
six horloges, d’où une instruction d’écart selon la ligne. Faire varier ce
seuil de 530 à 538 ne change aucune des mesures : il faut modéliser les
cycles de bus à l’intérieur de l’instruction, ce que le planificateur par
instruction ne fait pas. Les captures complètes restent donc divergentes
(4540M : VRAM à 14 251, 6212M : entre 25 001 et 27 501) ; la synchronisation
à 100 % de ces deux films n’est pas atteinte.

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

## Référence native bsnes (lsnes) et remontée au cycle

`tools/bsnes_native/` rejoue le journal d'entrées d'un `.lsmv` avec le cœur bsnes v085 de lsnes rr2-β23
(profil *compatibility*), sans lsnes ni Wine. Ces nombres sont des observations de l'outil, pas des mesures
du matériel.

```
tools/bsnes_native/build.sh <sources lsnes>/bsnes build/bsnes_native     # patch bsnes-trace.patch + harnais
deepeel desync run --platform snes --rom ROM --movie F.lsmv --movie-id ID --compat lsnes-v085 \
    --reference build/bsnes_native/bsnes-native --from-frame 1 --frames N --auto-trace --out DIR
```

- `--reference` pointe vers un ELF : la source devient le harnais (domaines wram, vram, aram, oam, cgram ;
  `scpu_regs` n'est pas exposé par libsnes). 1000 trames en ≈ 4 s.
- `--timing-trace` produit `source.timing.tsv` et `m0boy.timing.tsv` (une ligne par instruction CPU) ;
  `--timing-watch ADRESSE` (répétable) ou `--timing-watch all` ajoute les accès de bus lus/écrits, au cycle
  près côté harnais (chaque `op_read`/`op_write` de bsnes). Côté m0boy, `all` couvre les accès WRAM et E/S
  (les lectures ROM ne sont pas observées : comparer avec `--common-only`).
- `--auto-trace` : à la première divergence d'état (trame F), relance les trames F-1..F avec `--timing-trace
  --timing-watch all` dans `DIR/trace-fF/` et affiche, via `deepeel desync first`, la première différence
  d'écriture, de lecture et d'instruction, puis les changements de décalage temporel (`--drift`) : l'événement
  affiché *avant* chaque changement est celui dont le coût diffère.
- Utilisation manuelle : `deepeel desync first ref.tsv cand.tsv --unit write|read|cpu --common-only
  --time-tolerance 8 --drift 10`.
- Oracle bas niveau du harnais : `--line-trace FILE` (D = `dma_counter`, position de la pause DRAM par ligne).

Constat sur Illusion of Gaia 4540M, trame 12 : contenu des 7379 écritures identique ; m0boy écrit `$76` 34 clocks
trop tôt, de l'autre côté de la capture. Les décalages de 40 clocks alternent d'une instruction à l'autre : la
pause de refresh DRAM tombe sur une autre instruction (granularité de tranche de m0boy), plus des écarts de 4
clocks en fin de ligne.

### Historique matériel permanent

Chaque exécution SNES garde en anneau (1 048 576 événements par défaut,
`DEEPEEL_HISTORY_EVENTS`, 0 = coupé) les dernières instructions avec
registres (A, X, Y, S, P, DBR, DP, E), les accès aux registres E/S et les
transferts DMA, avec trame, ligne et horloge. L'anneau n'est pas dans l'état
sauvé. Il est écrit en `f<N>.history.tsv` avec chaque état sauvé
(`--save-frames`) et en `hardware-history.tsv` dans tout bundle de
divergence ; `DEEPEEL_HISTORY_DUMP_MAX` borne le nombre de lignes écrites
(200 000 par défaut). `desync run --auto-trace` sauve l'état et l'historique
aux trames F−1 et F. Observation de l'outil ; la reprise native (harnais
bsnes) depuis un état reste à brancher.

### Reprise, états périodiques et explication

- `--state-every N` sauve, tous les N trames, l'état complet des deux
  cœurs (`STATES/m0boy/fN.state` + `fN.history.tsv`, `STATES/source/fN.bin`
  pour le harnais bsnes natif). `--state-dir` fixe le magasin (défaut
  `SORTIE/states`).
- `--resume-from N` repart des états de la trame N des deux côtés : la
  fenêtre de capture commence à N+1. Vérifié : reprise du harnais natif
  sur 100 trames identique octet pour octet à l'exécution continue, et
  reprise m0boy (`--from-state`) identique sur 18 trames (observations de
  l'outil). L'historique matériel de m0boy repart vide à la reprise.
- `--auto-trace` reprend du dernier état stocké avant la fenêtre, trace
  les trames F−1..F au cycle, sauve états et historique de F−1 et F, puis
  lance `deepeel desync explain SESSION` (en C, dans l'exécutable ; `--writes N|all`, 32 par défaut, `--context N`, 48 par défaut), qui résume : octet divergent, dernières
  écritures de chaque côté, première écriture qui diffère et les
  instructions (avec registres) qui la précèdent.
- Le harnais natif accepte `--save-state N:FICHIER` et
  `--load-state N:FICHIER`.

### Brancher une nouvelle plateforme

Une plateforme est explicable sans code d'outil si elle fournit :
1. `DpMachine.history_dump(m, chemin)` : anneau permanent écrit en TSV
   `seq frame line clock unit addr op_or_val a x y sp p dbr dp emu aux`
   (`unit` : `cpu`, `io-r`, `io-w`, `dma` ; colonnes sans objet vides) ;
   le noyau l'appelle avec chaque état sauvé et chaque bundle de divergence ;
2. la trace de timing `frame line unit cpu_clock … pc op a …` avec
   `DEEPEEL_DSY_TIMING_WATCH=all` ;
3. l'état sérialisé (`save`/`load`) pour la reprise ;
4. la correspondance domaine/offset → adresse de bus dans `ADDRESS_MAPS`
   de `src/core/desync_explain.c` (ou `--addr`).

Une référence qui ne sait pas reprendre (BizHawk, Snes9x, Gambatte) n'empêche
pas `--resume-from` : seul l'état m0boy est requis, la référence rejoue le
film depuis son début en ne capturant qu'à partir de N+1, et m0boy,
relancé depuis son état antérieur, est comparé aux états de la référence.


### Lecteur DSY partagé, `inspect` avancé et réglages de la trace automatique (0.473.0)

- **Lecteur unique** (`src/core/dsy_reader.[ch]`) : `desync A B` (DSY1), `inspect`, `timeline` et `run` lisent les
  captures par le même code (mode strict pour `inspect`, mode « en cours d'écriture » pour `timeline`).
  `run` appelle `inspect` comme fonction, plus de sous-processus.
- **`desync inspect`** : `--ignore DOMAINE:LO-HI` (répétable, mêmes plages que le comparateur DSY1),
  `--sustain N` (la différence est « soutenue » si N trames consécutives diffèrent, « transitoire » si les
  domaines redeviennent identiques avant ; sinon « unresolved »). Le JSON de la première trame divergente
  porte désormais `diff_bytes`, `domains` (tous les domaines qui diffèrent) et, avec `--sustain`,
  `persistence` / `healed_frame`. `desync run` demande `--sustain 3` et l'écrit dans `report.json`/`report.txt`.
- **Table de capacités** (`CAPS` dans `desync_run.c`) : timing, lot, reprise, `--boot`, profils `--compat`,
  trace APU. Une nouvelle plateforme y ajoute une ligne ; les contrôles lisent la table, pas le nom.
  `explain` a sa propre table `ADDRESS_MAP` (domaine → adresses du bus, miroirs compris).
- **Trace automatique** : `--trace-tolerance N` (défaut 8 cycles, écart d'horloge toléré entre deux accès),
  `--trace-drift N` / `--trace-drift-min N` (défauts 12 / 4, passe CPU).
- **Protocole d'environnement** (version 1) lu par les machines : `DEEPEEL_DSY_FRAMES`, `_FROM`, `_DIGEST`,
  `_DIRECT`, `_STRIDE`, `_SNES_BOUNDARY` (capture) ; `DEEPEEL_DSY_TIMING_TRACE`, `_WATCH`, `_WATCH_ONLY`
  (trace de timing) ; `DEEPEEL_NATIVE_STATE_DIR`, `_SAVE_STATES`, `_LOAD_STATE` (états des références
  natives) ; `DEEPEEL_HISTORY_DUMP_MAX` (historique matériel).

- **Première divergence soutenue** : quand la première différence est transitoire (les domaines redeviennent
  identiques), `inspect` poursuit le balayage et ajoute `sustained_frame`, `sustained_domain`,
  `sustained_offset`, `sustained_value_a/b` (premier passage de N trames consécutives qui diffèrent). Le
  rapport de `desync run` l'affiche. Observation de l'outil sur Gaia 4540M contre le harnais bsnes natif
  (`--compat lsnes-v085`, 1000 trames, 6 s) : première différence à la trame 12 (1 octet de WRAM, transitoire),
  première différence soutenue à la trame 86 (A-RAM `0x3b`). Sur 6212M (BizHawk 2.5.2 sous Wine,
  `--compat bsnes-v087-randomized`, 60 trames) : trame 2, 1 octet de WRAM, transitoire.
- **Auto-trace** : le relevé au bus n'existe qu'avec le harnais natif ; avec toute autre référence, `run` le dit
  et garde le rapport de comparaison au lieu d'échouer.

## Registre des plateformes

Tout ce que les outils savent d'une plateforme par son nom (commande d'exploration, systèmes TASVideos, extensions de ROM,
cœur BizHawk, adresse de la RAM de travail et son miroir, capacités de `desync run`), ses réglages d'exploration
et sa carte matérielle sont dans un seul fichier par console, sous [`src/profiles/`](../src/profiles/) ;
[`src/core/platforms.c`](../src/core/platforms.c) n'en tient que la liste. Ajouter une console au lot, à
`desync run`, au watch ou à `desync explain` = un fichier et son nom dans la liste ; la machine
(`src/mach/*_machine.c`) et l'ISA restent à écrire.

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

## DSY4 (2026-12-19) — référence complète : `docs/DSY4.fr.md`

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
(les octets non typés restent anonymes : pas de champs « junk » pour sauter l'inutile). `src/core/typemap.h` : quatre sortes de lignes de texte,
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
