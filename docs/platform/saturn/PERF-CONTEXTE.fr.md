# Saturn : contexte de travail sur la vitesse (journal de session)

Fichier de travail : état, essais, succès/échecs, plan. Mis à jour au fil de
la session du 2026-12-08. Les nombres sont des observations de l'outil sur
cette machine (Radeon Rembrandt, 16 threads), pas des mesures de matériel.

## Rejeu de NiGHTS (14 décembre 2026)

Les écritures B-bus paient désormais leur temps de bus dans le modèle
matériel (`saturn_devices_tick`, coûts SCSP/VDP1/VDP2), derrière le define
`SAT_BBUS_WRITE_TICKS` ; il est actif dans le profil matériel et coupé dans le
profil de compatibilité Saturnus. Les comparaisons de performances doivent
donc préciser le profil et ce define.
Le [journal de synchronisation de NiGHTS](SYNC.fr.md)
détaille les mesures sur le film 3810M et la procédure de reproduction.

## Objectif

Le noyau Saturn (m0boy via `src/mach/saturn_machine.c`) reste trop lent,
surtout au passage des maisons qui tombent dans Clockwork Knight (0,6×
mesuré avant les derniers correctifs Vulkan). Utiliser `desync` / les
captures DSY3 pour vérifier qu'aucune optimisation ne change le
comportement, puis gagner du temps CPU.

## Entrées

- Disque : `/run/media/m/Windows/roms/saturn/clockwork/…(USA) (3S).cue`
- Film : `build-saturn/tasdb/movies/2052/4236M/ezgames69v3-clockworkknight.bk2`
  (50 667 trames, BizHawk 2.4.2, 460 trames BIOS sautées en HLE)
- Commande de base (sans son) :
  `SDL_AUDIODRIVER=dummy DEEPEEL_SATURN_TIMING=1 DEEPEEL_NO_PACE=1 build/deepeel saturn explore CUE --tas BK2 --dsy OUT.dsy3 --dsy-frames N --dsy-no-image`

## Journal

- Derniers commits (HEAD 679f7f94) : Vulkan VDP1/VDP2 (GPU, quads, ancres),
  option cartouche 4 Mio, Neo Geo. Rien de perf CPU côté noyau SH-2.
- Mesure 1 : trames 0-2500, CPU seul (`--dsy-no-image`) : 10,1 ms/trame
  d'émulation, 1,2 ms de sortie. Le passage lent n'est pas dans cette plage.

- Mesure 2 (fenêtre Vulkan, `--dsy-window`, NO_PACE) : trames 0-3000 ≈ 10,1 ms
  d'émulation + 1,6 ms de sortie ; 0-5700 ≈ 10,1 + 1,4 ; avec
  `DEEPEEL_SATURN_VDP1_VULKAN=1` la sortie monte à 2,6-3,7 ms (plus lent
  que VDP1 logiciel sur ces plages). Toujours > 1× : le passage à 0,6× est
  plus loin dans le film.
- Profil CPU (perf, 3000 trames) : `step_inner` 32 %, `sequential` 9 %,
  `dp_dsy_frame` 7 % (capture), `fetch` 6,5 %, `saturn_devices_tick` 5 %,
  `saturn_irq_ready` 4,5 %. Le code SH-2 est dans `~/dev/m0boy/targets/saturn/runtime/sh2.c`
  (table de décodage 64K et lots de cycles déjà en place). Pas de traductions
  natives dans ce build (`native words=0`).
- Garde-fou : la capture DSY3 des 3000 premières trames est identique octet
  pour octet entre interpréteur et chemin par défaut.
- Retours utilisateur : pousser à chaque avancée ; artefacts aux bords des
  textures sur le fond dessiné (à localiser, rendu Vulkan récent) ; tester avec
  le vrai BIOS (`/run/media/m/Windows/deepeel-data/bios/`) et pas le HLE.

- Mesure 3 : vrai BIOS US 1.00a (`--bios`) au lieu du HLE, trames 0-3000 :
  10,2 ms d'émulation + 1,2 ms de sortie, même vitesse que le HLE.
- Retour utilisateur : mes lancements (`explore --dsy`, boucle de rejeu
  CLI) atteignent 1,9× là où leur lancement donne 0,7×. Les mesures ci-dessus
  ne reflètent donc PAS le chemin lent. À mesurer : `saturn play`
  (`dp_saturn_live_frame`, thread d'émulation + présentation), avec le film.

- Fait : `saturn play --tas FILM` suit la boucle de rejeu (commit e2d80c40).
  Même vitesse que `explore` sur les 3 000 premières trames (10,2 ms).
- Succès : image identique HLE / BIOS réel aux trames de film 2000 et 5000.
- Piège : `/tmp` est un tmpfs ; les captures DSY3 l'ont rempli. Tout gros
  fichier va dans `/run/media/m/Windows/deepeel-data/saturn-session`.

## Plan

1. Localiser la trame lente (sonder des tranches de film).
2. `perf record` sur cette tranche, trouver le point chaud.
3. Optimiser sans changer le comportement : vérifier avec une capture DSY3
   avant/après (`desync` ou comparaison de domaines) — identique octet pour octet.
4. Noter ici succès/échecs, puis une ligne dans `docs/platform/saturn/MATERIEL.fr.md`.

## Succès

- Spécialisation par opcode (`SATURN_NATIVE_HEADER`, liste des opcodes
  séquentiels réellement exécutés : 3 147 sur 1 500 trames de Clockwork Knight) :
  10,80 → 10,12 ms/trame d'émulation (−6 %), capture DSY3 des 1 500 trames
  identique octet pour octet. Observation de l'outil, une machine. Le gain est
  faible : le coût de `step_inner` n'est pas l'aiguillage d'opcode. Non gardé en
  configuration (la liste vient d'un run) ; à générer par `m0recomp` depuis la
  couverture quand le build natif sera branché.

## Échecs / pistes éliminées

- `swap_side` par échange sur place (au lieu de trois copies) : DSY3 identique,
  aucun gain (10,80 → 10,84 ms/trame). Le « 14 % » venait d'un profil R-Type
  Leo ; sur Clockwork l'esclave est peu actif.
- `saturn_irq_ready` (5,5 %) : déjà gardée par `irq_pending` et TIER/FTCSR ;
  gain plafonné à 5 % au mieux, non tenté.
- Profil perf 9 000 trames de Clockwork (9,97 ms/trame) : `step_inner` 32 %,
  `v1_quad` 12,6 % (VDP1 logiciel, sur GPU dans la fenêtre), `sequential`
  7,5 %, `dp_dsy_frame` 7,1 % (capture seulement), `fetch` 5,9 %,
  `saturn_irq_ready` 5,5 %, `advance_frame` 4,7 %. La scène à 0,7× n'est pas
  dans les 9 000 premières trames de film.

- Profil NiGHTS 800 trames (18 décembre 2026, build sans LTO) : `step_inner` 46,7 %, `saturn_step_branch` 8,9 %, `sequential` 8,2 %,
  `cache_read` 7,0 %, `fetch` 5,8 %, `read_bus` 4,1 %. `perf annotate` de `step_inner` : environ 30 % de sa durée sur trois
  instructions qui suivent un chargement (prologue : état et table de décodage ; branchement de retour de `fetch`), aucune
  boucle interne isolable. Bench 1500 trames : 14,65 s (~100 trames/s). Le gain restant passe par la recompilation par blocs
  (décodage une fois par bloc, état en registres), pas par une micro-optimisation locale.

## GPU par défaut (2026-12-08)

- Fenêtre Vulkan : le rasterizer VDP1 (`vdp1.comp`) est actif par défaut ;
  `DEEPEEL_SATURN_VDP1_VULKAN=0` rétablit le logiciel. Le VDP2 est un shader
  (`vdp2.comp`) : NBG0-3 (cellules, bitmap, zoom), fenêtres (boîtes, tables de
  ligne, fenêtre sprite), calcul de couleur (ratio, additif, second écran,
  écran de ligne, CC étendu), ombre sprite, priorité et CC spéciaux, types de
  sprite 0-F, décalage de couleur, RBG0 (tables de paramètres A/B, modes
  coefficient et fenêtre, table de coefficients VRAM/CRAM, débordement d'écran,
  cellules et bitmap ; produits 64 bits par `imulExtended`, état par ligne en
  forme fermée). Mosaïque (MZCTL, NBG0-3 et RBG0, taille H/V) faite. Défilement vertical par cellule fait (SCRCTL bits 0/8, table VCSTA ; relu contre Ymir `vdp_renderer_sw.cpp::VDP2DrawNormalScrollBG` et `vdp_state.hpp` : adresse de table, entrée en bits 8-26 et entrelacement NBG0/NBG1 concordent ; l'entrée k est indexée par les cellules défilées franchies depuis le premier point de la ligne, pas par l'abscisse écran >> 3, corrigé. Non repris : le retard d'un cycle des lectures selon les motifs CYCxn, et la priorité de la mosaïque sur ce défilement). RBG1 fait (emplacement NBG0, paramètre de rotation B, registres NBG0 ; cas RBG0+RBG1 simultané non vérifié contre Ymir). Réduction faite (incrément ZMXIN/ZMYIN sur 3 bits entiers, appliqué aux tuiles comme aux bitmaps ; ZMCTL 1/2-1/4 non modélisé par Ymir non plus). Mesh VDP1 : déjà fait (damier, bit 8 du mode, `vdp1.comp` ; le mesh transparent d'Ymir est un enrichissement, pas le matériel). Gradation de couleur faite (CCCTL bits 12-15, moyenne à 3 points des points x-2, x-1, x de l'écran désigné d'après Ymir `Color888GradationMasked`, mode TV normal, CRAM mode 0, désactive l'insertion de la couleur de ligne) pour le sprite et NBG0-3 ; pas pour RBG0/RBG1 comme écran désigné. Absente du rendu logiciel de m0boy : seule la lecture du source d'Ymir et un test à la main la valident. Objectif : tout ce qui est possible sur le GPU, cible PC.
- Profil `saturn play` R-Type Leo (thread SH-2 = 97,6 %) : le CPU, pas la
  vidéo, domine ; `swap_side` (memcpy de 0x200 octets) ≈ 14 %. Un quantum de
  tranche maître/esclave n'apporte rien (8,4 ms/trame, sortie identique).
  Prochaine étape : deux contextes SH-2 sans échange d'état, puis un thread
  par SH-2 quand la cible a au moins 2 cores.

## Audit perf Saturn pendant le watch NiGHTS (2026-12-19)

Profil `perf --call-graph dwarf` du processus `desync run --watch` (thread principal, observation de l'outil) :

| Part | Coût |
|---|---|
| SH-2 : `step_inner` 28,6 %, `sequential` 9,4 %, `slave_catch_up` 6,7 %, `cache_read` 4,1 %, `fetch` 3,5 %, `saturn_step_branch` 2,9 %, bus 5 % | ≈ 62 % |
| Vidéo CPU : `v1_quad` 2,8 % (VDP1), readback Vulkan (`memcpy` libc) ≈ 10 % | ≈ 13 % |
| Surcoût du watch : LZ4 3,1 %, `dsy_encode` 2,5 %, comparaison d'écrans 1,6 % | ≈ 7 % |
| Périphériques : `saturn_devices_tick` 3,2 %, SCU DSP 0,7 %, 68k 0,7 %, CD 0,4 % | ≈ 5 % |

- Vulkan est déjà le rendu par défaut (`Saturn video: Vulkan`) ; le VDP2 est sur le GPU. `malloc`/`free` : 0,04 %, pas un coût.
- Faits (m0boy `bcd3935`) : table de drapeaux par opcode (`op_flags`, 64 Ko) dans `step_body` au lieu de deux décodages (table de 786 Ko) et d'une chaîne de masques ; `getenv` mis en cache dans le chemin du bus (1,4-1,9 % avant) ; dénominateurs constants dans `cd_clocks` ; mémoire hôte `HOST_CACHED` préférée pour le readback Vulkan. Sync inchangée (3000 trames : 1 trame > 5 %, la 495).
- Reste : `swap_side` (copie du contexte SH-2 à chaque rattrapage de l'esclave) ; la recompilation par blocs reste le seul levier de fond sur les 62 % du SH-2.

## Profil perf 2026-12-19 (2500 trames NiGHTS, sans watch, Vulkan)

`perf record` : `step_inner` 15 %, `saturn_devices_tick` 14 %, `bus_access` 9,6 %, `sequential` 5,8 %, `read_bus` 4 %,
`cd_advance_events` 3,4 %, `fetch` 3,4 %, `saturn_cd_advance` 3 %, `write_bus` 2,9 %, `slave_catch_up_run` 2,8 %.
`saturn_devices_tick` divisait par la durée de ligne quatre fois par appel : un cache de ligne (`line_of`, hors
sauvegarde, reconstruit par division après un chargement d'état ou un changement de mode) les remplace
(14,6 % → 13,7 %, 110 s → 107 s). Le coût restant est réparti : le tick est appelé après chaque instruction et
avance FRT, WDT, SCU DSP, DMAC, CD à chaque fois. Piste suivante : regrouper les ticks jusqu'au prochain évènement
dû (changement de timing, donc à valider par le watch). `slave_catch_up`/`swap_side` (m0boy `0436d7f`) : sortie
anticipée en ligne et échange des contextes CPU sur place.
`dp_core_report` plantait en fin d'un `desync run` sans drapeaux de couverture (`flags` NULL) : garde ajoutée.

## Chemin rapide CD pendant le flux de secteurs (2026-12-19)

Profil `perf` de 800 trames NiGHTS (observation de l'outil) : `saturn_devices_tick` 14,6 %,
`cd_advance_events` 3,6 %, `saturn_cd_advance` 3,2 %. Un compteur temporaire sur 74,7 M de ticks a
montré que presque tous (74 735 111) quittaient le chemin rapide parce que `pend_count != 0` : NiGHTS
lit en continu. Or, sans recherche en cours, un tick de flux se réduit à `pace_acc += cycles` tant que
l'accumulateur n'atteint pas la période d'un secteur. `saturn_cd_advance` traite maintenant ce cas sans
appeler `cd_advance_events` (hors mode `DEEPEEL_SAT_DRIVE_FAST`).

Mesure A/B (1500 trames, `desync run` sans référence, deux passes chacune) : 55,8 s contre
56,6 s et 56,8 s, soit environ 1,5 %. Le DSY3 `m0boy.dsy` est identique octet pour octet
(`b0f9202d9e5a8fe5` en tête de SHA-1) : aucun effet sur la synchro. Le gain reste modeste ; le coût
dominant est l'interprétation SH-2 (`step_inner` 15,1 %, `bus_access` 9,3 %, `sequential` 5,9 %).

## Profil du watch en cours (2026-12-19, `perf record -p` du processus d'exploration, 20 s, observation de l'outil)

`step_inner` 19,5 %, `saturn_devices_tick` 12,9 %, `sequential` 7,1 %, `slave_catch_up_run` 4,9 %, `read_bus` 4,2 %, **`hw_probe` 2,7 %**,
`cache_read` 2,6 %, `cd_advance_events` 2,6 %, `saturn_cd_advance` 2,5 %, `fetch` 2,5 %, `saturn_snd_tick` 1,7 %, libc (`memcpy`/`memcmp`) ≈ 7 %,
`saturn_poke_state` 1,7 %, LZ4 2,3 %, `dsy_encode` 1,7 %. Les 7 % de libc, `hw_probe` et `saturn_poke_state` sont du surcoût du watch/de l'observation, pas du SH-2.

`saturn_devices_tick` est plat (aucune ligne au-dessus de 6 %) ; à chaque vidage il réécrit HCNT, VCNT et TVSTAT (`vdp2reg_set` ×5, `saturn_is_pal`, divisions
évitées par `line_of`). **Piste (non faite, à valider par un A/B après le run, jamais pendant)** : calculer ces trois registres à la lecture du VDP2 à partir de
`cycles + owed` au lieu de les entretenir à chaque vidage ; ils sont déjà marqués volatils dans le typemap. Autres pistes : regrouper `saturn_snd_tick` (68k) sur
l'échéance du prochain évènement, éviter `hw_probe` quand aucune sonde n'est armée.

## Essai : garde sur HCNT/VCNT/TVSTAT (2026-12-19, annulé)

Banc : `deepeel saturn explore … --replay-only --dsy` sur 2500 trames NiGHTS (observation de l'outil), référence 91 s deux fois, DSY `394b9234bfcffa69`.
Avec une garde qui saute la réécriture des trois registres tant que le point (4 cycles) et la ligne ne changent pas : DSY identique, mais 100 s puis 94 s,
donc aucun gain mesurable (le coût de `saturn_devices_tick` n'est pas là). Code retiré. Reste à tenter : regrouper les ticks jusqu'au prochain évènement dû.

## Profil perf du rejeu NiGHTS, 3 000 trames (2026-12-19)

`perf record -F 499 -g` sur `deepeel saturn explore … --replay-only --dsy-frames 3000` (build-nolto, compat none) :
`step_inner` 32,5 %, `sequential` 10,5 %, `slave_catch_up_run` 6,8 %, `saturn_devices_tick` 5,4 %, `cache_read` 4,3 %,
`fetch` 4,3 %, `saturn_step` 3,6 %, `read_bus` 3,5 %, `write_bus` 2,9 %, `v1_quad` 2,1 %, `dsy_encode` 1,8 %. L'annotation de
`sequential` est plate (aucune instruction au-dessus de 4,5 %) : c'est le décodage par `switch` d'un interpréteur, sans point
chaud trivial. Un gain mesurable passe par la traduction en blocs (B0-B4 de `RECOMPILATION.fr.md`), pas par une retouche locale.
