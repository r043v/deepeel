# Couverture Saturn : exploration, état et mesures

Contexte de reprise de la recherche de couverture (`deepeel saturn explore`). Norme commune :
`docs/COUVERTURE.fr.md`. Les nombres sont des observations de l'outil, pas des mesures de matériel.

## Où on en est (23 décembre 2026)

NiGHTS, 60 s, 8 jobs, aucune option :

| | octets naturels | forcés | registres touchés | mémoire de pointe |
|---|---|---|---|---|
| avant | 862 | 446 à 502 | 16 / 251 | 1 439 Mo |
| après | 29 850 | 32 214 | 212 / 251 | 1 402 Mo |

Avant, la file était épuisée en 16 s : l'outil s'arrêtait en croyant avoir fini.

## Les quatre causes, et ce qui les corrige

1. **Pas de session par défaut.** Saturn coupait la session d'attente (`attract_frames = 0`). Elle est active.
   Le budget commun de 5 millions de pas couvrait 16 trames ; il est de 200 millions pour Saturn.
2. **Coupe « état exact » trop large.** `state_hash` ignorait le SH-2 esclave, le 68000 du son, les canaux DMAC
   et le DSP du SCU. Un maître qui attend l'un d'eux répétait donc « le même état » et le chemin était coupé.
   Ils sont inclus (`side_hash`). Leurs phases libres (temporisateurs, échantillons du son) restent dehors :
   elles ne se réalignent jamais et cacheraient toutes les vraies répétitions.
3. **Clés partagées.** Une session passait sur un état déjà vu par une fourche et s'arrêtait. Ses clés lui sont
   propres : seule sa propre répétition l'arrête.
4. **Copies d'état.** Un état fait 14,8 Mo et le solveur en rechargeait jusqu'à 256 par octet, soit environ 85 %
   du temps. Voir ci-dessous.

## Copies d'état

- `src/core/dirty.c` : le noyau Linux dit quelles pages ont été écrites (userfaultfd en écriture asynchrone et
  `PAGEMAP_SCAN`, Linux 6.7 ou plus, sans privilège). Ailleurs, copie complète.
- `DpMachine.keep` et `rewind` (facultatifs) : prendre et reprendre un instantané en ne copiant que ces pages.
  Saturn les fournit ; les autres machines gardent `save` et `load`.
- `dp_state_alloc` : les grands états sont alloués en pages de 2 Mio. Une copie coûtait 7,3 ms de fautes de page
  pour 1,2 ms de copie.
- File d'attente (`state_pack`) : un état d'au moins 1 Mio attend sous forme de pages qui diffèrent d'un des huit
  états de référence. La file est bornée par ses octets réels, un quart de la mémoire libre, 3 Gio au plus.
- `DpMachine.load_over` et `written_over` (facultatifs) : un état en attente se charge par-dessus sa référence en ne
  copiant que les pages écrites depuis le chargement précédent et celles de l'état. Le tassement suivant ne compare que
  les pages écrites depuis. Avant : deux copies complètes par chargement, une comparaison complète par tassement.
- Une fourche dont le site est saturé n'est plus copiée si rien ne doit la conserver.

Contrôle : `DEEPEEL_SAT_FULL_COPIES=1` rend les copies complètes. À un job, 600 000 et 3 millions de pas donnent
le même rapport et la même couverture dans les deux modes ; à 600 000 pas, l'ancien binaire aussi.
`tests/test_dirty.c` vérifie le suivi des pages.

Mesure du 24 décembre 2026 (NiGHTS, un job, une exécution par case, machine partagée). Rapport, résumé, couverture et
carte SH-2 identiques octet pour octet dans les trois colonnes :

| Pas | Avant `load_over` | Avec | Copies complètes |
|---|---|---|---|
| 600 000 | 5,0 s | 6,0 s | 15,9 s |
| 3 millions | 12,0 s | 10,5 s | 24,9 s |
| 6 millions | 36,1 s | 24,3 s | 548,5 s |

À 600 000 pas il n'y a presque pas de fourche : aucun gain, l'écart n'a pas été étudié.

## Fichiers du CD

`src/mach/saturn_disc.c` lit le système de fichiers ISO 9660 et choisit ce qui entre dans l'espace ROM de
l'explorateur (32 Mio, contre 16 auparavant) : d'abord les secteurs placés avant le premier fichier (IP,
répertoires), puis les fichiers, puis les secteurs non nuls qui n'appartiennent à aucun fichier. Les flux
reconnus (Cinepak, MPEG, AIFF, WAVE, ADX, pistes audio) et les fichiers vides restent dehors : ils n'ont pas de code.

- Un format reconnu (PRS, BMP, texte, programme 68000, sons) marque ses octets comme données. Une observation
  n'est jamais écrasée. Le contenu d'un PRS est décompressé pour être typé.
- Le rapport compte, par format, les fichiers, les octets, les octets lus et les octets exécutés.
  `--disc-files FICHIER` écrit la liste complète (TSV).
- Un format non reconnu est rapporté `unknown`, sans supposition.

Les types sont dans `saturn_files.c` de m0boy et ne dépendent d'aucun jeu :

| Type | Règle |
|---|---|
| `gif`, `jpeg`, `bmp`, `aiff`, `wave`, `adx`, `cinepak`, `mpeg` | signature ou en-tête du format |
| `cdda` | le fichier commence dans une piste audio : ce n'est qu'un nom donné à la piste (`CDDA2`, `.SFD` de NiGHTS) |
| `palette` | couleurs RGB555 dont le bit fort est toujours à 1, au plus 16 Kio, par multiples de 16 couleurs |
| `sh2` | au moins 8 sauvegardes de PR, 8 restaurations et 8 `rts` à des adresses paires. Les octets ne sont pas marqués : un tel fichier contient aussi des données |
| `loads` | un secteur d'entrées (adresse, taille, mode), puis chaque morceau sur des secteurs entiers. Les adresses doivent être en mémoire et les tailles donner exactement celle du fichier |
| `sound` | table de zones du pilote son Sega (genre et banque, adresse en RAM son, taille ; fin `FF`), puis les banques de sons, séquences et effets. Au moins deux zones, dont une banque, croissantes et dans les 512 Kio |
| `part` | fichier inconnu dont les octets sont aussi un morceau d'une liste `loads` du même disque |

Pour `loads` et `part`, la colonne `holds` donne la destination : `work`, `sound`, `vdp1`, `vdp2`, `color`. Chaque
morceau est classé selon elle (son, image, palette) ; ce qui va en RAM de travail reste sans type. Le mode 2 des
listes de Sega Rally est une compression propre au jeu, non décodée ici.

Les fichiers d'une piste MODE2 sont lus depuis cette piste (24 octets d'en-tête par secteur). Avant, les 23 films et
voix de NiGHTS étaient comptés comme vides.

Fichiers sans type, avant et après (même disque, 23 décembre 2026) :

| Jeu | Fichiers | Avant | Après |
|---|---|---|---|
| NiGHTS | 191 | 41 « vides » | 0 (89 PRS au contenu inconnu) |
| Sega Rally | 211 | 189 | 26 |
| Clockwork Knight | 74 | 39 | 4 |
| Saturn Bomberman | 430 | 214 | 14 |
| R-Type Leo | 10 | 9 | 7 |

Le 24 décembre 2026, 22 des 111 PRS inconnus de NiGHTS (`*SND.PRS`, `*SEQ.PRS`) sont reconnus comme `sound`. Sur le
disque entier, les octets sans type passent de 62,3 % à 41,3 % (courtes explorations de 40 à 60 s) et 21 % sont classés son. Restent
89 PRS sans format standard reconnu : ils sont au format propre du jeu et ne sont pas devinés. Le rapport donne
maintenant ce que contiennent les PRS (`the prs hold: unknown 89 sh2 17 sound 22`).

### Type par l'usage (`--disc-uses`, 24 décembre 2026)

Un format propre au jeu ne se reconnaît pas dans ses octets. Mais si un fichier se retrouve en mémoire vidéo, il
contient des images. Le lecteur de m0boy le relève pendant un film :

```
SATURN_FILE_USES=usages.txt[:TRAMES] saturn_host JEU.cue --mute --pads FILM.pads ...
deepeel saturn explore JEU.cue --disc-uses usages.txt [--disc-files liste.tsv]
```

- Toutes les 30 trames, le lecteur relève les blocs de 32 octets présents en RAM de travail, RAM son, VDP1, VDP2 et
  couleurs. À la fin, il les cherche à tous les décalages dans les fichiers, PRS décompressés. Les blocs trop
  uniformes ne comptent pas. Le film reste identique.
- Un fichier sans format connu prend un type si plus de la moitié de ses octets reconnaissables ont été vus au même
  endroit : vidéo (VDP1 et VDP2 ensemble), son ou couleurs. Un format reconnu garde son type. Vu seulement en RAM de
  travail, le fichier est une donnée de travail et ne reçoit pas de type d'image ou de son.
- Le type vaut pour le fichier entier : un fichier vidéo à 60 % est classé vidéo.
- Plusieurs relevés se mettent bout à bout (`cat`). La colonne `seen in` de `--disc-files` donne les mémoires.
- Limites : ce que le jeu transforme avant de l'envoyer, ou garde moins de temps qu'un relevé, n'est pas vu.

NiGHTS, film de 69 110 trames et 20 000 trames sans manette, 89 PRS sans format connu (10,58 Mo sur les 26,87 Mo de
l'espace ROM, soit 39,4 %) :

| Usage | Fichiers | Octets sur le disque | Part |
|---|---|---|---|
| Images (`RD*P`, `GTX*`, `AL*P`, `TITLE`…) | 35 | 4 324 334 | 16,1 % |
| RAM de travail seulement ou surtout (`GRD*` terrains, `PLMOT`, `*H`) | 26 | 2 867 979 | 10,7 % |
| Pas vus (`HINT*`, `ENDING*`, `NAME`, `OVER`, `DEMO*`) | 28 | 3 386 536 | 12,6 % |

La part sans type d'image ou de son passe de 39,4 % à 23,3 %. Les derniers demandent un film qui atteint la fin du
jeu, l'écran d'aide et la partie perdue. Test : `saturn_cd_uses`.

Le recompilateur utilise aussi ces types : un morceau `sh2` d'une liste est analysé à l'adresse que donne la liste.

NiGHTS : 191 fichiers, 13 118 secteurs sur 19 560 dans l'espace ROM. 128 sont des PRS, dont 4 lus en 60 s.

Observations (23 décembre 2026, exécutions courtes, à ne pas lire comme une couverture finale) :

| Jeu | Durée, jobs | Octets naturels | Fichiers | Secteurs dans l'espace ROM | Racines statiques |
|---|---|---|---|---|---|
| NiGHTS | 60 s, 8 | ≈ 30 000 | 191 | 13 118 sur 19 560 | non relevé |
| Clockwork Knight | 40 s, 8 | 22 390 | 74 | 14 567 sur 92 017 | 1 129 |
| Sega Rally | 40 s, 6 | 27 530 | 211 | 12 362 sur 12 633 | 3 765 |

Le dernier secteur du programme, souvent partiel, n'est pas partagé avec l'image de démarrage : la liste y ajoute
ce qui a tourné depuis cette image.

## Analyse statique SH-2

`static_roots` (`src/mach/sh2_isa.c`) propose des débuts de routine : une sauvegarde de PR ou de registres juste
après une fin de routine ou une réserve de littéraux, et les mots qui pointent vers du code. Ces octets sont
classés « code probable », séparément du code exécuté.

NiGHTS, 60 s, comparé aux 134 188 octets de code exécutés dans des parties enregistrées :

| | part retrouvée |
|---|---|
| exécution observée seule | 20,7 % |
| avec le code probable | 91,2 % |

64,0 % des octets probables sont confirmés par une exécution. C'est un minimum : le reste peut être du code que ces
parties n'ont pas atteint. Les 9 % manquants n'ont pas été analysés.

## Éclaireurs : partir des états du jeu recompilé

Le jeu recompilé avance bien plus vite que l'explorateur. Il enregistre sa machine toutes les N trames d'une suite de
manettes, et l'exploration part de ces états :

```
SATURN_SCOUTS=DOSSIER:1500 …  # variable lue par l'hôte m0boy, avec une suite de manettes
deepeel saturn explore JEU.cue --scouts DOSSIER
```

Chaque état donne une courte session avec une manette du catalogue, puis un départ sans manette. L'ordre les répartit
sur tout le film. L'origine du code en RAM est retrouvée en comparant la RAM à l'espace ROM (suites d'au moins
32 octets ; un mot relogé reste sans origine). Un fichier d'un autre jeu ou d'une autre version de m0boy est refusé.

NiGHTS, 60 s, 8 jobs, 46 états du film 3810M :

| | sans éclaireurs | avec |
|---|---|---|
| octets naturels | 29 978 | 90 319 |
| octets forcés | 33 678 | 7 896 |
| code des parties enregistrées retrouvé par exécution | 20,7 % | 61,5 % |
| le même, avec le statique et le probable | 91,2 % | 97,2 % |
| mémoire de pointe | 1 563 Mo | 3 178 Mo |

Réserve : les états viennent d'un film qui fait aussi partie des parties de référence. Les 61,5 % mesurent donc la
reprise de ce que le film montre, pas la découverte de code inconnu. En 60 s, 31 départs sur 92 ont été faits.

Pour que ce soit rentable, il a fallu ne plus écrire de gros états sur disque sous le verrou de la file. Dans une
exécution bornée (ni `--unbounded`, ni dossier d'état), quand la file de gros états est pleine :

- une fourche de conditionnel est reportée et comptée (« forks postponed ») ; son site reste ouvert ;
- les fourches d'interruption attendent aussi, sans dépenser leur clé, mais elles ne sont pas dans ce compte.

La campagne auto le fait seule : elle construit un éclaireur natif (sans fenêtre, son ni HD), lui fait envoyer par un
tube les blocs exécutés, le code interprété et ses états, et retrouve l'origine des blocs dans les fichiers du disque.
Voir `docs/JOURNAL.fr.md` (24 décembre).

La Saturn est la seule machine qui lit ces états (`DpMachine.scout_load`). Rien de technique n'empêche les autres :
c'est à faire.

## Ordre d'une campagne (26 décembre 2026)

Films, attract et deux sessions aléatoires depuis le démarrage, puis, quand plus aucune ne trouve rien pendant 60 s
(et après 1 000 trames d'attract), construction du natif et lancement des éclaireurs. La lecture d'un flux du disque
compte comme un progrès. Aucune fourche sur cette machine : à une dizaine de trames par seconde elle ne trouve presque
rien. Essai sur Burning Rangers : les sessions aléatoires atteignent le jeu.

## Le code exécuté par les workers part au natif (26 décembre 2026)

Dans une campagne, chaque worker Saturn écrit `<sortie>/code-<pid>-….partial.cov` : une ligne `saturn-code-v1`
(`hits pc bytes(16)`) à la première exécution de chaque instruction en WRAM, et à nouveau si un overlay y met autre
chose (une fois par couple adresse/opcode). La construction du natif lit ces fichiers avec les autres relevés. Burning Rangers, trois minutes d'un worker
aléatoire : 26 623 instructions recompilées depuis ces lignes, 217 418 dans le code de portage contre 213 769 sans
elles (observation de l'outil).

## La recompilation converge

Mesure sur Burning Rangers (natif sans affichage, boutons tirés au hasard, 120 s ; observation de l'outil) :

| Construction | Instructions interprétées | Lignes encore signalées |
|---|---|---|
| Code de quatre minutes de worker | 200 millions | 920 |
| + les lignes signalées, avant correction | 6,5 millions, à chaque tour | 384, toujours les mêmes |
| + traduction à part des instructions signalées de nouveau | 12 887 | 0 |

Les 384 lignes existaient dans les fichiers du disque : le générateur les tenait pour déjà traduites, alors que la
région tirée du fichier était rejetée à l'exécution.

Pour mesurer à la main : `M0_SCOUT_FD=3 M0_TRAIN_STATES=<fichier vide> M0_TRAIN_FRAMES=1000000 SATURN_PORT_STATS=1
saturn_scout <cue> 3>canal.bin` (sans canal, l'éclaireur quitte à sa première trouvaille).

### Les autres disques

Même méthode, un tour : trois minutes d'un worker, construction, 100 s de natif, reconstruction avec les lignes
signalées, 100 s de natif (observations de l'outil ; les trajets des deux passes diffèrent).

| Disque | Instructions interprétées, 1re construction | après un tour | Lignes encore signalées |
|---|---|---|---|
| WipEout (`.cue`) | 101 840 | 101 | 0 |
| Sega Rally (`.chd`) | 180 074 | 144 | 192 |
| NiGHTS (`.cue`) | 5 239 966 | 138 591 | 0 |
| Clockwork Knight (`.cue`) | 50 888 194 | 754 351 | 0 |
| Saturn Bomberman (`.mdf`) | 184 186 | 12 917 | 4 |
| Iron Chaos NTSC | 281 078 | 94 | 0 |
| Iron Chaos PAL | 280 671 | 94 | 0 |
| R-Type Leo | 58 310 | 5 | 0 |

Un `.chd` était pris pour une ROM Game Boy (corrigé). Le `.mds` n'est pas lu : donner le `.mdf`.

### Traduction à part : éclaireurs seulement

La « traduction à part des instructions signalées de nouveau » ci-dessus change le déroulement du film NiGHTS à partir
de la trame 628 (comparaison de deux rejeux complets ; cause non isolée : bug ou décalage de temps). Elle n'est donc
active que pour les constructions qui explorent (`SATURN_PORT_AGAIN=1`, posé par `deepeel scout-build`). Le code d'un
jeu construit est redevenu identique à celui d'avant.

### Film NiGHTS complet (26 décembre 2026)

Le générateur et le runtime actuels rejouent les 69 110 trames **à l'identique** de la référence `n9w`
(`port/replay-n9.sh`), avec le code `gen-n8` comme avec un code régénéré depuis les relevés antérieurs à `gen-n8`
(`find out -name '*.miss' ! -newer gen-n8/port_code_10.c`, `rc02/code-merged.rows`, `jouer/*.found.code`).

Pièges rencontrés (une divergence « à la trame 357 » annoncée à tort) :
- `filml9.sh` compare à `n9c0`, une référence périmée ; la bonne est `n9w` ;
- la liste de relevés de `port/gen.sh` donne un code qui diverge à la trame 357. Le choix des relevés change donc le
  déroulement : **cause non isolée**. Après toute régénération, rejouer le film avant de livrer.

## Vitesse d'un worker par disque

Un worker d'attract sans entrée, 60 s, binaire PGO entraîné sur Burning Rangers (observation de l'outil sur cette
machine, le 26 décembre 2026) :

| Disque | Images/s |
|---|---|
| WipEout | 11,0 |
| Sega Rally | 16,3 |
| NiGHTS | 16,9 |
| Burning Rangers | 19,9 |
| Saturn Bomberman | 31,4 |
| Clockwork Knight | 32,7 |
| Iron Chaos (NTSC) | 36,8 |
| R-Type Leo | 35,0 |

Plusieurs workers ensemble vont chacun moins vite.

## Vrai BIOS : le menu de langue, pas un blocage (26 décembre 2026)

Burning Rangers lancé avec `--bios` sans appuyer sur rien reste sur le menu « Set Language » du BIOS (vu aux trames
2115, 3501 et 5008) : une console neuve demande ses réglages. La note précédente (« le jeu reste sur l'écran de licence
à la trame 2171 ») ne désigne pas un défaut d'émulation démontré. Pour comparer avec le vrai BIOS : appuyer pour
valider le menu, ou partir de réglages déjà enregistrés.

## Images de l'éclaireur natif (26 décembre 2026)

Elles étaient toutes noires : `send_screen` prenait le 0 de succès de `saturn_render` pour un échec et n'envoyait que
les images à affichage coupé (−1). Corrigé (m0boy) ; sur Burning Rangers, 20 images non noires sur 31 en 50 s.

Depuis, deepeel donne au vrai BIOS le contenu minimal des réglages sauvegardés : heure réglée et langue (anglais ;
`DEEPEEL_SAT_LANGUAGE=0…5` pour anglais, allemand, français, espagnol, italien, japonais). Burning Rangers enchaîne
alors sans menu (logo Sonic Team à la trame 1056).

## Mémoire d'une session d'observation

L'ensemble des états exacts déjà vus grandissait sans fin (1 Gio en sept minutes d'attract, enfants tués à 3 Gio). En
session observée il est vidé à 4 millions de clés : l'attract de Burning Rangers reste vers 350 Mio sur cinq minutes.

## Vitesse d'un worker : compiler en PGO (26 décembre 2026)

`cmake -DROM=<jeu.cue> -DCONFIGURE=-DM0BOY_DIR=<m0boy> -P cmake/pgo.cmake` construit `build-pgo/deepeel`, entraîné sur
des sessions d'observation (ou sur un film avec `-DSATURN_TAS=<bk2>`). Burning Rangers, une session aléatoire depuis le
démarrage : 1 167 trames en 60 s contre 735 pour la compilation ordinaire (observation de l'outil, sur une machine).

## Burning Rangers : rayures verticales en partie (26 décembre 2026, corrigé)

Le jeu relit le tampon de dessin du VDP1 (`05C80000`, 112 lignes de 352 octets) en WRAM `060BD600` par DMA SCU
(routine `06006B3C`), puis l'ajoute à l'image par NBG1 (`06006662` vers `05E60000`). Notre DMA n'acceptait comme
source que la WRAM et le port du CD : la capture était rejetée, et le tampon gardait les restes 32 bits de la vidéo
d'introduction, relus en 16 bits, d'où une colonne sur deux. Les sources du bus B (RAM son, VDP1, VDP2, CRAM) sont
acceptées ; `test_saturn_scu_dma` couvre le cas. Les sessions qui sautaient la vidéo ne montraient rien : le tampon
y était resté vide.

Reste ouvert : après correction, une lueur avec des lignes fantômes reste visible en partie. Le tampon capturé
ressemble au quart haut gauche de l'image (agrandi deux fois et ajouté) plutôt qu'à une passe en demi-résolution ;
non démontré, à comparer avec une référence matérielle.
La capture est redemandée à chaque image échangée (`06006822`–`0600682A` remet `GBR+63` à 2) : l'effet est permanent.
La routine voisine arrête le VDP1 (`05D0000C`), capture, et le dessin est relancé ensuite (`05D00004`, `06006BB6`) :
piste à vérifier, ce que notre VDP1 a déjà dessiné au moment de la capture diffère de la console.

## Départ des runs et charge (26 décembre 2026)

- L'attract écrit `start.state` au premier écran non uni ; les runs au hasard en partent et martèlent Start et A
  pendant 600 trames. Un écran uni ne donne jamais de snapshot ; seuls les gains d'un run en produisent.
- La campagne démarre avec la moitié des workers possibles et monte selon les cœurs mesurés libres. Si la machine se
  charge ensuite, un run au hasard retourne dans la file toutes les 30 s tant qu'il y en a deux de trop.

## Images CHD (26 décembre 2026)

Un `.chd` s'emploie comme un `.cue` : la campagne le reconnaît, et `tasdb` identifie le disque par sa piste 1 extraite
(mêmes empreintes qu'un dump en `.bin`, donc les mêmes films). L'extraction va dans `M0BOY_CD_CACHE`, sinon
`~/.cache/m0boy/cd` (la taille du disque).

## Vitesse de l'éclaireur natif (26 décembre 2026)

Burning Rangers, observations de l'outil (`perf stat`, 20 s depuis le démarrage, machine de travail) :

| État | Trames/s de CPU | Instructions hôte par trame |
|---|---|---|
| Départ | 595 | 14,5 M |
| Ni mixage ni DSP sans sortie son (m0boy `92c687f`) | 645 | 13,5 M |
| VDP1 sans pixels hors des images envoyées (`d55bef4`) | 743 | 11 M |
| Plus le code manqué réinjecté une fois | 845 | 10 M |
| Tranche son de 256 cycles (`SATURN_SND_SLICE`, défaut de l'éclaireur) | 955 | 9 M |

La réinjection (lignes `C` du canal, en `.partial.cov`) fait tomber l'interpréteur de 6–10 % du temps à 0,2 % ; 39
adresses restent jamais traduites. Les trames comptées comprennent des chargements : une scène jouée est plus lente.
Restent : temps compté aux seuls retours de boucle, traduction par fonctions, adresses résolues à la traduction,
mémoire dans l'ordre de l'hôte.

## Vitesse des workers en campagne (26 décembre 2026)

Fenêtre de campagne, 5 workers, à 90 s, observations de l'outil : la compilation PGO passe Burning Rangers de 10–11 à
12–14 images/s et WipEout de 6–7 à 8–9 ; la couverture à la même date passe de 0,3 à 1,4 % et de 1,0 à 6,3 %. Le temps
d'un worker est réparti (noyau 12 %, périphériques 10 %, observation 13 %) ; ni la coupure des états exacts ni la tranche son de 256 cycles n'y changent quelque chose (un worker seul fait environ 380 trames en 45 à 46 s dans les trois cas).
WipEout reste sous 10 images/s.

## Coût du noyau par instruction observée (26 décembre 2026)

WipEout, un worker aléatoire de campagne, 600 trames à graine fixe (sorties identiques avant et après, PGO, observations
de l'outil) : **−7 % d'instructions PC** (545 → 507 milliards) et 4 à 8 % de temps CPU en moins. En campagne à 5 workers,
deux paires d'essais donnent −2 % et +14 % de trames par worker (charge de la machine variable) : WipEout reste sous
10 images/s. Gains : octets d'instruction lus d'un bloc (`fetch_n`), index ROM du pc calculé une fois par pas, compteurs
de chaleur sans verrou avec un seul worker, écritures verrouillées seulement quand le bit change.

Sans effet : mémoriser `saturn_decode` dans une table par opcode (moins d'instructions, plus de cycles), les grandes
pages (`glibc.malloc.hugetlb=1`, THP est déjà actif). Le reste du temps est surtout dans le runtime SH-2 et les
périphériques de m0boy (`saturn_devices_tick` 13 %), puis `obs_read` et `run_path`.

## Recompilation après réinjection du code manqué (26 décembre 2026)

Neuf disques, trois constructions par disque ; entre deux, les lignes manquées par l'éclaireur sont rendues en
`.partial.cov`. Chaque mesure est une exécution de 40 s depuis le démarrage, boutons pressés au hasard (observations de l'outil) :
elle ne dit rien des parties du jeu non atteintes.

| Disque | Interpréteur, construction 1 → 3 | Lignes encore manquées |
|---|---|---|
| Burning Rangers | 7,8 → 0,1 % | 423 (39 adresses, stables) |
| Clockwork Knight | 5,4 → 0,2 % | 0 |
| WipEout | 13,6 → 0,0 % | 0 |
| Sega Rally | 0,2 → 0,0 % | 0 |
| Saturn Bomberman | 2,1 → 0,0 % | 26 (stables) |
| Iron Chaos NTSC, PAL | 0,0 → 0,0 % | 0 |
| NiGHTS | 1,1 → 0,1 % | 10 (stables) |
| R-Type Leo | 0,0 → 0,0 % | 0 |

Convergence avec des exécutions de 200 s, interrompue après un disque : Burning Rangers 9,6 → 0,0 % d'interpréteur,
1 782 → 0 ligne manquée.

La cause des adresses restantes a été trouvée : une région n'est prise que si **tous** ses octets sont en mémoire, or le
jeu réutilise la mémoire voisine de code qui continue de tourner. Les régions ne sont plus fusionnées par-dessus une
adresse qu'une exécution a signalée. Après ce changement : Burning Rangers 423 → 0 ligne, NiGHTS 10 → 0, Saturn
Bomberman 26 → 2.

## Campagne d'une heure (WipEout, 26 décembre 2026)

Observations de l'outil, depuis zéro, fenêtre absente : 0,6 % du disque connu à 15 s, 30,4 % à 5 min, 39,0 % à 20 min,
puis **39,2 % sans changement jusqu'à 60 min** (code 0,4 %, données 38,7 %). Sur la fin, la campagne attendait de la mémoire avec 6 Go libres. Cause relevée : un worker prend environ 360 Mio en
régime (dont 70 Mio de fichiers) et monte vers 750 Mio en écrivant son bilan ; ce pic était réservé pour chaque worker.
L'estimation porte désormais sur la mémoire **moyenne** des derniers workers : sur 6 minutes, aucune attente (contre 16
lignes sur 29) et jusqu'à 7 workers. Limiter l'estimation aux huit derniers pics, essayé d'abord, ne changeait rien
(seconde heure : 39,0 %).

Heure avec la moyenne : 38,9 % de 20 à 30 min, puis **42,9 %** à partir de 40 min (données 42,5 %, code 0,3 %). Des
attentes de mémoire reviennent tout de même (85 lignes sur 229). Un seul essai par réglage : la part du hasard des
tirages dans ce palier supplémentaire n'est pas connue.

## Performances de l'éclaireur : instructions par instruction SH-2

Burning Rangers, 29 658 trames depuis le démarrage, boutons au hasard : environ **43** instructions PC par instruction SH-2
traduite exécutée, dont environ **8** dans le code généré (19 %) ; le reste est l'aiguillage, les périphériques, les
accès mémoire lents, le son et la vidéo. Sur l'essai : 6,4 milliards d'instructions SH-2, 274 millions d'aiguillages,
145 millions de lectures lentes, 58 millions d'écritures lentes. Mesuré avec `SATURN_PORT_COUNT`, qui ajoute
lui-même quelques instructions.

Mesure à travail fixe (les 12 000 premières trames de Burning Rangers, sans images, `perf stat`, répétable à 1 %) :

| Version | Instructions PC par trame |
|---|---|
| Avant | 9,41 M |
| `FTCSR` lu sans synchroniser les périphériques avant l'échéance du timer | 8,21 M |
| `HIRQ` de même avant l'échéance du CD | **7,95 M** (−16 %) |

Sans effet à 1 % près : l'entrelacement des deux SH-2 porté de 256 à 4 096 cycles, et la tranche son de 512 ou 1 024.
Sous `callgrind`, ne pas laisser l'éclaireur envoyer des images : il en envoie une par seconde d'horloge, ce qui gonfle
le rendu jusqu'à 40 % du total. Restent en tête : la mise à jour des périphériques (37 % avec ce qu'elle appelle, dont le
tracé du VDP1), les lectures de périphériques et l'aiguillage.

## Éclaireurs bloqués par une faute du 68000 (26 décembre 2026)

Dans l'heure de WipEout ci-dessus, 11 passes d'éclaireur sur 18 ont été tuées à leur délai. Cause : un 68000 son en
faute rendait la main sans consommer de cycle, et `saturn_snd_tick` redemandait la même tranche sans fin ; le jeu
n'émettait plus de trame et les états restants de la passe n'étaient pas joués. Corrigé dans m0boy : les deux passes
rejouées vont au bout de leur temps (627 et 1 444 trames, contre 17). La raison de la faute du 68000 elle-même n'est
pas étudiée, et l'effet sur la couverture d'une heure reste à mesurer.

Heure suivante, avec le correctif : 3 passes tuées au lieu de 11, et **43,3 %** du disque connu (contre 42,9 %, écart qui
peut tenir au hasard des tirages). Les trois passes restantes, rejouées, vont au bout de leurs 60 s : elles n'étaient pas
bloquées, mais tuées 5 s après leur durée sur une machine chargée. La marge est désormais de 30 s.

## Limites

- Après 15 s il ne reste souvent que la session principale : la vitesse d'une machine borne alors la couverture.
  Trois ou sept sessions manette de plus donnent 26 000 à 30 000 octets en 60 s, donc aucun gain net.
- À plusieurs jobs, deux exécutions ne donnent pas le même total.

## C1 · Branche retardée SH-2 (27 décembre 2026)

Le test `saturn_delay` exerce `dp_core_explore`, l’inversion `alternate`
et `saturn_step_branch` sur `fix_saturn_delay.bin` à 0x06004000.
Après CLRT, BF/S prend naturellement la branche. Une seule fourche
inverse cette décision. Le test vérifie les deux octets de chaque instruction.

| Décalage | Exécution | Sources de `src_flags` |
|---|---|---|
| 00–01 | naturelle | `DP_SRC_FORK_NATURAL` |
| 02–05 (BF/S et slot) | naturelle et forcée | `DP_SRC_FORK_NATURAL` et `DP_SRC_FORK_FORCED` |
| 06–09 | forcée | `DP_SRC_FORK_FORCED` |
| 0A–0F | aucune | aucune |
| 10–13 | naturelle | `DP_SRC_FORK_NATURAL` |

Le marquage statique peut se superposer à ces statuts. Il ne suffit pas
à valider une exécution. Le test porte sur la couverture du slot, sans
vérifier la valeur finale de R0.

## C1 · D8, fourches IRQ des deux SH-2 (27 décembre 2026)

Sur le runtime à deux contextes, `irq_ready` consulte `saturn_irq_ready`
pour chaque CPU actif dont le pipeline a capté une IRQ. Les identifiants
du maître restent inchangés, ceux de l’esclave commencent à 32.
`irq_alt` vide le pipeline du CPU choisi dans la copie et `bus_access`
décompte les lectures d’instructions supplémentaires sur ce CPU.

| Test `saturn_irq` | Source locale | Vecteur | Gestionnaire | PC de retour pour un retard d |
|---|---|---|---|---|
| VBlank maître | 0 | 0x40 | 0x06004120 | 0x06004000 + 2d |
| VBlank esclave | 22 | 0x43 | 0x06004140 | 0x06004080 + 2d |

La fixture `fix_saturn_irq.bin` utilise une suite de NOP pour d de 0 à 3.
Le gestionnaire et le slot de RTE incrémentent chacun un registre distinct.
Le test contrôle aussi la restauration de SR et SP. Dans le noyau, chaque
octet des deux gestionnaires cumule `DP_SRC_FORK_NATURAL` et `DP_SRC_IRQ`.
La variante temporelle garde une exécution naturelle au sens du noyau.

Les IRQ sont injectées au point d’échantillonnage. La génération du signal
vidéo et les interruptions entièrement consommées entre deux pas du maître
ne sont pas testées. La clé de site du noyau reste le PC maître.

## C1 · Sonde TVSTAT du SH-2 maître (27 décembre 2026)

Dans `fix_saturn_tvstat.bin`, MOV.W lit TVSTAT à 0x25F80004. Le programme
saute à 0x06004040 + 4 × (TVSTAT & 15). Sans sonde, seule la valeur 2
(ODD) est observée au démarrage de cette fixture.

`event_probe` modifie les quatre bits bas dans chaque instantané avant
la lecture. Le registre reste en lecture seule sur le bus. Le test
`saturn_tvstat` vérifie les quatre octets de chaque boucle BRA et NOP.

| Valeur | Cible | Sources avec sonde |
|---|---|---|
| 0 | 0x06004040 | `DP_SRC_PROBE` |
| 1 (PAL) | 0x06004044 | `DP_SRC_PROBE` |
| 2 (ODD) | 0x06004048 | `DP_SRC_PROBE` et `DP_SRC_FORK_NATURAL` |
| 4 (HBlank) | 0x06004050 | `DP_SRC_PROBE` |
| 8 (VBlank) | 0x06004060 | `DP_SRC_PROBE` |
| 12 (les deux) | 0x06004070 | `DP_SRC_PROBE` |

Les six cibles sont naturelles au sens du noyau, sans branche forcée.
Les dix autres restent inexécutées. La sonde simule une valeur lue.
Elle ne change ni la région de la machine ni la cadence vidéo.

## C1 · JMP @R1 après BF/S (27 décembre 2026)

Le test `saturn_indirect` exécute les deux issues de BF/S sur
`fix_saturn.bin` avec `run` et `invert_condition`. Il vérifie R1 avec
`get_regs` après le MOV.L du slot puis le PC après JMP et son NOP.
Les offsets sont relatifs à 0x06004000.

| Issue | Littéral | JMP | R1 et PC cible | Source d’exécution |
|---|---|---|---|---|
| Prise | 0x60 | 0x20 | 0x06004100 | `DP_SRC_FORK_NATURAL` |
| Inversée | 0x48 | 0x06 | 0x06004120 | `DP_SRC_FORK_FORCED` avec `--no-taint-cut` |

Par défaut, le noyau arrête le chemin inversé avant le transfert
`DP_FLOW_INDIRECT`. La fermeture statique repère le JMP à 0x06,
sans résoudre 0x120. Avec la coupure désactivée, le JMP et sa cible
sont exécutés sur le chemin forcé. Seul le littéral à 0x60 porte
`DP_CORE_DATA`, réservé aux lectures naturelles.

Ce test vérifie les destinations exécutées. Le rapprochement automatique
avec les entrées de table par `jt_note` reste limité aux cibles 16 bits
et aux mots de deux octets en petit-boutiste. Il ne couvre pas ces
pointeurs SH-2 de 32 bits en grand-boutiste.

### SH-2 · Table MOVA, MOV.L indexé et JMP

`tests/fixtures/saturn.py` produit `fix_saturn_table.bin` à 0x06004000.
Dans `src/mach/sh2_isa.c`, `switch_bound` lit la borne 2 du CMP/HI et
`code_table` retrouve la table à 0x06004040 par MOVA. L’index 1 multiplié
par quatre sélectionne le pointeur à +0x44. Le test `saturn_indirect`
vérifie les quatre octets de chaque boucle BRA et de son slot.

| Offset | Sans fourches de table | Avec fourches de table |
|---|---|---|
| 0x80 et 0xC0 | fermeture statique seule | forcé |
| 0xA0 | naturel | naturel et forcé |
| 0xE0 | absent | absent |

Les fourches sont préparées avant que le JMP naturel ait exécuté sa cible.
Les trois destinations sont donc encore inédites. Les compteurs de fermeture
comptent les parcours, une même table peut être traitée plusieurs fois.

### SH-2 · Table MOV.W indexé et BRAF

Dans `fix_saturn_braf.bin` (base 0x06004000), BRAF à +0x9C prend pour
origine +0xA0 après le slot NOP. MOVA pointe sur cette même adresse.
SHLL double l’index 1. Seuls les octets +0xA2 et +0xA3 de la table
portent la marque de lecture naturelle. Le test `saturn_indirect`
contrôle les quatre octets de chaque boucle, slot compris.

| Mot signé | Cible | Sans fourches de table | Avec fourches de table |
|---|---|---|---|
| −32 | +0x80 | statique seule | forcé |
| −128 | +0x20 | naturel | naturel et forcé |
| +32 | +0xC0 | statique seule | forcé |
| +64 | +0xE0 | absent | absent |

La borne 2 de CMP/HI exclut le dernier mot, pourtant valide.

### SH-2 · Graines statiques et code provisoire

Dans `fix_saturn_roots.bin`, le SH-2 boucle à 0x06004000. Trois routines
identiques sauvegardent PR, le restaurent et reviennent par RTS suivi
de NOP. Avec `cfg.rom_image`, `static_roots` de `src/mach/sh2_isa.c`
retient deux entrées que `closure_walk_untrusted` parcourt.

| Offset | Contexte | Résultat sur les huit octets |
|---|---|---|
| +0x20 | Après RTS et son slot NOP | provisoire |
| +0x40 | Prologue isolé | absent |
| +0x60 | Pointeur long aligné à +0x80 | provisoire |

Sans image fournie à l’analyse, aucune graine et aucune marque provisoire.
Dans les deux parcours, `saturn_indirect` vérifie que les trois routines
restent sans source d’exécution et sans marque `DP_CORE_STATIC`.

### SH-2 · Remplacement d’une instruction en WRAM

À 0x06004020, `fix_saturn_intact.bin` exécute MOV #7,R2. Dans
`fix_saturn_wram.bin`, MOV.W écrit 0x0009 à cette adresse avant le
branchement. Le NOP laisse R2 inchangé. Le test `saturn_wram` contrôle
`rom_index` avant l’exécution puis R2 après le pas. Il relance ensuite
chaque image sur une machine neuve pour mesurer la couverture.

| Observation | Témoin | Avec écriture |
|---|---|---|
| Index des deux octets | 0x20 et 0x21 | −1 chacun |
| Source à +0x20 et +0x21 | naturelle | aucune, sans marque statique |
| NOP précédent, BRA suivant et slot | naturels | naturels |
| `exec_outside` | 0 | 1 |
| `exec_wram_rom` | 0 | 0 |

Dans `src/mach/saturn_machine.c`, `bus_access` retire l’origine des
octets modifiés. `outside_rom` dans `src/explore/core.c` compte une
instruction hors image. L’écriture immédiate ne provient d’aucune copie.

### SH-2 · Écriture partielle et réécriture identique en WRAM

Quatre paires de fixtures complètent `fix_saturn_intact.bin` et
`fix_saturn_wram.bin` : `fix_saturn_wram_hi`, `_lo`, `_bytes` et `_same`,
avec leurs témoins `_intact` sans écriture. Le test `saturn_wram` amène
chaque image à 0x06004020, vérifie `rom_index` par octet puis R2 après
le pas, et relance une machine neuve pour la couverture (1 000 pas au
total, 32 par chemin, sans sessions).

| Cas MOV.B | R2 témoin → écrit | Index +0x20, +0x21 | Source +0x20, +0x21 | `exec_outside` | `exec_wram_rom` |
|---|---|---|---|---|---|
| Mot complet (MOV.W) | 7 → inchangé (NOP) | −1, −1 | aucune, aucune | 1 | 0 |
| Octet haut | 9 → inchangé (NOP) | −1, 0x21 | aucune, naturelle | 1 | 0 |
| Octet bas | 7 → 9 (MOV #9,R2) | 0x20, −1 | naturelle, aucune | 0 | 0 |
| Haut puis bas | 7 → inchangé (NOP) | −1, −1 | aucune, aucune | 1 | 0 |
| Réécriture identique | 7 → 7 | 0x20, 0x21 | naturelle, naturelle | 0 | 0 |

Pour l’écriture haute, l’octet bas conservé reste naturel avec
`DP_SRC_FORK_NATURAL`, sans marque de début d’instruction et avec zéro
coup au compteur `hits`. Pour l’écriture basse, l’octet haut reste le
début d’instruction naturel et compté ; l’octet bas perd son origine.
`exec_outside` teste le seul octet de tête du PC : une écriture basse
laisse donc le PC dans l’image et ne l’incrémente pas, alors que la
couverture par octet perd bien l’octet modifié. L’écriture haute puis
basse vérifie l’état intermédiaire après chaque MOV.B. La réécriture
identique passe par un littéral MOV.L et conserve les deux origines.

Dans `outside_rom`, l’attribution d’une instruction RAM à ses octets
source en ROM ignore désormais les octets encore attachés à l’image
(`rom_index >= 0`) : sans ce filtre, une écriture haute partielle
comptait `exec_wram_rom` à 1 sans aucune copie. Les cinq cas gardent
`exec_wram_rom` à 0. `saturn_machine.c` n’a pas changé : `bus_access`
comparait déjà l’ancienne valeur avant d’effacer l’origine par octet.

## C1 · Catalogue commun pour Saturn (27 décembre 2026)

Chaque ligne reprend le [catalogue commun](../../COUVERTURE.fr.md#2-catalogue-normatif-des-techniques)
pour le SH-2. Les résultats citent la fixture et le test existants ; une croix signale une lacune
du chemin Saturn, pas une impossibilité matérielle.

| Ligne | État | Symbole ou mécanisme | Fixture, test et résultat |
|---|---|---|---|
| D1 | ◐ | `mark`, `obs_rom`, `flags`, `src_flags` | `saturn_delay`, `saturn_irq` : `NATURAL`/`FORCED`/`START` par octet et `DP_SRC_IRQ` ; pas de types `ENTRY`/`IRQ` distincts ni de `cov_context` SH-2. |
| D2 | ✅ | `bus_access` → `obs_read`, `data_hits` | `saturn_indirect` vérifie `DP_CORE_DATA` sur les littéraux et les entrées de table ; `saturn_v1` contrôle les lignes de couverture. |
| D3 | ✅ | `profiles/saturn.c` (`regs`, `irqs`), `saturn_memmap_parity` | `saturn_bus` et `saturn_memmap_parity` (sautée sans la table hors dépôt) ; `saturn_iso_explore` rapporte les accès par registre. |
| D4 | ✅ | `obs_read`/`obs_write`, `source_set`, `ram_source` | `saturn_cd_exec_from_disc` trace le code copié du CD ; `saturn_wram` contrôle l’effacement d’origine par écriture immédiate. |
| D5 | ◐ | `bus_copy` → `obs_copy` | `saturn_scu_dma` valide les transferts SCU du runtime ; aucun test Saturn ne contrôle `DP_CORE_COPIED`/`DP_SRC_COPY` dans le noyau. |
| D6 | — | espace plat image + disque | Aucune banque commutable : sans objet. |
| D7 | ✅ | `alternate`, `invert_condition` | `saturn_delay` (`fix_saturn_delay.bin`) : BF/S et slot, deux cibles, sources naturelle et forcée. |
| D8 | ✅ | `dp_saturn_hooks.irq_source_*`, `irq_alt` | `saturn_irq` (`fix_saturn_irq.bin`) : vecteurs 0x40 et 0x43, retards 1 à 3, `DP_SRC_IRQ` sur les gestionnaires et slot RTE. Limite : clé de site PC maître, IRQ pendant le rattrapage non testées. |
| D9 | — | aucune ligne IRQ par bouton | Sans objet pour le pad Saturn modélisé ; la lecture passe par le SMPC (voir D10). |
| D10 | ✗ | aucun `event_probe` d’entrée | `saturn_pad` ne teste que le runtime ; aucune variante de valeur de pad n’est semée par le noyau. |
| D11 | — | pas de répétition de bloc SH-2 | Sans objet : les boucles DT/BF relèvent de D7. |
| D12 | ✅ | `code_table`, dispatch forks | `saturn_indirect` : JMP @R1 après BF/S (cibles 0x100/0x120) et deux tables (3 cibles sur 4, avec et sans fourches). Limite : `jt_note` ne rapproche pas les tables de pointeurs 32 bits SH-2. |
| D13 | ◐ | `stop_on_fault`, `saturn_step_branch` | Une voie d’exploration s’arrête sur opcode illégal ou fetch impair (`saturn_machine.c`) ; pas de `cut_pc`/`cut_sp` ni de glissade de padding testée sur SH-2. |
| D14 | ◐ | `SATURN_SLEEP`, watchdog | `saturn_wdt` valide le watchdog du runtime ; `rom_ramp` exige une instruction d’un octet et ne couvre pas le padding SH-2. |
| S1 | ◐ | `static_roots` (`sh2_isa.c`) | `fix_saturn_roots.bin` et `fix_saturn_table.bin` qualifient prologues et pointeurs ; `saturn_static`/`saturn_static_disc` valident le disque. Pas de scan padding Saturn dédié. |
| S2 | ◐ | `core_closure`, `code_table` | `saturn_indirect` prouve la fermeture des deux tables et l’arrêt sur données ; `saturn_static` couvre le flot direct et les écritures. Pas de mesure des plafonds ni de fermeture directe générale sur fixture Saturn. |
| S3 | ✅ | `source_get`/`source_set`, `bus_access` | `saturn_wram` (5 cas) : provenance par octet, écriture partielle, réécriture identique ; `saturn_cd_exec_from_disc` : provenance disque. |
| S4 | ✅ | `code_table` (`MOV.L @(R0,Rm),Rn` + `JMP`, BRAF `MOV.W` signé) | `fix_saturn_table.bin` et `fix_saturn_braf.bin` via `saturn_indirect` : 3 entrées sur 4, cibles relatives avant/après, sources naturelle/forcée/statique. |
| S5 | ✗ | pas de règle Saturn testée | Aucune fixture multi-copies ni test de frères de copie ; l’inférence commune existe dans le noyau mais n’est pas qualifiée ici. |
| S6 | ✗ | aucun rejeu de décodeur de table | Le code de `code_table` s’arrête aux formes S4 ; pas de rejeu de décodeurs de flux sur Saturn. |
| S7 | ◐ | `infer_static` dans `core_workers.c` | Appelée quand `cfg->rom_image` et une ISA sont fournis (cas `saturn_wram` avec image) ; pas de fixture Saturn dédiée aux classes inférées. |
| G1 | ◐ | reset naturel, `irq_source_alt` | L’entrée vient de l’en-tête d’image ; `saturn_irq` force les IRQ par le hook. `--seed-vectors` est retiré du noyau : pas de semis de la table de vecteurs. |
| G2 | — | pas de banque | Sans objet. |
| G3 | ◐ | entrée d’image | L’entrée est celle de l’image ; `--entry`/`--seed-banks` ne sont pas exposés pour Saturn dans le noyau. |
| G4 | ◐ | fermeture statique unique | La fermeture et les tables sont semées automatiquement (`saturn_indirect`) ; `--second-pass` est retiré du noyau et aucun second passage chiffré n’existe sur Saturn. |
| C1 | ◐ | `dp_core_sections`, verdicts | `saturn_iso_explore` contrôle `sections 4` et le rapport donne `required`/`speculative` ; la liveness par section n’est pas mesurée sur fixture Saturn. |
| C2 | ◐ | `ctx_hash`, `--no-proj` | La projection de contexte existe (`saturn_machine.c`) mais `--ctx-cap`/`--ctx-live` sont retirés ; aucune éviction par contexte activable/testée sur Saturn. |
| C3 | ◐ | `state_hash`, `side_hash` | `side_hash` inclut esclave, 68000, DMAC et DSP ; dédup exacte du noyau présente, sans test Saturn dédié. |
| F1 | ◐ | file, spool, `--resume`, `--state-dir` | Mécanisme commun ; `core_unbounded`/`core_spool_fair` le testent sur GB/SMS, aucune passe Saturn chiffrée avant le lot C2 du plan. |
| F2 | ✗ | arbre de choix | `--tree` est retiré du noyau ; pas d’arbre persistant. |
| F3 | ◐ | `--jobs` | Workers du noyau partagent l’état ; pas de preuve Saturn d’instances clonées par jobs. |
| J1 | ◐ | `--sessions`, `--attract-frames`, `set_input` | Le pad et les sessions existent (`saturn_pad`, campagnes) ; pas de fixture Saturn contrôlant les sessions du catalogue. |
| J2 | ◐ | `--tas`, rejeu de pads | Rejeu de film présent dans les outils Saturn ; shoots et parité complète du catalogue non testés sur Saturn. |
| J3 | ✗ | identité ROM des films | Aucun contrôle d’identité ROM pour les films Saturn. |
| J4 | ◐ | `--cells` du noyau, `--novelty` retiré | Cellules disponibles par option commune ; aucune fixture Saturn de cellules écran. |
| J5 | ✗ | mode humain, export d’état | `--export-state` est retiré du noyau ; pas de mode humain qualifié sur Saturn. |
| O1 | ✅ | `core_outputs.py` | `.map`, PNG et `--summary` JSON vérifiés sur `fix_saturn.iso` par `core_outputs`. |
| O2 | ✅ | `core_outputs.py`, `--sh2-coverage` | `.cov`, `--romdata`, `--evidence` via `core_outputs` ; `saturn_v1_coverage` vérifie les lignes SH-2 triées avec `@PC` et les seize octets. |
| O3 | ◐ | `--watch`, `--watch-dump` | Option commune du noyau ; aucune fixture Saturn ne vérifie le rendu de surveillance. |
| K1 | — | pas d’écriture de mapper | Sans objet. |
| K2 | ✗ | RAM de cartouche | Le runtime connaît `cart_ram_enabled` (`saturn_native`), mais la cartouche ROM CS0 reste hors du chemin de découverte (voir PLAN, reste à faire). |
| K3 | ◐ | `speculative_gaps` | Désassemblage spéculatif commun disponible ; pas de fixture Saturn dédiée. |
| K4 | ◐ | état exact hors horloges, `--unbounded` | `side_hash` et `--unbounded` existent ; aucun test Saturn de répétition exacte. |
| K5 | ◐ | checkpoints de film et budgets | Mécanisme commun (`--tas-ckpt-*`) ; `saturn_checkpoints` teste la trace d’exécution, pas les checkpoints de film. |

**Lacunes retenues.** Les options du catalogue encore listées mais retirées du noyau
(`--ctx-cap`, `--ctx-live`, `--seed-vectors`, `--second-pass`, `--tree`, `--export-state`) ne sont pas
disponibles sur Saturn ; les lignes D10 (sondes d’entrée), S5/S6 (frères et rejeu de tables), J3/J5
(identité de film, mode humain), F2 (arbre) et K2 (cartouche CS0) restent absentes. Les lignes ◐
ont un mécanisme commun mais pas de fixture Saturn dédiée : elles sont à couvrir aux lots C2 et R suivants.

## C2 · Frontière et reprise Saturn (27 décembre 2026)

La fixture synthétique `fix_saturn_frontier.bin` (base 0x06004000) enchaîne
trois `BT` avec T=0 vers les bras 0x20, 0x40 et 0x60 ; la voie naturelle
exécute le `BRA` à 0x0c vers le code commun à 0x80 qui finit par `SLEEP`. Le test `saturn_c2` exécute
`fix_saturn_frontier.bin` avec image plate, sans sessions, sans fermeture
ni inférence ni spéculation, et compare les ensembles d'octets couverts
(`--cov`, drapeaux sans les compteurs de coups) et de débuts d'instruction
(`--summary`). Budget de pas fixe : 1 000 pas au total, 1 000 par chemin.

| Passage | Steps | Chemins | Forks | Saturation | Spool écrit / restant | Frontière | Octets / cibles |
|---|---|---|---|---|---|---|---|
| Continu, `--queue-max 1000` | 17 | 4 | 3 | 0 | 0 / 0 | vidée | 38 octets, 19 débuts |
| Borné, `--max-total 6 --queue-max 1` | 6 | 1 | 3 | 1 | 3 / 3 | 4 sauvés | 12 octets |
| Même borné, `--queue-max 1000` | 6 | 1 | 3 | 1 | 0 / 0 | 4 sauvés | 12 octets, mêmes ensembles |
| Reprise du borné (`--resume`, 1 000 pas) | 19 | 5 | 0 | 0 | 3 / 0 | 4 repris | 38 octets, mêmes ensembles |
| Continu, `--queue-max 1` | 17 | 4 | 3 | 0 | 2 / 0 | vidée | 38 octets, mêmes ensembles |
| `--unbounded`, `--queue-max 1` | 17 | 4 | 3 | 0 | 2 / 0 | vidée | 38 octets, mêmes ensembles |

Les quatre entrées de la frontière bornée sont les bras forcés
0x06004020, 0x06004040 et 0x06004060 et la suite naturelle 0x0600400c.
La saturation `total 1` vient du budget `--max-total 6` (path/loop/site
à 0) ; les 26 octets manquants sont ceux de ces quatre chemins en attente,
`pending_dropped` et `deferred` restent à 0. La reprise consomme les
quatre états (dont trois repris depuis le spool) sans perte ; les compteurs
de coups des octets naturels rejoués diffèrent, pas les ensembles. Le
mode illimité draine le spool forcé (2 états) et conserve le même résultat.

Débit, cinq essais à huit jobs sur `fix_saturn_cd.iso` (`--no-sessions`,
`--attract-frames 0`, `--max-total 1000000`, machine partagée) :

| Mesure | Médiane | Étendue |
|---|---|---|
| Temps réel | 0,948 s | 0,362 – 4,521 s |
| Pas exécutés | 800 066 | 700 066 – 900 066 |
| RSS maximal | 541 384 Kio | 508 848 – 579 464 Kio |
| Octets sur disque | 1 216 175 | 1 116 629 – 1 307 472 |
| Délais > 60 s | 0 / 5 | — |

Nouveaux octets par source, identiques sur les cinq essais : naturel 136,
forcé 0, lecture de données 66, copie 36, statique 0. Les temps varient
avec la charge de la machine ; ce sont des observations de l'outil.

## R1 · Mesure du modèle fidèle Saturn (27 décembre 2026)

Le test `saturn_r1` fige la fixture `fix_saturn_cd.iso`, une couverture
courte de 6 lignes et 6 opcodes (`short.sh2`, SHA-256
`d94db0014c3022b50bc57c9eda4e8cfc5ae8bd254f2ddf486e0e94d3f92692a7`),
générée par `deepeel saturn explore --sh2-coverage` avec 50 pas et 5 pas
par chemin, sans fermeture, inférence, spéculation ni sessions. Le projet
est généré par `m0recomp --system saturn --target desktop`, puis construit
avec `SATURN_FAITHFUL=ON`, `SATURN_LTO=OFF`, `M0BOY_LTO=OFF`, en Release
et `-j1`. Les essais sont sans fenêtre (`--mute`, `--bios-hle auto`) ;
la séquence courte fait 100 000 pas, la complète 900 000. Les sorties
standard, les RAM vidées et les empreintes d'état sont comparées.

Le runtime measure sous `SATURN_NATIVE_STATS` les compteurs par CPU :
mots natifs (régions et `native_sequential`), instructions interprétées,
appels/sorties/redémarrages/arrêts de région, refus de garde et motifs
de repli (`fallback_no_region`, `fallback_variant`, `fallback_chain`).
Sur cette fixture HLE le maître agit seul ; le compteur de l'esclave
reste à zéro.

| Séquence | Mode | Mots natifs | dont région / opcode | Interprétées | Total | CPU (s) | Mur (s) | RSS (Kio) |
|---|---|---|---|---|---|---|---|---|
| Courte 100k, v1 | natif | 23 660 | 5 / 23 655 | 111 817 | 135 477 | 0,0285 | 0,0289 | 20 028 |
| Courte 100k, v1 | interp | 0 | 0 / 0 | 135 477 | 135 477 | 0,0288 | 0,0292 | 22 076 |
| Complète 900k, v1 | natif | 556 993 | 5 / 556 988 | 1 178 484 | 1 735 477 | 0,0750 | 0,0849 | 22 868 |
| Complète 900k, v1 | interp | 0 | 0 / 0 | 1 735 477 | 1 735 477 | 0,0578 | 0,0586 | 23 892 |
| Rejeu réinjecté 900k, v2 | natif | 835 489 | 5 / 835 484 | 899 988 | 1 735 477 | 0,0727 | 0,0735 | 24 916 |
| Rejeu réinjecté 900k, v2 | interp | 0 | 0 / 0 | 1 735 477 | 1 735 477 | 0,0597 | 0,0607 | 25 940 |

Sur la complète v1, les appels de région se répartissent en 1
redémarrage, 1 sortie, 0 arrêt et 0 refus de garde ; 899 995 replis
viennent de l’absence de région (couverture courte), 1 de la chaîne.
`found.code` a enregistré 31 mots d’opcode (815 octets, SHA-256
`4034e351cd4a0efa9ed77f8db8a445d0be15ec56eb13a6e7d6f46b1ee700525d`),
dont 25 mots (50 octets) absents des 6 opcodes initiaux. Réinjecté dans
une seconde génération (27 opcodes natifs au lieu de 5), il échange
278 496 mots du chemin interprété contre du natif sans changer les
événements observables ; le fichier `found.code` rejoué reste identique
(aucun octet nouveau). Aucun premier écart n’est apparu, ni sur la
séquence courte ni sur la complète ou la réinjectée.

Variante : une copie de la fixture change le NOP à 0x06002e04 en
`MOV R0,R0` (0x6003) alors que la couverture a gardé 0x0009. En 100 000
pas, le natif compte 1 refus de garde et 1 repli `variant` (99 990
interprétées, 35 487 mots natifs dont 3 de région et 35 484 d’opcode) ;
l’interpréteur exécute 135 477 instructions. Sortie et RAM restent
identiques.

Coûts distincts : GPU nul (aucun appel de rendu en mode sans fenêtre),
configuration 0,941 s / 0,926 s (CPU 0,569 / 0,576 s), compilation
complète 56,161 s / 57,885 s (CPU 51,413 / 53,405 s, RSS 317 116 /
314 592 Kio) pour v1 / v2 à `-j1` ; binaire 2 441 832 octets dans les
deux cas, C généré 6 515 203 / 6 515 748 octets. Les temps natifs sont
ici plus lents que l’interpréteur : la couverture est volontairement
mince et la fixture minuscule ; ce sont des observations, pas une
mesure de débit.

## R2 · Attentes SH-2 (27 décembre 2026)

Dans `m0boy/recompiler/src/saturn_port.h`, `wait_loops` classe chaque boucle
reconnue par `wait_kind` : suivi conservateur des constantes de registre
(immédiat, littéral PC-relatif, MOVA, ADD) puis registre lu et masque testé.
Les catégories sont `vblank`, `hblank`, `timer`, `drawing`, `dma`, `cd`,
`sound` et `shared` ; l'absence d'adresse ou de masque résoluble donne
`ambiguous`. `port/port_waits.txt` porte `kind=…` sur les lignes `block`,
`loop`, `unrecognised` et `delay`, et les appels générés `P_IDLE`/`P_WAIT`
reçoivent le commentaire de catégorie. Les boucles de calcul sans lecture
matérielle ne sont pas classées attente et gardent leur code normal.

Le pilote `m0boy/tests/saturn_wait_rows.py` décline huit fonctions
d'attente à 0x06020000 (pas de 0x40) : VBlank et HBlank via TVSTAT
(0x05F80004, masques 8 et 4), timer via FRC (0xFFFFFE12), dessin via
VDP1 (0x05D00004), DMA via DSTA (0x05FE007C), CD via HIRQ (0x05890008),
son via SCSP (0x05B0042C), drapeau partagé via WRAM (0x06030000). Une
neuvième fonction sonde @R1 sans initialiser R1 (catégorie `ambiguous`) ;
une dixième exécute 5 itérations `ADD R1,R2`/`ADD #-1,R1` (R2 = 15).
`saturn_wait` contrôle l'inventaire du générateur, les commentaires du C
généré, puis exécute le code généré contre l'interpréteur sur le maître
et l'esclave : la boucle `shared` sort au premier tour (drapeau à 1,
R0 = 1, R2 = 0x5a, T = 0, PC = fin), la boucle de calcul reste intacte
(R1 = 0, R2 = 15, T = 1). Les états finaux et la WRAM sont identiques.

Sur le profil `cd.sh2` de `fix_saturn_cd.iso`, les six boucles de
scrutation HIRQ sont classées `cd` et la boucle non reconnue (appel) à
0x0600407a reste `ambiguous`. Limites mesurées : une adresse chargée dans
une autre région ou calculée reste ambiguë ; les alias non couverts par
les tables ci-dessus aussi ; dans le build par défaut les appels
d'attente restent sans effet de temps (le mode `SATURN_NATIVE_SYNC` les
utilise).

```sh
ctest --test-dir /run/media/m/Windows/nights/br/plan/m0-r2 \
  -R '^saturn_wait$|^saturn_port_cuts$' --output-on-failure -j1
```

Résultat : 2/2 réussis.

## R3 · Synchronisation native, IRQ par ligne et délais (27 décembre 2026)

Sous `SATURN_NATIVE_SYNC=1`, le C traduit ne compte plus les cycles :
`P_COST(n)` devient `((void)0)`. Les appels d'attente deviennent
`P_IDLE(cost)` → `port_idle(s, cost)`, `P_WAIT()` → `port_sleep(s)`,
`P_DELAY(r, cost)` → `r -= port_delay(s, r, cost)`. Le préprocesseur
(`cc -E -DSATURN_PORT=1 -DSATURN_NATIVE_SYNC=1`) sur `sync/port_code_1.c`
montre `((void)0)`, `port_idle(s, 6)` et `port_delay(s, (c->r[1]), 5)`.
Le temps avance aux attentes et aux accès périphériques ; `port_slice`
va au prochain évènement (ligne, timer, CD, SMPC), et une soupape
`port_valve` coupe la tranche après 4096 passages d'une tête non
reconnue.

Le pilote `tests/saturn_sync_rows.py` place une scène à effet par ligne :
boucle principale à 0x06030000 qui scrute TVSTAT bit HBlank (0x05F80004,
`TST #4`) ; gestionnaires HBlank (vecteur 0x42, 0x06031000) et VBlank
(vecteur 0x40, 0x06031040) qui incrémentent deux compteurs en WRAM
(0x06050000 et 0x06050004) ; boucle de temporisation à 0x06030200
(100 itérations `ADD #-1,R1`/`TST R1,R1`/`BF`, inventoriée
`delay 6030202-… kind=timer`). IMS ne laisse passer que les sources 0 et
2, SR est sans masque, VBR pointe la table en WRAM.

`saturn_sync` exécute une trame (`saturn_run(…, 1)`) avec `-j1` :
224 IRQ HBlank (source 2, vecteur 0x42, niveau 13) aux horloges 1712,
3417, 5128, 6833, …, 380888, 382593 (écarts de 1705–1711 cycles, ligne
théorique 1708), puis 1 IRQ VBlank-IN (source 0, vecteur 0x40, niveau
15) à 397966 ; `hblank_handler = 224`, `vblank_handler = 1`,
`hblank_before_vblank = 224`. Les compteurs en WRAM reflètent l'effet
par ligne et l'ordre du journal `irqlog`. La temporisation fait 1 appel
natif (laps appliqués par `port_delay`) contre 302 appels interprétés,
avec le même R1 final (0) et le même état.

```sh
ctest --test-dir /run/media/m/Windows/nights/br/plan/m0-r2 \
  -R '^(saturn_sync|saturn_wait|saturn_port_cuts)$' --output-on-failure -j1
```

Résultat : 3/3 réussis. Limites : la scène est synthétique et ne mesure
pas les effets d'un jeu réel ; le coût de 64 cycles par accès
périphérique reste un réglage ; les attentes non reconnues restent
bornées par la soupape.

## R4 · Accès périphériques natifs et fin de DMA programmée (28 décembre 2026)

Dans `recompiler/src/saturn_port.h`, une propagation de constantes limitée
au bloc reconnaît les adresses littérales des registres SCU, SMPC, CD,
son et VDP, ainsi que les increments/décrements de base. Un accès mémoire
à une telle adresse est émis vers `P_RB_DEV`/`P_RW_DEV`/`P_RL_DEV` ou
`P_WB_DEV`/`P_WW_DEV`/`P_WL_DEV` ; le runtime appelle `port_read_dev` /
`port_write_dev` (chemin périphérique direct, sans table RAM de travail)
et revient à l'accès général si le registre ne correspond plus à la
constante. Sur le pilote, 25 sites d'accès directs couvrent 16 adresses
des cinq familles (SCU, SMPC, CD, son, VDP) ; les adresses calculées hors
du bloc ou après branchement restent générales.

Sous `SATURN_NATIVE_SYNC`, une DMA compatible en incrément et sans
observateur ni port de données CD emprunte toujours la copie directe
`saturn_copy_block` ; les autres gardent le chemin octet par octet. La
fin de transfert n'est plus levée au démarrage : `dma()` programme
l'échéance (`saturn_dma_end_schedule`) dans une file de huit entrées,
`port_slice` s'arrête à l'échéance et `port_tick` lève l'IRQ et le bit
IST à ce moment. Une source-destination en RAM haute et le coût par mot
de bus sont comptés comme dans le modèle fidèle (0 cycle pour RAM haute
vers RAM haute, 1 par mot VDP2, 13 par mot SCSP).

Le pilote `m0boy/tests/saturn_dev_rows.py` exécute des sondes avant la
DMA (lecture VDP2, IST, IMS, écriture/lecture SF SMPC, masque HIRQ CD,
RAM son, VRAM VDP2), programme les registres de la voie 2 du SCU et lance
4 096 octets de RAM haute vers la VRAM VDP2 (`0x05E40000`). `saturn_dev`
vérifie :

- avant : données VDP2 `001F001F`, IST sans bit 9, IMS `FFFFFDFF`,
  SMPC `1`, CD `0010`, son `1234`, VDP `4321` ;
- pendant : données déjà copiées (`7C00557A`), bit 9 d'IST encore à 0,
  compteur d'IRQ à 0, drapeau « running » à 1 ;
- après : gestionnaire entré avec « running » = 1 et données copiées,
  une seule IRQ source 9 vecteur `0x49` niveau 6 à l'horloge 3 367,
  copie VDP2 et source identiques sur 4 096 octets, marqueur `600D` ;
- image présentée par `saturn_render` : fond rouge `F80000` avant, bleu
  `0000F8` après transfert du mot `7C00` dans la VRAM ; le rendu VDP par
  shaders n'est pas modifié.

```sh
ctest --test-dir /run/media/m/Windows/nights/br/plan/m0-r4 \
  -R '^(saturn_dev|saturn_sync|saturn_wait|saturn_port_cuts)$' \
  --output-on-failure -j1
```

Résultat : 4/4 réussis. Limites : la copie directe publie le bloc d'un
coup (pas de visibilité partielle octet par octet) mais l'IRQ et l'état
IST restent différés ; la visibilité intermédiaire testée porte donc sur
les données copiées, le drapeau « running » et l'absence d'IRQ avant
l'échéance. Les fins programmées vivent dans `Saturn.port`, hors état
sérialisé : une sauvegarde au milieu d'un transfert ne conserve pas
l'échéance. Les adresses connues ne couvrent que les littéraux propagés
dans un bloc ; le coût par accès périphérique reste réglé à 64 cycles.

## R5 · Fonctions C directes, registres locaux et retours après IRQ (28 décembre 2026)

Dans `recompiler/src/saturn_port.h`, chaque région devient une fonction C
externe `void f<id>(Saturn *, SaturnCpu *, unsigned entry)` (les
prototypes des cibles d'appels directs résolus sont émis en tête de chaque
unité). Les registres SH-2 utilisés par la région sont des variables
locales `uint32_t rN` ; `LOAD` les matérialise depuis `c->r` à l'entrée
et après un appel repris, `SAVE` les écrit dans `c->r` aux sorties et
avant les appels. `T`, `Q`, `M` restent locaux avec le même passage par
`c->sr` ; `MACH`, `MACL`, `PR`, `GBR` restent dans le contexte.

Pour un `BSR` direct vers une adresse qui appartient à une seule région
et une seule entrée du profil, le code émet :

```c
if (P_LIKELY(port_region_ready(s, to, region, entry))) {
    port_direct_calls++; SAVE c->pc = to;
    f<id>(s, c, entry);
    if (c->pc != retour || P_LEFT < 0) return;
    LOAD
} else {
    SAVE c->pc = to; port_call(s, c, retour); ...
}
```

`port_region_ready` vérifie le slot actif de la cible (et active la région
si elle est présente en mémoire) ; `port_call` compte les passages par
l'aiguilleur dans `port_dispatcher_calls`. Les cibles multiples
(overlays), les appels indirects et les variantes absentes retombent sur
`port_call`.

Le pilote `tests/saturn_fn_rows.py` construit une chaîne imbriquée :
`main` met R4=10 et appelle F1 ; F1 sauvegarde PR (`STS.L PR,@-R15`), met
R5=20, appelle F2 et ajoute 1 au retour ; F2 sauvegarde PR, met R6=30,
appelle F3, attend le drapeau partagé posé par le gestionnaire HBlank puis
ajoute 2 ; F3 renvoie R4+R5+R6. `saturn_fn` vérifie R0=63, R4=10 conservé,
marqueur `600D`, drapeau à 1, 224 IRQ HBlank sur une trame, et les
compteurs `port_direct_calls=3`, `port_dispatcher_calls=0`. Une première
version sans sauvegarde de PR bouclait après le retour de F2 et n'écrivait
pas les résultats : le test couvre donc bien la convention d'appel.

Le C généré du pilote contient 8 régions, 53 instructions, 14 entrées,
3 prototypes de cibles directes et 3 sites `port_direct_calls++` ; les
déclarations locales `uint32_t r0/r1/...` et les lignes
`r0 = c->r[0];` / `c->r[0] = r0;` sont présentes. L'inventaire compte le
bloc d'attente `kind=shared` à 0x0603040A et la boucle d'arrêt ambiguë.

```sh
ctest --test-dir /run/media/m/Windows/nights/br/plan/m0-r4 \
  -R '^(saturn_fn|saturn_dev|saturn_sync|saturn_wait|saturn_port_cuts|saturn_port|saturn_bus_port)$' \
  --output-on-failure -j1
```

Résultat : 7/7 réussis (saturn_port 21,72 s, saturn_bus_port 5,51 s,
les autres < 0,1 s). Limites : la résolution d'un appel direct exige une
cible unique dans le profil ; les appels indirects, overlays et variantes
restent dans l'aiguilleur. La sauvegarde des registres d'un gestionnaire
d'IRQ reste explicite dans le code invité (le test n'utilise que R8/R9,
préservés par le gestionnaire) ; la matérialisation aux frontières écrit
tous les registres utilisés par la région, sans analyse fine des valeurs
vivantes inter-régions.

## R6 · Fil dédié au SH-2 esclave, son 68000 traduit et échantillons sous charge (28 décembre 2026)

L'option `SATURN_SLAVE_THREAD` ajoute dans `targets/saturn/runtime/saturn_port_core.h`
un fil `pthread` dédié à l'exécution de l'esclave. À chaque point de
synchronisation du port (`port_slave`, après une tranche maître ou un
événement), le maître dépose une tâche `(Saturn *, cible)` et attend sa fin
sous mutex/condition ; le fil travaille seul sur `Saturn`, donc les
échanges restent sérialisés et déterministes mais passent bien par un
autre fil. Les diagnostics `port_slave_thread_jobs` et
`port_slave_thread_id` permettent de vérifier l'offload. Cette option est
désactivée par défaut : aucun recouvrement temporel maître/esclave n'est
encore fait (le maître bloque pendant la tâche), donc aucun gain de vitesse
n'est revendiqué.

Le pilote `m0boy/tests/saturn_r6_rows.py` contient deux tâches SH-2 :
le maître publie M1, libère l'esclave, attend S1, publie M2, libère à
nouveau, attend S2 puis publie M3 dans un journal WRAM ; l'esclave recopie
une boîte aux lettres (`12345678`) et publie S1/S2. Il ajoute une tâche
son 68000 (`7007 5200 11C0 2000 60F8` : MOVEQ #7,D0 ; ADDQ.B #1,D0 ;
MOVE.B D0,($2000).W ; BRA.S) traduite en C par `port_sound.c` (1 program,
1 région, 4 instructions) ; `sat68k_holds(0x1000, ...)` le confirme.
Un secteur CDDA/routage SCSP (EXTS0, slot 16 `0xE0`, volume `0x0F`) fournit
des échantillons non nuls au puits audio. Le C SH généré fait 4 régions,
77 instructions, 20 entrées ; l'inventaire relève 6 attentes d'un bloc
(4 `shared` + 2 boucles d'arrêt ambiguës), 0 plus longue, 0 délai.

`saturn_r6` rejoue le scénario quatre fois : deux fois sans charge et deux
fois avec deux fils « burner » qui tournent avant et pendant
`saturn_run`. Résultat identique sur les quatre exécutions :

- journal `00004D31 00005331 00004D32 00005332 00004D33` (M1,S1,M2,S2,M3) ;
- boîte `12345678`, fin maître `600D`, fin esclave `D0D0` ;
- octet son `0x2000` passé du témoin `A5` à `80` (seul le premier octet
  est écrit, le voisin reste `5A`) ;
- `port_slave_thread_jobs = 264`, identifiant du fil esclave distinct de
  celui du thread principal ;
- 737 échantillons audio, empreintes gauche/droite identiques
  `8c4a221ed8a82d87` ; durées murales observées 0,0030–0,0043 s, sans
  blocage.

L'équivalent natif DSP est vérifié par `saturn_dsp_port` : 24 programmes
d'effet compilés contre l'interpréteur sur 3 000 échantillons chacun
(même état DSP/SCSP). `saturn_sound_cpu` vérifie aussi les deux miroirs du
68000.

```sh
ctest --test-dir /run/media/m/Windows/nights/br/plan/m0-r4 \
  -R '^(saturn_r6|saturn_fn|saturn_dev|saturn_sync|saturn_wait|saturn_port_cuts|saturn_dsp_port|saturn_sound_cpu)$' \
  --output-on-failure -j1 --timeout 60
```

Résultat : 8/8 réussis. Limites mesurées : fil esclave sérialisé (pas de
parallélisme simultané, temps muraux comparables sous charge) ; sur les
exécutions testées, les deux fils de charge n'ont pas allongé sensiblement
les 3–4 ms du scénario, donc la preuve porte sur l'égalité stricte des
sorties et l'absence de blocage plutôt que sur une différence de temps.
Le 68000 son et le DSP s'exécutent encore dans les ticks périphériques du
fil maître, pas sur un fil séparé ; les programmes testés sont des tâches
synthétiques (4 instructions 68000, 24 petits programmes DSP), pas encore
les pilotes complets d'un jeu.

## R7 · Identité du code dynamique, cibles indirectes et rejeu des variantes (28 décembre 2026)

Les appels `JSR @Rn` / `BSRF` et les appels directs sans cible unique
passent par `port_resolve_fn(s, to, &entry)` : si une région active ou
présente en mémoire correspond, la fonction C native est appelée
directement et `port_indirect_calls` est incrémenté ; sinon seulement,
`port_note_fallback(s, 4, to)` puis `port_call` prennent le relais. Les
replis du code traduit vers l'interpréteur sont comptés par cause
(`fb_variant`, `fb_noregion`, `fb_unknown`, `fb_call`) dans `Saturn.port`.
`SATURN_PORT_STRICT=1`(position lu à l'init) marque `strict_failed` et
imprime le premier repli ; `SATURN_PORT_MISS` reçoit les instructions
manquantes, `saturn_port_flush_misses()` les écrit immédiatement, et les
runs `interp_only` (oracle) ne polluent plus le profil.

Le pilote `tests/saturn_r7_rows.py` contient un appel direct `BSR F1`
(F1 renvoie 1) et un appel indirect `JSR @R4` vers F2 (renvoie 2) ; le
profil ne contient que ces formes. `saturn_r7` vérifie :

- normal, strict : OBS = 1/2, `600D`, directs=1, indirects=1,
  aiguilleur=0, replis=0, `strict_failed=0` ;
- même PC 0x06030300 avec un second contenu (`MOV #7,R0`) : OBS = 7/2,
  directs=0, indirects=1 (F2 reste natif), aiguilleur=1, replis=3
  (`fb_call=1`), `strict_failed=1` ; en mode diagnostic `strict_failed=0`
  et l'état final (WRAM complète, PC, R0) égale le run interprète ;
- cible indirecte inconnue 0x06030500 (`MOV #9,R0; RTS; NOP`) : OBS = 1/9,
  directs=1, indirects=0, aiguilleur=1, replis=3, `strict_failed=1`,
  état final égal au run interprète ;
- fichier de couverture : 4 rangées manquantes (`@06030300`, `@06030302`,
  `@06030500`, `@06030502`).

`r7/miss.txt` est ensuite donné à `saturn_emit_port` avec le profil
d'origine (`saturn_r7_replay`, commande de build) : le nouvel émetteur
produit 2 images, 6 régions, 25 instructions, 10 entrées, 1 patch et
contient le `switch P_LITW` `case 0xe001u` / `case 0xe007u`. Le rejeu
compile et exécute ce code régénéré :

- variante F1 : OBS 7/2, directs=1, indirects=1, aiguilleur=0, replis=0,
  strict=0 (native) ;
- cible 0x06030500 découverte : OBS 1/9, directs=1, indirects=1,
  aiguilleur=0, replis=0, strict=0 (native) ;
- nouvelle cible inconnue 0x06030600 : OBS 1/9, indirects=0, aiguilleur=1,
  replis=3, strict=1 (toujours signalée).

```sh
ctest --test-dir /run/media/m/Windows/nights/br/plan/m0-r4 \
  -R '^(saturn_r7|saturn_r7_replay|saturn_r6|saturn_fn|saturn_dev|saturn_sync|saturn_wait|saturn_port_cuts|saturn_dsp_port|saturn_sound_cpu)$' \
  --output-on-failure -j1 --timeout 60
```

Résultat : 10/10 réussis. Limites : les compteurs de replis comptent les
instructions interprétées autant que les événements d'appel (3 replis
pour un appel et deux instructions de F1) ; la découverte n'est pas encore
orchestrée automatiquement pour un jeu complet (le CTest utilise une
commande de build dédiée sur le pilote) ; le mode strict marque l'échec
mais le scénario applicatif reste à faire échouer explicitement. Les
variantes testées sont une fonction à deux formes et une cible inconnue,
pas encore un jeu qui réécrit son code en cours de partie.

## R8 · Jeu complet — étape non satisfaite (28 décembre 2026)

L'essai borné porte sur le profil Saturn partiel disponible
`nightscov/full/code-19490-7f340c36b000.partial.cov` (64 002 rangées,
3,9 Mo) et les éditions `nights.edits` (17 des 39 lignes appliquées),
car le profil unifié d'une campagne complète n'est pas produit ici et
l'espace disque libre est de 4,2 Go quand les sorties complètes
précédentes occupent 27 Go. `saturn_emit_port` produit 3 images,
1 255 régions, 68 016 instructions, 11 199 entrées, 12 parties,
4 patches et 663 appels directs ; les attentes inventorient 75 blocs
d'un coup, 11 boucles plus longues, 1 délai et 121 boucles non reconnues.

Le lecteur a été construit dans `/run/media/m/Windows/nights/br/plan/m0-r8`
depuis `m0boy-r4` (`SATURN_NATIVE_SYNC=ON`, `SATURN_PORT_DIR` pointant le
C généré dans `/tmp/opencode/r8probe`, sans tests). Essai headless avec
`--bios-hle us-1.00a --mute`, NVRAM neuve dans `/tmp` et 300 trames
d'entrée nulle :

```sh
saturn_host "$cue" --bios-hle us-1.00a --mute --nvram /tmp/r8.nvram \
  --pads /tmp/r8_300.pads --dump /tmp/r8.ram
```

Résultat observé : la boucle s'arrête à la trame 186, horloge
88 833 890 cycles, 147 IRQ, 8 172 commandes CD, `slave_cycles=88 833 892` ;
`port dispatches=1 049 312`, `interpreted=295 050` (28,1 % des
aiguillages), `slow_reads=848 583`, `slow_writes=699 101`,
`code_stores=73`, `activations=276`, `drops=15`, `slices=51 636`,
soupape déclenchée 31 fois (sites principaux 0x06007072 ×12,
0x0600704c ×7, 0x060071ea ×4), et 549 instructions manquantes annoncées
pour le fichier de couverture (`--pads`/`--dump` restent dans `/tmp` ; le
fichier `.cue.found.code` créé à côté du CUE a été retiré). Un essai
strict de 20 trames confirme le premier repli (`port strict: fallback
reason 4 at 06000794`) avec 14 191 aiguillages dont 536 interprétés et
une soupape à 0x06004024.

Ces chiffres montrent l'écart à la sortie R8 : zéro instruction
interprétée et zéro repli ne sont pas atteints, aucune image, sauvegarde,
reprise, fin de niveau ni parcours de menu ne sont validés, le profil
n'est pas complet et le mode fidèle de comparaison n'est pas rejoué. La
limite de disque et le temps de compilation d'un projet complet
expliquent l'arrêt de l'essai, pas une conformité partielle.

## R9 · Généralisation — non commencée (28 décembre 2026)

Le disque WipEout est présent hors dépôt
(`/run/media/m/Windows/roms/saturn/WipEout (Europe)/...cue`) mais aucun
profil Saturn v1, projet porté, build ni scénario n'ont été générés pour
ce second titre. R8 n'étant pas satisfait, les contrôles R2 à R8 sur un
deuxième jeu n'ont pas été refaits et les particularités du premier titre
ne sont pas isolées. Écart mesuré : 0 % du parcours R9 ; seuls les
10 tests synthétiques R2–R7 passent après les changements communs.
