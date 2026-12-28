# Variables d’environnement

Table des variables lues par le code (`getenv`), générée depuis `src/` le 2026-12-03 : 110 variables.
La colonne « Rôle » reprend le commentaire du code quand il existe ; les rôles ajoutés en 2026-12-03 sont déduits d’une lecture de l’usage dans le code (à confirmer).
Aucune de ces variables n’est requise pour un usage normal : ce sont des réglages de mesure et de débogage.

**Table incomplète (à vérifier)** : le 27 décembre 2026, `src/` lit 226 noms distincts par `getenv` ; elle est à régénérer.

| Variable | Rôle (commentaire du code) | Fichiers |
|---|---|---|
| `DEEPEEL_AUTO_KEEP` | test control: the forks keep their coverage files | `explore/auto.c` |
| `DEEPEEL_COMPAT_DIR` | répertoire des profils de compatibilité émulateur (défaut `profiles/compat`) | `core/emuprofile.c` |
| `DEEPEEL_DEBUG_CGB_HRAM` | débogage : fichier dont le contenu remplace la HRAM après la boot ROM CGB | `mach/gb_machine.c` |
| `DEEPEEL_DEBUG_CGB_WRAM` | débogage : fichier dont le contenu remplace la WRAM après la boot ROM CGB | `mach/gb_machine.c` |
| `DEEPEEL_DEBUG_WATCHR` | desync diagnostics | `mach/m0boy.c` |
| `DEEPEEL_DEBUG_WATCHW` | desync diagnostics | `mach/m0boy.c` |
| `DEEPEEL_DEBUG_WATCHWR` | "lo-hi" hex range, desync diagnostics | `mach/m0boy.c` |
| `DEEPEEL_DIVERGE_FRAMES` | enregistreur de vol : nombre de trames consécutives au-delà du seuil qui déclenchent la divergence | `explore/core.c` |
| `DEEPEEL_DIVERGE_PCT` | enregistreur de vol : seuil d’écart d’écran (en %) de la détection de divergence | `explore/core.c` |
| `DEEPEEL_DIVERGE_TOL` | enregistreur de vol : tolérance par pixel de la détection de divergence | `explore/core.c` |
| `DEEPEEL_WATCH_STALL_S` | watch : secondes sans avancée avant abandon (défaut 10) ; à relever sur une machine chargée | `core/desync_watch.c` |
| `DEEPEEL_DSY_BOUNDARY_FORCE` | force la phase de frontière de trame SNES du pilote snes9x (défaut : profil de compatibilité) | `core/desync_run.c` |
| `DEEPEEL_DSY_DIGEST` | transmis au sous-processus de capture : « 0 » désactive le condensé par trame | `mach/gb_machine.c` |
| `DEEPEEL_DSY_DIRECT` | `0` rétablit la boucle de l'explorateur pour un rejeu simple ; par défaut un rejeu (`--replay-only`, sans reprise d'état) passe par la boucle directe, sans machinerie de fourches | `explore/core_workers.c` |
| `DEEPEEL_DSY_ASYNC` | `0` écrit les DSY dans le thread d'émulation ; par défaut un thread écrivain fait le diff, LZ4 et `fwrite` (capture sans lecteur en direct) | desync `desync.c` |
| `DEEPEEL_DSY_HASH` | chemin d'un flux `.dsh` (« DSH1 ») : un hash 64 bits par trame et par domaine, écrit à côté de la capture ; `deepeel desync A.dsh B.dsy` compare au niveau hash (première trame/domaine qui diffère) | desync `desync.c`, desync `desync_hash.c` |
| `DEEPEEL_DSY_SNAP` | un enregistrement complet toutes les N trames (défaut 240) ; une table « DSIX » en fin de fichier permet `deepeel desync … --from TRAME` (saut au snap précédent puis rejeu des diffs) | desync `desync.c`, desync `dsy_reader.c` |
| `DEEPEEL_DSY_DOMAINS` | règles `NOM`, `NOM@DE-A`, `*@DE-A` (`*` = tous les blocs, bornes de trames incluses, l'une ou l'autre omissible) : seuls les blocs ainsi retenus sont écrits dans le DSY, par trame (toutes plateformes) ; vide = tous. `desync run --capture RÈGLES` la transmet au côté m0boy | desync `desync.c`, `core/desync_run.c` |
| `DEEPEEL_DSY_COMPRESS` | `0` écrit les blocs DSY4 sans zstd (lisibles par `tools/dsy4read.py` sans module zstd) | desync `desync.c` |
| `DEEPEEL_DSY_ZSTD` | niveau zstd des pages DSY4 (défaut 3) | desync `desync.c` |
| `DEEPEEL_EVLOG` / `REF_EVLOG` | chemin du journal d'événements estampillé (deepeel / oracle) ; `…_FRAMES=DE:A`, `…_KINDS=sélecteur`, `…_MEM=ADDR:LONG,…` (voir `docs/DESYNC.fr.md`) | desync `evlog.c` |
| `DEEPEEL_DSY_FRAMES` | nombre de trames de la fenêtre de capture desync | `core/timing_trace.h`, `explore/core.c` |
| `DEEPEEL_DSY_FROM` | première trame de la fenêtre de capture desync | `core/timing_trace.h`, `explore/core.c` |
| `DEEPEEL_DSY_SNES_BOUNDARY` | phase de frontière de trame SNES (nom du profil, ou entier) | `deepeel.c` |
| `DEEPEEL_DSY_STRIDE` | échantillonne une trame sur N dans la capture desync | `deepeel.c`, `explore/core.c` |
| `DEEPEEL_DSY_TIMING_TRACE` | set by `desync run --timing-trace`: the core's instruction trace | `core/desync_ref.c`, `core/desync_src.c`, `core/timing_trace.h` … |
| `DEEPEEL_DSY_TIMING_WATCH` | --timing-watch: the bus writes as well | `core/desync_ref.c`, `core/desync_src.c`, `explore/core.c` … |
| `DEEPEEL_DSY_TIMING_WATCH_ONLY` | « 1 » : la trace de timing ne suit que les adresses surveillées | `core/desync_ref.c`, `mach/snes_machine.c` |
| `DEEPEEL_FCEUX` | chemin de l’exécutable FCEUX de référence (défaut : `~/dev/fceux/build2/src/fceux`) | `core/desync_run.c`, `core/desync_src.c` |
| `DEEPEEL_FCEUX_LUA` | chemin du script Lua passé à FCEUX | `core/desync_src.c` |
| `DEEPEEL_FCEUX_NEWPPU` | active le nouveau PPU de FCEUX pour la référence | `core/desync_src.c` |
| `DEEPEEL_FLIGHT_DIR` | répertoire racine de l’enregistreur de vol (images d’écran avant divergence) | `deepeel.c`, `explore/auto.c`, `explore/core.c` |
| `DEEPEEL_FLIGHT_DISK_EVERY` | enregistreur de vol : période (en trames) d’écriture sur disque | `explore/core.c` |
| `DEEPEEL_FLIGHT_MB` | enregistreur de vol : budget mémoire en Mo | `explore/auto.c`, `explore/core.c` |
| `DEEPEEL_FLIGHT_RAM_EVERY` | enregistreur de vol : période (en trames) de capture en RAM | `explore/core.c` |
| `DEEPEEL_GBS_MATCH` | seuil (0–1, défaut 0,9) de ressemblance pour rattacher un code GB à un morceau GBS | `deepeel.c` |
| `DEEPEEL_GB_PATH_STEPS` | short paths, many entries: Zelda 39 M steps 4x the natural bytes of 100000-step paths | `deepeel.c` |
| `DEEPEEL_GB_POINTER_SEEDS` | nombre maximal de graines du balayage de pointeurs GB (défaut 0 : désactivé, ses départs sont surtout des données) | `deepeel.c` |
| `DEEPEEL_HISTORY_DUMP_MAX` | SNES : nombre maximal d’entrées de l’historique écrites dans le dump | `mach/snes_machine.c` |
| `DEEPEEL_HISTORY_EVENTS` | SNES : liste des évènements enregistrés dans l’historique | `mach/snes_machine.c` |
| `DEEPEEL_KDUMP` | débogage : fichier où le noyau écrit une trace de ses pas (m0boy) | `mach/m0boy.c` |
| `DEEPEEL_KWRAM` | <n>:<file>: WRAM at vblank n | `mach/m0boy.c` |
| `DEEPEEL_LIVE_DUMP` | control output: what the window shows, once a second | `explore/auto.c`, `gui/livewin.c` |
| `DEEPEEL_LOCAL_FREE_CAP_GB` | test control: pretend the local disk has at most N GiB free | `explore/auto.c` |
| `DEEPEEL_MAPWIN_DUMP` | test hook: the last drawn map as a binary PPM | `gui/windows.c` |
| `DEEPEEL_MD_OWN_NAME` | nom affiché pour la légende de la fenêtre MD de l’outil (face à la référence) | `gui/windows.c` |
| `DEEPEEL_MIDX_DEBUG` | every hit with its tier, position and game key | `core/music_index_seeds.c` |
| `DEEPEEL_NATIVE_LOAD_STATE` | reprise de la référence native : `trame:fichier` de l’état à charger | `core/desync_ref.c` |
| `DEEPEEL_NATIVE_SAVE_STATES` | trames (liste) dont la référence native sauvegarde l’état | `core/desync_ref.c` |
| `DEEPEEL_NATIVE_STATE_DIR` | répertoire des états sauvegardés par la référence native | `core/desync_ref.c` |
| `DEEPEEL_NO_SEGA_CLOSURE` | C3 option B: the provenance closure inside the kernel | `platform/sega/command.c` |
| `DEEPEEL_NO_WINDOW` | si défini, l’exploration automatique n’ouvre pas la fenêtre SDL | `explore/auto.c` |
| `DEEPEEL_PCE_REF_CORE` | `pce` ou `pcehawk` : force le profil de cœur PCE d’un film rejoué sur un autre cœur que celui de son en-tête | `platform/pce/tas.c` |
| `DEEPEEL_REF_WAIT_S` | délai d’attente (s) d’une image de la référence dans la fenêtre watch (défaut 2) | `gui/fbwatch.c` |
| `DEEPEEL_SCREEN_EVERY` | période (en trames) d’écriture des images d’écran du flux `.scr` | desync `screencmp.c` |
| `DEEPEEL_SCREEN_OUT` | fichier `.scr` où l’écran est enregistré pour la comparaison d’écran | desync `screencmp.c`, `explore/core.c` |
| `DEEPEEL_SCREEN_PCT` | seuil d’écart d’écran (en %) du verdict de comparaison (`--screen-pct`) | `core/desync_run.c` |
| `DEEPEEL_SCREEN_REMAP` | 0: compare the RGB values themselves | desync `screencmp.c` |
| `DEEPEEL_SCREEN_TOL` | tolérance par pixel de la comparaison d’écran (`--screen-tol`) | `core/desync_run.c` |
| `DEEPEEL_STOP_ON_DIVERGE` | enregistreur de vol : arrête le rejeu à la première divergence | `explore/core.c` |
| `DEEPEEL_TASDB` | the same root as the tasdb module | `core/desync_run.c`, `core/tasdb.c`, `explore/auto.c` |
| `DEEPEEL_TAS_CGB_BIOS` | chemin de la boot ROM CGB utilisée pour rejouer un film GBC | `deepeel.c` |
| `DEEPEEL_TAS_DIVEXTRA` | GB, film BizHawk : décalage de DIV ajouté (défaut 0xFE4D) | `mach/gb_machine.c` |
| `DEEPEEL_TAS_DIVSKEW` | GB, film Gambatte : biais de DIV appliqué au rejeu | `mach/gb_machine.c` |
| `DEEPEEL_TAS_HALTSND` | GB : réglage de l’arrêt du son pendant HALT (profil de compatibilité) | `mach/gb_machine.c` |
| `DEEPEEL_TAS_HRAM` | débogage : fichier où la HRAM est écrite à chaque trame du rejeu | `explore/core.c` |
| `DEEPEEL_TAS_INSTR` | débogage : fichier de trace d’instructions (cycle, pc, registres) du rejeu m0boy | `mach/m0boy.c` |
| `DEEPEEL_TAS_INSTR_IF` | ajoute IF/IE/LY à chaque ligne de la trace d’instructions | `mach/m0boy.c` |
| `DEEPEEL_TAS_INSTR_WIN` | fenêtre (plage de trames ou de cycles) de la trace d’instructions | `mach/m0boy.c` |
| `DEEPEEL_TAS_IRQTRIM` | GB : cycles retranchés au dispatch d’interruption (défaut 20) | `mach/gb_machine.c` |
| `DEEPEEL_TAS_LYLAG` | GB : retard de lecture de LY, en cycles (défaut 1) | `mach/gb_machine.c` |
| `DEEPEEL_TAS_MASKS` | the movie as tools/lr_dsy masks (U D L R B A Select Start), for the reference side | `deepeel.c` |
| `DEEPEEL_TAS_NOECHO` | désactive l’écho de l’ancienne entrée (`echo_old`) d’un film | `mach/gb_machine.c` |
| `DEEPEEL_TAS_NOINIT` | désactive l’initialisation de la RAM propre au film VBA/BizHawk (RAM à zéro) | `mach/gb_machine.c` |
| `DEEPEEL_TAS_NOMODE3` | désactive l’horloge de VBlank Gambatte | `mach/gb_machine.c` |
| `DEEPEEL_TAS_OFFCLOCK` | GB, film VBA : décalage d’horloge hors-cycle (défaut 2) | `mach/gb_machine.c` |
| `DEEPEEL_TAS_PADDELAY` | GB, film GBHawk : délai de la manette en cycles (défaut 14481) | `mach/gb_machine.c` |
| `DEEPEEL_TAS_PPUPHASE` | GB, film BizHawk : phase du PPU en cycles (défaut 405) | `mach/gb_machine.c` |
| `DEEPEEL_TAS_RTCOFF` | GBC, BizHawk 2.3.2 : décalage du diviseur de l’horloge RTC, tiré du film | `mach/gb_machine.c` |
| `DEEPEEL_TAS_SNES_COMPAT` | nom du profil de compatibilité SNES (ex. `lsnes-v085`) | `deepeel.c` |
| `DEEPEEL_TAS_WRAM` | débogage : fichier où la WRAM est écrite à chaque trame du rejeu | `explore/core.c` |
| `DEEPEEL_TAS_WRAM_BASE` | débogage : adresse de base de la WRAM écrite par `DEEPEEL_TAS_WRAM` | `explore/core.c` |
| `DEEPEEL_WATCH_REF` | chemin du flux d’images de la référence affichée par la fenêtre watch | `explore/ref_feed.h` |
| `DP_LR_PAD_DEVICE` | force the port-1 controller type (e.g. 0x101 = GPGX "MD Joypad 3 Button", 0x201 = 6 Button) | `mach/libretro.c` |
| `DP_MD_DSY_FROM` | DP_MD_DSY_STRIDE=N: write every N-th V-int only (long movies) | `mach/mdmach.c` |
| `DP_MD_DSY_STRIDE` | MD : n’écrit qu’un V-int sur N (longs films) | `mach/mdmach.c` |
| `DP_MD_DSY_TO` | MD : dernier V-int de la fenêtre de capture (avec `DP_MD_DSY_FROM`) | `mach/mdmach.c` |
| `DP_MD_DSY_VINT` | MD : numéro de V-int cible de la capture desync | `mach/mdmach.c` |
| `DP_MD_DSY_ZRAM` | DP_MD_DSY_ZRAM=1: add the 8 KiB Z80 RAM block "zram" (Z80 handshake debugging) | `mach/mdmach.c` |
| `DP_MD_GENS` | MD : profil Gens-rr (horloge de clown, DMA, manette sur la ligne 0) ; chaque réglage reste surchargeable | `mach/mdmach.c` |
| `DP_MD_LINESCREEN` | MD : conserve un écran par ligne (débogage des effets H-int) | `mach/mdmach.c` |
| `DP_MD_PAD_LINE0` | MD : l’entrée d’une trame est verrouillée à la première ligne active (Gens-rr), pas au V-int d’ouverture | `mach/mdmach.c` |
| `DP_MD_PCLOG` | diagnostic: instruction PCs in V-int window a:b, optional pc range lo:hi | `mach/mdmach.c` |
| `DP_MD_PCLOG_V` | diagnostic: instruction PCs in V-int window a:b, optional pc range lo:hi | `mach/mdmach.c` |
| `DP_MD_SHOT` | MD : préfixe des PPM d’écran écrits pendant la fenêtre `DP_MD_SHOT_FROM/TO` | `mach/mdmach.c` |
| `DP_MD_SHOT_FRAMES` | MD : sélection de V-int (liste) des captures `DP_MD_SHOT` | `mach/mdmach.c` |
| `DP_MD_SHOT_FROM` | MD : premier V-int des captures `DP_MD_SHOT` | `mach/mdmach.c` |
| `DP_MD_SHOT_STEP` | MD : pas entre deux captures `DP_MD_SHOT` | `mach/mdmach.c` |
| `DP_MD_SHOT_TO` | MD : dernier V-int des captures `DP_MD_SHOT` | `mach/mdmach.c` |
| `DP_MD_VINT_LOG` | MD : journal stderr de chaque V-int (compteur, ligne, pc) | `mach/mdmach.c` |
| `DP_MD_WLOG` | MD : plage d’adresses dont les écritures sont journalisées | `mach/mdmach.c` |
| `DP_MD_WLOG_V` | MD : plage de valeurs filtrant le journal `DP_MD_WLOG` | `mach/mdmach.c` |
| `DP_NES_EDGE_CYC` | NES : cycles d’avance de la frontière de trame (un enregistreur capture entre deux instructions) | `mach/nesmach.c` |
| `DP_NES_FRAME_EDGE` | NES : ligne de la frontière de trame de l’enregistreur (défaut 242) | `mach/nesmach.c` |
| `DP_NES_RAM_FILL` | NES : motif de remplissage de la RAM à la mise sous tension (profil de l’enregistreur) | `mach/nesmach.c` |
| `DP_NES_WARMUP` | NES : trames de montée en chauffe du PPU (défaut 1) | `mach/nesmach.c` |
| `DP_NO_VSEED` | wide-address vector tables (68000): every handler is a forced start, queued after the natural path so they run first (cheap, and starved oth | `explore/core.c` |
| `DP_PAD_DEBUG` | PCE : journal stderr des lectures de manette | `mach/pce_machine.c` |
| `DP_PCE_INTERP` | PCE : force l’interpréteur à la place du code natif | `mach/pcemach.c` |
| `DP_SATURN_TRACE` | Saturn : trace stderr (lectures TVSTAT, pas SH-2) | `mach/saturn_machine.c` |
| `DP_SEGA_TAS_MASKS` | fichier de sortie : le film chargé en un octet de masque par trame (alimente le dumper BizHawk) | `platform/sega/tas.c` |
| `DP_TAS_PAD_SHIFT` | k : le rejeu non décalé voit l’entrée du film k trames plus tard (films Gens-rr : 1) | `explore/core.c` |
| `DP_WATCH_EVLOG` | fenêtre watch : journal des évènements | `gui/watch.c` |
| `DP_WATCH_FPS` | cadence d’affichage de la fenêtre watch (défaut 240) | `core/desync_run.c`, `core/desync_watch.c`, `gui/fbwatch.c` |
| `DP_WATCH_JITTER` | per window present: how many frames the tile advanced (smooth = steady), once a second | `gui/windows.c` |
| `DP_WATCH_LEAN` | fenêtre watch : « 0 » désactive le mode économe | `explore/core.c` |
| `DP_WATCH_SMOOTH` | fenêtre watch : « 0 » désactive le lissage | `gui/fbwatch.c` |
| `DP_WS_EDGE_LINES` | WonderSwan : décalage en lignes de la frontière de trame | `mach/wsmach.c` |
