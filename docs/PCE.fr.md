# PC Engine (HuCard et CD-ROM²)

deepeel explore les HuCards PC Engine / TurboGrafx-16 avec le cœur de
m0boy : le HuC6280 (`targets/pce/runtime/huc6280.c`), le VDC et le PSG sont
compilés tels quels. Le pont `src/platform/pce/pcemach.c` inclut `pce.c` de
m0boy et intercepte tout le bus hors WRAM : les fenêtres ROM directes du CPU
sont coupées et le pont projette lui-même les pages MPR, ce qui lui permet de
signaler chaque lecture de la cartouche.

## Exploration CD-ROM² et Super CD-ROM²

```bash
mkdir -p output/ys3
python3 tools/pce_cd_image.py "/chemin/Ys III - Wanderers from Ys (USA).zip" output/ys3/ys3.pcecd
build/deepeel pce explore output/ys3/ys3.pcecd --jobs 2 --max-total 1000000 \
    --play-sessions 4 --play-frames 600 --summary output/ys3/coverage.json
```

Le convertisseur accepte les ZIP avec CUE et BIN, les CUE autonomes et les CHD
via `chdman extractcd --splitbin`. Il extrait la première piste MODE1 à partir
d’INDEX 01 et conserve le numéro de piste et, pour les secteurs bruts, son LBA.
Les index du rapport sont les offsets des secteurs utiles de 2 048 octets dans
le `.pcecd`, avant les métadonnées de fin de fichier.

Le pont HuC6280 charge l’IPL et modèle la System Card à haut niveau. Il
sauvegarde les 256 Kio de RAM CD et Super CD, les fenêtres MPR et la provenance
des transferts, ainsi que l’état SCSI, ADPCM et BRAM. Il attribue au disque les
octets exécutés et lus dans les overlays en RAM CD tant que leur contenu
correspond à leur source. Les lectures BIOS et SCSI alimentent l’observateur de
copies. Les bifurcations de pad incluent les appels à `EX_JOYSNS`. Le noyau
réutilise les sessions de jeu et les fourches d’IRQ. La fermeture statique
HuCard et l’inférence de remplissage sont désactivées sur CD, où une même
adresse peut désigner plusieurs overlays et où la piste mélange code et
ressources.

Le modèle couvre notamment le chargement d’overlays et les transferts vers la
VRAM, les commandes SCSI TEST UNIT READY, REQUEST SENSE, READ(6) et les
commandes NEC de lecture audio, de pause, de sous-canal Q et de table des
pistes, une partie des appels vidéo et des vecteurs BIOS, la RAM et les états de lecture ADPCM.
La System Card HLE fournit les opérations de fichiers BRAM, la table des
pistes, le sous-canal Q synthétique et la lecture CDDA avec le fichier audio
optionnel. Le décodeur ADPCM lit le tampon de 64 Kio ou les secteurs du
disque avec `AD_CPLAY`. La lecture continue HLE signale chaque secteur
atteint à l’observateur. Le DMA matériel ADPCM avance à raison de 75 secteurs
par seconde et expose son état au registre $180C. Les registres $1805/$1806
donnent le niveau PCM du canal sélectionné, avec alternance à la lecture de
$1803. Les sous-canaux bruts et les délais mécaniques du lecteur restent à
modéliser.

`--arcade-card` ajoute les 2 Mio partagés, les quatre ports et leurs miroirs
MPR $40–$43, l’auto-incrément, les opérations de décalage et de rotation.
L’exploration enregistre les accès aux ports, y compris via les banques, et
restaure la RAM d’extension avec chaque état de fourche. Les transferts
`CD_READ` vers ces ports signalent leurs octets source au rapport.
Les appels BIOS inconnus sont signalés et arrêtent le chemin concerné. La
provenance peut être perdue lors de copies indirectes ou de recouvrements
partiels successifs dans un même secteur de RAM.

Le CHD et le ZIP de Ys III (USA) fournissent un `.pcecd` identique. Lors
d’une campagne bornée sans TAS, la reprise a rechargé 1 880 états et parcouru
5 218 trames supplémentaires. La couverture cumulée a atteint 7 409 octets
de code naturel, 3 608 de code forcé et 358 400 octets source
distincts marqués par les observateurs de copies. Ce sont des observations
du modèle. Les plafonds de pas et de fourches ont été atteints.

Un rejeu de 9 300 trames à partir d’une session m0boy a observé
661 507 octets distincts, soit 1,306 % des 50 642 944 octets utiles de la
piste de données. Les 20 406 octets exécutés recoupent les plages chargées
par le jeu. Une campagne autonome bornée à cinq millions de pas de
fourche a classé 0,709 % de cette même piste. Ces deux parcours mesurent
des observations différentes et le calcul exclut les pistes audio.

### Journal et profil HLE

```bash
build/deepeel pce explore output/ys3/ys3.pcecd --cd-hle-trace --cd-hle-coverage \
    --jobs 2 --play-sessions 6 --play-frames 900 --max-total 5000000 \
    --summary output/ys3/hle.json 2>output/ys3/hle.log
```

`--cd-hle-trace` écrit sur stderr les appels System Card, leurs arguments,
leur résultat et les copies démarrées par ces appels. Il journalise aussi les
commandes SCSI et les passages par les relais d’IRQ. L’attente de synchronisation
est journalisée à son entrée et à sa sortie. La trace peut être volumineuse
lorsque le noyau rejoue des chemins depuis plusieurs états.

Le BIOS Super System Card 3.0 étudié route `PSG_BIOS` de $E0D8 vers $FE0C.
L’entrée lit le numéro de commande dans `DH` et mappe la banque $02 dans MPR6.
Le HLE configure le timer, enregistre les banques et les tables du pilote PSG,
puis conserve ces paramètres dans les états. Avec `--cd-hle-coverage`, il
court-circuite les commandes de lecture, d’arrêt et de volume implémentées
dans ce profil. Les interrogations renvoient des pistes à l’arrêt. Les
lectures des tables d’index et des entrées de canaux passent par l’observateur
ROM. Le journal indique ces raccourcis avec `result=shortcut`. Les
sauvegardes d’exploration du profil ont une identité propre.

Références [manuel BIOS Hudson](https://github.com/MiSTer-devel/TurboGrafx16_MiSTer/blob/master/docs/Hu7%20CD%20System%20-%20BIOS%20Manual.pdf)
et [manuel du pilote PSG Hudson](https://github.com/MiSTer-devel/TurboGrafx16_MiSTer/blob/master/docs/Hu7%20CD%20System%20-%20PSG%20Driver.pdf).

## Utilisation

    deepeel pce explore jeu.pce [--tas FILE]... [--play-frames N] [--play-sessions N] [--sessions N]
        [--max-total N] [--max-steps N] [--queue-max N] [--fork-cap N] [--fork-site-cap N] [--pad-full]
        [--multitap] [--jobs 2] [--entry ADDR]... [--seed-banks] [--music-index [FILE]]
        [--text rapport.txt] [--map carte.txt] [--png carte.png] [--summary FILE] [--cov FILE] [--evidence FILE]
        [--watch] [--unbounded] [--time-limit N] [--core]

Les options du moteur historique (`--novelty*`, `--pad-fork-cap`, `--irq-fork-cap`,
`--no-static`, `--no-infer`, `--seed-vectors`, `--ctx-cap`, `--ctx-live`, `--loop-cap`,
`--bank-dispatch`, `--demo`, `--lot`, `--tree`, `--export-state`, `--second-pass`, `--seed`)
répondent « option retirée avec le moteur historique » au lieu de ne rien faire ;
`--play`/`--sessions`/`--attract-frames` restent des alias des options de session du noyau.
Voir `docs/PLAN-PCE-RETOUR.fr.md` pour l'inventaire du retrait et les tranches de retour.

L'en-tête copieur de 512 octets est retiré s'il est présent. Les images de
384 Kio suivent le découpage matériel (256 Kio en $00-$3F, la fin en
$40-$7F). Les autres tailles sont projetées modulo leur nombre de pages.

Les index ROM sont les offsets physiques, ce qui revient à
`banque16K * 0x4000 + (addr & 0x3FFF)`, comme sur les autres plateformes.

0.336.0 : `--music-index [FICHIER]` (défaut `output/music_index/music_index.bin`) passe par
la glue CLI partagée (`src/core/music_index_seeds.c`, comme GB et les plateformes Z80) :
CRC32 du fichier brut, recherche dans l'index musical (DPMDX002, hors dépôt), ligne de
rapport unique. 0.340.0 : **ça sème** — les rips hes de la bibliothèque locale sont vérifiés
octet à octet contre le dump (relocation `src/core/rip_verify.c` (le script Python `tools/rip_verify.py` est retiré) par banques 8 Ko à travers les
pages MPR du header, sidecars `.verified`), la paire (rip, dump) vérifiée porte la projection
`init_rom`/`play_rom` en espace ROM, et les graines entrent dans les deux moteurs : noyau
(`--core`, `seed_regs` + `bank_view` — les deux pages MPR du bloc à `$4000`-$`$7FFF`) et
legacy (points d'entrée confirmés `dp_pce_enter(page, pc)` + A/SP du rip, compteur
`music-rip seeds`). Le bloc qu'aucune fenêtre MPR ne montre est refusé et compté, jamais
silencieux ; les collections hes locales ne matchent pas encore les dumps disponibles
(0/2 155 au batch — la chasse continue, et le runtime auto-vérifie tout rip qui s'ancrerait).

## Passes

1. **Fourches bornées.** Les deux issues de chaque conditionnel sont
   explorées. Pour BBR/BBS, c'est le bit en page zéro qui est inversé.
   S'y ajoutent les fourches de manette sur les lectures de $1000 et les
   fourches d'IRQ (vblank VDC, timer) aux points d'activation (CLI, PLP, RTI,
   écriture de $1402). Ces fourches sont plafonnées par site
   (`--fork-cap`, `--pad-fork-cap`, `--irq-fork-cap`), par chemin
   (`--max-steps`) et par arrière-branche (`--loop-cap`), avec un budget
   global (`--max-total`).
2. **Jeu.** `--play N --sessions K` lance des sessions depuis la mise sous
   tension avec des entrées aléatoires tenues. `--tas film.bk2` rejoue un
   film BizHawk, ou un texte d'un octet hexadécimal par trame (préfixe `R`
   pour un reset). Toutes les 300 trames, un point de reprise amorce la file
   des fourches.
3. **Recherche par nouveauté.** `--novelty PAS` fonctionne à la manière de
   Go-Explore. Une archive d'états compressés est entretenue ; chaque essai
   reprend l'état le plus productif (gain de cellules par sélection) et joue
   `--novelty-frames` trames d'entrées aléatoires. Les essais qui découvrent
   des cellules ajoutent un point de reprise à l'archive, plafonnée par
   `--novelty-archive`. En mode jeu, le pont exécute la boucle native de m0boy
   ligne par ligne, avec un crochet de trace par instruction.
   Le flux d'instructions est identique au pas à pas, ce qui a été vérifié
   sur Raiden : les mêmes cellules sont observées.
4. **Analyse statique.** Elle comprend :
   - une fermeture statique dans la fenêtre MPR observée de chaque page ;
   - la détection des tables `JMP (abs,X)` ;
   - le bourrage ;
   - l'inférence des petits trous entre du code et des données
     (`--no-static`, `--no-infer`).

Les copies ROM→VRAM sont consignées sur quatre canaux : les écritures sur le
port de données VDC (registre 2) d'une valeur lue juste avant en ROM, un
transfert de bloc (TII/TDD/TIN/TIA/TAI) vers ce port, un stockage CPU vers
la donnée couleur VCE, et un transfert de bloc vers ce port VCE (palette).

Toute saturation est comptée et rapportée dans la ligne `cuts:` du rapport.
Les instructions illégales coupent le chemin (`illegal`). L'exécution hors
ROM (WRAM) est comptée dans `exec outside ROM`.

`--novelty-cells` active une variante Go-Explore. Les cases de l'archive
sont indexées par une empreinte grossière de l'écran (zone visible de la
BAT, défilement vertical par pas de 32 pixels). L'octet de vies est appris
sans connaître le jeu : un octet ≤ 9 qui ne baisse que par pas de 1, espacés
d'au moins 200 trames, et ne remonte que rarement de 1. Les essais qui
perdent une vie sont rejetés, et la sélection favorise les cases profondes.
Sur Raiden, elle identifie bien le compteur (`$34C5`), mais ne dépasse pas
2 480 trames de jeu en un million de trames jouées. Elle reste donc
optionnelle ; la sélection par gain reste le défaut.

Les copies vers le VDC sont regroupées en flux, quel que soit le `pc`, avec
un trou d'au plus 8 octets (les octets de contrôle d'un décompresseur). Un
rejeu d'un flux déjà consigné n'ouvre pas de nouvel enregistrement.

## Observations sur Raiden (USA)

Ces chiffres sont des observations de l'outil (machine concrète, RAM à
zéro), pas des mesures du matériel.

| passe                                | observé | classé |
|--------------------------------------|--------:|-------:|
| fourches seules, 20 M pas            |  8,7 %  | 20,9 % |
| jeu aléatoire, 13 309 trames         | 17,6 %  | 31,8 % |
| nouveauté, 6 G pas (≈ 3 min)         | 23,6 %  | 39,5 % |

L'essentiel de la ROM est constitué de graphismes et de données de niveaux,
qui ne sont lus que lorsque le niveau correspondant est atteint. L'objectif
de 90 % suppose d'atteindre tous les niveaux. Aucun film TAS de Raiden
n'existe sur TASVideos ; un film BizHawk d'une partie complète, passé en
`--tas`, reste la voie la plus directe.

## 0.250.5 — fidélité PCE : banc de comparaison Beetle PCE

`tools/pce_compare_reference.sh ROM film trames` rejoue le même film
(.bk2 PCEHawk ou texte hexadécimal, chargeur `dp_pce_tas`) sur le cœur
libretro Beetle PCE / Mednafen (`DP_BEETLE_SO`, cloné et construit hors
dépôt) et sur le runtime m0boy, diff des 8 Kio de RAM de travail par trame
(la SYSTEM_RAM de Beetle porte les banques SuperGrafx/CD au-delà ; la
comparaison prend les 8 Kio partagés). Diagnostic 0.251.12 : la « divergence » du boot
n'en est pas une. Le banc trace les écritures à la cellule `RAM[0]`
(côté référence : patch de trace hors dépôt du `.so` Beetle, activé par
`DP_PCE_TRACE=1`) : le jeu écrit un **compteur incrémenté** à cette cellule
(0, 1, 2, 3…), et les deux cœurs coupent la trame à des instants différents
— l'octet lu diffère (Mednafen $EB, m0boy $FF) sans divergence CPU. Les
diffs suivants confirment le déphasage : à 600 trames, `ramdiff` ≈ 46-52
cellules et les fenêtres diffèrent du **même flux de données décalé de
quelques octets** (ex. `$01AB-$01B5` : ref `0e 00 00 c1 41 24…` = dut
`c1 41 24 e2…` décalé). Sondes ajoutées au banc :
`DP_PCE_DUMP=FRAME` (16 premières cellules différentes de la trame FRAME)
et `DP_PCE_SHIFT=1` (référence trame N contre DUT trame N+1 : le décalage
d'une trame ne referme pas non plus le diff — plusieurs compteurs en
phases différentes). Prochaine étape : comparer à un événement aligné
(front d'appui ou fenêtre stationnaire), pas à la découpe de trame.
Observations de l'outil, pas des mesures de matériel.

## 0.249.85 — `--summary` (campagne JSON)

`pce explore --summary FILE` écrit le même profil JSON de campagne que MD
(deepeel, platform, rom_size, classes du map, known_pct, compteurs de pas,
courses, fourches, coupes, exécution hors ROM) : la matière première de
`tools/compare_platforms.py`, qui alimente la ligne PCE du tableau comparatif
`docs/COMPARATIF.fr.md`. Test `pce_summary`. Première observation (Raiden
USA, 5 M pas, borné 120 s) : 18,3 % connus — cohérent avec le tableau
ci-dessus (les données de niveaux ne se révèlent qu'en jouant).

## 0.249.91 — frontière partagée (§6) : `--defer-tiers` (opt-in)

Comme NES (0.249.90) : l'admission des continuations coupées (`step`,
`loop`) passe par la politique partagée `src/explore/frontier.c` — reprise
à budget ×4 jusqu'à `--defer-tiers N` (0 : coupes finales, défaut), raison
bruyante bornée au quart de la zone, fourches au palier du parent, restes
au lot disque. Rapport : `frontier: deferred steps/loop; resumed; final;
dropped`. Test `pce_defer_tiers`.

## m0boy

Correctif rétroporté : ST0/ST1/ST2 écrivent toujours sur le VDC, en
$1FE000-$1FE003 physique, quelle que soit la projection de MPR0.
L'interpréteur et l'émetteur du recompilateur sont corrigés.

**S2 : motif `lda #page ; tam #bit` (0.323.0).** Le balayage statique suit le nouveau mapping au lieu de s'arrêter au `tam`.
Le compteur « through a lda/tam view » dénombre les `tam` ainsi résolus (non des octets) : Bonk 3 : 7, Tonma : 2,
Raiden : 8 (`--max-total 3000`). Observations de l'outil ; le gain en octets n'est pas isolé.

## 0.447.0 — retour des fourches pad dans le noyau

Le détecteur de lecture manette de l'ancien moteur (`reads_pad`, `fork_pad`)
revient dans le hook `pce_event_probe` : une lecture abs de `$1000-$13FF` sous
la page `$FF` (MPR0 au boot m0boy) sème un état par bouton tenu, tous les
masques avec `--pad-full` (D10 du noyau, plafonnement et compteurs génériques).
`m->input_bits` est posé. Les vecteurs : l'entrée NMI (`$FFFC`) complète les
entrées IRQ du registre plateforme (G1 générique — le semis par le registre
couvrait déjà IRQ2/IRQ1/timer ; l'option morte `--seed-vectors` est retirée).
La donnée couleur VCE (`$0404-$0405`) est typée `DP_DEST_CRAM` dans
`data_dest` : les palettes entrent dans la couverture typée. Fixtures
`fix_pce_pad` (16 variantes, 512 avec `--pad-full`) et `fix_pce_vec` (4
graines de vecteurs) ; `tests/kernel_fixtures.sh`. Observations de l'outil.
`fix_pce_tam*` (0.447.0, même version) : le motif `lda #page ; tam #bit` revient
sous forme générique — `DpIsa.acc_map_write` (le `tam` y est reconnu) et
`DpMachine.map_sel_write` (`dp_pce_set_mpr_mask`) prolongent la simulation de
banques de la closure (`closure_banks`) : la continuation du parcours statique
est suivie sous les fenêtres re-mappées (compteur « closure bank writes
simulated during walks », fixture `fix_pce_tam`). Là où l'exécution naturelle
a déjà changé les MPR, la closure voit la vue courante ; le gain porte sur le
côté non exécuté d'un conditionnel prouvé statiquement.

### Jouer au CD sur PC dans m0boy

Depuis m0boy, configurer CMake avec `-DDEEPEEL_DIR=/chemin/vers/memscan`
et SDL2, puis compiler la cible `pce_cd_pc`. Le programme
`build/bin/pce_cd_pc disque.pcecd` utilise le frontend partagé de m0boy,
son HuC6280, son VDC et son PSG, avec le matériel CD et le BIOS HLE de
deepeel. La manette SDL est détectée à l'ouverture et au branchement.
Au clavier, les flèches déplacent, X et Z correspondent à I et II, Entrée
à RUN et Maj à SELECT. `--record-input` enregistre les boutons par trame,
`--input` les rejoue et `--cd-hle-trace` affiche les appels BIOS.
Pour activer la musique CDDA et conserver les sauvegardes du jeu entre
lancements, fournir le fichier de pistes produit par le convertisseur et
un chemin BRAM. Le frontend écrit la BRAM à la fermeture si elle a changé.

```bash
python3 tools/pce_cd_image.py disque.zip disque.pcecd --audio disque.pceaudio
build/bin/pce_cd_pc disque.pcecd --cd-audio disque.pceaudio --bram disque.bram
```

Avec `--bios /chemin/syscard3.pce`, m0boy exécute une System Card de
256 Kio fournie par l’utilisateur, dès le vecteur de reset du HuC6280, via
les registres du lecteur émulé. Ce mode exécute aussi le pilote PSG du
firmware. Pour les jeux qui demandent l’extension Arcade Card, ajouter
`--arcade-card`. Munir le lancement du fichier `.pceaudio` pour fournir la
table des pistes complète et les secteurs CDDA au BIOS. Sur Ys III, ce mode
passe le démarrage et charge le jeu. Des corruptions graphiques restent
observables avec la System Card native. Le lecteur utilise le mode HLE par
défaut.

Le fichier `.pceaudio` contient la table des pistes et les secteurs PCM
stéréo de 2 352 octets. Il ne change pas les offsets de couverture de la
piste de données.

Pour Ys III, la System Card établit le mode vidéo avant l'IPL. Le HLE
reproduit le compteur de vblank attendu par `EX_VSYNC`, applique les
registres vidéo mémorisés par le BIOS et restaure l'index VDC au retour
des callbacks. Il reproduit aussi les transferts de la palette et la
sélection du port VRAM par `EX_SETWRT` et `EX_SETRED`.
Les transferts de couleur comptent par palette de 16 couleurs, soit
32 octets. Le frontend PC recadre chaque image sur les lignes actives
effectivement émises par le VDC et suit les changements de largeur
programmés par le jeu, notamment le mode 192 × 144 de la cinématique de Ys III.
