# SNES — désynchronisation et outils

Extrait de [docs/DESYNC.fr.md](../../DESYNC.fr.md) pour la SNES : profils de
compatibilité, pilotes externes, watch et harnais natif bsnes. Le
fonctionnement général de `deepeel desync` reste dans le document racine.

## Watch SNES

```sh
# SNES : l'émulateur du film (API TASVideos) choisit le producteur
deepeel desync run --watch --rom ROM.sfc --movie FILM.lsmv --compat lsnes-v085 \
  --reference lsnes-bsnes.exe --mapwin          # lsnes sous Wine + Xvfb
deepeel desync run --watch --rom ROM.sfc --movie FILM.smv --reference snes9x-state-capture \
  --allow-unpinned-reference                     # harnais Snes9x natif (--pace)
```

- **SNES** : identification du film par la base TASVideos locale, vérification
  du binaire de référence et du SHA-256 de la ROM (mêmes contrôles que `run`).
  Le décodeur PNG/PPM est interne (`src/core/dppng.c`) ; le script Lua d'lsnes
  est embarqué dans l'exécutable. Seules les références lsnes (exe Windows sous
  Wine) et Snes9x 1.43 v9/improvement7 ont un producteur d'écran ; BizHawk
  2.5.2 SNES et le harnais lsnes natif n'en ont pas (limite technique : pas de
  capture d'écran). Voir aussi [SYNC.fr.md](SYNC.fr.md) et
  [SNES9X-143.fr.md](SNES9X-143.fr.md).

## Pilote externe et rejeu SNES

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

## État machine de SmashManiac avec lsnes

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

## Reproduction 4540M (120 trames, lsnes rr2‑β23)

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

## État machine de LeHulk avec BizHawk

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

## Point de comparaison SNES pour lsnes

Avec le pilote lsnes rr2-β23, le superviseur sélectionne le début de la ligne
241 comme frontière de replay et de capture pour m0boy. C'est la ligne où le
cœur bsnes v085 rend la main à lsnes. Le domaine `vcounter` contient le numéro
de ligne sur deux octets, en ordre little-endian. Il est accessible via
`--domain vcounter`. Le réglage de replay est consigné dans le manifeste.

m0boy s'arrête à la transition de ligne après avoir fini l'instruction en
cours. Le compteur vertical commun permet d'écarter un décalage de plusieurs
lignes. Le calage au cycle maître et à l'accès bus près reste à établir.

## Compatibilité WRAM de lsnes v085

L'option `--compat lsnes-v085-wram` initialise la WRAM de m0boy à
`0x55` à la mise sous tension du replay SNES. Le pilote exige une
publication SNES attribuée à lsnes rr2-β23 par TASVideos et consigne le
profil dans le manifeste. Le remplissage s'applique une fois au
démarrage. Les resets du film suivent le comportement du cœur.

Une sonde de lsnes avant l'exécution du code de la ROM a relevé
`0x55` dans les 128 Kio de WRAM. Pour SmashManiac (4540M), la
comparaison à la ligne 241 déplace le premier écart WRAM de
`0x0100` à `0x940a` à la première trame. Le film diverge encore.

## DMA de démarrage de SmashManiac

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

## Amorce SPC700 de SmashManiac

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

## Référence native bsnes (lsnes)

Le harnais natif bsnes, la remontée au cycle et `--auto-trace` sont décrits
dans [docs/platform/snes/DESYNC.fr.md](DESYNC.fr.md).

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
   de `src/desync/explain.c` (ou `--addr`).

Une référence qui ne sait pas reprendre (BizHawk, Snes9x, Gambatte) n'empêche
pas `--resume-from` : seul l'état m0boy est requis, la référence rejoue le
film depuis son début en ne capturant qu'à partir de N+1, et m0boy,
relancé depuis son état antérieur, est comparé aux états de la référence.


### Lecteur DSY partagé, `inspect` avancé et réglages de la trace automatique (0.473.0)

- **Lecteur unique** (`src/dsy4/reader.c` du dépôt desync) : `desync A B` (DSY1), `inspect`, `timeline` et `run` lisent les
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

## Portage : transferts vers le SPC700

L'image peut être juste alors que les échantillons transférés sont faux. Comparer la mémoire du processeur son :

```sh
s_host --frames 450 --no-render --interp --aram ref.aram
s_host --frames 450 --no-render --aram port.aram
deepeel desync romcopy ROM.sfc ref.aram port.aram
```

