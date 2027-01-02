# Game Boy et Game Boy Color : journal détaillé

Notes de version et de campagne, de la plus ancienne à la plus récente. Résumé : [HISTORIQUE.fr.md](HISTORIQUE.fr.md).
Les chiffres sont des observations de l'outil, pas des mesures de matériel.

## 0.43.0

- J3 (début) : `src/core/dpmachine.h` définit `DpIsa` et `DpMachine`. Le SM83 et le backend GB (m0boy) les implémentent ; la closure GB classe le flot des instructions par l'ISA. Pas de changement de rapport attendu ; test `dpmachine`. Le reste de J3 (extraction du noyau) est ouvert.

## 0.44.0

- J3 : `DpIsa` complet pour le SM83 (condition, effets de registres, illégal). Le moteur GB, la closure et la provenance passent par l'ISA ; la provenance est générique (flot + `regs_effect` sur un treillis paire-pointeur/accumulateur). Carte identique à 0.43.1 sur Zelda à budget égal.

## 0.45.0

Fin de J3 : `DpIsa.mem_operand` (opérande mémoire du SM83), `DpMachine.observe`,
`ctx_components` et `probes` pour la GB, et découpage de `explorer.c`
(`forks.c`, `seeds.c`, `ctxproj.c`, `frontier_disk.c`, `explorer_priv.h`).
Aucun changement de comportement : carte de Zelda (3 M pas) identique octet
pour octet à 0.43.1. Observation de l'outil, pas une mesure matérielle.

## 0.59.0

J9 (partiel) : deux surfaces matérielles de plus.
- **NES, DMA du canal DMC** : `$4012` (adresse `$C000 + A·64`, repli sur
  `$8000`) et `$4013` (longueur `L·16+1`) sont suivis ; une écriture
  `$4015` bit 4 consigne une copie (canal 2) et marque les octets de ROM
  `DP_NES_SAMPLE` (type samples). Rapport : « DMC DMA starts … distinct
  sample bytes from ROM ». Test `test_dmc`.
- **GB, HDMA CGB** : l'exécution reste DMG (rien n'est émulé), mais les
  registres `$FF51-$FF54` donnent source et destination et `$FF55` la
  longueur : une copie ROM→VRAM (canal 2, `hdma`, verbatim) est consignée et
  la source marquée donnée. Un transfert à cheval sur deux fenêtres est
  coupé à la fenêtre. Fixture `fix_hdma`.
- Observations de l'outil sur les registres écrits, pas des mesures de
  matériel.

## 0.60.0

J9 (partiel) : typage APU des données ROM sur Game Boy. Un octet de ROM lu
puis écrit tel quel dans la wave RAM (`$FF30-$FF3F`) est marqué `sample`
(`DP_DF_SAMPLE`) ; écrit dans un registre APU (`$FF10-$FF25`), `music`
(`DP_DF_MUSIC`). L'attribution est par égalité de valeur avec la dernière
lecture de ROM (heuristique : une coïncidence de valeur peut sur-marquer).
Rapport : ligne « apu typing ». Fixture `fix_apu`. Observation de l'outil,
pas une mesure de matériel.

## 0.61.0

J9 (partiel) : sondes événementielles Game Boy. Sont comptés, par site de
code distinct (cap 16 chacun) : les démarrages de transfert série
(`$FF02` bit 7) et les sélections de registre RTC MBC3 (écriture `$4000-$5FFF`
de la valeur 8 à `$C`). Rapport : ligne « probes ». Fixture `fix_probes`.
Les registres ne sont pas émulés : c'est l'observation des écritures, pas du
comportement matériel.

## 0.62.0

J9 (partiel) : sondes de lecture temporelles Game Boy. Les sites de code
distincts (cap 16 chacun) qui lisent `DIV` (`$FF04`), `STAT` (`$FF41`) et `LY`
(`$FF44`) sont comptés : ce sont les boucles d'attente de synchronisation.
Rapport : ligne « timing probes ». Fixture `fix_probes` étendue. Observation
de l'outil sur les lectures, pas une mesure de matériel.

## 0.63.0

J9 (partiel) : typage palette CGB. Un octet de ROM lu puis écrit tel quel au
port de données de palette `BCPD` (`$FF69`) ou `OCPD` (`$FF6B`) est marqué
`DP_DF_PALETTE`. Même heuristique d'égalité de valeur que le typage APU
(sur-marquage possible sur coïncidence). Rapport : ligne « cgb typing ».
Fixture `fix_pal`. Observation de l'outil ; l'exécution reste DMG, les ports
ne sont pas émulés.

## 0.75.0

J12 (partiel) : **parité de fourches** entre le backend m0boy de l'explorateur
et le pilote de fourches libretro de niveau B.
- `dp_lr_open_native` : backend de niveau B en processus (pas de `.so`), dont
  la table de trace et les images d'état viennent de l'appelant.
- `tests/test_lr_parity.c` : la machine GB m0boy est exposée derrière l'ABI de
  trace (un pas = une instruction, `force_branch` retourne la condition en
  modifiant le drapeau Z/C, observateurs exec/read/write/branch) et pilotée
  par `dp_lr_explore` ; la même machine est explorée par `dp_explore`
  (graine de reset seule, sans fermeture statique ni scan de pointeurs, sans
  forks IRQ/touches/P1). Résultat sur 11 fixtures générées (branch, loop,
  vblank, irq, copy1, copyx, unreach, jumptable, nsdata, pal, probes) : les
  ensembles de débuts d'opcode sont identiques (0 manquant, 0 en trop).
  Observation de l'outil sur ROM ROM-only de 32 KiB.
- Hors périmètre de la comparaison, dit tel quel : les vecteurs RST/IRQ
  (< $100, graines froides de l'explorateur, pas des fourches) et le padding
  exécuté (non enregistré par l'explorateur).
- Nouveau garde du pilote : plafond de fourches par site (`site_cap`, défaut
  2), compteur `capped_forks` rapporté par `deepeel lr explore` (code retour 3
  s'il est non nul) ; sans lui, une boucle à état changeant noyait la file.
- Reste : un vrai cœur patché hors dépôt, le rapport complet (typage, copies,
  longueurs d'instruction), cartes multi-banques (la parité ne couvre que les
  ROM 32 KiB sans bancs).

## 0.131.0

Deux changements décidés par le propriétaire : la couverture prime sur le temps
et les ressources.

- **Code exécuté en WRAM (GB).** Les écritures en WRAM alimentent le traqueur
  de copies ; une boucle ROM→WRAM verbatim est enregistrée (`-> wram`). Quand le
  pc est dans cette plage WRAM, l'instruction compte comme exécutée aux octets
  source de la ROM (`exec_wram_rom`, ligne `outside-rom exec (N traced to ROM
  copy sources)`). Avant, ce code était seulement compté. Test `wram_exec_trace`
  (fixture `fix_wramexec`). Limite : seulement les copies verbatim observées ;
  un code WRAM construit autrement (décompression, patch) reste non rattaché.
- **`--unbounded`.** Aucun plafond de forks par site, de chemins, de pas, de
  file, de spool, ni arrêt sur plafond mémoire. La file qui déborde, la zone
  d'attente pleine et l'échelle de paliers épuisée écrivent dans `spool.bin`
  (`<sortie>.state`, créé si absent), relu quand la file se vide. Le pruning
  « deux côtés déjà couverts » est conservé. Test `unbounded_spool` : file de
  taille 1, 21 états écrits puis relus, 0 débordement, même résidu que sans
  budget.

Mise en garde mesurée : sans le pruning « couvert », un essai sur
`fix_branch.gb` a écrit plusieurs Gio de spool en 20 s (quota tmpfs atteint) :
l'espace d'états à compteurs de données est infini. `--unbounded` s'arrête donc
à l'épuisement ou à SIGINT (reprise par `--resume`), pas forcément vite, et il
faut un disque en face. Je n'ai pas relancé Zelda en `--unbounded` : la
campagne reste à faire (J13).

## 0.134.0

GB S4 : à chaque `jp hl` exécuté, si un `ld hl,nn` exécuté le précède de moins
de 24 octets, la table de mots à `nn` (≤ 64 entrées, adresses ROM, instruction
légale, hors padding, même banque que le saut) devient des racines de la
fermeture statique. Ligne de rapport `S4 operand tables of executed JP HL`.
Test `gb_jp_table` (fixture `fix_jptable`). Limite : seul le motif `ld hl,nn`
proche est reconnu ; une base calculée (`add hl,de` depuis une autre origine)
n'est pas suivie.

## 0.144.0 (GB)

`--session-cells` (J4 GB) : les sessions jouées archivent dans le pool de
checkpoints chaque fond d'écran jamais vu (empreinte FNV de la carte de tuiles
choisie par LCDC + défilement grossier, échantillonnée toutes les 8 images en
jeu aléatoire). Le pool choisit déjà le point le moins tiré, donc une nouvelle
cellule est reprise en priorité. Rapport : `N screen cells archived into the
checkpoint pool`. Observation de l'outil, pas une mesure de matériel.

## 0.145.0 (GB — rejeu des films BizHawk Gambatte)

Le rejeu des films `.bk2` GB reste calé sur BizHawk Gambatte bien plus loin.
Mesuré sur `dadinfinitum-supermarioland2.bk2` (SML2, 74 317 images jouées), en
comparant à chaque image un hash de la WRAM $C000–$DFFF avec libgambatte :
la concordance passait de ~18 800 images à **41 774 images** (56 %). Observation
de l'outil, pas une mesure de matériel.

Ce qui a été corrigé :

- Le film démarre à la mise sous tension chez BizHawk : `$0100` arrive à
  l'image 334. Deepeel décale donc les masques d'entrée de 334 images.
- Horloge d'images « mode 3 » (`gbl_sync_vba_off_clock = 3`) : une image dure
  35 112 échantillons ou s'arrête au vblank, comme `gambatte_runfor`. Les
  périodes LCD éteint/rallumé comptent comme dans Gambatte.
- État initial : WRAM/HRAM issues de l'état post-boot Gambatte
  (`gambatte_init.c`), SRAM à $FF.
- Phase de la DIV : le jeu en tire sa graine aléatoire (SML2 lit DIV deux fois
  avant l'écran d'attente). Un décalage de lecture de **40 cycles** (valeur
  par défaut pour les films BizHawk ; toute valeur entre 25 et 64 donne les
  mêmes lectures sur ce film) rend la première lecture 0x1d comme Gambatte au
  lieu de 0x1c.

Limite connue : vers l'image 32 150 puis l'image 41 340, des compteurs en HRAM
(FF99, FFC0, FFC6, FFC8) s'écartent de 1 à 5 unités. Ils se résorbent la
première fois ; la seconde, la référence éteint le LCD à l'image 41 870 alors
que deepeel reste à l'écran d'attente jusqu'à l'image 51 251. Le film complet
n'est donc pas encore rejoué à l'identique.

Pistes écartées (observations de l'outil) : FFC0/FFC1 est une position de
scroll du jeu et non un compteur son ; à l'image 32 150 les traces
d'exécution (PC) des deux côtés sont identiques sur 1 113 instructions puis
divergent sur un `jr c` après `cp $48` qui dépend d'un octet de SRAM
(`$A8EF`, tampon de carte) lu à une adresse calculée depuis FFB7/FFB8 ; la
WRAM et la SRAM concordent au début de l'image, hors deux octets de pile
résiduelle (`$A8FB/$A8FC`, qui diffèrent dès l'image 18 sans conséquence
visible). La cause exacte du premier écart n'est pas élucidée.

Diagnostics (variables d'environnement, hors usage normal) :
`DEEPEEL_TAS_DUMP=<fichier>` (hash par image), `DEEPEEL_TAS_DUMPFRAME=<n>`,
`DEEPEEL_TAS_TRACEFRAME=<n>`, `DEEPEEL_TAS_DIVSKEW=<k>`, `DEEPEEL_TAS_NOINIT`,
`DEEPEEL_TAS_NOMODE3`, `DEEPEEL_DEBUG_WATCHR/WATCHW=<adresse hex>`.

Le décalage de 334 images, l'état initial Gambatte, l'horloge mode 3 et la phase
DIV ne s'appliquent qu'aux films dont l'en-tête annonce `Core Gambatte`. Le film
`mugg_masterjun` (BizHawk 2.0, cœur **GBHawk**) garde l'alignement simple et n'a
pas de référence native ici : sa fidélité n'est pas validée.

## 0.146.0 (GB — S6 : rejeu de décodeurs sur tables de flux)

Un `CALL` inconditionnel dont la routine lit, en première lecture de données ROM,
l'adresse contenue dans HL, DE ou BC à l'appel est un **décodeur** (`src/explore/streams.c`).
Deux départs observés dont les positions dans la ROM sont à pas constant (2 à 16 octets)
désignent une table de pointeurs (même banque 16 Kio) ; elle est étendue dans les deux sens.
Chaque autre entrée est rejouée : l'image machine d'avant l'appel est restaurée, le registre
reçoit le pointeur, et l'état est poussé comme fourche forcée. Les décodeurs dont les départs
grandissent sont rejoués périodiquement et à la fin de l'exploration.

Le rapport affiche `stream replay (S6)` : décodeurs, tables, candidats, rejeux en file,
saturations (plafond de 2048 candidats par décodeur, levé par `--unbounded`).
Fixture `streams` : le troisième flux, jamais appelé par la ROM, est lu grâce au rejeu.
Observation de l'outil sur Zelda (100 M de pas) : 56 décodeurs, 913 tables, 245 rejeux ;
l'inconnu résiduel passe de 53 783 à 51 837 octets. Reste : SMS/MSX/NES/PCE, bases calculées.

## 0.151.0 (J10 — chunk `dpTb`)

Le PNG de carte GB porte un chunk `dpTb` (JSON versionné) : les tables de pointeurs que le rejeu S6 a
localisées (`at` = index ROM compact, `stride`, `n` entrées), 128 tables au plus. Les tables de sauts S4
et les frères de copie n'y figurent pas encore ; `dpIx` reste à faire (la GB n'a pas d'enregistrements
indexés). Test `explorer` (fixture `streams`).

## 0.153.0 (J10 — chunk `dpCh`)

Le PNG de carte GB porte un chunk privé `dpCh` : en-tête `DPCH` (version, plateforme, nombre d'octets,
masque de sections) puis, par section non nulle, les `exec_flags`, `data_flags`, `static_flags` (1 octet
par octet de ROM) et les compteurs `exec_hits`, `data_hits`, `play_exec_hits`, `play_data_hits` (u32 LE).
Omis au-delà de ~4 Mo de ROM. Extraction : `deepeel mapx carte.png out --chunk dpCh`. Test `explorer`.

## 0.158.0 (J9 — paquets SGB)

Un décodeur observe les écritures `$FF00` : impulsion `00` (début), 128 bits LSB d'abord (`10` = 1,
`20` = 0, chacun suivi de `30`), bit d'arrêt. Le rapport liste « SGB packets on P1 » avec le compte par
commande (octet 0 >> 3). Observation seule : aucune bordure ni palette SGB n'est rendue ni typée ; l'état
du décodeur est par explorateur (restauré par les fourches depuis 0.187.9, cf. fin du document). Test `explorer` (fixture `sgb`).

## 0.159.0 (archive RAM — événements SMC, GB)

Chaque octet de WRAM exécuté est marqué ; une écriture ultérieure dans un octet marqué compte comme un
événement SMC (W^X) : le rapport affiche « self-modifying WRAM code: N writes… (first at pc $…) »,
en plus du compteur de variantes polymorphes de l'archive. Un octet réécrit puis ré-exécuté compte à
nouveau. HRAM/VRAM ne sont pas suivis ; les autres plateformes n'ont pas encore ce compteur. Test
`explorer` (fixture `smc`).

## Divergence TAS Gambatte : état au 0.174.0 (observations de l'outil)

Film `dadinfinitum-supermarioland2.bk2`, comparé à `libgambatte` de BizHawk (callback de trace de registres :
cycle, PC, SP, A, B, C, D, E, F, H, L) :

- **Image 32 150 (note de 0.145.0) : ne se reproduit plus.** Les 2 957 instructions de l'image concordent sur PC,
  A, BC, DE, HL et SP ; la WRAM concorde aux images 32 140, 32 151 et 32 160. La divergence `jr c` sur `$A8EF`
  décrite plus haut vient d'états antérieurs du moteur (corrigés depuis) ou d'un mauvais alignement des flux.
- **Première divergence de WRAM : image deepeel 41 775 (BizHawk 42 109).** À 42 108 la WRAM est identique ; à
  42 109, 734 octets diffèrent : la référence a rempli `$C000…` de `$36` (tampon vidé) là où deepeel garde encore
  d'anciennes données. C'est une routine de remplissage qui s'exécute une image plus tôt (ou plus tard) côté
  référence, cohérent avec l'extinction du LCD de la référence à l'image 41 870 vs 51 251 chez deepeel :
  un écart de phase image/vblank pendant une période LCD éteint, pas une erreur de CPU. Non élucidé.
- Diagnostic : la trace `DEEPEEL_TAS_TRACEFRAME` est préfixée `<variante>.<machine>` pour isoler le flux du film
  des autres machines de l'exploration (le fichier mélange sinon plusieurs machines).

## 0.176.0 (J10 : chunk `dpIx`)

Le PNG de carte GB porte un chunk privé `dpIx` (JSON) : pour chaque site de code qui lit la ROM comme donnée
(table lock-free de 2048 sites, débordement compté dans `dropped`), l'index ROM du site, la plage d'index ROM lue
(`kmin`…`kmax`) et le nombre de lectures. C'est une observation par site : aucune base ni aucun pas n'est inféré
(les `DpIndexed` complets de COUVERTURE §5 — base+index, `idx_max`, déclaration `index-inference` — restent à faire).
`deepeel mapx --chunk dpIx` l'exporte.

## 0.180.0 (`--mapwin` : l'écran de jeu à côté de la carte)

Avec `--play` et un film `--tas`, `--mapwin` affiche aussi l'écran de la Game Boy (160×144 en ×2, quatre nuances) à droite
de la carte, avec le nom du film et sa position (film i/n, image/total). L'écran se rafraîchit environ quatre fois par
seconde, la carte environ une fois par seconde. Sans film, la carte seule. Une exploration peut être arrêtée (SIGINT) et
reprise avec `--state-dir D --resume` : la fenêtre se rouvre avec la même option.

### Observation TAS SML2 : WRAM identique, HRAM différente (image 41774 deepeel / 42108 référence)

Dump complet à l'image 41774 côté deepeel et 42108 côté BizHawk/gambatte (décalage de 334 images) : les 8 Kio de WRAM
sont **identiques octet pour octet**, mais 22 octets de HRAM diffèrent (compteurs et état temporaire : `$FF97`, `$FF99`,
`$FFB7-$FFB9`, `$FFC0-$FFCE`, `$FFF0`, `$FFFF`), ainsi que la RAM de cartouche (782 à 7 387 octets par banque). Le
hash de WRAM[:$F00] reste constant des deux côtés sur des dizaines de milliers d'images (attente) : le décalage de 334
images est donc ambigu, et la divergence observée tient à la sortie de cette attente (référence à l'image 42109, en plein
remplissage `$039E-$03A2` ; deepeel reste en `pc=$0300` jusqu'à l'image 51252). Observation de l'outil, cause non
établie : il faut tracer ce qui fait sortir la référence de l'attente (état de `IE/IF/$FFFF`, DIV/timer, HRAM).

## 0.181.1 (profil VBA 1.7.2 : RES/SET b,(HL))

La table de cycles du cœur V7 de VBA (`gbCyclesCB`) facture `RES`/`SET b,(HL)` 3 cycles machine au lieu de 4 ; le
cœur V8 l'a corrigé. Le profil VBA 1.7.2 (`gbl_sync_vba_off_clock == 2`, `cmake/m0boy-tas-compat.patch`) reproduit
maintenant ce défaut, comme le reste de la table. Aucun effet visible sur le film Zelda
`bobmario511-zeldagb-playaround.vbm` : les images de la trame 1800 à 4500 sont identiques avant et après.

**Film Zelda, état de l'observation** : après « Shield back! », Link arrive sur la plage, reste presque immobile
contre un mur (trames ~2300–3400) puis change d'écran sans jamais prendre l'épée (emplacement A vide). Les
versions 0.25.0 et 0.181.1 rejouent la même chose, donc ce n'est pas une régression ; l'origine (désynchronisation
du cœur V7, ou film qui joue vraiment ainsi) n'est **pas établie** faute d'un VBA 1.7.2 de référence compilé
sans affichage (l'arbre `vba-rerecording` n'a pas le script de construction Unix, la maquette précédente était
temporaire). Prochaine étape : reconstruire cette référence et comparer les hachages de WRAM par trame.

## 0.181.2 (`--mapwin` : repeinture incrémentale)

La fenêtre `--mapwin` garde les classes déjà peintes et ne repeint, à chaque rafraîchissement, que les octets dont la
classe a changé (le tampon RVB persiste). `dp_map_build` recalcule encore la carte entière toutes les ~1 s : le calcul
incrémental de la carte elle-même (bitmap de pages sales) reste à faire.

### Film Zelda contre les cores libretro (observation, sans changement de code)

Rejeu des entrées de `bobmario511-zeldagb-playaround.vbm` (ROM USA/Europe rév. 0, somme `47B7` recalculée = celle du
film) dans `gambatte_libretro` et `sameboy_libretro` (une trame de film par `retro_run`, sans boot ROM) : à la trame 1800
Gambatte est encore à la saisie du nom, SameBoy à l'écran-titre puis à la saisie, alors que deepeel (profil VBA 1.7.2)
est dans la maison après « Shield back! ». Aucun des deux cores précis ne suit ce film : il dépend de la temporisation
de VBA 1.7.2 (démarrage, introduction), donc ce test ne départage pas « désynchronisation de deepeel » et « film qui
joue vraiment ainsi ». Seul un VBA 1.7.2 de référence le ferait.

## 0.182.0 (`deepeel bh` : référence BizHawk libgambatte ; correctif du LogKey BK2)

**Correctif (le film `mugg_masterjun` n'était pas joué correctement depuis la 0.3.0).** Les BK2 de BizHawk 2.x
écrivent le `LogKey` « `#P1 Up|P1 Down|…` ». Le chargeur coupait aussi sur l'espace : « P1 » devenait une touche à part
et les caractères de chaque trame étaient décalés (812 trames « appuyées » au lieu de 1 220 sur ce film). Le
découpage se fait maintenant sur `|` seul, le préfixe `P<n> ` est retiré. Test : `tas_logkey` (échoue sans le
correctif). Les films au `LogKey` sans préfixe (par exemple `dadinfinitum`) n'étaient pas touchés. Tout résultat
obtenu avec un BK2 à préfixe `P1` avant cette version est à refaire.

**`deepeel bh LIBGAMBATTE ROM --tas FILE`.** Rejoue un film sur le `libgambatte.so` de BizHawk
(`BizHawk/Assets/dll/`), chargé par `dlopen` (jamais copié dans le dépôt). L'API C de cette bibliothèque porte les
rappels d'exécution, de lecture/écriture et de CD-logger : c'est un moteur indépendant de m0boy. Sorties :
`--cov` (drapeaux par octet de ROM : 1 opcode, 2 opérande, 4 donnée), `--ranges` (plages exécutées `banque:adresse`),
`--ppm`, `--shot-every N PREFIXE`, `--bios`. Observation (SML2, `mugg_masterjun`, 2 752 trames, sans boot ROM,
d'après l'outil) : 15 148 octets de ROM exécutés dont 7 894 opcodes. Limite : ce film a été enregistré avec le cœur
GBHawk (`Core GBHawk` dans l'en-tête), pas avec Gambatte ; Gambatte le suit sans garantie d'exactitude trame à trame.

## 0.182.1 — film GBHawk : profil de boot DMG, trace de registres

- Un BK2 déclarant `Core GBHawk` avec boot ROM DMG reçoit le même alignement de trame que Gambatte
  (334 trames de boot retirées). Avant, le film `mugg_masterjun` (SML2) partait avec 334 trames de décalage.
- `DEEPEEL_TAS_REGS=<fichier>` : une ligne `trame pc sp a bc de hl` par vblank du film (worker TAS).
- Comparaison avec la trace GBHawk (`tools/gbhawk_ref`, 2 752 trames) — observation de l'outil, non concluante :
  à décalage 333 le SP coïncide sur de longues plages (p. ex. trames 531–1186) avec des écarts isolés ; les
  captures d'écran coïncident parfois (trame 450 : 0 pixel de différence) et divergent ailleurs. L'échantillonnage
  du registre au vblank dépend de la phase exacte du cycle : la première divergence réelle n'est pas établie.

## J11/J12 : adaptateur gambatte niveau B (exécuté)

`tools/gambatte_trace.patch` (observation/forçage des 16 conditionnels de `cpu.cpp`, gambatte-core de
pokemon-speedrunning) et `tools/gambatte_lr.cpp` (adaptateur `DpLrTraceApi` en processus, démarrage `NO_BIOS`)
ont été exécutés sur les fixtures de `test_lr_parity` avec le pilote de fourches `dp_lr_explore` (observations de
l'outil). Un pas = un `runFor` d'un échantillon ; sur HALT l'horloge avance (borne ~4 trames) jusqu'au réveil ; le
prefetch du HALT n'est pas compté comme exécution. Débuts d'opcode ≥ $0100, gambatte contre m0boy :
`branch` 20/19, `loop` 3/2, `copy1` 13/12, `copyx` 14/13, `unreach` 5/4, `pal` 5/4, `jumptable` 17/16,
`nsdata` 28/27, `vblank` 28/27, `probes` 12/11 : l'écart constant de 1 est le `nop` en $0100, exécuté par gambatte
(PC initial $0100) et non compté par le parité m0boy. `irq` : 32 431 débuts, et ce n'est pas un défaut de l'adaptateur : gambatte émet de vrais VBlank, donc le HALT en
$0158 se réveille, le gestionnaire revient en $0159 et la traîne de `nop` du remplissage s'exécute jusqu'à la fin de
la ROM (le parité m0boy ne la voit pas : pas de second VBlank, et il exclut le remplissage par `DP_SF_PAD`). Fourches de gambatte :
`branch` 6, `copy1` 4, `jumptable` 2.
`rom_index` suit les banques (`GB::dpRomIndex` ajouté au patch) : sur `mbc5` et `closure` les débuts de banque 2/3
sortent à $8000/$C000, l'index compact de l'explorateur. La valeur lue est transmise (`GB::dpPeek`, sans effet de bord, ROM/WRAM/HRAM seulement ; 0 ailleurs, et 0 pour les écritures). Test : `lr_gambatte_parity` (ctest) compare les décomptes de débuts d'opcode ci-dessus ; il se saute (code 77) sans
`DEEPEEL_GAMBATTE_LR` (binaire produit par `tools/gambatte_lr_build.sh DIR`, qui clone le cœur et applique le patch).
Les callbacks `dma` (OAM DMA par $FF46, HDMA/GDMA à `Memory::dma`) et `bank` (`setRombank0`/`setRombank`) sont branchés
(`dp_trace.h` dans le patch) : `fix_dma` voit 1 copie, `mbc5` 3 bascules, `closure` 16 ; `fix_hdma` en voit 1 avec `GLR_CGB=1`
(cause du cas précédent : l'en-tête de la fixture sans drapeau CGB mettait le cœur en compatibilité DMG, où le HDMA est
désactivé ; l'adaptateur pose alors le drapeau dans sa copie de la ROM). Le callback `bank` signale aussi VBK (fenêtre 2) et SVBK (fenêtre 3), observés
seulement en mode CGB (fixture `fix_cgbbank`, 2 changements ; m0boy, DMG, n'en voit aucun). Limites : pas de parité de copies/banques contre
m0boy, seulement des décomptes. J11/J12 restent donc ◐.

## 0.187.3 — rapport du niveau B : copies matérielles et bascules de banque

`dp_lr_explore` branche enfin les observateurs `dma` et `bank` : le rapport
`--libretro` affiche « hardware copies seen » et les bascules par fenêtre
(rom0/romx/vram/wram). Sur gambatte en mode CGB : `fix_dma` 1 copie, `fix_hdma`
1 copie, `fix_cgbbank` vram 1 / wram 1, `mbc5` romx 3. Observations de l'outil,
cumulées sur tous les chemins ; ce ne sont pas encore des enregistrements
typés dans l'archive de copies. m0boy reste DMG-only par conception (Gamebuino
Meta, 32 Ko de RAM) : un éventuel CGB dans m0boy devra être une option de
compilation qui laisse la cible DMG inchangée.

## J11/J12 : parité de la séquence de banques ROM

Sur `fix_mbc5`, la séquence de banques de la fenêtre ROMX vue par gambatte (après la banque initiale 1 posée au chargement)
est `2 3`, celle que `explore` consigne pour m0boy (`romN 0 -> 2`, `romN 2 -> 3`). Épinglé côté gambatte dans
`lr_gambatte_parity`, côté m0boy par `test_explorer`. Fixture `fix_mbc1m1` ajoutée (voir « Écart MBC1 mode 1 »).

## J13 : campagne sur ROMs réelles, GB (observations de l'outil)

Binaire 0.187.5, `--jobs 4 --time-limit 240`, ROMs de `m0boy/roms` (hors dépôt), machine concrète DMG, RAM à zéro,
registres événementiels statiques. Ce sont des observations de l'outil, pas des mesures de matériel ; les trois runs
s'arrêtent au mur de temps, donc ce sont des bornes basses de couverture, pas des fermetures.

| ROM | pas | chemins | forks (branche / irq / touche / p1) | sections | exécution hors ROM (rattachée à une copie ROM) | résidu inconnu |
|---|---|---|---|---|---|---|
| Super Mario Land 2 | 80,0 M | 12 080 | 214 628 (10 866 / 3 / 201 263 / 2 496) | 8 773 | 1 162 167 (2 109) | 65 333 o en 2 790 plages |
| Tetris DX (mode compat. DMG) | 160,0 M | 83 330 | 287 050 (9 959 / 443 / 273 400 / 3 248) | 7 621 | 18 787 660 (278 972) | 58 313 o en 1 983 plages |
| Pokémon Jaune (mode DMG) | 500,8 M | 40 848 | 119 527 (20 431 / 73 / 95 823 / 3 200) | 17 026 | 27 025 048 (194 231) | 149 263 o en 2 159 plages |

Saturations déclarées, jamais silencieuses : 4 / 8 / 26 murs de pas, 201 348 / 193 540 / 61 870 débordements de file,
18,5 M / 14,9 M / 67,5 M forks plafonnés par site. Les trois ROMs sont donc loin d'être épuisées.

Limites : m0boy est DMG-only, donc Tetris DX et Pokémon Jaune sont explorés dans leur mode de compatibilité DMG
(pas de VBK/SVBK/HDMA réels) ; le niveau B gambatte, borné par défaut, sature très tôt sur ces deux ROMs
(884 / 385 pas). Cette campagne a révélé les courses de données de `--jobs` corrigées en 0.187.5.
Reste pour J13 : MD, NES, PCE, MSX sur ROMs réelles, et l'audit complet de la matrice §2.1.

## Écart MBC1 mode 1 : fenêtre ROM0 (J11/J12, trouvé par fixture)

`fix_mbc1m1` (1 Mio, MBC1) écrit `$6000=1` (mode 1) puis `$4000=1` : la fenêtre ROM0 (`$0000-$3FFF`) affiche alors la
banque `$20` et ROMX la banque `$21`. Observation de gambatte (`lr_gambatte_parity`, assertion fenêtre ROM0 = 32) :
conforme. Observation de m0boy/deepeel : les écritures `MODE` et `RAMB` sont vues (2 chacune) mais l'exécution reste
dans la banque 0 (13 octets de code en banque 0, 2 sections) : **le remappage de la fenêtre ROM0 n'est pas modélisé**,
donc le code placé en banque `$20/$40/$60` d'une grosse ROM MBC1 est mal attribué. Écart réel, non corrigé : la
correction touche le runtime généré de m0boy (hors de ce dépôt). Le test ne fige pas le comportement fautif de m0boy.

**Corrigé en 0.187.7.** m0boy : `gbl_core.c` remappe `gbl_rmap[0..3]` sous garde `GBL_MBC == 1 && !GBL_ROM_STREAM &&
GBL_ROM_BANKS > 32` (aucun coût pour les cibles de petite ROM) et expose `gbl_rom0_bank` (variable séparée : `gbl_cpu_t`
et les fichiers d'état sont inchangés). deepeel : `dp_gbl_bank_of()` remplace `pc < 0x4000 ? 0 : rom_bank` aux sites
vivants (attribution d'exécution, cibles de fourche, voies de session, flux d'appel, lectures de copie). Test
contractuel `mbc1m1` dans `test_explorer` (code avant le basculement en banque 0, après en banque `$20`).
Reste : les sites qui lisent une image d'état différée (`explorer.c` graines, `frontier_disk.c`) supposent encore la
banque 0 pour `pc < $4000` ; ils n'affectent que la priorité/dédup des graines différées d'une ROM MBC1 ≥ 1 Mio.

## 0.187.9 — état du décodeur SGB porté par les images de fourche

Le décodeur de paquets SGB (`sgb_bit`, `sgb_buf`, écritures sur `$FF00`) vit dans l'explorateur, pas dans la machine :
une fourche prise en plein paquet repartait avec un décodeur au repos. Chaque image d'état porte désormais un
trailer de 24 octets (magic `SGB1`, bit courant, 16 octets) écrit par `ex_save` et relu par `ex_load` (`explorer.c`) ;
`ex->sb = ex->mb + 24`, le hash de dédup ne couvre que la partie machine (`ex->mb`). Une image sans trailer valide
(autres chemins d'écriture) se lit « décodeur au repos ». Les fichiers spool/lot existants sont refusés (taille
d'image différente) : ils se relancent à neuf. Test `explorer` : aller-retour mi-paquet et image sans trailer.
Non fait : rendu bordure/palettes SGB et typage associé.

## 0.191.0 : GB S4, base de table dans DE/BC (2026-11-04)

- Le `jp hl` exécuté reconnaît aussi `ld de,nn` / `ld bc,nn` suivi d'un `add hl,de` / `add hl,bc`
  exécuté avant le saut ; un `ld hl,nn` proche qui ne donne aucune entrée n'arrête plus la recherche
  (le motif `ld hl,0 ; add hl,de` ne cachait la vraie base que dans l'ancienne version).
- Fixture `fix_jptable_de`, test `gb_jp_table_de` (échoue sans le correctif, vérifié).
- Limite : la fenêtre reste de 24 octets de code droit, l'index n'est pas évalué (toutes les
  entrées, ≤ 64, sont prises) ; une base calculée par arithmétique autre que `add hl,rr` n'est pas suivie.

## 0.201.0 : `gbconform`, tableau de passage de m0boy sur les ROMs de test (2026-11-04)

- Nouvel outil d'observation `tests/gbconform.c` (cible `gbconform`, hors `ctest`) : exécute des ROMs de test GB
  sur le cœur m0boy tel que deepeel le pilote et décide par protocole (registres Mooneye, texte série ou RAM de
  cartouche Blargg, `$FF82` gbmicrotest).
- Résultats consignés dans `m0boy/docs/GB_CONFORMANCE.fr.md` (observations de l'outil sur un cœur DMG sans boot ROM) :
  948 ROMs à protocole machine, 430 passent, 291 échouent, 227 sans verdict ; Mooneye 31/115, gbmicrotest 354/513,
  Blargg 20/58 (cpu_instrs individuels tous passés). Gambatte, mealybug et acid2 attendent une comparaison de captures.

## 0.203.0 : GB S6, tables de flux inter-banques (2026-11-04)

- Le rejeu de décodeurs ne se limitait qu'aux tables de pointeurs de 2 octets dont les flux sont dans la **même banque**.
  Il reconnaît maintenant les tables à entrées de 3 octets (banque, ptr) ou (ptr, banque) : les départs observés
  gardent leur banque, deux entrées à pas 3 situent la table, qui est étendue dans les deux sens (banque valide,
  pointeur en $4000-$7FFF), puis chaque entrée est rejouée en sélectionnant la banque par une écriture mapper
  ($2000) avant l'appel. Fixture `fix_streams_bank` : le flux de la banque 3, jamais appelé par la ROM, est lu.
  Rapport `stream replay (S6)` : 1 table, 1 candidat (0 sans le correctif).
- Limite restante : tables à stride ≠ 3, banque codée ailleurs que dans l'entrée (octet séparé), registre de banque autre que $2000.

## 0.218.0 : GB, phase PPU du profil GBHawk (lecture LY exacte)

Complément au profil GBHawk de 0.217.0 : le dernier écart trace contre trace était la
phase de ligne PPU à $0100. GBHawk gèle son compteur de ligne pendant le boot (LCD off)
et la ligne 153 de sa trame remise à zéro du compteur `LY` au cycle 6 en sautant la
frontière suivante (`GB_PPU.cs`), donc son front LY 0→1 tombe 912 cycles après la
frontière de la ligne 153. Mesure sur SML2 (`tools/gbhawk_ref` étendu d'une colonne LY
et d'un journal des écritures $FF40/$FF50) : frontières de ligne 153 à $0100−405 et
0→1 à $0100+507 ; m0boy démarre sa ligne à $0100 (front à $0100+456), d'où les îles
±52 cycles des boucles d'attente `LY==0x94` et la dérive −64 cycles.

- Nouveau knob `gbl_sync_ppu_phase` (patch tas-compat, gbl.h) : cycles de la ligne 153
  écoulés à $0100 ; le profil GBHawk pose 405 et la machine appelle
  `gbl_ppu_phase_apply()` juste après le chargement de l'état initial (`DpGblApi`
  gagne le pointeur ; deepeel l'appelle dans le chemin TAS GBHawk). Le wrap 153→0 de
  m0boy tombe alors sur la frontière sautée de GBHawk et son front 0→1 sur le sien :
  les lectures LY coïncident cycle par cycle (200 000 instructions comparées, écart 0).
- Environnement : `DEEPEEL_TAS_PPUPHASE` (défaut 405). Le délai manette reste 14 481
  (fenêtre mesurée 14 470..14 550) et la phase DIV $FE4D.
- WRAM par trame : 2 406 des 2 418 trames du film identiques (m0 trame f = GBHawk
  trame f+333). Écarts : trames 1-4 (boot) et 520-526 — la transition intro→titre écrit
  la WRAM en continu et les deux côtés l'échantillonnent à ~51 235 cycles d'écart dans
  la trame (m0 au bord vblank, GBHawk au budget FrameAdvance) : états intermédiaires
  différents, point final identique (trames 527-2418 toutes conformes). Artefact
  d'échantillonnage, pas une divergence de jeu.

Observation de l'outil sur ROM réelle, pas une mesure matérielle. Reste ouvert : une
lecture LY de m0boy en dehors du profil (matériel) n'est pas remise en cause — le knob
ne touche que la machine TAS.

## 0.248.0 — S3 GB : provenance de BC et DE

`dp_provenance` (GB) suit désormais BC et DE comme paires entières à côté de HL (`ld rr,nn`, `inc/dec rr`,
`ld a,(de|bc)` sur un octet de ROM prouvable, `ld a,b|c|d|e`, `ld h,d|b`, `ld l,e|c`). Seules les instructions connues
pour ne pas toucher B/C/D/E conservent les paires ; toute autre les oublie (jamais de valeur périmée). La clé des états
visités mélange BC/DE (une collision ne fait qu'élaguer). Test `gb_prov_de` (fixture `fix_provde`) : avant, 0 cible
`jp hl` prouvée ; après, 1 cible et 2 octets de données statiques (témoin négatif vérifié).

## 0.249.43 : coupure de tranche au milieu d'une instruction (2026-11-05)

- **Bug** : le vblank se déclenche dans la synchronisation PPU d'une lecture de registre (`ldh a,[$41]`,
  boucle d'attente du mode STAT). Une coupure de fin de tranche (`DP_CUT_SEGEND`, `run_epoch`) faite à cet
  endroit laissait `pc` après l'opcode ; à la reprise, l'opérande était exécuté comme un opcode
  (`$41` = `ld b,c`) et la pile recevait une adresse de retour décalée d'un octet. Le jeu partait en exécution
  hors ROM. Cas observé : Super Mario Land 2, film `dadinfinitum` (enregistré sur Gambatte), blocage vers
  la frame 41 750 (écran noir jusqu'à la fin).
- **Correctif** (`src/mach/m0boy.c`) : pendant le hook vblank, `SEGEND` est différé jusqu'au début de
  l'instruction suivante (`cut_pending`, pris dans `dp_gbl_hook_trace`) ; `QUIT` et le chien de garde de
  halt restent immédiats.
- **Vérification** (observation de l'outil) : sur le film complet (74 317 frames), le hash de la WRAM de
  deepeel est identique à celui de libgambatte (`deepeel bh`) à 74 316 frames sur 74 317 (seule la
  frame 2, pendant le démarrage, diffère). Les 174 tests passent (`lr_gambatte_parity` ignoré).
- Outils de diagnostic ajoutés : `deepeel bh … --dump FICHIER` (hash WRAM, registres et octets de pile par
  frame), `DEEPEEL_DEBUG_WATCHWR=lo-hi` (écritures sur une plage), et la trace `DEEPEEL_TAS_TRACEFRAME`
  affiche cycles, IME, IF et le haut de pile. GBHawk n'est pas exécutable ici (pas de BIOS DMG, `gbh.dll`
  non construit) : la référence est libgambatte, qui a enregistré ce film.

## 0.249.47 : mappers approchés (HuC1, HuC3, Pocket Camera, MBC6, MBC7) (2026-11-05)

Sur le romset de 1 659 ROMs, 15 portaient un mapper sans variante compilée (HuC1 ×10, Pocket Camera ×3, HuC3,
TAMA5) et étaient écartées comme `unsupported` sans aucune couverture. `dp_mach_pick_variant` leur
associe désormais une variante dont le banking ROM est compatible : HuC1 → MBC1 ; HuC3, Pocket Camera, MBC6
et MBC7 → MBC5. `dp_mach_mapper_note` émet un avertissement sur stderr : les extras de la cartouche
(port infrarouge, capteur, horloge, accéléromètre, EEPROM, seconde fenêtre MBC6) ne sont **pas** modélisés,
donc la couverture de ces ROMs est une observation sous approximation, pas une mesure du matériel.
Toujours non supportés : TAMA5 et MMM01 (registres par quartets / banque 0 mobile).
Écart restant du matériel : CGB non modélisé (seulement 8 ROMs « CGB enhanced » dans ce romset, aucune
CGB-only), RTC MBC3, liaison série, valeurs de LY/STAT/DIV/TIMA non fourchées. Essai : Nectaris GB (HuC1)
est maintenant exploré (`--redo` du batch pour les 15 ROMs).

## 0.249.51 — reprise du spool sans balayage complet

`--resume` vérifiait les enregistrements du spool depuis l'offset 0 : sur un spool de 53 Go (≈243 millions
d'enregistrements, état SML2 sans limite) cela relit tout le fichier à ≈150 Mo/s avant de démarrer (≈6 min,
observation). Le fichier curseur `<spool>.rd` contient déjà `wr` du dernier flush, une frontière
d'enregistrement : le contrôle des enregistrements entiers part maintenant de là et ne parcourt que la
queue écrite après. Sans curseur valide, le balayage complet reste le repli.

### Arbre sur disque (0.249.52)

L'arbre est maintenant stocké en blocs de 65 536 choix. Tout bloc plein (sauf le premier) est écrit dans
`<state>/tree.spill` et sa RAM libérée ; ses choix encore ouverts restent dans une table (`pin`). La RAM ne porte
plus que la frontière, quelle que soit la taille de l'arbre. (Première version « bloc entièrement fermé » :
inopérante, les 91 372 choix ouverts du `tree.bin` SML2 sont répartis dans les 4 300 blocs.) L'enregistrement
de `tree.bin` passe par un fichier temporaire renommé. Le rechargement de `tree.bin` fait de même bloc par bloc (le `tree.bin` SML2 de
282 millions de choix, 5,6 Go, se recharge sans les 5,6 Go de RAM). Le format de `tree.bin` est inchangé :
les anciens fichiers se lisent. Avant ce changement la croissance de l'arbre (20 octets par choix, sans plafond
ni repli disque) était la principale consommation de RAM d'une exploration longue. Un `tree.bin` illisible reste
mis de côté (`tree.bin.prev`) avec un message au lieu d'être écrasé.

### Diagnostic mémoire (0.249.53)

`kill -USR1 <pid>` d'un `deepeel explore` en cours écrit sur stderr la taille de chaque structure en RAM :
malloc total, file, pool partagé (images), différés, ensemble de dédup exact, arbre (blocs résidents, choix
épinglés). Sert à savoir ce qui grossit sans arrêter le run (gdb est bloqué par ptrace_scope).

### File d'exploration bornée en octets (0.249.54)

Mesuré par `kill -USR1` sur SML2 (reprise, `--queue 60000`, `--jobs 8`) : file en RAM = 239 999 états de
25 193 octets = 5,9 Go, soit 4 × `--queue` (croissance adaptative `queue_max`, qui n'était freinée que par
`--mem-cap`, absent). La file est maintenant bornée aussi en octets : `--queue-mem MB` (défaut 1536). Au-delà,
les états vont dans le spool disque (jamais jetés) et reviennent quand la RAM le permet.

### Écriture du spool en parallèle (0.249.55)

Mesuré par `perf record` sur le drain parallèle de SML2 (`--jobs 15`) : 3 threads sur 13 actifs, les autres
en attente de verrou, et plus de la moitié des échantillons dans `deflate`. Chaque état déversé était
compressé deux fois, la seconde (delta XOR contre l'image clé) **sous le verrou du spool** : tous les workers
passaient par un seul compresseur. Le delta est maintenant calculé hors verrou sur une copie de la clé (une clé
périmée reste valide : les clés ne sont jamais effacées du fichier). Le format du spool est inchangé.

### Drain en profondeur et arrêt dans un chemin (0.249.56)

Mesuré sur SML2 (`--unbounded --jobs 15`) : le spool grossissait de 0,8 Go par minute sans fin (76 Go). Cause :
le pool partagé dépilait le plus ancien (parcours en largeur, frontière = une couche entière de l'espace
d'états) et `spool_feed` le remplissait de vieux enregistrements à chaque pas, repoussant les fourches neuves
sur le disque. Avec `cfg.dfs` (recherche totale), le pool dépile maintenant le plus récent (frontière = pile,
profondeur × fan-out) et le spool n'est plus qu'une réserve, rechargée jusqu'à un plancher de 256 états quand
le pool se vide.

Autre mesure : SIGINT n'était testé qu'entre deux pas d'exploration, jamais dans un chemin ; sans mur de pas
(`--unbounded`), un chemin qui pousse des fourches sans fin ne s'arrêtait plus (arrêt > 30 min, disque qui se
remplit). Tous les 1024 pas, un chemin voit l'interruption et reste en attente comme continuation, comme au
mur de pas : l'arrêt est prompt et ne perd rien.

### SIGINT pendant la recherche totale (0.249.57)

Cause trouvée du « SIGINT sans effet » : avec `--play`, `sessions.c` installe un gestionnaire coopératif qui
ne touche que les sessions de jeu, et il n'était jamais remplacé après la phase de jeu. Pendant le drain, le
signal n'atteignait donc jamais `dp_explore_interrupt` (runs de 30 min à 3 h sans arrêt, disque plein). Le
gestionnaire de l'explorateur est réinstallé à l'entrée de la recherche totale ; en plus, une demande d'arrêt
est honorée avant d'ouvrir un nouveau chemin et à l'intérieur d'un long chemin. Mesure sur un état neuf :
arrêt et rapport en 28 s. Les workers du drain s'adaptent aussi à la RAM libre (mise en pause par palier de
400 Mo sous 4 Go), et les continuations de chemin retournent dans le pool avant le spool.

### Élagage par destination sous --unbounded (0.249.58)

Cause de l'explosion du spool (5,8 Go en 10 min) : (1) les forks de branchement dont les deux côtés sont
déjà exécutés étaient *différés* au lieu d'être jetés, donc tous envoyés au disque (plafond infini) ;
(2) les forks d'événements (LY, STAT, DIV, TIMA, série), de port P1 et de touches n'avaient aucun plafond
sous `--unbounded` : chaque lecture dans une boucle d'attente relançait jusqu'à 12 variantes.
Les valeurs testées viennent de constantes écrites en dur au site (plus la constante du `cp` qui suit) :
un tour par (site, registre, constante) suffit. Sous `--unbounded`, un fork « deux côtés couverts » est
jeté (compté en `defer_final`), et les forks événement/P1/touches font un seul tour par site.
`--nocredit-cut N` ferme un chemin sans nouveau crédit depuis N pas (20000 par défaut en `--unbounded`).
Observation de l'outil sur SML2, état neuf, 20 min : RAM ~480 Mo, spool 325 Mo (au lieu de 5,8 Go),
inconnu 52 064 octets (74 355 avant).

### tree.bin v2 : seuls les choix ouverts (0.249.59)

Le `tree.bin` v1 stockait les 322 M de choix (6 Go) ; sa lecture réécrivait ces 6 Go dans `tree.spill`, et chaque
sauvegarde en écrivait 6 de plus. Sur le disque ntfs3 (écritures ~14 Mo/s, pas de fichier creux : un écrit à
6 Go de décalage alloue 6 Go de zéros) cela faisait ~7 min par chargement. Les lectures, elles, vont à 200-370 Mo/s.
Un choix fermé n'est plus jamais lu (son issue est dans les compteurs de l'en-tête, sa profondeur ne sert qu'à ses
enfants, tous issus de choix ouverts) : la v2 n'écrit que les choix ouverts et les compteurs. Mesure sur l'état
neuf : 358 Mo → 3,4 Mo, rechargé avec les mêmes compteurs. Une v1 se lit encore, compactée à la volée sans écrire
le spill, puis la prochaine sauvegarde est en v2. Le spill est indexé par un numéro de bloc relatif (`spill_skip`).

### Classe `probable-data` (0.249.60)

Les plus grosses plages inconnues de SML2 (20:64bc, 23:7820, 21:7203, 21:781d, 18:7401, 9:6da6) sont des données :
décodées en SM83 elles donnent ~4 % d'opcodes illégaux (le taux d'octets aléatoires), et 32-52 % de leurs octets sont des
octets de tramage (`aa/ab/ba/ee…`, ~5 % attendus au hasard). Les octets « code-forcé/statique » qui les bordent sont
du même type. La carte reçoit donc une classe `probable-data` (vert pâle, « incertain ») : une plage inconnue d'au moins
32 octets dont le score moyen d'un modèle de bigrammes d'octets, appris sur les octets que ce run a *observés* (code
naturel contre données lues/copiées/statiques/tables), atteint 0,5 nat/octet. Elle est signalée à part dans le résumé
(« data includes X% probable »), jamais réinjectée dans la fermeture et jamais mémorisée en sticky (recalculée à chaque
construction). Validation croisée par banques sur SML2 : 0,2 % des fenêtres de code observé sont jugées données, 85-92 %
des fenêtres de données observées le sont (fenêtres de 32-128 octets). Hors échantillon, avec l'ancienne carte
(`map.92.png`) : sur 20 639 octets prédits, aucun n'est devenu du code *naturel* ; ils sont devenus `code-static`
(3 763), `code-forced` (1 093), donnée (3 594) ou sont restés inconnus (12 178) : la passe statique produit du faux code
sur ces zones. Observation de l'outil : inconnu de SML2 21 937 → 10 261 octets sur une copie de l'état.

Pistes mesurées et **non retenues** : (a) « inconnu entre une donnée et un remplissage = donnée » est réfutée par les
classes observées (12 plages sur 12 dans cette situation sont du code) ; les 314 franges de remplissage ne sont pas du
remplissage (0-50 % de 00/FF) mais des tuiles, les courtes (< 32 octets, ~2,2 Ko) restent inconnues ; (b) l'amorçage
statique par tables de pointeurs (suites de ≥ 4 mots dont la moitié vise du code exécuté) ne donne que 23 racines à
décodage propre sur SML2, dont une seule au début d'une plage inconnue : rendement trop faible pour le coût.

## Segments aléatoires depuis les checkpoints TAS (0.249.61)

Par défaut, une session en touches aléatoires sur deux repart d'un snapshot TAS
(le moins déjà tiré) et joue un segment long : au moins `--tas-rng-frames`
images, prolongé tant qu'il découvre, terminé après `--tas-rng-frames` images
sans découverte : chaque
graine du run quasi parfait reçoit ainsi de nombreuses explorations aléatoires de
son voisinage. Réglages : `--tas-rng-share N` (1 départ sur N, défaut 1),
`--tas-rng-frames N` (défaut 2000), `--no-tas-rng` pour revenir à l'ancien
comportement. Les snapshots restent aussi des graines de fourches. Non mesuré sur
ROM réelle à ce stade : à comparer à temps égal (inconnu avant/après).

### 0.249.62 : snapshots TAS toutes les 5 s, plusieurs segments par snapshot, fenêtre `--mapwin` adaptée à l'écran

- `--tas-ckpt-secs` passe à 5 (défaut), `--tas-ckpt-max` à 4096. Chaque snapshot reçoit `--tas-rng-per` (8) segments
  aléatoires longs avant que les segments normaux reprennent (`--tas-rng-share` défaut 1).
- Mesure (SML2, 1 run chacun, 4 workers, charge machine variable — indicatif, pas une preuve) : inconnu 22 521 octets /
  676 plages sans (`--no-tas-rng`), 20 684 / 578 avec ; mais 1,62 M images jouées contre 1,34 M (confondant).
- `--mapwin` : la disposition suit la zone utilisable de l'écran ; 8 blocs par ligne si ça tient, sinon plus haut
  avant plus large ; `--mapwin N` est un plafond d'échelle.

### 0.249.63 : tous les films, tous rejoués (file d'attente de films)

Prendre tous les films possible est la norme : plus de plafond de 8 films
(`--tas`, `--tas-dir`, jusqu'à 1024). Quand il y a plus de films que de machines,
chaque worker dont le film se termine enchaîne sur le suivant non réclamé
(état d'allumage, profil de synchro propre au film) : « TAS queue: worker N
starts movie k/n ». Un film refusé (autre ROM) est sauté, déjà rapporté ;
la fin de `--tas-solo` attend la file vide. `deepeel tasfetch` lit la
Subs-List du jeu (tous statuts). Test : 20 copies d'un film sur 16 machines,
4 films en file, tous rejoués.

### 0.249.64 : echoRAMFix des VBM, outils de comparaison de replay

- VBM : le bit 6 de l'octet d'options (0x17) à 0 (echoRAMFix désactivé, cas des
  films VBA anciens) met `$E000-$FDFF` en mémoire séparée de la WRAM (knob
  `sync_echo_old`, patch m0boy). Sans effet mesuré sur Zelda LA (dumps identiques).
  `DEEPEEL_TAS_NOECHO=1` l'inhibe.
- `DEEPEEL_TAS_RAW=<fichier>` écrit les 0x2000 octets de WRAM à chaque vblank ;
  `tools/replay_compare.py` les compare à ceux de la référence GBHawk
  (`GBH_RAW`, `GBH_TRACE_FROM/TO` pour la trace d'instructions d'une frame).
- Observation (SML2, film GBHawk) : sur la frame LCD éteint 518/852, les traces
  d'instructions deepeel et GBHawk sont identiques (10 235 instructions, mêmes
  PC et registres, décalage de cycles constant). L'écart de WRAM aux frames
  519..524 n'est donc pas un écart d'exécution mais de phase d'échantillonnage :
  deepeel échantillonne à son vblank, GBHawk à la fin de son chunk de 70 224
  cycles (~14 481 cycles plus tard, le même décalage que `sync_pad_delay`).
  La comparaison de WRAM doit se faire hors des boucles de remplissage ou avec
  ce décalage.

## Fidélité VBM : motif d'allumage VBA-rr (0.249.65)

Un harnais VBA-rr sans tête (hors dépôt, construit à part) rejoue un VBM image
par image et sort la WRAM et les registres. Constats (observations de l'outil) :
- cœur V8 (VBM mineure ≥ 1) : WRAM initiale en motif `$FF`×8 / `$0F`×8 par blocs
  de `$800` alternés, HRAM à `$FF` ; deepeel l'applique désormais ;
- cœur V7 (mineure 0) : WRAM à zéro, aucun motif. Sur Zelda 2076, deepeel colle
  au cœur V7 jusqu'à l'image 23 ; le premier écart restant est `$C13D` (RNG qui
  lit LY), donc une différence de cadence cycle par cycle, à traiter ensuite.

## Fidélité VBM : lecture de LY du cœur VBA 1.7.2 (0.249.66)

Le cœur V7 de VBA-rr applique les cycles d'une instruction au LCD *après*
l'avoir exécutée : une lecture de `$FF44` voit donc l'état du début de
l'instruction. Pour les films VBA à mineure 0, le réglage `sync_ly_lag` (20
cycles, `DEEPEEL_TAS_LYLAG` pour expérimenter) fait lire la ligne de 20 cycles
plus tôt. Sur Zelda LA (film 2076), la première divergence de WRAM contre le
harnais VBA V7 passe de la frame 24 à la frame 43 (observation de l'outil).
Reste ouvert : la divergence de la frame 43 (`$C13D`, RNG), puis l'épée.

### Mise à jour 0.249.67 : lecture de LY au début d'instruction

Le décalage `sync_ly_lag` (profil `vba_old`, VBA V7) devient un décalage signé
appliqué à l'offset de ligne **au début de l'instruction** lectrice
(`gbl_insn_cyc`), défaut −16 T (`DEEPEEL_TAS_LYLAG`). Observation de l'outil
sur Zelda (bobmario2-zeldala.vbm, référence VBA V7 : harnais hors dépôt) : les
42 premières frames sont identiques à la référence (hors HRAM/OAM) ; la frame
43 diverge (RNG $C13D, compteurs $C1xx/$D00x). Un balayage coût de dispatch ×
lag montre que seules les combinaisons (20,−16), (16,0), (8,16) passent la
frame 43 ; aucune ne va au-delà : la cause restante n'est pas encore
localisée (un écart de découpage de frame apparaît dès la 43). Le replay
intégral de Zelda sans désynchro n'est donc **pas** atteint.

### Mise à jour 0.249.68 : entrée du film et dispatch d'IRQ (VBA V7)

- L'entrée de la frame 0 du film est appliquée dès le départ aussi pour les
  cœurs VBA 1.7.2 (le masque de la frame n+1 est alors présenté au vblank n) :
  l'ancien traitement retardait chaque entrée d'une frame (le Start de la
  frame 43 de Zelda était vu une frame trop tard).
- Le dispatch d'interruption ne coûte plus que 16 T au lieu de 20 sur ce
  profil (`DEEPEEL_TAS_IRQTRIM`, défaut 4) ; `sync_ly_lag` repasse à 0.
- Observation de l'outil (Zelda, bobmario2-zeldala.vbm, référence VBA V7) :
  première divergence à la frame 2088 au lieu de 43 ; 3269 des 4921 premières
  frames sont identiques. Les écarts suivants sont de courts décalages d'une
  frame ($C5D0, $D744) puis des différences de $C13D (RNG).

### Mise à jour 0.249.69 : réveil du HALT sur la grille sonore de VBA V7

- VBA 1.7.2 exécute une CPU en HALT par pas bornés par
  `min(gbLcdTicks, gbLcdLYIncrementTicks, soundTicks, timer)`. Le pas sonore
  vaut 24 ticks (96 cycles) : le réveil sur le vblank tombe donc sur une
  grille de 96 cycles (11316 des 11413 entrées vblank en HALT de Zelda sont
  alignées). Le profil V7 reproduit cette grille (`DEEPEEL_TAS_HALTSND`,
  phase en cycles, défaut 32 ; 0 = réveil matériel) ; elle ne s'applique
  qu'aux réveils par vblank LCD allumé (`sync_halt_snd`, `gbl_halt_wait`).
- Cas limite reproduit : quand le flip LY=144 tombe exactement sur la grille,
  `soundTicks` reste collé à 0, le pas suivant n'est plus borné par le son et
  la CPU dort jusqu'à l'incrément de LY suivant (+456 cycles).
- Diagnostic `DEEPEEL_TAS_HRAM` : vidage de la HRAM à chaque vblank.
- Observation de l'outil (Zelda, bobmario2-zeldala.vbm, référence VBA V7) :
  12873 des 13714 frames sont identiques à la référence (4335 avant). Restent
  des écarts isolés (frames 2088, 2090, 3579, 3669, 3765, 6252–9103) et une
  dérive finale à partir de la frame 13278 (sprites des crédits), pas encore
  expliquée. Ce n'est pas une mesure de matériel.

### Mise à jour 0.249.70 : attente d'IRQ VBlank, mode 3 fixe, EI (profil VBA V7)

Trois comportements de VBA-rr V7 reproduits dans le profil `sync_halt_snd` :

- **Attente d'IRQ (`gbInterruptWait`)** : posée à 6 ticks au passage LY=144,
  décrémentée à chaque instruction ; la VBL est servie à la fin de la première
  instruction qui démarre avec l'attente expirée. `EI` l'annule, `RETI` non.
- **Mode 3 de durée fixe** (43 ticks = 172 dots) : pas de pénalité sprite /
  fenêtre / SCX dans ce profil.
- **Écriture STAT** en mode LCD < 2 : lève IF STAT (quirk DMG de VBA).

Observation de l'outil sur le film Zelda `bobmario2-zeldala.vbm` (WRAM
comparée à VBA V7) : 13106 images identiques sur 13714 (12873 en 0.249.69),
première divergence à l'image 24. Cause ouverte : l'IRQ STAT de l'image 23 est
servie par VBA 2 ticks après le pc 476f, par deepeel ~44 cycles plus tard
(phase de la ligne 153 → LY=0 différente). Essai « LY 153→0 à 24 cycles » : sans
effet, retiré. Le replay intégral n'est pas encore sans désynchronisation.

Piste explorée, non retenue (observations de l'outil) : dans VBA V7, la
première ligne après un allumage du LCD dure 1140 ticks (mode 0, LY=0) : le
premier VBlank tombe 17443 ticks après l'écriture LCDC, soit ~4104 cycles de
plus que le matériel. Reproduit dans deepeel (ligne 0 allongée), l'effet fait
diverger plus tôt (première image 10 au lieu de 24 : `$DB97` apparaît une
image trop tôt) — le modèle reste à compléter avant d'être activé. De même,
LY 153→0 à 24 cycles n'a aucun effet mesuré.

### Outil de lockstep VBA V7 / deepeel (`tools/lockstep.py`)

Lance le harnais VBA V7 (`VBAH_PCT`, `VBAH_T0`, `VBAH_T1`) et deepeel
(`DEEPEEL_TAS_INSTR`) sur le même film, journalise chaque instruction des
deux côtés (fenêtre en ticks VBA, 1 tick = 4 cycles deepeel), aligne les
traces et indique chaque changement du décalage de temps (cycles deepeel −
4 × ticks VBA) puis la première instruction où pc ou registres diffèrent,
avec le contexte des deux côtés. `--mask-a LO-HI` ignore A/F sur une plage de
pc (lectures du joypad, bits 7-6 de `$FF00`), `--env K=V` passe les réglages
de profil à deepeel. Observations de l'outil, pas des mesures de matériel.

Constats avec cet outil (Zelda, `bobmario2-zeldala.vbm`) : avec
`DEEPEEL_TAS_IRQTRIM=20`, `DEEPEEL_TAS_HALTSND=0` et `LY153_CMP` à 24
cycles, les images 22 à 25 sont identiques instruction par instruction ; la
première divergence d'image passe de 24 à 25, mais le total d'images
identiques baisse (3740 contre 13106) : réglage non retenu par défaut. Reste
une phase des lignes visibles (LYC) en retard de quelques cycles dans la
trame 24 (le front LY32 arrive 2 cycles après la fin de l'instruction où VBA
l'a vu).

Constat du lockstep (SRAM) : le harnais VBA-rr V7 démarre avec la RAM de
sauvegarde à `$FF` (Zelda lit `$FF` en `$A100` à l'image ~14). deepeel
l'initialise désormais ainsi pour les films VBA mineur 0 (`DEEPEEL_TAS_NOINIT`
désactive). La première divergence d'instruction de la fenêtre 180k–592k ticks
passe du tick 246 490 au tick 372 306 (VBL prise une instruction plus tôt par
VBA). Observation de l'outil, pas une mesure matérielle.

Pistes lockstep suivantes (non retenues, observations de l'outil) :
- Le réveil du HALT par une requête VBL tombant sur la grille son (reste
  `(t−ph)%96` de 0 ou 6 selon la phase) attend jusqu'au prochain incrément de
  LY (+360 cycles), comme le cas déjà modélisé à 22.
- Avec `IRQTRIM=20`, `HALTSND=0`, `LYLAG=-3`, ce réveil et l'activation LCD
  décalée de −6 cycles, les 125 679 premières instructions de la fenêtre
  180k–700k ticks sont identiques, la première divergence d'image passe de 24
  à 38 et 13 143 images sur 13 714 sont identiques (13 106 par défaut). Le
  résidu est la phase des lignes : VBA réinitialise son compteur de LY sans
  report à chaque trame (quantifié à la fin d'instruction), alors que celle de
  deepeel est exacte ; un simple ancrage de la ligne 0 sur l'instant observé
  fait chuter le total (2 457 images) et n'est pas retenu.

### Mise à jour 0.249.71 : profil VBA V7 complet (replay Zelda identique)

Le film `bobmario2-zeldala.vbm` (VBM mineur 0, ROM Link's Awakening) se rejoue
sur les 13 714 images identiques à VBA-rr V7 (VRAM comparée image par image,
observation de l'outil), là où le profil précédent en donnait 13 106. Défauts
du profil VBA mineur 0 : `LYLAG=1`, `IRQTRIM=20`, `HALTSND=0` (variables
`DEEPEEL_TAS_*` toujours prioritaires). Règles ajoutées au runtime
(`cmake/m0boy-tas-compat.patch`), toutes actives seulement avec ce profil :

- SRAM à $FF au démarrage (0.249.70) ; activation LCD comptée depuis le début
  de l'instruction qui écrit LCDC (+2 cycles) ;
- lecture de LY : passage 153→0 vu 6 ticks après l'entrée en ligne 153
  (relatif à l'observation, `q153`) et événement de passage armé en
  permanence ;
- une correspondance LYC ne lève IF STAT que si IE bit 1 est positionné au
  moment de la comparaison (`gbCompareLYToLYC`) ; les sources de mode, non ;
- HALT réveillé par VBlank : marche pas à pas comme VBA (pas = min(prochaine
  frontière LCD, prochain tick son ; un pas qui démarre exactement sur la
  grille de 24 ticks n'est pas borné par le son) ; `gbInterruptWait` (6 ticks)
  est consommé par la durée des pas à partir de celui de l'entrée VBL, et
  l'IRQ est prise à la fin du premier pas qui démarre avec l'attente expirée.
  Remplace la règle empirique « +360 cycles » ;
- `tools/lockstep.py` ignore le quartet bas de F (VBA le conserve après
  `POP AF`, deepeel stocke les drapeaux décomposés).

## Mise à jour 0.249.73 : réveil de HALT, débit des sessions, libellé du watch

- **Réveil de HALT (VBA V7)** : quand un HALT démarre alors que le vblank est déjà levé mais retenu par `gbInterruptWait`, le patch compat marche le HALT par pas (grille sonore de 96 cycles, puis ligne LCD suivante) avec l'attente restante, au lieu d'un cas figé. Sur `bobmario511-zeldagb-playaround` (145 368 images), l'écart durable qui commençait à l'image 52691 disparaît ; le premier écart durable restant est à l'image 59601 (observation de l'outil face à VBA V7).
- **Débit** : `dp_section_touch` ne prend plus `sec_mtx` à chaque instruction exécutée (cache de compteurs par thread, vidé en fin d'époque), `steps_total` est mis à jour par lots de 1024, `dp_cov_mark` et `flags_or` n'écrivent plus quand les bits sont déjà posés. Neuf sessions sur huit films Zelda : 396 snapshots en 25 s contre 112 avant.
- **Watch** : le libellé affiche le numéro réel du film (parmi tous ceux en file) et non l'emplacement du worker ; le compteur de vitesse repart à zéro à chaque changement de film.

## Mise à jour 0.249.75 : phase de la grille sonore de HALT, watch côte à côte avec VBA

- **Grille sonore de HALT (VBA V7)** : la grille de 96 cycles de VBA court sur un compteur 64 bits ; `gbr.cyc` est sur 32 bits et 2³² mod 96 = 64, donc après chaque repli la grille se décale de 32 cycles (modulo 96). Le patch compat compte les replis vus pendant les HALT (`halt_track`, bits hauts de `gbl_sync_halt_snd`) et corrige la phase (`halt_grid_phase`). Sur `bobmario511-zeldagb-playaround`, l'écart RNG de l'image 59601 (réveil de HALT 32 cycles trop tôt) et ceux qui en découlaient (67887, 82068, ~90k) disparaissent ; le premier écart durable est maintenant à l'image 123131 (`$C13D`). Limite : un état rechargé en cours de film (reprise) perd le compte de replis. Observation de l'outil face à VBA V7, pas une mesure de matériel.
- **Comparaison en direct** : `DEEPEEL_WATCH_REF=<fichier>` ajoute à la mosaïque une vignette « VBA 1.7.2 (reference) » alimentée par un harnais VBA (`VBAH_LIVE=<fichier>`, écran partagé par mmap, `src/explore/ref_feed.h`). Le rejeu du premier film ne dépasse pas la référence de plus d'une image : les deux vignettes montrent la même image. Le harnais VBA reste hors du dépôt.
- `DEEPEEL_TAS_INSTR_IF=1` ajoute IF/IE/LY (ligne `#IF=…`) à la trace d'instructions `DEEPEEL_TAS_INSTR` (diagnostic, incompatible avec `tools/lockstep.py`).

## Mise à jour 0.249.76

Profil VBA (`cmake/m0boy-tas-compat.patch`, hors m0boy : comportements de VBA, pas du matériel) :

- VBA ne verrouille jamais la VRAM ni l'OAM : `gbl_ppu_blocked` renvoie 0 sous le profil VBA. Le film
  bobmario 2021 lit la VRAM en mode 3 (frame 15858 : `ld a,(hl)` en `$8217`) ; avec le verrou, deepeel lisait
  `$FF` et l'ordre des sprites divergeait.
- Lecture de `$FF02`, `$FF03`, `$FF08-$FF0E` : l'octet brut, comme la mémoire de VBA.
- Résultat sur la bobmario 2021 : WRAM identique à VBA sur 145 366 frames sur 145 368 (écarts d'un octet aux
  frames 74207 et 135700), OAM et tilemaps identiques. Il reste des octets de tuiles recopiés depuis des
  registres d'E/S (DIV, IF, son), sans effet sur le jeu.
- Outils : `DEEPEEL_TAS_VRAM=<fichier>` (VRAM bank 0, OAM, LCDC/SCY/SCX par vblank) et `tools/vram_compare.py`
  pour comparer à la référence (`VBAH_VRAM` du harnais VBA). Observations de l'outil, pas des mesures de matériel.

## 0.250.7 — S3 GB : BC et DE octet par octet

`prov_pairs` porte la connaissance **par octet** (bit3 B, bit2 C, bit1 D,
bit0 E) au lieu de paires entières : `ld b/c/d/e,n`, `ld b|c|d|e,a`,
`inc/dec r` et `inc/dec rr`, `ld r,r'` entre registres suivis (la valeur
transite quand la source est prouvée, l'octet s'oublie sinon — jamais de
valeur périmée), `add hl,bc|de` calculé quand tout est prouvé. La règle
des autres opcodes est **inversée** : seuls les opcodes qui écrivent
réellement B/C/D/E (ld r,r' vers ces destinations, ld r,n, inc/dec r,
pop bc/de, préfixe CB) ouvrent un octet ; tout le reste conserve — un `cp`
ne tuait plus toute la paire (l'ancien défaut tuait B/C/D/E pour toute
instruction non listée, ce qui rendait le suivi inutilisable en pratique).
La clé des états visités mélange les valeurs avec leurs masques (une
collision n'épure que l'état). Fixture `fix_provbyte` (test
`gb_prov_byte`) : la fourche `ld a,($44)`/`cp 0` — le côté `ld b,a`
(H inconnu) laisse son `jp hl` non résolu, le côté `ld b,$01`/`ld c,$90`
prouve sa cible `$0190`. Reste pour S3 GB : la RAM (le z80 la suit déjà).

## Noyau générique (0.302.5)

`deepeel explore rom.gb --core` utilise le noyau `dp_core_explore` : une instance m0boy par worker
(`clone` = autre copie compilée, statiques propres), `--jobs N|auto`, sondes d'événements (`$FF00`
manette), fourche d'IRQ vblank, session attract unique (`--attract-frames`, défaut 6000 ;
`--attract-stall`). Les options du noyau passent avant celles de l'ancien moteur.
Bornes de temps communes à toutes les plateformes : `--min-time`, `--max-time`, `--stall-time`.
Observation de l'outil (pas une mesure matérielle) : Super Mario Land, 50 M de pas, 1 job : natural 8945.
Parité avec l'ancien moteur non encore mesurée ; l'ancien moteur reste le défaut.
(Entrée historique : le noyau `dp_core_explore` est le défaut GB depuis la bascule documentée plus bas — `--legacy`/`DEEPEEL_GB_LEGACY=1` relance l'ancien.)

## Rejeu TAS sur le noyau (0.303.2)

`deepeel explore rom.gb --core --tas film` rejoue un film (VBM, BK2, log) dans le noyau : le compteur de trames
est porté par l'état sauvegardé (les forks reprennent à leur trame) et le profil de synchro de l'enregistreur
(`dp_tas_tune_machine`, partagé avec l'ancien moteur) est appliqué à l'instance et à ses clones. Le chemin du
film s'arrête à sa fin ; ses forks poursuivent l'exploration. Observation de l'outil sur SML (muggv3, 20 M de
pas) : natural 7086 octets ; fidélité image par image au film non vérifiée côté noyau.

### Parité GB, seconde ROM (0.303.7)

Super Mario Land 2, 40 M de pas, 8 workers (observations de l'outil). Noyau : 13 720 octets d'exécution naturels, 33 181
au total (forcé inclus). Ancien moteur : son `--cov` marque tout flag 4 (spéculatif) et ne distingue pas le naturel
(0 octet naturel), mais 141 459 octets exécutés au total — l'ancien moteur couvre beaucoup plus en spéculatif sur GB
(forks à budget plus large). Le critère « naturel ≥ ancien » tient ; la couverture totale spéculative du noyau GB reste
inférieure. Cause identifiée en partie : l'ancien moteur GB ajoute la **fermeture statique** (tour 1 : +39 007 octets
statiques, 2 535 entrées semées) dont les octets sont du code décodé, pas exécuté ; le noyau n'a pas cette boucle
fermeture→graines. Écart non résorbé : à porter (ou à écarter explicitement) avant de retirer l'ancien moteur GB.

### Rejeu TAS GB sur le noyau : vérification incomplète (0.303.7)

`--core --tas muggv3-supermarioland.vbm` (SML Rev A) applique le profil de synchro VBA et rejoue un chemin TAS
(`tas replay paths 1`, 8 234 octets d'exécution non spéculatifs sur 20–60 M de pas). La preuve que le film atteint le
monde 4 passe par les lectures de données (tuiles bank 1 $47F2–$4FB1), que le `--cov` du noyau n'exporte pas (pas de
drapeau 8) : la fidélité reste **non vérifiée**. À faire : exporter les lectures de données du noyau, ou journaliser
le dernier frame du film atteint.

### `--cov` du noyau : lectures de données (0.303.8)

Le `--cov` du noyau marque désormais le drapeau 8 (octet ROM lu comme donnée par un chemin naturel ; `DP_CORE_DATA`),
sans que cela compte comme couverture de code. Attention aux colonnes : l'ancien `--cov` GB donne l'**adresse CPU**
(`$4000`–`$7FFF`), celui du noyau l'**offset dans la banque** (`$0000`–`$3FFF`).

Mesure SML Rev A + muggv3, `--tas-solo` (le film va au bout dans les deux moteurs), observations de l'outil :
- ancien moteur : 339 octets lus dans les tuiles du monde 4 (bank 1 $47F2–$4FB1) et 22 dans le flux de niveau
  ($5832–$5965) — il atteint le monde 4 ;
- noyau : **aucune** ligne de la bank 1 (ni exécution, ni donnée) ; les banques actives sont 0, 2 et 3 seulement.

Verdict : la fidélité du rejeu GB sur le noyau **échoue** (le film se désynchronise ou la banque est mal vue au
rechargement d'état ; cause non trouvée). Piste : comparer `dp_gbl_bank_of` après `gb_load`/`gb_clone` et le profil
de synchro entre l'ancien moteur et le noyau, frame par frame.

Précision (0.303.8) : même **sans** film, `--core` sur SML Rev A (64 Kio) n'accède à aucune adresse de la fenêtre
$4000–$7FFF en banque 1 (seules les banques 2 et 3 sont vues ; sonde temporaire sur `gb_rom_index`), alors que
l'ancien moteur y lit 5 193 octets. Ce n'est donc pas propre au rejeu TAS : le noyau GB n'entre pas dans le code de la
banque 1 de ce jeu. Piste : état initial / registre de banque du mapper après `dp_machine_gb` (le jeu commence-t-il avec
la banque 1 mappée ?), ou semis d'entrées de l'ancien moteur (fermeture statique) qui visite cette banque.

Piste suivie (0.303.8, sans correctif) : à la fin du film, `rom_index(0x4000)` du noyau tombe sur la **banque 2**
(index 32768), alors que le monde 4 de l'ancien moteur lit la banque 1 ; `gb_fetch` ne lit ni la WRAM ni les E/S
(`$FFAC`, `$FFB4`, `$FF40` reviennent à `$FF`), donc l'état du jeu n'est pas observable depuis le noyau. Étapes
suivantes : (1) accès lecture RAM/E/S dans `DpMachine` (ou dump de l'état sauvegardé) ; (2) comparer frame par frame
le registre de banque et `$FFAC` entre l'ancien moteur et le noyau pour trouver la première divergence du film.

`gb_fetch` lit maintenant la WRAM ($C000–$DFFF) et la HRAM ($FF80–$FFFE) sans effet de bord. À la fin du film muggv3 sur
le noyau (message `TAS movie played to its end`, qui affiche désormais `$FFAC` et `$FFB4`) : `$FFAC=4f`, `$FFB4=11`
(niveau 1-1 si `$FFB4` code monde/niveau) — le film devrait finir en 4-3 : ~~désynchronisation confirmée~~ — **CONCLUSION RETIRÉE** : ce test
utilisait `Super Mario Land (World) (Rev A).gb` (checksums 9d/5ecf) alors que `muggv3` est enregistré sur
`Super Mario Land (World).gb` (Rev 0, 9e/416b) ; l'ancien moteur refuse ce film sur la Rev A. Le noyau ne
vérifiait pas l'identité de la ROM : il le fait désormais (même message de refus, `--tas-any-rom` pour forcer). La
vérification du monde 4 par le noyau doit se refaire sur la Rev 0.

#### Rejeu `muggv3` sur le noyau, Rev 0 (0.303.8, observations de l'outil)

Sur `Super Mario Land (World).gb` (identité vérifiée), avec `--max-total` élevé (le plafond par défaut de 20 M de pas
coupe le chemin du film bien avant ses 43 726 images), le noyau rejoue le film jusqu'à la fin mais `$FFB4=11`, aucune
exécution en banque 1 : le résultat de l'ancien moteur (monde 4) n'est **pas** reproduit.

Comparaison HRAM image par image (`DEEPEEL_TAS_HRAM`, ancien moteur `--play` contre noyau `--core`) : les 13 premières
images sont identiques (hors transitoires), puis le noyau accuse un retard d'une image du jeu (`$FFB3` : 14 contre 15 à
l'image 14). Le film n'est pas en cause (ses entrées sont à zéro jusqu'à l'image 15), pas plus que les techniques du
noyau (`--no-event-probes`, `--no-solve`, `--no-irq-jitter`, `--no-taint-cut` : même premier écart). Piste constatée :
`api->frame` n'avance pas à un des vblanks (le 15e rappel vblank porte le même `frame` que le 14e) ; compter les
rappels vblank à la place de `api->frame` ne change pas l'écart. Reste à localiser : granularité d'une instruction par
`dp_mach_run` (le noyau coupe à chaque pas) contre exécution continue de l'ancien moteur.

## 0.304.4 — noyau : TAS GB rétabli (disposition des boutons)

Cause de la désynchronisation du rejeu de film sur le noyau (`--core --tas`) : `gb_set_input`
traduisait le masque noyau vers une disposition de pad qui n'est pas celle de `set_buttons`
(A=1, B=2, Select=4, Start=8, Droite=16, Gauche=32, Haut=64, Bas=128, celle des films et de
l'ancien moteur). Les touches arrivaient permutées (Haut → Select, etc.). Ni l'EI ni le profil
VBA n'étaient en cause : les hypothèses « délai EI perdu à la coupure » et la comparaison KDUMP
ont permis de situer la première divergence à la lecture du pad (`ldh a,(00)` en $47F6, banque 3)
puis la table de conversion. Corrections : `gb_set_input` (disposition native) et Select ajouté au
masque noyau (bit 0x80, `deepeel.c`).

Observation de l'outil sur SML Rev 0, film `muggv3` : les empreintes WRAM par vblank du noyau et
de l'ancien moteur sont identiques sur les 845 premiers vblanks comparés (une ligne dupliquée à
l'indice 15) ; fin de film (43726 trames) : `ffb4=43`, `ffac=8e` dans les deux moteurs (avant la
correction : `ffb4=11`, couverture naturelle 9818 octets ROM ; après : 12251 octets à 55 M de pas).

## 0.306.0 — noyau : technique 6 sur toutes les ISA, sondes LY/STAT SM83, observateurs HuC6280 et 6502

- **Technique 6 (décompresseurs)** : fixtures `fix_{gb,pce,md,nes}_decomp` (32 octets de ROM étendus 1:2 en RAM) et
  tests `core_decompress_{sm83,huc6280,68000,6502}` (avec `--no-decompress` → 0). Les deux échecs initiaux
  ont révélé deux lacunes d'observation, corrigées :
  - **6502** : le crochet de lecture du cœur NES signale aussi les octets d'opérande de l'instruction ; ils
    écrasaient la dernière lecture de données et cassaient la détection de copie (seules deux copies sur 32
    étaient vues, par coïncidence de valeur). Les opérandes sont désormais ignorés (`nes_oplen`).
  - **HuC6280** : le cœur ne passe pas par le bus ; seules les lectures zp/abs de la RAM étaient décodées. Le
    décodage couvre maintenant tous les modes d'adressage des lectures et écritures (ROM incluse, jamais les
    registres matériels) et les transferts de blocs TII/TDD/TIN/TIA/TAI. Conséquence : détection de copie
    ROM→RAM/VRAM et marquage des données ROM désormais actifs sur PCE.
- **Technique 2 sur SM83** : la lecture de LY (`$FF44`) ou STAT (`$FF41`) (`ldh`/`ld a,(nn)`) donne une fourche par
  valeur plausible (LY 0, $90, $99, $8F ; STAT modes 0..3). Fixture `fix_gb_lyprobe`, test `core_event_probes_sm83`.
  Reste : sonde d'état VDP sur 68000 et sondes de pad/statut VDC sur HuC6280.

## 0.311.0 — chargeur GB sur le lecteur générique ; correction « Input Cycle »

Le chargeur de films GB (`src/explore/tas.c`) passe par `src/core/bizhawk.c`. Les films SubGBHawk ont une colonne
`Input Cycle` (compteur, ex. `70224,`) : l'ancien analyseur la lisait caractère par caractère comme des boutons et
décalait les colonnes suivantes (masque `Down` lu `0xF8` au lieu de `0x80` sur `casualpokeplayer-…gameendglitch.bk2`).
Le lecteur générique la traite comme une valeur numérique (colonne « axe »). Conséquence : les couvertures GB lancées
avant 0.311.0 avec de tels films ont rejoué des entrées erronées ; à relancer.

## 0.432.0 — rejeu GB ×17 plus rapide, `tools/gb_sync_check.py`

- **Vitesse** : en rejeu pur (`--replay-only`, `--watch`), le noyau prenait encore, à chaque instruction, un
  instantané complet de l'état (fenêtre du solveur avant un conditionnel) et les instantanés des forks d'IRQ.
  Inutiles sur le chemin du film, ils sont désormais sautés (même garde `watch_lean` que les autres forks).
  Pokémon Crystal CGB (mrwint) : 43 → ~730 trames/s (observation de l'outil, un worker, sans fenêtre).
- **Vérification d'état complète** : `python3 tools/gb_sync_check.py --deepeel BIN --lib libgambatte.so
  [--bizhawk-23] --rom R --bios B --movie M.bk2 --frames N --work DIR` produit les deux flux DSY1 (m0boy via
  `explore --dsy`, Gambatte via `deepeel desync gambatte-reference`) et compare à chaque trame regs, WRAM (banques), VRAM, OAM,
  HRAM, SRAM, IE. Il rapporte, par bloc, la première trame divergente après le boot, le nombre de trames
  divergentes, les octets avec leur adresse (`$FF8B`, `bank3:$C0CA`…) et les registres de la trame précédente. Les
  octets que ni l'un ni l'autre cœur n'a écrits (motif d'allumage différent) sont ignorés. `--digest` (CRC-32 par banque,
  `DEEPEEL_DSY_DIGEST=1`) permet de balayer des centaines de milliers de trames ; `--from-frame N`
  (`DEEPEEL_DSY_FROM`) écrit une fenêtre détaillée autour d'une divergence ; `DEEPEEL_DSY_FRAMES=N` borne le natif.
- **Mesure** (Crystal mrwint, 100 000 trames, BizHawk 2.3) : aucune divergence persistante ; écarts transitoires
  seulement (PC de fin de trame décalé dans 1,7 % des trames, 1 à 57 trames par bloc pour WRAM/HRAM/VRAM).
  Observation de l'outil, pas une mesure de matériel.

## Synchro Crystal (TAS BizHawk 2.3.2) : état et méthode

- Métadonnées du film : API TASVideos obligatoire (`deepeel tasdb emu`, `tools/tasmeta.py`). Crystal = BizHawk 2.3.2 (Gambatte 2.3.2) ; `tools/gb_sync_check.py --bizhawk-232`, `GB_REF_ABI23=2`.
- Modèle de trame Gambatte 2.3.2 (vérifié sur les sources) : les événements sont traités à la première frontière d'instruction dont cc ≥ date de l'événement ; budget de trame = cc de la frontière + 70224 (sans arrondi) ; extinction LCD : `blit = cc_écriture + 456*4`.
- RTC : cycles Gambatte 2.3.2, `DEEPEEL_TAS_RTCOFF` posé par `gb_sync_check`.
- Après le correctif IRQ (IF effacé avant les événements dus au cycle du vecteur, Gambatte) : 14000 trames, une seule trame diverge (wram0 à 11840, 1 octet) ; le combat ne diverge plus.
- Le profil CGB 2.3.2 mémorise le déclenchement de la fenêtre du PPU et peut rendre la main à la fin d'une trame pendant un `HALT`. Au réveil, le PC empilé tient compte des IRQ apparues pendant la lecture de l'opcode. Les changements d'échéance de la trame invalident le cache des événements du PPU, y compris lors du premier affichage blanc après l'extinction du LCD.
- Le calcul de TIMA conserve le bon nombre de ticks au débordement du compteur CPU. TIMA et la RTC ignorent les reculs temporaires du compteur pendant la synchronisation des périphériques. Le profil CGB 2.3.2 reproduit aussi l'avance de phase de TIMA quand une écriture dans TAC ou DIV arrête l'ancienne horloge du timer. Ce tick décale une IRQ après le reset logiciel de Crystal vers la trame 455 200.
- Sur le film Crystal de la publication TASVideos 4015, les 31 000 premières trames donnent des digests identiques pour les registres, les banques WRAM et VRAM, l'OAM, la HRAM, la SRAM et IE après exclusion du bruit de démarrage. Le rejeu franchit également l'ancien blocage à 95 983 et la désynchronisation durable à 183 706.
- Sur les 604 876 trames du film, le correctif TAC élimine le décalage durable qui commençait à 455 706. Le dernier écart transitoire est à 505 349. Les digests des 99 527 trames suivantes concordent selon les filtres de `gb_sync_check.py`.

## 0.434.0 — campagne autonome : `deepeel ROM [DISQUE_DEBORDEMENT]`

Sans autre argument qu'un éventuel chemin de débordement (par ex. le disque Windows), l'exécutable
gère seul la recherche de couverture (`src/explore/auto.c`, superviseur ; les enfants sont des
`deepeel explore ...` lancés par `fork`/`exec` de l'exécutable lui-même, aucun script).

1. **Films** : `tasdb sync` si la base est vide, puis `tasdb find ROM --fetch` (API TASVideos, seule
   source). Seuls les films de **la même version de ROM** sont rejoués (un film d'une autre version
   désynchronise et gonfle la mémoire). Rejeu en parallèle, **les plus longs d'abord**.
2. **Stagnation** : `--tas-stall N` arrête un rejeu quand aucun octet de ROM nouveau n'est apparu depuis
   N trames (défaut du superviseur : 36000 = 10 min de jeu réel) ; message `TAS-STAGNATION`, rapport
   `--tas-report`, et `<sortie>/movies.txt` liste chaque film : `ok`, `stagnation` (désynchronisé ou
   incompatible) ou `failed`. Seule la stagnation arrête une recherche (pas de limite de temps ni de pas).
3. **Snapshots** : `--snap-every 600 --snap-dir D` écrit l'état machine toutes les 600 trames
   (`sN.state`, écriture atomique), repris avec `--from-state`.
4. **Exploration depuis chaque snapshot** : `--from-state S --random 10` (dix parcours à pad aléatoire,
   chacun arrêté par `--random-stall`, défaut 36000 trames sans octet nouveau) et fourches des deux côtés
   de chaque conditionnel, dans l'ordre grossier→fin (bisection des snapshots de chaque film).
   Arrêt global : une vague de explorations (2×workers, au moins 8) sans aucun octet nouveau.
5. **Ressources** : workers = cœurs − 2 ; un enfant démarré à la fois (montée en charge de 8 s) et
   seulement si `MemAvailable` couvre réserve (1/8 de la RAM, ≥ 1,5 Gio) + pic observé + marge restante des
   enfants en cours ; **jamais de swap** : si la RAM tombe sous la moitié de la réserve ou si le swap
   croît de plus de 128 Mio, le dernier enfant est arrêté (SIGINT) et remis en file. File de chaque enfant
   bornée (`--queue-max`), le reste va au spool disque de son répertoire d'état. Disque : les données
   lourdes vont en local tant que ≥ 8 Gio libres, sinon sur le chemin de débordement ; sous 1 Gio libre,
   arrêt propre.
6. **Sortie** : `<ROM>.deepeel/<ROM>.map.png` (union des couvertures de tous les enfants, réécrite toutes
   les 2 min et à la fin), `coverage.bin` fusionné, `movies.txt`, journal de supervision sur stderr
   (couverture, workers, RAM, swap, disque).
7. `--live-flags FILE` (noyau) : le noyau réécrit à chaque tick de progrès ses octets de couverture
   (format `coverage.bin`) pour le superviseur ; `--random N`, `--random-frames`, `--random-stall`,
   `--from-state`, `--snap-*`, `--tas-stall`, `--tas-report` sont de nouvelles options de `explore`.

Limites connues : la couverture des enfants n'est pas pré-semée avec l'union (chaque enfant redécouvre ce
qui est connu, la stagnation globale compense) ; Pokémon Crystal et les autres jeux CGB demandent
l'exécutable CGB (`build-cgb/deepeel`).

## Campagne : synchro des films, couverture et fenêtre (2026-11-25)

- **BIOS CGB** : un film Gambatte CGB démarre dans le boot ROM qu'il nomme (SHA-1 `GBC_Firmware_World`). L'exécutable
  le cherche seul, par empreinte, parmi les fichiers de 2 304 octets : dossier de la ROM, dossier du film,
  `~/.config/deepeel`, `~/.local/share/deepeel`, `roms/` du dépôt m0boy. `DEEPEEL_TAS_CGB_BIOS` reste prioritaire.
  Introuvable : le film est refusé (il désynchroniserait par construction).
- **RTC BizHawk 2.3.2** : quand l'API TASVideos nomme cette version, la campagne passe elle-même le
  `RTCDivisorOffset` du film au rejeu.
- Un film dont l'API ne nomme pas l'émulateur est écarté ; deux fiches aux mêmes entrées ne sont rejouées qu'une fois.
- Observations de l'outil sur Zelda DX V1.0 : les films BizHawk 2.3 atteignent la fin du jeu. Les films VBA-rr de
  cette ROM essayés (599M, 2628M) désynchronisent et sont signalés comme tels sur leur PNG.
- Les chemins contenant une apostrophe sont désormais correctement transmis aux commandes internes.
- **VBA-rr désactivé** pour l'instant ; la liste des émulateurs source et révisions suivis est dans
  [EMULATEURS.fr.md](../../EMULATEURS.fr.md). `movies.txt` donne désormais l'émulateur de chaque film.
- **Mémoire** : la réserve d'états différés d'un enfant est plafonnée en octets (192 Mio), le surplus va sur disque ;
  les explorations CGB ne dépassent plus le plafond de 1 Gio.

## 0.436.1 — campagne : films, fenêtre live

- **Films** : un film ne se rejoue que sur sa propre ROM (la version que l'API TASVideos lui attribue) et avec un
  émulateur compatible. S'il vise une autre version (autre région ou révision), la campagne cherche la ROM de ce
  SHA1 **dans le dossier de la ROM donnée** et le rejoue dessus ; absente, le film est écarté et le SHA1 attendu est
  nommé dans le journal. Restent écartés les films VBA-rr (désactivés) et les doublons.
- **Transposition** (0.437.0) : la couverture observée sur l'autre version est reportée sur la nôtre par contenu
  (suites identiques de 24 octets et plus ; mêmes instructions avec adresses 16 bits masquées, à partir de code
  exécuté ; tuiles de 16 octets lues comme données). Elle forme une classe à part (« from other versions », violet :
  code, turquoise : données), jamais confondue avec ce qui a été observé sur notre ROM, et ne sert pas de graine aux
  explorations. `coverage.bin` la porte dans la section `XPO1` ; la couverture brute de l'autre version est dans
  `versions/<film>.cov`.
- **Tuiles aléatoires** : un groupe reçoit ses 4 quarts avant que le suivant commence.
- **Appuis longs** (0.438.0, `--random-hold N`) : un appui sur 32 est maintenu 0,5 à 4 s, les autres durent
  8 trames (les appuis longs font environ un tiers à la moitié du temps).
- **Notation des snapshots** (0.438.0) : un snapshot vaut ce que le film a découvert autour de lui ; les mieux notés
  passent d'abord. Une passe aléatoire qui trouve au moins 32 octets neufs est rejouée avec d'autres graines et une
  durée minimale plus longue (jusqu'à 5 passes). `snapshots.tsv` consigne score et découvertes par passe.
- **Mémoire** (0.438.0) : un quart de la RAM (3 Gio au moins) reste à la machine ; sous la moitié de cette réserve,
  l'enfant le plus récent est tué puis remis en file.
- **Code observé** (0.438.1, `--fabricated-forced`) : ce qui s'exécute dans un état fabriqué par l'explorateur
  (banque forcée, interruption ou événement injecté, valeur résolue) est compté forcé, plus naturel : les banques
  graphiques exécutées par ces fourches gonflaient le code observé. Les runs d'observation ne sauvegardent plus
  d'états pour des fourches de banque qu'ils jetaient.
- **Autre version** : ses snapshots reçoivent aussi les runs aléatoires, sur sa ROM, transposés comme son film
  (pas de fourches).
- **Fenêtre live** : la carte, banques serrées, prend exactement sa largeur ; les tuiles s'ajoutent à sa droite, une
  par une : en haut, puis juste dessous, puis la colonne suivante. Une nouvelle paire de rangées ne commence qu'au bord
  de l'écran. La fenêtre est redimensionnée sur place, sans être fermée.


**0.438.3** — Les enfants de la campagne tournent en priorité basse (nice 19, classes CPU et disque « idle » sous Linux) : la machine reste réactive. Chaque run `--random` écrit dans le log de l'enfant ses trames, les octets de code et de données nouveaux et la trame de la dernière découverte de chacun.

**0.439.0** — Campagne autonome :
- *Shot de shot* : un run aléatoire qui trouve au moins 32 octets neufs sauve l'état de la machine (au plus un toutes les 5 s de jeu) ; des runs aléatoires et une fourche repartent de ces états, sans limite de profondeur autre que les découvertes.
- Les 12 runs d'une passe sont faits en deux moitiés de 6 : toutes les premières moitiés passent avant les secondes. Parmi les snapshots d'un film, un sur quatre est joué d'abord. Rien n'est élagué.
- Répartition par passe : 3 runs sans Start ni Select, 3 sans Start, 6 avec toutes les touches. La stagnation d'un run compte les données neuves comme le code.
- La mémoire d'échange qui grossit ne tue un enfant que si la RAM disponible est sous la réserve.
- Une campagne relancée dans le même répertoire reprend la couverture déjà obtenue (les tâches sont rejouées).
- Build guidé par profil, pour la machine locale (environ 20 % de temps en moins sur les runs mesurés) : `cmake -DROM=<rom> -P cmake/pgo.cmake`, binaire dans `build-pgo/`.
- LTO activé dans `cmake/pgo.cmake` (observations sur Zelda DX, une machine) : environ 6 % de temps en moins que le PGO seul sur le run mesuré ; rejeu complet d'un film identique à `-O2` (snapshots, couverture, états par trame jusqu'à la trame 63 000). Le premier essai divergeait : l'édition de liens partielle du runtime m0boy ne voit que les définitions `weak` par défaut et supprimait l'appel à `gbl_platform_safe_point` (fin de trame pendant `HALT`) ; corrigé dans m0boy (`noipa`). Après un changement de compilation, refaire cette comparaison.

## LTO par défaut sur tout l'arbre (2026-12-06)

Le build standalone de deepeel active l'optimisation au lien (LTO) sur tous
les noeuds quand la chaîne d'outils la supporte (`CMAKE_INTERPROCEDURAL_OPTIMIZATION`),
machine GB m0boy générée comprise : le drapeau `-flto=auto` est ajouté à
`BASE_FLAGS` de `cmake/dp_gbl_build.cmake`, qui gère déjà ce cas par
partial-link `-flinker-output=nolto-rel` (le point faible
`gbl_platform_safe_point`, corrigé par `noipa` côté m0boy, reste à surveiller
à tout changement de flags — la suite `test_core`/`gbconform` le couvre).
Les runtimes dont les symboles sont renommés par objcopy (`*_raw`) sont
explicitement exclus (propriété IPO à OFF et `-fno-lto`), y compris quand
l'IPO vient d'un projet hôte : deepeel est construit dans l'arbre par m0boy,
qui active désormais le LTO sur son propre build. `cmake/pgo.cmake` n'a pas
changé : il passe déjà LTO et `-fprofile-*` par `CMAKE_C_FLAGS`/`BASE_FLAGS`,
toutes plateformes d'entraînement comprises.

### Live Coverage et recherche des derniers trous

La campagne peut sélectionner automatiquement des snapshots dont les accès
récents passent à proximité d'une zone ROM inconnue ou suspecte. La part
d'essais ciblés augmente à mesure que le balayage avance. La fenêtre indique
l'adresse ROM ciblée sur la tuile du worker. Le premier scan Game Boy prend
désormais en compte les longues suites de `00` ou `FF` même si elles
commencent au milieu d'un bloc de la carte. Voir
[le suivi du ciblage Live Coverage](../../CAMPAGNE.fr.md#cibler-un-trou).

### Watch de désynchronisation Game Boy

- `deepeel desync watch` lance le rejeu Game Boy du noyau actuel pour afficher le TAS à côté de la référence BizHawk.

### Séances VBM en couverture et en désynchronisation

Le lecteur Game Boy alimente désormais la représentation commune des films.
La longueur déclarée du VBM sert à la résolution TASVideos. Le rejeu conserve
l'entrée supplémentaire que VBA lit dans le fichier. Live Coverage et
`desync run` utilisent cette distinction. Une capture m0boy est disponible
avec `--core m0boy`. Pour comparer au VBA-rr de publication, le banc accepte
un pilote DSY2 via `--source-driver`. Un cœur libretro sélectionné
explicitement permet une comparaison entre émulateurs et le watch.

Rejeu confirmé synchronisé jusqu’à la fin avec VBA-rr v24 pour le film
2091M de *Super Mario Land* (World v1.0, démarrage à froid en DMG). La
capture DSY2 locale couvre les 43 725 trames côté m0boy.

## Live Coverage et recherche de snapshots

- Le replay TAS donne à chaque snapshot un score fondé sur les octets découverts pendant les 300 dernières trames. Les accès proches de zones encore non observées ajoutent un bonus plafonné. `--snap-window` règle la fenêtre en trames et `--snap-radius` règle la proximité en octets, par blocs de 64. Un rayon nul désactive le bonus.
- Le superviseur répartit les premiers essais entre les régions du film. Chaque tâche manette lance un seul essai. Les régions déjà parcourues perdent progressivement en priorité. Les runs productifs bénéficient d'un délai plus long avant la coupe pour stagnation. L'attract observe la ROM sans produire de snapshot.
- La fenêtre affiche la capacité courante des workers selon la charge CPU et la RAM disponible. Le scan initial GB signale en gris les blocs d'au moins 64 octets homogènes en `00` ou `FF` comme remplissage probable. L'inférence sur l'union se rafraîchit au plus une fois par minute si la couverture évolue et qu'un worker est disponible. La variable `DEEPEEL_INFER_EVERY` règle l'intervalle en secondes, avec `0` pour garder la seule passe de clôture.
- `deepeel ROM --snap-target 0x9000-0x90ff --out DIR` classe les états de la campagne par distance minimale aux blocs ROM récemment accédés. Pour la GB, la notation hexadécimale `02:5000` est également acceptée. Le chemin de la dernière colonne permet une reprise avec `explore ROM --from-state CHEMIN`. La requête est disponible pendant la campagne et exclut les snapshots d'autres versions de la ROM. Les anciens états restent relançables, leur classement requiert un nouveau replay avec index.

- Live Coverage rejoue un snapshot TAS sur seize sans aucune touche pour laisser expirer les minuteurs, à raison d’un essai simultané et avec cinq minutes émulées de stagnation. Ces essais et les réserves conditionnelles ont leurs propres compteurs. Le ciblage privilégie les accès qui encadrent le trou dans la même banque GB. Les nouveaux index permettent à `--snap-target` d'afficher l'adresse et le site ROM des lectures voisines.

- Sur Super Mario Land v1.0 DMG (TAS 2091M), le run atteint 92,5 % hors suspects, soit 60 643 octets connus. Deux des neuf essais sans touches apportent 32 octets inédits à eux deux. Le détail figure dans [le suivi Live Coverage](../../CAMPAGNE.fr.md#rejeux-sans-touches).

## 0.565.0 : films Gambatte à trames de longueur égale

- Un BK2 enregistré avec `EqualLengthFrames` avance d'une entrée tous les 70224 cycles de la machine (le double en double vitesse), et non à chaque VBlank. Les deux grilles s'écartent dès que le jeu éteint l'écran.
- Observé sur Super Mario Land (film 5867S) : avant, désynchronisation vers la trame 9 300 et 7 000 octets de ROM environ vus au rejeu ; après, les mondes 1 à 3 sont traversés jusqu'au 4-3 et 7 613 octets nouveaux. La fin du jeu n'est pas atteinte.
- L'état sauvegardé d'une Game Boy grandit de 8 octets (position dans la trame du film) : les anciens points de reprise ne se rechargent pas.

## 0.586.0 : oracle VBA-RR sans SDL, motifs d'allumage V8

- Nouveau patch [vba_rr_dsy.patch](../../../tools/vba_rr_dsy.patch) et script
  [vba_rr_build.sh](../../../tools/vba_rr_build.sh) : VBA-RR est construit sans SDL et
  capture un DSY2 par trame à partir des masques de `desync masks`. Le binaire
  est reproductible sur un clone propre (DSY2 identique octet pour octet).
- Le profil VBA V8 de m0boy complète les conventions d'allumage mesurées :
  OAM `$FF` et SRAM `$FF` (WRAM `$FF`/`$0F` et HRAM `$FF` existaient déjà).
  Sur Super Mario Land 2 (film 2651M), la trame 1 devient identique sur tous
  les domaines.
- Première divergence réelle DMG identifiée : trame 79, variables HRAM
  `$FF80/$FF81 = 08/00` et `$FF9B = 19/01`, puis SRAM trame 80 et WRAM trame
  293. Elle suit les pressions de Start (supprimer celle de la trame 79 la
  déplace à la suivante, trame 132, à l'identique) et le helper `$2000` y
  écrit `C` (`00` chez VBA, `08` chez m0boy). La synchronisation CGB (Link's Awakening DX 3102S) diverge dès la
  trame 1 (WRAM et `A = 8F/90`). Contexte et reproduction dans
  [GB-VBARR.fr.md](VBA-RR.fr.md).

## 0.580.0 : critère d'état TAS officiel, LADX zéro écart persistant

- `desync phase --ignore-range DOMAIN:LO:HI` rend explicite la règle d'état TAS : la page de pile
  (`$DF00-$DFFF`) et le fichier de registres au point de frontière ne sont pas de l'état de jeu.
  Sur les 230 990 trames LADX détaillées : `identical over 230990 frame(s) up to the frame boundary`,
  zéro écart persistant, mémoire comparée octet par octet.
- La fenêtre VRAM 194-210 et `$C22F` restent résolues par l'horloge LCD-off de 0.579.0.
- Reproduction Metal Slug : `mslug-ref-730.dsy` vs `mslug-ours-4700.dsy` donne bien
  `$10F275 = 18/14` à la trame 730. La valeur est constante sur les trames voisines côté m0boy :
  ce n'est pas le compteur par trame décrit dans la note, il reste à identifier.

## 0.579.0 : horloge LCD-off Gambatte, VRAM du TAS LADX complète

- `profiles/compat/gambatte.compat` fixe `DEEPEEL_TAS_OFFCLOCK=3` pour le libgambatte courant :
  une trame LCD éteinte dure 3 vblanks, pas 4 comme dans le cœur 2.3.2. Cela corrige la fenêtre
  VRAM 194-210 et la valeur WRAM `$C22F` du TAS LADX.
- Comparaison détaillée complète (230 990 trames) : VRAM, OAM, SRAM, HRAM et IE sont identiques
  sur toutes les trames (à la frontière près) ; il reste des valeurs transitoires de pile à
  `$DFFD` (29 trames d'un octet) et des PC de frontière, sans divergence persistante.
- Test `emuprofile` : les profils de compatibilité sont chargés depuis le dépôt et Gambatte
  sélectionne bien l'horloge 3.

## 0.578.0 : comparaison à la frontière de trame

- `desync phase` accepte, octet par octet, une valeur qui est celle de la trame précédente ou
  suivante sur l'autre flux : une écriture prise d'un côté ou de l'autre de la frontière de trame
  n'est pas une désynchronisation. Le TAS LADX complet (230 990 trames détaillées) sert de mesure :
  la trame 5 et la majorité des écarts de registres sont des passes de frontière ; VRAM 194-210 et
  WRAM `$C22F` restent persistants (calendrier CPU/interruption de m0boy, hors comparateur).
- Le run complet reste identique en état persistant sur les quinze domaines, trame finale comprise.

## 0.577.0 : TAS LADX complet sur 230 990 trames

- Le TAS brouillon LADX est rejoué en entier contre la référence Gambatte
  (230 990 trames, CRC de chaque banque WRAM/VRAM, OAM, SRAM, HRAM, IE,
  registres). L'état persistant est identique sur tous les domaines : la
  divergence de jeu documentée à la trame 220130 a disparu avec l'état de
  puissance CGB. Les écarts restants sont transitoires (au plus 20 trames,
  un octet) et la trame finale est identique partout.
- `desync timeline --persistent` distingue ces passes transitoires d'un écart
  durable ; une fixture vérifie les deux cas.

## 0.573.1 : corrections Windows signalées par un testeur

Premier retour sur un vrai Windows (0.573.0) : RAM à 0 MiB, « La syntaxe du nom de fichier… est incorrecte », workers en blanc dans la fenêtre live.

- **Mémoire et CPU** : un seul lecteur (`src/core/sysmem.h`) : `/proc/meminfo` sur Linux, `GlobalMemoryStatusEx` sur Windows ; charge CPU par `GetSystemTimes`. Sans cela la campagne restait en « waiting for RAM ».
- **Commandes** (`tasdb`, `curl`, `7z`) : sous Windows, `dp_popen`/`dp_system` lancent le processus par `CreateProcess` sans passer par `cmd.exe` ; les guillemets simples POSIX ne sont plus utilisés.
- **Fenêtre live** : les écrans et états des workers étaient écrits dans `/dev/shm`, absent de Windows ; ils vont dans `%TEMP%` (`dp_shm_dir`), et `rename` remplace la destination comme sous POSIX.
- **Jeu produit** : lien statique sous Windows (la chaîne réduite n'a pas `libgcc_s`), et `main` du runtime GB en `extern "C"` pour `libSDL2main`.
- Vérifié sous Wine seulement ; le téléchargement de la chaîne et l'affichage de la fenêtre live restent à confirmer sur un vrai Windows. Les fichiers `.frame` sur disque sont un pis-aller : une mémoire partagée nommée est prévue.

## GB/GBC — le boot ROM DMG Rev 1 en natif, identique au vrai (14 décembre 2026, 0.594.0)

Le HLE du boot ROM DMG (`gbl_boot_hle.c`, runtime m0boy) est réécrit
instruction par instruction : coût de la table `gbl_cycles.h`, chaque accès
bus joué à son cycle sur le bus de la machine. `deepeel desync gb-boot ROM.gb`
le compare au vrai boot : registres, horloge, E/S, IE, VRAM, OAM, HRAM et
WRAM identiques (cycle 23 524 216, trame 335) sur les cartouches de test ;
10 octets de l'état sérialisé interne restent différents. La trace du HLE
(`GBL_BOOT_HLE_TRACE`) est identique à la trace d'instructions du vrai boot.
Fait établi en chemin : l'écran est allumé (`LCDC=$91`) pendant tout le boot
DMG et les écritures VRAM en mode 3 sont bloquées, des deux côtés.
Détail et méthode dans [platform/gbc/HLE.fr.md](HLE.fr.md).
`gb-boot` gagne `DEEPEEL_GBBOOT_DUMP` (domaines en brut) et
`DEEPEEL_GBBOOT_NOWATCH`. CGB, AGB, MGB, DMG Rev 0 : non faites.

## DSY4 seul format de capture ; options de capture unifiées (19 décembre 2026, 0.600.0)

- DSY1, DSY2 et DSY3 sont retirés (lecteur, écrivain, `desync pack`, tests, outils). `DEEPEEL_DSY_FORMAT` n'existe plus ; `DEEPEEL_DSY_COMPRESS=0` désactive zstd.
- Options : `--dsy FILE` (aligné sur les trames du film ; sur `saturn explore` c'est la capture machine, ancien `--dsy-run`), `--dsy-free FILE` (frontière libre, ancien `--dsy` nu), `--dsy-boot FRAMES FILE`. `--dsy2` et `--dsy-run` sont supprimés.
- Aucune fonction perdue : alignée/libre, intervalle d'instantané (1 compris), domaines, index, diffs, capture intra-trame restent gérés par DSY4. Le lecteur refuse maintenant un nom de domaine dupliqué dans un enregistrement.
- Les producteurs externes (hooks Lua, patch VBA-RR, harnais snes9x, `nes_dsy`, `pce_dsy`, `md_ref_live`…) écrivent un flux DRP1 (`tools/drp_out.h`), que `desync ingest FICHIER OUT.dsy --aligned` convertit. Lecture Python : `tools/dsy4read.py` ; `dsydiff.py` et `dsy1_cmp.py` retirés (`desync A B`, `hashdiff` les remplacent).

## Ancien moteur Game Boy : sessions jouées, copies, profils et carte PNG (0.22.0 à 0.26.0)

### Sessions jouées (`explore --play`)

Le moteur de fourches explore tout ; les sessions jouent le jeu. N workers
POSIX (défaut 10, `--sessions`, borné au nombre d'instances), chacun sa
machine instance + son contexte d'enregistrement partageant les cartes :


Le moteur de fourches explore tout ; les sessions jouent le jeu. N workers
POSIX (défaut 10, `--sessions`), chacun sa machine (la SRAM cartouche vit
dans la machine, snapshotée avec elle) :

- **inputs uniformes** (défaut) : une touche tirée uniformément parmi les 8,
  tenue 1..`--uniform-hold` frames (64) puis re-tirage — aucun biais « appuis
  attendus » ; `--inputs m0x` rend le générateur pondéré historique ;
  `--input f` rejoue un script m0boy (held-named) ; `--fixed mask` (tests).
- **TAS** : `--tas f` charge un movie tool-assisté — `.bk2` BizHawk (zip
  pouvant être imbriqué, `Input Log.txt` avec LogKey), `.vmv` VBA (binaire
  `VBM\x1a` ou en-tête texte), ou un log extrait — un worker par fichier,
  rejoué frame par frame depuis la mise sous tension (les films ancrés sur
  savestate sont signalés : le replay est un effort, pas du frame-exact) ;
  à la fin du film le worker passe en jeu aléatoire. **Le TAS est
  prioritaire** : pendant le replay aucun budget ne coupe le worker — ni
  `--frames`, ni la stagnation, ni la rotation des segments (l'index du film
  et l'état machine restent en pas l'un avec l'autre) — le film couvre un
  gameplay complet et est joué jusqu'au bout ; l'état de fin de film rejoint
  le pool au segment suivant. Validé bit à bit sur les TAS Super Mario Land
  de tasvideos (43 755 et 43 986 frames).
- **segments** : 480 + rand(1920) frames comme m0x ; 1 segment sur 8
  redémarre power-on, sinon le checkpoint **le moins choisi** du pool (48,
  jamais le slot 0) ; fin de segment sur stagnation, impasse HALT, crash
  (opcode indéfini) ou glissade dans du padding (voir plus bas).
- **scheduler d'époques** (`--epoch`, défaut 480 frames) : crédit = nouveaux
  octets exec + data + copies + registres + banques (premier basculement
  exact via atomiques) ; le thread principal draine la boîte à graines des
  sessions vers le fourcheur et avance le fourcheur pendant que les workers
  attendent (bounded par `--fork-paths`, défaut 200, 0 = coupé) ; sessions
  stagnantes re-semées depuis le meilleur crédité.
- **persistance** : `--state-dir D` écrit le pool (`pool.bin` v3, snapshots
  TAS compris) et les snapshots toutes les `--save-epochs` époques (et à
  l'arrêt, SIGINT y compris) ; `--resume` recharge et continue. Un run
  coupé/repris est identique au run continu au sein de la session rejouée
  (testé).
- **arrêt** : `--frames` (budget), `--stagnation F` frames sans découverte,
  `--until-static` (carte statique entièrement expliquée), `--mem-cap MB`,
  `--tas-solo` (fin des films), SIGINT gracieux ;
  l'arrêt des sessions enchaîne **obligatoirement** la phase de recherche
  totale (DFS sur la frontière commune, ci-dessous).

### Copies des longues sessions, provenance, sources sœurs, identité des films (0.22.0)

Quatre corrections génériques du moteur et de la carte, mesurées sur toute la
campagne (observations de l'outil, pas des mesures de matériel).

- **Copies des sessions** : le traceur de boucles de copie n'émettait un
  enregistrement qu'en fin de chemin ; une lecture ROM ou une écriture VRAM
  hors fenêtre (IRQ, routine suivante) **réinitialisait** la fenêtre accumulée
  sans l'émettre. Une session jouée (un TAS entier) perdait ainsi presque
  toutes ses copies réelles. La fenêtre est désormais émise avant d'être
  réinitialisée (même règle des ≥ 2 itérations). Ligne de rapport
  `copies: N records, M emitted at window breaks, K dropped by the cap` ; le
  plafond `max_copies` est compté (`copies_dropped`), plus jamais silencieux.
- **Provenance réellement exécutée** : `closure_rounds` quittait la fonction
  (`return`) au premier tour sans graine — la passe de provenance et la
  closure finale ne tournaient jamais (« 0 data bytes static » partout).
- **Closure par flot garanti** : un successeur d'instruction exécutée (ou
  d'une ligne droite déjà garantie) traverse une marque heuristique `table`
  du scan de pointeurs — le flot de contrôle prouve une instruction. La
  garantie tombe après un `CALL`/`RST` (données en ligne après un appel) ;
  padding, data verbatim et opcodes illégaux arrêtent toujours. Chaque état
  est visité au plus deux fois (garanti / non garanti) : borné.
- **Sources sœurs d'une copie** (`DP_DF_SIBLING`, classe `inferred-data`) :
  une copie ROM→VRAM *verbatim* (≥ 16 octets) dont l'adresse source est un
  mot d'une table ROM lue (mots contigus, non exécutés, lus ou pointeurs,
  même fenêtre, ≤ 64 entrées) rend les autres entrées de la table sources de
  même longueur — les tuiles d'un niveau jamais joué, chargées par le même
  chargeur. Refus comptés (une plage sœur sur du code naturel), plafonds
  comptés ; ligne stderr `copy siblings: tables, ranges, bytes (refused,
  caps)` ; compteurs `sib_*`. Une inférence ne masque jamais une observation.

Campagne `scan_all` bornée (300 s de jeu par ROM, `--jobs 7`, deux passes
parallèles ; le moteur est déterministe : deux passes de référence
identiques à l'octet) :

| ROM | 0.13 (référence) | 0.22 | résidu |
|---|---|---|---|
| Super Mario Land | 99,826 % | 99,991 % | 114 → 6 o |
| Zelda LA | 91,70 % | 91,88 % | 43 513 → 42 590 o |
| Mystic Quest | 90,27 % | 90,81 % | 25 516 → 24 105 o |
| SML2 | 85,20 % | 86,85 % | 77 606 → 68 925 o |
| Pokémon Jaune | 77,55 % | 80,30 % | 235 455 → 206 592 o |

La part déduite **baisse** sur SML2 et Pokémon : les copies des sessions sont
de l'observation nouvelle. Aucun octet de code n'est étiqueté data par la
règle des sœurs (contrôle : décodage des plages nouvellement déduites).

Règles essayées puis **écartées** (elles étiquetaient du code en data) :

- *bords mixtes code|data* (trou après un terminateur `RET`/`JP`, ou avant du
  code atteint par saut) : sur Zelda, ~43 % des octets ainsi déduits se
  décodent en vraies routines jamais exécutées (`call $3B8D … ret`) ;
- *segments entre cibles d'une table de pointeurs copiée* : une table de
  routines non exécutées (Zelda 1:$6027) passe pour des segments de données ;
  exiger une lecture observée du segment la rend inopérante là où il n'y a
  pas de jeu.

Limite connue de la règle préexistante `data|data` (≤ 1024 octets) : une
marque `table` (heuristique) compte comme bord de data ; des routines non
explorées encadrées de faux pointeurs deviennent ainsi `inferred-data`
(vu sur Zelda 6:$53B8, Pokémon 15:$6870). L'exclure entièrement fait
s'effondrer la carte (Mystic 90 % → 53 %) : dans les banques de tuiles la
règle est juste ; elle reste donc, documentée.

Super Mario Land : les 6 octets restants (1:$58D1, $5915, $592D–$592F, $5953)
sont dans le flux de niveau du monde 4, comme les tuiles de 1:$47F2–$4FB1
(désormais `inferred-data` par la règle des sœurs). Le monde 4 n'est jamais
joué : les films TAS désynchronisent au jeu bonus de 1-3 — lot tiré de
`DIV & 3` en $3E7D ; un décalage de phase de DIV donne le bon lot, puis
l'aléa des poissons de 2-1 (DIV encore) diverge : la phase de DIV n'est pas
reproduite au cycle près par rapport à VBA/Gambatte.

**Identité des films TAS** : l'attribution des films par `scan_all.py` se
fait au nom de fichier ; deepeel vérifie maintenant l'identité de la ROM
enregistrée dans le film — SHA-1 du `Header.txt` BizHawk, checksums d'en-tête
et global de l'en-tête VBM ($31-$33). Un film d'une autre révision est
**refusé** et journalisé (`TAS … refused: recorded on another ROM`),
`--tas-any-rom` le force. Sur Super Mario Land World, quatre des sept films
visaient la Rev A et désynchronisaient par construction (Gambatte lui-même
décroche en 2-1 en rejouant le BK2 Rev A sur la ROM World).

**Fidélité de la machine** : les écarts entre m0boy et deux références
indépendantes (SameBoy et Gambatte, identiques entre elles instruction par
instruction et cycle par cycle sur la zone étudiée) sont corrigés dans le
runtime m0boy ; deepeel compile ce runtime avec `GBL_ACCESS_BLOCK=1`
(blocage VRAM/OAM par mode). Rapport : `docs/m0boy-fidelite.fr.md` (rétroporté dans m0boy, commit `645df84`).

### Compatibilité TAS hors de m0boy, profil VBA 1.7.2, diagnostic Rev A (0.25.0)

**Séparation** : m0boy ne garde que les corrections matérielles (fidélité
DMG vérifiée contre SameBoy et Gambatte). Les réglages de synchronisation de
film (`gbl_sync_div_skew`, `gbl_sync_vba_off_clock`) ne sont pas du
matériel : ils vivent dans deepeel, `cmake/m0boy-tas-compat.patch`, appliqué
à une **copie** du runtime dans l'arbre de build (`m0boy/cmake/gb_variants.cmake`,
`DP_GBL_PATCH`). Si m0boy évolue au point que le patch ne s'applique plus, la
construction s'arrête en le disant.

**Profil VBA 1.7.2** (VBM de version mineure 0 : VBA 1.7.2 rerecording
jusqu'à VBA-rr v23.0, cœur « V7 ») :

- l'entrée de la trame k est lue à la k-ième vblank (pas à la mise sous
  tension, contrairement à v23.1+/v24 et BizHawk) ;
- aucune trame tant que le LCD est éteint (une toutes les 600 longueurs de
  trame au plus, pour que le crochet de trame de l'hôte tourne encore) ;
- au rallumage, la ligne 0 dure dix lignes en mode 0 (VBA charge la durée du
  mode 1), sans le front STAT LYC=0 immédiat.

Profil **partiel**, assumé : ces cœurs ont aussi des défauts CPU que deepeel
ne reproduit pas (`RES b,(HL)` en 12 cycles au lieu de 16, réveil de HALT sur
STAT/timer décalé, DIV à 0 au démarrage). Ils s'accumulent dans la phase de
DIV, et le jeu bonus de 1-3 tire `DIV & 3` : sur Super Mario Land Rev A,
TheAxeMan (rr 9), xenos (rr v19.2) et mugg-hard (v21) suivent désormais le
cœur V7 trame pour trame jusqu'au jeu bonus (puis 2-1) au lieu de mourir en
1-2, mais le prix tiré diffère (V7 lit $D2, m0boy $D3) et le film décroche.
Le cœur V7 lui-même ne synchronise pas xenos (enregistré sur une version
antérieure, introuvable à l'identique). Le film BizHawk « Small Only 100% »
est enregistré en mode GBC (matériel CGB non émulé).

Couverture Rev A inchangée (observation de l'outil) : 99,7 %, 170 octets du
contenu des mondes 3 et 4, que seul un film synchronisé jouerait.
Super Mario Land World : toujours 100,0 % (0,0 % déduit) avec le patch.

### Carte PNG compressée, 1 pixel par octet, chaleur d'usage pour m0boy (0.26.0)

- **PNG par défaut et compressé** : `--map P` écrit le PNG sauf si P finit
  par `.map` ou `.txt` (texte) ; sans extension, `.png` est ajouté. L'image
  passe par zlib (niveau 9, `compress2`) au lieu de blocs DEFLATE « stored »,
  et toutes les charges utiles vont dans des chunks **zTXt** (zlib), snapshots
  compris (`deepeel_snapshot`). Les anciens fichiers (stored, tEXt) restent
  lisibles. zlib devient une dépendance (`find_package(ZLIB)`).
- **1 pixel = 1 octet** : chaque banque est une tuile de 128×128 pixels (une
  ligne par 128 octets), colorée par la classe exacte de chaque octet — les
  vraies zones, plus de cellule de 64 octets à la classe dominante. À droite
  de chaque banque, un **panneau de chaleur** de même géométrie : usage joué,
  échelle log2, du violet sombre au jaune pâle (légende en bas).
- **Usage réel seulement** : `play_exec_hits` / `play_data_hits` comptent les
  instructions exécutées (octet d'opcode) et les octets ROM lus par les
  sessions jouées (TAS, aléatoire, attract, humain), jamais les chemins forcés
  du fork-explorer. Tous les compteurs par octet saturent à 2³²−1 au lieu de
  reboucler ; les plafonnements sont comptés (`hits_saturated`, rapport texte
  et JSON).
- **Statistiques par zone** (`src/report/heat.c`) : une zone = une ligne du
  `.map` ; octets, exécutions et lectures jouées, rang par usage, et
  **ensemble chaud** (les zones qui portent 90 % de l'usage). Sorties :
  top 20 dans le rapport texte, bloc `heat` du JSON et de `deepeel_meta`,
  chunks du PNG :
  - `deepeel_heat` : `bank start end class bytes exec reads rank hot`, toutes
    les zones ;
  - `deepeel_cov` : le `.cov` joué (hits 32 bits des sessions), débuts
    d'instruction seulement, plages de données prouvées en une ligne avec une
    5ᵉ colonne de longueur ;
  - `deepeel_rom` : lectures jouées par page de 256 octets (format
    `--rom-profile` de m0boy).
- `--cov` garde son format (hits désormais 32 bits, plus plafonnés à 0xFFFF).
- **m0boy** lit ce PNG : `gbrecomp --coverage x.map.png` prend `deepeel_cov`
  (classement du budget de flash par les comptes joués) et, sans
  `--rom-profile`, `deepeel_rom` pour choisir les blocs ROM résidents.
- **m0boy lit aussi le `.cov` directement** (interface de consommation, axe 9
  du plan) : `--coverage campagne.cov` — le format « gbl coverage v1 » de
  deepeel est le format natif du recompilateur (`bank addr flags(1=exec,
  2=entry,4=speculative,8=data) hits`, plages de données prouvées avec une
  5ᵉ colonne de longueur). Une campagne deepeel complète pilote donc la
  recompilation sans découverte propre côté m0boy. Mesure bout-en-bout
  (Super Mario Land World, `.cov` de la campagne TAS deepeel, 42 706
  enregistrements) : 6 963 instructions compilées en 74 régions,
  **interpreter-only 0**, 21 125 enregistrements de données prouvées laissés
  en données — la recompilation sans interpréteur tient déjà sur une
  couverture partielle ; ce qui reste à 100 % est la couverture elle-même
  (axe 10), pas le repli.

Super Mario Land World (TAS muggv3) : PNG de 146 Ko contre 155 Ko pour
l'ancien format, qui ne portait qu'une image par cellules de 64 octets et le
`.map` (image + carte : 26 Ko au lieu de 155 Ko) ; l'ensemble chaud tient en
23 zones, 7 241 octets (moteur en banque 0, banque 3). Observations de
l'outil, pas des mesures de matériel.

## Contre-vérification de l'audit du cœur (27/12/2026)

- m0boy : RAM cartouche des MBC3 à horloge, port série (décalage, horloge rapide CGB, annulation) et `F` après le boot
  CGB ; `m0boy-tas-compat.patch` régénéré, ses correctifs de RAM et de série étant passés dans le runtime.
  Détail : [gameboy-conformite](../../audits/gameboy-conformite.fr.md).
- m0boy (suite) : RAM cartouche sans mappeur (types `$08/$09`) accessible dès le reset.

## HLE de boot branché et palettes CGB relevées (28/12, deepeel 0.622.0)

Étape H1 du [plan SM83](../RECOMPILATION-SM83.fr.md) et relevé des palettes. Observations de l'outil.

- `gbl_reset` exécute le boot DMG en natif ; cartouche CGB : registres de passation (H2). Détail dans
  [HLE.fr.md](HLE.fr.md). Versions firmware : META 0.10.81, Pokitto 0.10.42, PC 0.2.9, ESPboy 0.3.12, AKA 0.3.9,
  ODROID 0.1.1.
- Coût, Super Mario Land, avec le HLE contre `gbl_skip_boot` : META +3 572 octets de flash, RAM égale ;
  Pokitto +3 576 octets, RAM égale ; ESPboy +3 384 octets de flash, +48 octets de RAM. Démarrage : 12 ms sur le PC
  de développement (`-O3`), non mesuré sur console.
- Films rejoués, capture par trame (empreintes) identique au binaire de référence du 28/12 : 17 films Super Mario
  Land (VBM et BK2 5867S, films entiers) et Cristal mrwint (12 000 premières trames, vrai boot ROM CGB). Non
  comparés : 6596M (rejeu ancré qui s'arrête aussitôt, avant comme après), brouillon Link's Awakening DX (non résolu
  par la base TASVideos).
- `desync gb-boot` DMG, vrai boot ROM contre HLE : registres, horloge, E/S, VRAM, OAM, HRAM et WRAM identiques ;
  4 octets du bloc d'état diffèrent (`78` contre `00`, 57 octets avant la fin). Même écart avec le binaire de
  référence : antérieur, champ non identifié.
- Effet du démarrage réel sur une fixture m0boy : la passation a lieu à LY=152, écran allumé, VBlank en attente. La
  fixture de `meta_target_end_to_end` écrivait en VRAM pendant le balayage (gestionnaire VBlank dès `ei`, remplissage
  de carte) : `IF` effacé et remplissage lancé à LY=128.
- Un logo ou une somme d'en-tête invalide verrouille la machine. Les fixtures deepeel écrivent désormais le logo ;
  `gb_boot` l'efface pour garder le chemin d'échec.

## HLE du boot CGB Rev 1 : passation (28/12, deepeel 0.623.0)

Détail et vérifications dans [HLE.fr.md](HLE.fr.md). Observations de l'outil.

- `gbl_reset` exécute le programme CGB1 en natif pour une cartouche CGB (PC et deepeel) : l'exploration et `play`
  d'une cartouche CGB partent désormais de la passation du vrai boot, sans fichier.
- Les « 4 octets du bloc d'état » du 28/12 : `compat.insn_cyc`, le début d'instruction que tient le runtime patché.
  `desync` nomme maintenant les champs de l'état (`gbl_state_describe`) et le HLE pose ce champ.
- `gb-boot` comparait les cartouches CGB aux tailles DMG (`vram1` et banques WRAM absents des domaines) et bootait
  une cartouche DMG en mode DMG sur le boot ROM CGB ; les deux sont corrigés.
- Coût flash du programme CGB sur Cortex-M0+ (`-Os`, objet `gbl_boot_hle.o`) : 31 401 octets contre 5 528, aucune
  RAM ; absent des firmwares (pas de mode CGB).

## State hash du harnais GB/GBC comparé à l'interpréteur (28/12, deepeel 0.623.0)

- `test_meta_target_e2e` compare maintenant `state_hash` des builds précis et Thumb précis à
  `--interp` (le build rapide reste hors comparaison : ses drapeaux morts diffèrent par conception).
  Avant correctif il échouait (`209155da21bb8a6f` contre `86afd66ba41c4d24`) ; le diagnostic par
  instrumentation du rappel d'image a montré le TIMA paresseux (`08` contre `00`) et `gbr.pc` au
  milieu d'une instruction (61 trames), sans autre écart sur 260 trames.
- `gbl_host.c` matérialise désormais TIMA par `gbl_io_rd(0x05)` avant de mélanger l'état et n'inclut
  plus `gbr.pc` dans `state_hash` (non défini au milieu d'une instruction) ; `meta_target_e2e` et
  `meta_cgb_e2e` (dont le test compare aussi `state_hash` précis/rapide à `--interp`) passent.

## Banc GBC dédié et `cov_loop_gbc` en mode couleur (28/12)

- `bench_gbc` construit maintenant une cartouche CGB-only (`0x143=$C0`) avec la cible `pc --cgb` :
  boucle de 9 instructions en banque WRAM 1 (`SVBK=1`), gestionnaire VBlank qui fait un GDMA de
  16 octets vers la banque VRAM 1 (`VBK=1`). Référence mesurée par `bench_platforms.py gbc`
  (`perf stat -e instructions:u`) : 53,19 instructions hôte par instruction invitée (interpréteur
  158,15), consignée dans `bench_reference.json` et `CONVENTIONS-PLATEFORMES.fr.md`.
- `cov_loop_gbc` passe en cible `pc --cgb` sur une fixture CGB-only qui écrit/relit les banques
  WRAM et VRAM puis lance un GDMA ; contrôle direct : 1 ligne initiale, 36 manques compilés, aucun
  manque restant, empreintes identiques au passage `--interp`.

## rtcode : départs d'instruction fournis par deepeel seulement (28/12)

- `m0recomp` (`meta_emitter.cpp`, `load_rtcode`) ne parcourt plus les octets d'une ligne rtcode v1
  avec `op_length` : chaque ligne nomme un seul départ, son `pc` est la seule tête compilée.
- CTest `gb_rtcode_heads` : avant correctif, une ligne `c000 3e4218fe` compilait 2 instructions
  (`c000` et `c002`) et le test échouait ; après, elle en compile 1 et deux lignes contiguës
  `c020`/`c022` en compilent 2. Test vert.

## Recompilation : WRAM banquée CGB (30 décembre 2026)

Le code traduit par m0boy ignorait `SVBK` pour les adresses constantes `$D000–$DFFF` et leur écho (toujours la banque 1).
Trouvé par le différentiel `meta_random` étendu au CGB, corrigé dans l’émetteur (`GBL_WRAMX`). Les projets générés avant
ce correctif sont à régénérer. `desync syncpoints` compare désormais aussi la ligne d’état de chaque point commun.

Autre écart du même différentiel : un `EI` en fin de code traduit ne retardait pas l’interruption quand l’instruction
suivante n’était pas traduite. Corrigé (`gbl_ei_defer`), boucle assembleur M0+ comprise (assemblée pour Cortex-M0+,
non exécutée : ni console ni émulateur ARM sur ce poste).

## Table de cycles SM83 faussée puis corrigée (31 décembre 2026)

La relance de la conformité montrait trois pertes (`instr_timing`, deux `02-write_timing`). Dichotomie sur la
paire deepeel + m0boy : bon le 14 décembre à 13 h, cassé à 21 h. La table « matérielle » introduite alors comptait
`INC rr`/`DEC rr` 4 cycles et `LD ($FF00+C)` 12 ; les coûts réels sont 8. Les films n'étaient pas touchés, car
`gb_tas_tune` posait `gbl_sync_vba_cycles`, qui rétablissait les bonnes valeurs ; les jeux sans film l'étaient.

Corrigé dans m0boy (`gbl_cycles.h`), phase du diviseur au démarrage recalibrée (`0xD9D8`, boot de 23 384 564
cycles) ; l'option `gbl_sync_vba_cycles`, devenue sans effet, et `DEEPEEL_TAS_HWTIMING` sont retirés.
`tests/gbconform.c` gagne `GBC_SER` (texte série) et `GBC_SKIP` (démarrage sans boot).

## 2027-01-02 — coût du DMA OAM CGB au repos

Sur CGB, chaque accès mémoire du natif appelait `cgb_dma_conflict` puis `cgb_dma_sync`, même sans transfert (26 des
58 instructions x86 par instruction d'origine du banc). `gbl_core.c` sort désormais sans appel quand aucun transfert
n'est en cours ni en attente (`CGB_DMA_LIVE`). `bench_gbc` : 58,68 → 36,83.
