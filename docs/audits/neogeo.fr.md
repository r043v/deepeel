> Audit par DeepSeek (27/12/2026), **pas encore contre-vérifié** : revérifier avant de corriger.

# Audit de fidélité Neo Geo (MVS / AES)

Date : 2026-12-27. Périmètre : `./m0boy` (`targets/neogeo/runtime`, `targets/neogeo/host`, `targets/neogeo/video`, `recompiler/src/system/neogeo`, runtime 68000/Z80 partagé) et `./memscan` (`src/mach/neogeo_*`, `src/platform`, intégration deepeel). Aucun code n'a été modifié, aucun jeu ni BIOS n'a été exécuté, aucune fenêtre n'a été ouverte. Les tests existants sont cités d'après leur source, sans exécution dans cet audit.

## 0. Sources et méthode

Documents téléchargés dans `refs/neogeo/` (copies locales, consultées pour cet audit) :

- NeoGeo Development Wiki : `Memory_mapped_registers`, `Sprites`, `Sprite_shrinking`, `Sprite_graphics_format`, `Sticky_bit`, `Fix_layer`, `Fix_bankswitching`, `Palettes`, `Palette_RAM`, `Colors`, `Video_DAC`, `VRAM`, `Display_timing`, `Timer_interrupt`, `Auto_animation`, `68k_interrupts`, `Vector_table_swap`, `Watchdog`, `Wait_cycle`, `Hardware_DIPs`, `NEO-C1`, `Backup_RAM`, `Memory_card`, `CARD`, `RTC`, `System_ROM`, `System_ROM_tables`, `NEO-CMC`, `NEO-PCM2`, `NEO-SMA`, `NEO-PVC`, `YM2610`, `YM2610_registers`, `YM2610_ADPCM_bus`, `ADPCM`, `FM`, `SSG`, `YM3016`, `Z80`, `Z80_port_map`, `Z80_bankswitching`, `Z80/YM2610_interface`, `68k/Z80_communication`, `68k_memory_map`, `MVS_hardware`.
- Yamaha *YM2610 Application Manual* (traduction anglaise en ligne, `refs/neogeo/ym2610am_en.html`).
- Le manuel utilisateur Renesas du µPD4990A a été consulté en ligne pour les commandes 0–11 (pas de PDF local exploitable ; le lien téléchargé renvoie une page HTML).
- Fichiers de référence publics MAME/ymfm (`refs/neogeo/mame_neogeo*.cpp`, `mame_neogeo_spr.*`, `ymfm_opn_ref.cpp`, `ymfm_adpcm_ref.cpp`, `ymfm_ssg_ref.cpp`) : utilisés uniquement comme contrôle croisé d'implémentation, pas comme citation matérielle officielle. Aucun code n'en a été recopié.

Limites de vérification :

- Le manuel MC68000 n'est pas présent localement ; les temps sont contrôlés contre les commentaires de `m68k_time.h` (qui citent le manuel MC68000 section 8) et le contrôle croisé des tables. Les points non vérifiables sont marqués comme tels.
- Aucune comparaison échantillon par échantillon du YM2610 n'a été lancée (pas de ROM/Bios exécuté) ; l'audit est statique.
- « Conforme » signifie : conforme au document cité et au code relu, sans prétendre à une preuve par test matériel.

## 1. Synthèse par poste

| Poste | État général | Écarts principaux |
|---|---|---|
| 68000 (temps, IRQ, reset) | globalement conforme sur les temps d'instruction et les niveaux d'IRQ ; partiel sur quelques états de reset et les wait states cartouche | pas de wait states ROM/port/carte (PWAIT/ROMWAIT), IRQ3 réarmée à chaque `ng_reset`, état de reset LSPC/Z80 incomplet |
| Z80 son | conforme sur NMI, banques, banques M/SM1 et IRR ; **divergent sur le décodage des miroirs de ports** | ports `$C0/$C4-$C7/$CC/$D0…` et écritures `$09-$0B/$19-$1B` non acceptés ; banques initiales = hack MAME |
| LSPC | bon niveau sur le rendu logiciel des sprites/zoom/chaînage/limites/fixe ; partiel sur modes et fix banking | banques de fix layer `$7500+` absentes ; PAL 50 Hz absent ; quelques registres non lisibles/retour `$FFFF` ; timing d'auto-animation décalé dans le VBlank par rapport à `VSSTART` |
| Palettes | conforme sur les banques, le décodage des bits couleur, dark bit/shadow et le DAC ; **divergent sur l'écriture par octet** | une écriture octet ne duplique pas l'octet sur les deux octets du mot comme le dit la doc |
| YM2610 | FM 4 voies et ADPCM-A bien modélisés ; SSG/ADPCM-B globalement conformes ; partiels sur CSM, drapeau EOS ADPCM-B | EOS B non effacé sur stop/reset, phase fractionnaire non remise à 0 sur repeat, CSM absent, gain/échantillons non vérifiés contre référence |
| Registres système / I/O | l'essentiel est là (entrées, DIP, latches, RTC/carte, watchdog) | sens des ports miroirs/certaines écritures de latch, pas de détection de slot 6/4, pas de Select AES, sorties LED/coin non modélisées |
| SRAM / carte mémoire | SRAM 64 Kio et protection en écriture conformes ; **carte mémoire absente** | bus `$800000-$BFFFFF`, registres CRD, commandes BIOS CARD 0–7, format JEIDA absents ; persistance SRAM absente côté hôte |
| Calendrier | uPD4990A correct sur date/commandes 0–11 ; **services BIOS READ/SETUP_CALENDAR absents en HLE pur** | commandes 12–15 absentes, HLE calendrier no-op, test de lecture RTC partiel |
| Chiffrements / protections | **absents** sauf rejet des P chiffrées | NEO-CMC 042/050, NEO-SMA, NEO-PCM2, NEO-PVC non déchiffrés/non émulés |
| BIOS HLE | très avancé pour les services système et le boot C ; partiel sur les services périphériques | READ/SETUP_CALENDAR, HOW_TO_PLAY, CARD_ERROR, CREDIT_DOWN partagé absents ; CARD = sans carte seulement ; offsets de boot/documentation à revérifier ; fichier de blobs historiques encore présent |

---

## 2. Poste 68000 : temps, interruptions VBlank/timer, cold boot

### 2.1 Horloge et base de temps

Référence : NeoGeo Dev Wiki `68k` (68HC000/68000 à 12 MHz), `Display_timing` (384×264 pixels NTSC, pixel clock 6 MHz, 1536 mclk/ligne, soit 768 cycles 68000/ligne), `68k_interrupts`.

Code : `m0boy/targets/neogeo/runtime/neogeo.h:9` (`NG_LINE_CYCLES=768`, `NG_LINES=264`, trame `202752` cycles), `neogeo.c:59-64` (`VBLANK_RELOAD`, `VBLANK_IRQ`, `FIRST_VISIBLE=16`), Z80 `zcycle*3` pour le rapport 12/4 MHz. Le calcul 12 MHz / (264×768) = 59,18 Hz est cohérent avec le NTSC Neo Geo.

| Élément | Référence | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| Base 12 MHz et 264×768 cycles/trame | Wiki `68k`, `Display_timing` | `neogeo.h:9`, `neogeo.c:59-64`, `1196` | conforme | aucun test direct (les tests de rendu utilisent le même modèle) | nul si conforme | — |
| Ligne active | Wiki `Display_timing` : lignes actives 224 dans 264 | `FIRST_VISIBLE=16`, `video_boundary` `neogeo.c:1721` scanne `16..239` | conforme | `neogeo_vulkan` compare le shader au renderer logiciel, pas à la référence matérielle | nul | — |
| Wait states cartouche | Wiki `Wait_cycle` : `ROMWAIT`/`PWAIT0/1` configurables 0/1/2 cycles sur P ROM et zone port, 2 cycles fixes sur carte mémoire | `neogeo_m68k.h:50-125` et `m68k_time.h` ne modélisent aucun wait ; `m68k_ops.h:12` `M68K_READ_WAIT=0` | absent | aucun | faible à moyen : jeux utilisant les wait pins pour espacer les accès VRAM/ROM peuvent être trop rapides ; la carte mémoire n'est de toute façon pas émulée | Ajouter un profil de wait par cartouche (pins ou heuristique par set), compter les lectures/écritures concernées ; test synthétique comparant cycles avant/après un accès port et un accès carte (M). |

### 2.2 Interruptions VBlank / timer / reset

Référence : Wiki `68k_interrupts` (niveaux : VBlank niveau 1 vecteur autovectoriel `$64`, timer niveau 2 `$68`, reset niveau 3 `$6C` ; ack par `REG_IRQACK` bits 2/1/0), `Timer_interrupt` (compteur 32 bits horlogé pixel 6 MHz, reload `REG_TIMERHIGH/LOW`, bits de mode `REG_LSPCMODE` 4/5/6/7), `Display_timing` et MAME `NEOGEO_VBLANK_IRQ_HTIM` (`56+2` mclk) / `NEOGEO_VBLANK_RELOAD_HTIM` (`1146` mclk).

Code : `neogeo.c:537-550` (`ng68k_irq`, priorité level 3→1), `311-316` (`raster_reload` : `2*(timer_reload+1)` cycles 12 MHz = `timer_reload+1` pixels 6 MHz), `1189-1210` (frontière de trame, timer, `irq_late`, VBlank), `351-353` (ack IRQ bits), `239` (`vmod`/timer), `859` reset `irq=1`, `m68k_ops.h:251-260` (`m68k_interrupt`, 44 cycles, empile PC/SR dans l'ordre 68000).

| Élément | Référence | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| Affectation niveaux/vecteurs | Wiki `68k_interrupts` : VBlank=1, timer=2, reset=3 ; vecteurs `$64/$68/$6C` | `neogeo.c:537-543` : bit0→niveau3, bit1→niveau2, bit2→niveau1 ; `video_reg_write` reg12 ligne 352 ; `tick` ligne 1191 (`irq|=2`), ligne 1198 (`irq|=4`) | conforme | aucun test dédié ; `m68k_forms_ng` teste les exceptions standard mais pas l'ordonnanceur Neo Geo | nul | — |
| `REG_IRQACK` bits 2/1/0 | Wiki `Memory_mapped_registers` `REG_IRQACK` | `neogeo.c:351-353` : `s->irq &= ~value` | conforme | aucun | nul | — |
| VBlank période/relâche | Wiki `Display_timing` + constantes MAME : VBlank à ligne 240, reload à +1146 mclk, IRQ à +58 mclk | `neogeo.c:59-60` : `VBLANK_RELOAD=240*768+573` (= +1146 mclk), `VBLANK_IRQ=240*768+29` (= +58 mclk) ; frontière de trame à `VBLANK_IRQ-FRAME_LEAD` ; `irq_late=29` décrémenté ensuite, soit IRQ posée à `+49` cycles 12 MHz (voir remarque) | partiel / à vérifier | `neogeo_host --bios-check` compare des trames à la référence; pas de test unitaire de cycle exact | faible à moyen pour les jeux comptant les cycles autour du VBlank | Vérifier si le délai additionnel de 20 cycles est voulu (latence de reconnaissance CPU) ou décalé de trop par rapport à `+29`; écrire un test synthétique qui mesure la première prise d'IRQ après la frontière de trame et documente la constante. |
| Timer raster | Wiki `Timer_interrupt` : horloge pixel, compteur 32 bits, reload sur écriture bas, VBlank, ou zéro ; mode bits 4 (enable), 5 (reload immédiat), 6 (reload VBlank), 7 (reload auto) | `neogeo.c:311-316` : reload `+ (timer_reload+1)` pixels ; `346-350` ; `1189-1197` ; `1199`/`tick` bits 0x10/0x20/0x40/0x80 | conforme sur la logique ; précision d'écriture décalée du pipeline d'instruction à surveiller | aucun test dédié | faible à moyen (effets scanline type Viewpoint/Neo Turf Masters) | Ajouter un test synthétique de timer programmé à 2 lignes d'intervalle vérifiant le cycle de l'IRQ après écriture de `TIMERLOW` et après VBlank (S). |
| Masque SR / prise d'IRQ | Wiki `68k_interrupts` : bits 8–10 du SR | `m68k_ops.h:251-260` (`m68k_set_sr` masque, niveau dans SR), `ng68k_run` `neogeo_m68k.c:50-63` | conforme | `m68k_forms_ng`, `m68k_illegal`, `m68k_runtime` | nul | — |
| Acquittement non masqué / IRQ en attente | Un niveau non acquitté reste demandé | `neogeo.c:540` renvoie le niveau le plus prioritaire non différé ; `irq_delay` réservé exploration | conforme | `test_neogeo_credits.c` ne teste pas IRQ | nul | — |
| `RESET` logiciel 68000 (`$4E70`) | Manuel 68000 : remise à zéro des périphériques | `m68k_interp.h:223` : `return;` (aucun effet) | partiel | `m68k_illegal` vérifie le décodage, pas l'effet périphérique | faible | Si un jeu utilise `RESET`, relier à `ng_reset` ou documenter que le reset matériel n'est pas implémenté (S). |
| Cold boot (`ng_reset`) | Wiki `68k_interrupts`, `Wait_cycle`, `Memory_mapped_registers`, `Z80_bankswitching` | `neogeo.c:851-882` : `sys=0x20`, `p_bank`, `m_bank`, `irq=1`, YM/Z80/68000 reset, mais ne remet pas à zéro `vaddr/vmod/vmode/timer_reload/anim/anim_timer/board_io` ; `ng68k_reset` lit les vecteurs 0/4, `sr=0x2700`, `usp=0` | partiel | aucun test de reset matériel ; `neogeo_credits` démarre après `ng_create` sans comparer l'état initial | moyen si un jeu/cartouche dépend de l'état de reset de la LSPC ou du système latch | Définir explicitement l'état de reset documenté (LSPC, latch, IRQ3, banques M/Z80), le tester par instantané de reset (M). |
| IRQ3 de reset | MAME `machine_start` note « IRQ3 but NOT on a reset » ; le wiki indique un niveau 3 après reset / cold boot | `neogeo.c:869` met `s->irq=1` à **chaque** `ng_reset` (y compris watchdog) | divergent (ou à confirmer selon la source) | aucun | faible à moyen : un jeu qui a acquitté IRQ3 et subit un reset watchdog la verra réapparaître | Ne poser IRQ3 qu'au cold boot (`ng_init`/premier reset) ou justifier la différence (S + test de reset). |
| Arrêt `STOP` | Manuel 68000 : attend une interruption | `m68k_interp.h:225`, `ng68k_run` `m68k_ops.h` | conforme sur le principe ; `stopped` est remis à zéro par `m68k_interrupt` | `m68k_forms_ng` | faible | — |
| Privilège / erreur d'adresse | Manuel 68000 vecteurs 8/3 | Commentaire `docs/M68K.fr.md` : non modélisés | absent | `m68k_illegal` ne couvre pas ces vecteurs | faible (jeux bien élevés) | Non prioritaire ; documenter. |

### 2.3 Temps des instructions 68000 (familles)

Référence : manuel MC68000 section 8 (cité dans `m0boy/targets/m68k/runtime/m68k_time.h:1-10`), contrôle croisé des tables. Le code fixe les temps machine dans `m68k_time.h` et les applique dans `m68k_interp.h` / générateur (`m0boy/docs/M68K.fr.md`).

| Famille | Référence (manuel MC68000 §8) | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| MOVE / MOVEA | 4 + EA source + EA destination (pas de pénalité pré-décrément destination pour MOVE) | `m68k_time.h:20-29,112-117` ; `m68k_move_dst` mode4=4 | conforme (formules relues) | `m68k_forms_ng` (forms, 308 700 exécutions par machine) | nul | — |
| EA modes 0–7 | Table 8-1, +4 si long sauf Dn/An | `m68k_time.h:11-19` | conforme | `m68k_forms_ng` | nul | — |
| Bcc/BSR | byte non pris 8, pris 10 ; word non pris 12, pris 10 ; BSR 18 | `m68k_time.h:118-124`, `m68k_branch_taken` | conforme | `m68k_forms_ng` | nul | — |
| DBcc / Scc | DBcc condition vraie 12, boucle 10, expiré 14 ; Scc Dn 4/6, mémoire 8/10+EA | `m68k_time.h:125-130`, `m68k_interp.h:145-159` | conforme | `m68k_forms_ng` | nul | — |
| ADDQ/SUBQ/ADD/SUB/CMP/EOR/OR/AND | tables EA + base 4/8/12 etc. | `m68k_time.h:140-160,228-280` | conforme aux formules du commentaire (non comparé au manuel PDF) | `m68k_forms_ng` compare interpréteur/généré, pas le manuel | faible | Tester séparément les cas limites non couverts (MOVE pré-décrément, CMPI, ADDQ.W An) (S). |
| Décalages/rotations | immédiat 6/8 +2/count, registre +2*count ; long 8 | `m68k_time.h:283-286`, `m68k_interp.h:424-437` | conforme | `m68k_forms_ng` | nul | — |
| Bits (BTST/BCHG/BCLR/BSET) | Dn statique/dynamique 6/8, +4 immédiat, mémoire 4/8 +EA etc. | `m68k_time.h:130-140`, `m68k_ops.h:264`, `m68k_interp.h:182-193` ; `M68K_FIXED_BIT_TIME` dans `neogeo_m68k.h:128` | conforme ; le nom `M68K_FIXED_BIT_TIME` prête à confusion (il rend le surcoût dynamique 0 et compte fixed dans `m68k_time`) | `m68k_forms_ng` | nul | — |
| MULU/MULS | MC68000 : 38 + 2·n (n = bits à 1 / transitions Booth), 38..70 | `m68k_time.h:290-295`, `m68k_ops.h:265-274` ; défaut matériel `mul_fixed=0` | conforme ; option `NG_MAME_ALU_TIMING` met 16+EA = 54 fixes pour compat MAME | aucun test direct du choix matériel ; `m68k_forms_ng` teste le défaut | nul hors compat MAME | — |
| DIVU/DIVS | microcode variable ; division par zéro ≈38+EA ; overflow | `m68k_time.h:296-323`, `m68k_ops.h:276-293` | conforme sur les formules documentées ; option MAME 140/158 | `m68k_forms_ng` compare les deux chemins, pas le manuel | faible | Conservé pour TAS MAME ; documenter comme profil non matériel (S). |
| MOVEM | 8/12 + EA + 4/8 par registre ; prédécrément A7 encodage | `m68k_time.h:243-249`, `m68k_interp.h:288-317`, `m68k_ops.h` | conforme | `m68k_forms_ng` | nul | — |
| TRAP/CHK/LINK/UNLK/RTE/RTS | 34, 10+EA+exception, 16/12, 20/16 | `m68k_time.h:186-204`, `m68k_interp.h:221-281` | conforme aux constantes du commentaire | `m68k_forms_ng` | faible | — |
| Exceptions illégales / lignes A,F | 34 cycles, vecteurs 4/10/11 | `m68k_time.h:18-22`, `m68k_interp.h:111-115` | conforme | `m68k_illegal` (65 536 opcodes) | nul | — |
| Saut de boucles d'attente | Aucune référence matérielle : optimisation d'émulation | `m68k_wait.h:27-110`, `neogeo.c:566-588` ; saute seulement les boucles RAM sûres et s'arrête aux événements connus | conforme fonctionnellement ; VBlank/timer/watchdog horizon seulement | `m68k_forms_ng` / parité natif ; pas de test de compteurs de wait en RAM | faible si la boucle ne touche que la WRAM | Ajouter un test qui compare une boucle d'attente avec compteur WRAM en mode sauté/interprété sur plusieurs IRQ (M). |

---

## 3. Poste Z80 son : NMI, banques, communication

Référence : Wiki `Z80` (4 MHz, RAM `$F800-$FFFF` 2 Kio, fenêtres `$8000-$BFFF`, `$C000-$DFFF`, `$E000-$EFFF`, `$F000-$F7FF`, `$0000-$7FFF` fixe), `Z80_bankswitching` (ports `$08/$09/$0A/$0B`, numéro de banque dans B ou A, banque = `addr>>8`), `Z80_port_map` (ports 0 commande, 4–7 YM, 8–B banques, C réponse, 18 NMI off, masques de décodage, miroir `$C0`), `68k/Z80_communication` (commandes `$01/$02/$03`), `YM2610`/`Z80/YM2610_interface`.

| Élément | Référence | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| Horloge 4 MHz, ratio 3:1 | Wiki `Z80`, `68k` | `neogeo.c:848`, `1239`, `683` (`zcycle*3`) ; `z80.c` T-states | conforme | `ng_port_end_to_end` compare les images/sons entre modes, pas le cycle exact | nul | — |
| RAM son `$F800-$FFFF` 2 Kio | Wiki `Z80` | `neogeo.c:105,651-703`, `neogeo_machine.c:128-129` | conforme | `test_neogeo_credits` indirect ; aucun test dédié | nul | — |
| Fenêtre fixe `$0000-$7FFF` M ou SM1 | Wiki `Z80` / `Vector_table_swap` / `NEO-C1` | `neogeo.c:99-110` (`sys & 0x20`), `sound_read` `651-664` | conforme | campagnes HLE non exécutées ici | nul | — |
| Banques `$08-$0B` (4 fenêtres) | Wiki `Z80_bankswitching` (masques 2K/4K/8K/16K, banque 8 bits) | `neogeo.c:693-700` lecture, `106-110` mapping avec `bits=11+window` | conforme ; hors ROM bornée, modulo/masque au lieu de lignes non décodées | aucun test unitaire | faible | Tester lecture de port avec B/A pour les 4 fenêtres et tailles non puissance de 2 (S). |
| Miroirs de ports documentés | Wiki `Z80_port_map` : masque de lecture `$0C`, port `$C0` miroir de `$00`, `$C4-$C7` miroirs YM ; écritures `$09-$0B`/`$19-$1B` selon masque `$1C` | `neogeo.c:679-700` (lecture : `port=a&0xff` puis tests exacts `0/4/5/6/7`), `713-751` (écriture : `switch(port)` exact `0/4/5/6/7/8/0x18/0x0c`) | **divergent** | aucun (aucun test des ports Z80) | moyen : les drivers utilisant `$C0` (signalé par la doc) ou les miroirs ne lisent pas la commande / n'écrivent pas les bons registres | Canonicaliser le port selon les masques documentés (`port & 0x0c` pour lecture/écriture YM/commande, `port & 0x1c` pour NMI, banques via bits 3:2=10) ; ajouter un test de lecture/écriture d’un driver synthétique sur `$C0` et `$C5` (M). |
| Commande 68k→Z80 et NMI | Wiki `68k/Z80_communication` : écriture `REG_SOUND`, NMI si activé, lecture port 0, ack | `neogeo.c:357-363` (`sound_latch`), `679-682` (lecture port0), `745-749` (écriture port 8/18), `719-722` (ack) | conforme sur le principe ; `sound_pending` empêche une nouvelle NMI si précédente non consommée (comportement à confirmer par rapport au latch matériel) | `test_neogeo_credits` vérifie des timings SystemIO, pas ce latch | faible à moyen | Vérifier sur datasheet/écoute la sémantique d’un second write avant lecture (M). |
| Réponse Z80→68k | Wiki : port `$0C` écrit byte, lu par 68k sur `REG_SOUND` | `neogeo.c:233` (`sound_reply << 8`), `750` (`case 0x0c`) | conforme | aucun | nul | — |
| NMI vecteur/cycles | Z80 : NMI `$66`, 11 T-states, IFF sauvegardé | `z80.c:z80_service` (lignes ~65-80) | conforme | aucune fixture Neo Geo dédiée ; tests Z80 génériques (`test_z80_*`) | nul | — |
| IRQ YM vers Z80 | Wiki `Z80` : IRQ vecteur `$38` si timer activé | `neogeo.c:787-804`, `z80.c` (`c->irq`, IM0/1/2) | conforme en IM1 ; IM0/2 non utilisés par les drivers courants | aucun test YM/Z80 lié | faible | Tester IM1 avec flag timer A/B (S). |
| Reset Z80 : PC=0, SP=`$FFFF`, IFF=0, IM=0 | Wiki Z80 / datasheet Zilog | `z80.c:z80_reset` | conforme (registres indéfinis laissés 0) | aucun | nul | — |
| Banques initiales au reset | Wiki `Z80_bankswitching` : banques **indéfinies** (MAME utilise par compatibilité 1E/0E/06/02) | `neogeo.c:859-862` (mêmes valeurs que le hack MAME) | partiel / non matériel mais assumé | aucun | faible (les drivers initialisent leurs banques, mais un code non banké compte sur le miroir) | Documenter et ajouter un test de cartouche non bankée ; ne pas présenter comme fidèle matériel (S). |
| Communication BIOS commandes `$01/$02/$03` | Wiki `68k/Z80_communication` | aucune émulation dans le HLE pur ; le Z80 démarre directement dans M du cartouche ; en mode BIOS réel la SM1 tourne | absent en HLE pur | aucun | faible à moyen (drivers qui attendent l’état laissé par la commande BIOS `$01` ou le handshake `$01`) | Fournir un stub SM1 ou exécuter la séquence BIOS ; test de commande `$01` sur cartouche synthétique (M). |
| Chemin couvert / interpréteur et banques Z80 | Docs `NEOGEO.fr.md` | `z80_emitter.cpp`, `neogeo.c:776-785`, `sound_chain` | conforme au contrat ; pas de vérification matérielle des T-states dans cet audit | `ng_port_end_to_end`, `neogeo_native_parity` | faible | — |

---

## 4. Poste LSPC

Référence principale : Wiki `Memory_mapped_registers` (registres vidéo), `VRAM`, `Sprites`, `Sprite_shrinking`, `Sticky_bit`, `Auto_animation`, `Fix_layer`, `Fix_bankswitching`, `Display_timing`, `Timer_interrupt`, `Palettes`.

### 4.1 Registres vidéo et VRAM

| Élément | Référence | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| `REG_VRAMADDR` `$3C0000` | Wiki : bit15 isolé, masque `$87FF` si bit15, sinon `$7FFF` ; lecture VRAM immédiate sans modifier l’adresse | `neogeo.c:330-333`, `253` ; `video_read` `182-194` | conforme | aucun test direct ; rendu indirect | nul | — |
| `REG_VRAMRW` `$3C0002` | Wiki : lecture/écriture, modulo ajouté après écriture, zone haute bit15 | `neogeo.c:334-343` | conforme, y compris report bit15 et modulo 15 bits | aucun test unitaire | nul | — |
| `REG_VRAMMOD` `$3C0004` | Wiki : modulo signé 16 bits | `neogeo.c:344`, écriture ligne 344 et lecture | conforme | aucun | nul | — |
| Écritures octets sur registres vidéo | Wiki : adresses impaires non mappées, octets pairs dupliqués sur le mot | `neogeo.c:242,529-531` (`byte*0x101`) ; `video_reg_write` | conforme | aucun | nul | — |
| `REG_LSPCMODE` lecture | Wiki : compteur raster 9 bits en bits 15..7, compteur auto-animation 3 bits en 2..0, bit PAL/NTSC sur LSPC2 | `video_read` `182-192` calcule la ligne modulo 264 et mappe `$0F8..$0FF` etc. ; retourne `y<<7 | (anim&7)` | conforme NTSC ; bit 6 PAL/NTSC et mode 50 Hz non représentés | aucun test de lecture raster | faible sur MVS NTSC ; moyen sur AES PAL | Implémenter le mode PAL (312 lignes, drapeau 50 Hz) si la cible AES européenne est visée ; test de lecture de ligne (M). |
| `REG_TIMERHIGH/LOW` `$3C0008/A` | Wiki : 16 bits hauts/bas de la valeur de reload | `neogeo.c:346-350` | conforme | aucun | nul | — |
| `REG_IRQACK` `$3C000C` | Wiki : bits 2/1/0 VBlank/timer/reset | `neogeo.c:351-353` | conforme | aucun | nul | — |
| `REG_TIMERSTOP` `$3C000E` | Wiki : bit0 stop timer sur 32 lignes en PAL | `neogeo.c:193` retourne `0xFFFF` ; aucune écriture | absent | aucun | faible (PAL uniquement) | — |
| Lecture des registres 8/A/C/E | Selon implémentation matérielle (non documenté clairement) | `video_read` retourne `0xFFFF` pour `default` | non vérifiable | aucun | faible | À confronter à une capture matérielle ; peu de jeux lisent ces registres (S). |
| Restrictions de timing VRAM (16/12 cycles) | Wiki `VRAM` : délais minimaux entre écritures VRAM ; accès trop rapides ignorés/corrompus | aucune temporisation d’accès VRAM ; toutes les écritures réussissent au cycle du bus | absent | aucun | faible à moyen sur jeux comptant sur ces contraintes/overclock | Optionnel : modèle de slot d’accès VRAM si des divergences de rendu sont observées (L). |

### 4.2 Sprites (SCB1–SCB4, zoom, chaînage, auto-animation, limites)

Références : Wiki `Sprites` (381 sprites affichables par trame, 96 par ligne, SCB1 `$0000-$6FFF` 64 mots/sprite, SCB2 `$8000-$81FF` zoom X/Y, SCB3 `$8200-$83FF` Y/sticky/size, SCB4 `$8400-$85FF` X), `Sprite_shrinking` (Y par table L0, X par table de skips ; taille >16 tiles répète la dernière ligne), `Sticky_bit` (chaînage hérite Y, hauteur, zoom Y, seul zoom X propre), `Auto_animation` (2/3 bits, remplacement des bits bas de code, vitesse n+1 frames, bit3 désactive, compteur continue), `Sprite_graphics_format` (4 plans, ordre des blocs, nibble ordre).

| Élément | Référence | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| Limite 381 sprites/trame | Wiki `Sprites` / MAME `MAX_SPRITES_PER_SCREEN=381` | `SPRITES_N 381` `neogeo.c:23`, `select_sprites` boucle `< SPRIITES` | conforme | aucun test matériel ; rendu indirect seulement | nul | — |
| Limite 96 sprites/ligne | Wiki `Sprites` / MAME `MAX_SPRITES_PER_LINE=96` | `LINE_SPRITES=96` `neogeo.c:64`, `select_sprites`/`match_sprites` | conforme | aucun test dédié | nul | — |
| Listes paires/impaires `$8600/$8680` | Wiki `VRAM` : 0x8600 lignes paires, 0x8680 impaires, 128 mots chacune | `list_base` `neogeo.c:1511-1514`, `video_boundary` `1736-1740`, `scan_row` `1729` | conforme | aucun | nul | — |
| SCB1 64 mots/sprite, 32 tiles paires code+attr | Wiki `Sprites` | `neogeo.c:1635-1644` (`cell=i*64+tile*2`) | conforme | aucun | nul | — |
| Format graphique C 4 plans | Wiki `Sprite_graphics_format` (paires C1/C2 intercalées, blocs TR/BR/TL/BL) | `neogeo_rom.c:407-416` assemblage paires, `neogeo.c:1647-1662` lecture 4 octets, ordre plans, flip, ordre blocs | conforme (bits relus : plan0 bit0..plan3 bit3, bit0 du byte = pixel gauche, ordre droite/gauche géré) | `neogeo_vulkan` compare shader/renderer sur scènes synthétiques ; pas de ROM de référence | nul | — |
| Zoom horizontal (4 bits) | Wiki `Sprite_shrinking` table 16 motifs | `zoom_mask` `neogeo.c:1593-1596`, boucle `1663-1672` | conforme (table identique à la table dite vérifiée matériellement) | aucun test unitaire | nul | — |
| Zoom vertical (8 bits, table L0) | Wiki `Sprite_shrinking`, `Sprite` : LO `zoom_y*256` ligne ; inversion/retournement ; hauteur >32 répète | `neogeo.c:1621-1635` (`rom.lo[zoom_y*256+zy]`), inversion bit8 et bit1 attr | conforme | aucun test avec table L0 générée ; `test_neogeo_tables` vérifie la génération de LO indirectement via boot/VRAM | nul | Ajouter un test pixel avec une table LO connue (S). |
| Taille 0 et >32 | Wiki : taille 0 masquée (MAME skip `rows==0`) ; 33 (ou >32) boucle le bord | `select_sprites` ligne 1554/1568 ; `paint_sprites` `1623` `if (h > 32)` | conforme à MAME (taille 0 non listée ; >32 boucle) ; la valeur intermédiaire 32 ne boucle pas, comme MAME | aucun | faible | — |
| Chaînage sticky bit | Wiki `Sticky_bit` : bit6 SCB3, hérite Y/hauteur/zoom Y, X = X préc + largeur préc | `select_sprites` `1548-1554` ; `paint_sprites` `1610-1617` (`x=(x+width)&511`) | conforme | aucun | nul | — |
| Coordonnées et wrap 512 | Wiki `Sprites` : wrap 512×512, limites X 320..496 | `neogeo.c:1612-1613` (`y=(512-(v>>7))&511`), `1620` skip `320..496`, `1618` dy mod512 | conforme | aucun | nul | — |
| Auto-animation attributs | Wiki `Auto_animation` : bit3 prioritaire 8 tiles, bit2 4 tiles, remplacement bas de code | `neogeo.c:1638-1641` ; `s->vmode & 8` désactive | conforme | aucun test dédié | nul | — |
| Compteur/auto-animation vitesse | Wiki `Auto_animation` : timer 8 bits, reload = vitesse, incrément au sous-dépassement, vitesse prise en compte au reload, bit3 désactive sans arrêter le compteur | `tick` `neogeo.c:1216-1222` : tick à `phase == FIRST_VISIBLE*768` (ligne 16), reload `vmode>>8`, incrémente si timer nul | partiel : logique conforme, mais tick à la ligne 16 alors que MAME/VSSTART est situé à la ligne 256/264 dans le VBlank ; période et avance visibles conformes, fenêtre VBlank décalée | `neogeo_host` mesures du doc `NEOGEO-HLE.fr.md` (non reproduites ici) | faible : lecture du compteur par le CPU entre fin de VBlank et ligne 16 diffère | Ticker à la ligne VSSTART (256) ou au début du VBlank selon la référence retenue et ajouter un test de lecture de `REG_LSPCMODE` en VBlank (S). |
| Priorité / transparence sprites | Wiki `Sprites`, `Fix_layer` : fix au-dessus, couleur 0 transparente | `scan_row` `1689-1692` (sprites puis fix), `paint8`/`paint_sprites` ignorent 0, fond `0xfff` | conforme | `neogeo_vulkan` (comparaison logiciel/shader) | nul | — |
| Lecture VRAM des listes/SCB en mode observateur | Contrat deepeel : accès physiques observables | `select_sprites` chemin observé lit VRAM via `video_vram_read`, `paint_sprites` lit via `sprite_word` | conforme au contrat d’observabilité (pas matériel) | aucun | nul | — |
| Champs `video_writes`/`video_write_count` | Aucune référence : code de report d’écritures mort | Déclarés `neogeo.h:58-59`, utilisés dans `neogeo.c:1226-1232,1278-1280` mais jamais alimentés | mort / inoffensif | aucun | nul | Nettoyer ou expliquer (S). |

### 4.3 Couche fixe (FIX) et banques S

Référence : Wiki `Fix_layer` (map à `$7000`, 40×32 mots, palette 4 bits, tile 12 bits, 8×8 4bpp, S ou SFIX selon `REG_BRDFIX/CRTFIX`), `Fix_bankswitching` (NEO-CMC 042/050 : banques de tiles par ligne via `$7500-$75DF`, deux types : par ligne et par tuile).

| Élément | Référence | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| Adressage map FIX `$7000` | Wiki : `0x7000 + 32*x + y/8` sur 40×28 tiles visibles (NTSC) | `fixed_row` `neogeo.c:1477-1503` | conforme à MAME (même indexation ligne/colonne) | `neogeo_vulkan` compare sur scene | nul | — |
| Décodage pixels FIX | Wiki : tuiles 8×8 4bpp, plan par octets `0x10/0x18/0x00/0x08` | `neogeo.c:1483-1501` | conforme | `neogeo_vulkan` | nul | — |
| Choix S cartouche / SFIX BIOS | Wiki `Memory_mapped_registers` : `REG_BRDFIX=$3A000B` (SFIX/SM1 BIOS), `REG_CRTFIX=$3A001B` (S/M1 carte) | `neogeo.c:1480-1481` (`sys & 0x20 ? rom.s : rom.sfix`) | conforme | `test_neogeo_tables` vérifie le boot VRAM, pas le choix S/SFIX | nul | — |
| Banques de fix layer NEO-CMC | Wiki `Fix_bankswitching` : `$7500+` modifie les bits hauts de code tuile (types 1 et 2) | `fixed_row` ignore totalement `$7500-$75FF` et masque `word & 0xfff` | **absent** | aucun | élevé pour Garou, Metal Slug 3/4/5, KOF2000/2003, Matrimelee, SVC Chaos : textes/HUD faux ou tronqués | Implémenter les deux modes de banque (type Garou/MS3 et type KOF2000+) dans `fixed_row` avec lecture des mots `$7500+` par ligne/colonne, tester sur frames de référence (L). |
| Mode PAL fix | Wiki : 40×32 tiles avec bordures PAL | non modélisé (264 lignes NTSC) | absent | aucun | faible hors AES PAL | Lié au mode PAL LSPC (M). |

---

## 5. Poste palettes

Référence : Wiki `Palettes` (2 banques de 256 palettes ×16 couleurs, `$400000`, écriture octet dupliquée sur les deux octets du mot, banques commutées par `REG_PALBANK0/1`, couleur 0 référence noire, couleur `$FFF` fond), `Colors` (format 16 bits : bit15 dark bit, bits14/13/12 LSB R/G/B, bits11..0 nibbles hauts), `Palette_RAM`, `Video_DAC` (DAC résistif, shadow/dark), `Memory_mapped_registers` (latch).

| Élément | Référence | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| Deux banques de 4096 mots | Wiki `Palettes` | `neogeo.h:44`, `neogeo.c:219-220,481-489` | conforme | `neogeo_vulkan` / rendu | nul | — |
| Sélection banque `REG_PALBANK0/1` | Wiki : `$3A000F`/`$3A001F` | latch `neogeo.c:513-527` bit7 ; banque utilisée `scan_row` `1689`, adressage `219/483` | conforme | aucun test de commutation de banque | nul | — |
| Miroir `$400000-$7FFFFF` | Wiki : palette à `$400000`, miroir | `(a >> 22) == 1` `neogeo.c:217,481` | conforme | aucun | nul | — |
| Écriture mot 16 bits | Wiki | `neogeo.c:485` | conforme | aucun | nul | — |
| Écriture octet | Wiki `Palettes` : « Byte writes are allowed, but the value will be written to b […]» | `neogeo.c:485` : `(a&1) ? (*p&0xff00)|byte : (*p&0xff)|(byte<<8)` → n’écrit qu’un octet | **divergent** | aucun | moyen : les jeux/effets qui utilisent des écritures octet sur palette obtiennent une couleur différente | Écrire `word = byte*0x0101` quel que soit le fuseau (ou vérifier sur schéma/MAME si un octet seulement est valide) ; ajouter un test de `MOVE.B` sur `$400000` (S). |
| Décodage bits couleur | Wiki `Colors` : dark bit15, R0/G0/B0 bits14/13/12, nibbles hauts bits11..0 | `neogeo.c:1452-1458` : r = bits11..8 décalés + bit14 LSB, g + bit13, b + bit12 ; index DAC `(word>>15)|(shadow?2:0)` | conforme (recalculé bit à bit ; pas de confusion de largeur) | `neogeo_vulkan` compare renderer/shader sur palette synthétique | nul | — |
| Dark bit et shadow (DAC 4 modes) | Wiki `Video_DAC`/`Palettes`/`Colors` : shadow `REG_SHADOW` assombrit ; dark bit bit15 ; DAC à résistances 3900/2200/1000/470/220 avec pulls 8200 et 150 | `neogeo.c:890-903` construit les quatre tables DAC, `1457` sélectionne `dac[(dark)|(shadow?2:0)]` ; pondérations conformes à MAME (`mame_neogeo_v.cpp:25-68`) | conforme au modèle résistif documenté/MAME (tension relative non comparée à un oscilloscope) | aucun test dédié | faible | Ajouter un test de couleurs attendues pour les 4 combinaisons dark/shadow (S). |
| Transparence / fond | Wiki : couleur 0 transparente, `$FFF` fond | `neogeo.c:1690` `pens[]=0xfff`, `1693-1715` | conforme | `neogeo_vulkan` | nul | — |
| Cache LUT et changement de shadow | Le shadow change la conversion | `neogeo.c:1695-1700` invalide par table `lut_word` à chaque changement de shadow, banque séparée | conforme | aucun | nul | — |
| Lecture palette via observateur | Contrat deepeel : lecture physique des mots palette | `neogeo.c:1701-1705` émet NG_READ palette pour chaque pixel | conforme au contrat | aucun | nul | — |

---

## 6. Poste YM2610 : FM, SSG, ADPCM-A/B

Référence : Wiki `YM2610`, `YM2610_registers`, `YM2610_ADPCM_bus`, `ADPCM`, `FM`, `SSG`, `Z80/YM2610_interface`, Yamaha *YM2610 Application Manual* (sections ports/registres, timers, ADPCM-A/B, FM), manuel µPD4990A pour le RTC.

### 6.1 Interface Z80/YM2610, timers, statuts, busy

| Élément | Référence | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| Ports A/B et verrou d’adresse | Manuel YM2610 : ports 4/5 (A) et 6/7 (B), un seul registre d’adresse avec bit de sélection ; un write data n’est valide que sur la paire courante | `neogeo.c:720-731` (`audio.bank`, `ym_addr[bank]`, rejet si `bank != audio.bank`) ; vérifié conforme au comportement décrit par le manuel et ymfm | conforme | aucun test YM/Z80 dédié | nul | — |
| Registre d’adresse et données | Manuel : écrire adresse puis donnée ; délai 17/83 cycles ou polling busy | `neogeo.c:684`, `713-751` | conforme au déroulement ; délai busy de 24 µs (288 cycles 12 MHz = 192 cycles YM) correspond à ymfm (32×prescale 6) et satisfait le minimum manuel (10,4 µs) ; pas de busy après écriture d’adresse | aucun | faible (les drivers qui attendent busy après adresse seulement ne sont pas ralentis) | Ajouter un test du flag BUSY après écriture adresse vs donnée (S). |
| Statut 0 port 4 | Manuel : busy bit7, flags TA/TB bits0/1 | `neogeo.c:683-684` | conforme | aucun | nul | — |
| Statut 1 port 6 | Manuel : flags fin ADPCM-A bits0–5 et ADPCM-B bit7 | `neogeo.c:689-692` | conforme (masque `eos & mask`) | aucun | nul | — |
| Lecture données port5 SSG / ID | Wiki : registres SSG 0–13 lisibles, 14–15 non implémentés, `FF` renvoie 1 | `neogeo.c:686-689` (0–13 depuis `ym_regs[0]`, 14–15 = `0xFF`, `$FF` = 1) | conforme à ymfm | aucun | nul | — |
| Lecture port7 | Wiki : non implémenté, retourne 0 | `neogeo.c:693` | conforme | aucun | nul | — |
| Timer A | Wiki `YM2610_timers` : intervalle `72*(1024-valeur)/4M` s = `216*(1024-valeur)` cycles 12 MHz | `neogeo.c:705-710` (`(1024-(r24*4|r25&3))*216`) ; `sound_step` `791-800` | conforme | aucun test dédié | nul | — |
| Timer B | Wiki : intervalle `1152*(256-valeur)/4M` s = `3456*(256-valeur)` cycles 12 MHz | `neogeo.c:705-710` (`(256-r26)*3456`) | conforme | aucun | nul | — |
| Contrôle `$27` load/reset IRQ | Wiki : bits0/1 load TA/TB, bits2/3 enable IRQ, bits4/5 reset flags, bits6/7 2CH/CSM | `neogeo.c:732-741` (load et reset flags, IRQ via `sound_step` test `ym_regs[0][27]&(4<<i)`) | conforme sur la logique ; note : flags TA/TB posés seulement si IRQ activée (conforme au wiki, à revérifier si la puce les pose toujours) | aucun | faible | Test unitaire timer A/B avec/sans enable et lecture statut (S). |
| Phase timer B au chargement | Aucune doc : phase libre du prédiviseur | `neogeo.c:738` : `phase = (cycle/216)&15` ; timer A phase 0 | non vérifiable | aucun | faible | — |
| CSM (key-on auto sur timer A) | Manuel YM2610 : mode CSM, key-on opérateurs canal 2 sur débordement timer A | `neogeo.c:791-800` ne touche jamais `csm_key` ; `md_ym2612.c:360` saute `ym_timers` en mode OPNB | **absent** | aucun | faible (peu de jeux/drivers utilisent CSM) | Implémenter le key-on CSM dans `sound_step`/`md_ym_write` si nécessaire (S, test S). |
| Busy | Manuel : 17 cycles après adresse, 83 après donnée ; ymfm : 192 cycles YM (24 µs) après donnée | `neogeo.c:677` (`busy_until = zcycle*3 + 288`, soit 24 µs) | conforme au modèle ymfm ; pas de busy sur adresse | aucun | faible | — |

### 6.2 FM (4 voies)

| Élément | Référence | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| 4 voies FM, affectation des canaux | Wiki `FM` : CH1/CH2 sur ports A, CH3/CH4 sur B ; numérotation clavier `$28` 001/010/101/110 | `neogeo_audio.c:30` appelle `md_ym_write(bank,..)` ; `md_ym2612.c:231-232` mappe `$28` vers index 1,2,4,5 ; `md_ym2612.c:475` masque `0x36` | conforme (mapping codes vérifié : CH1→1, CH2→2, CH3→4, CH4→5 ; bits du masque 0x36 = indices 1,2,4,5) | `ng_port_end_to_end` ne teste que SSG ; aucun test FM | nul | Ajouter un test d’écriture `$28` et vérifier l’activation des 4 bons canaux (S). |
| Algorithmes, EG, LFO, SSG-EG, feedback | Manuel YM2610 / Wiki `FM` | `md_ym2612.c` (moteur OPN2 validé pour MD) ; `md_ym_sample_opnb` désactive ladder et applique `>>1` | conforme sur l’algorithme ; échelle de sortie OPNB (13 bits/32767) non comparée échantillon par échantillon | aucun test Neo Geo de waveform ; `megadrive_ym2612_matches_ymfm` valide le moteur OPN2 seul | faible à moyen sur le gain/volume global | Comparateur de flux YM2610 contre ymfm/BizHawk sur quelques morceaux (M). |
| Mode 2CH du canal 2 | Wiki `FM` : fréquences OP séparées `$A8/$A9/$AA`, `$AC/$AD/$AE`, dépend du bit6 de `$27` | `md_ym2612.c:140-144,239-244` ; `special_fnum_of_op={1,2,0,-1}` | conforme à l’architecture décrite (vérifier le mappage OP/registre exact avec une référence YM2610 dédiée) | aucun | faible | Test dédié des 4 fréquences du canal 2 (S). |
| Portée des registres FM `$A4/$A6` | Manuel : block/fnum latch | `md_ym2612.c:238` latch global unique | conforme au comportement OPN (latch unique) ; à confirmer si des drivers écrivent les deux ports en parallèle | aucun | faible | — |
| Sortie FM / niveaux | Manuel : mélange FM+ADPCM dans YM3016, pas de ladder 9 bits sur OPNB | `md_ym2612.c:355-465`, `neogeo_audio.c:180-203` | partiel : pas de ladder (correct), mise à l’échelle et clamp approximatifs non vérifiés | aucun | moyen si niveaux faux | Test de gain relatif FM/ADPCM/SSG vs référence (M). |

### 6.3 SSG

| Élément | Référence | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| 3 tons + bruit LFSR 17 bits | Wiki `SSG` : formules de période, bruit, LFSR | `neogeo_audio.c:115-170` | conforme sur les périodes et le LFSR (LFSR taps bit0/3, période bruit 0 traitée comme 1) | `ng_port_end_to_end` vérifie seulement un flux non silencieux (SSG) | nul | — |
| Fréquence des tons | Wiki `SSG` écrit `8M/2/(16*valeur)=250000/valeur` ; implémentation = `125000/valeur` ; ymfm configuré clock/16 et SSG horlogé 2:1 donne aussi 125000/valeur | `neogeo_audio.c:146-157` (`période = valeur*32` ticks 8 MHz, bascule à `>=période`) | **non vérifiable** (contradiction wiki/ymfm) | aucun test de pitch | moyen si le facteur 2 est faux (hauteur des sons SSG) | Trancher avec datasheet YM2610/YM2149 originale ou capture matérielle ; test de fréquence d’un ton A4 (S). |
| Enveloppe 8 formes | Wiki `SSG` / manuel : 32 pas, CONT/ATT/ALT/HOLD | `neogeo_audio.c:130-145` | conforme à la logique AY (vérifiée contre ymfm pour les formes principales) | aucun test de forme d’onde | faible | Test unitaire des 8 formes (M). |
| Volume fixe 4 bits et table | Manuel : niveaux 0–15, mappés sur 32 pas | `neogeo_audio.c:118-123,163-165` (`level*2+!!level`) | conforme au mappage ; table d’amplitude propre différente de celle d’ymfm aux petits niveaux | aucun | faible (niveau bas) | Aligner la table sur une référence mesurée si écart audible (S). |
| Mixage SSG mono | Wiki `YM2610` : sortie analogique SSG mono, mixée externe | `neogeo_audio.c:177-181` ajoute `ssg_sample/4` aux deux canaux | conforme au principe mono | aucun | faible | — |

### 6.4 ADPCM-A

| Élément | Référence | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| 6 voies, fréquence fixe 18,5 kHz | Wiki `ADPCM` : 8 MHz /12 /6 /6 = 18,5185 kHz | `neogeo_audio.c:168-174` (diviseur par 3 des échantillons 55,56 kHz) | conforme | aucun | nul | — |
| Registre `$00` AON/DM | Wiki/manuel : AON bit=1 active (DM=0), DM=1 stop ; clé sur AON | `neogeo_audio.c:31-39` (bit7 dump arrête ; bit i=1 et bit7=0 démarre/redémarre au début) | conforme à ymfm (`keyonoff` redémarre à chaque write AON=1) ; la doc wiki « nouveau sample ne relance pas » concerne le drapeau EOS, pas le redémarrage | aucun | faible | Tester redémarrage et flag résiduel (S). |
| Adresses start/stop (multiples 256 octets, blocs inclusifs) | Wiki/manuel : start/end/256, pas de croisement de page 1 Mo | `neogeo_audio.c:48-62`, `neogeo.c:1173-1181` ; arrêt `end+512` nibbles = `(end+1)<<9` | conforme (fin inclusive : dernier nibble décodé puis arrêt au nibble suivant) | aucun | nul | — |
| Décodage 4 bits, table 49 pas, votes 12 bits, accumulation | Wiki `ADPCM` / manuel | `neogeo_audio.c:64-88` (table, ajustement, wrap 12 bits) | conforme à ymfm/manuel | aucun test de décodage | nul | Ajouter un test de quelques octets connus (S). |
| Volume total `$01`, volume voie `$08-$0D`, pan | Wiki : `$3F` max total, `$1F` max voie, L/R bits7/6 | `neogeo_audio.c:188-199` | conforme à ymfm (formule de décalage/atténuation équivalente) | aucun | faible | — |
| Flags fin A0-A5 et masque `$1C` | Wiki/manuel : bit de fin par voie, masquage/clear par `$1C`, conserve le flag si non effacé | `neogeo_audio.c:47-51,26-29`, `neogeo.c:689-692` | conforme (lecture `eos & mask`, clear par écriture 1) | aucun | nul | — |
| FIFO/latence de lecture V | Contrat de lecture V observable | `neogeo.c:1173-1182` et `sample_read` | conforme | aucun | nul | — |

### 6.5 ADPCM-B

| Élément | Référence | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| 1 voie, fréquence variable `55555 * DeltaN / 65535` | Wiki `ADPCM` / manuel `$19/$1A` | `neogeo_audio.c:94-99` (`fraction += DeltaN; /65536`), `neogeo.c` | conforme à 1/65536 près (documenté comme arrondi) | aucun | nul | — |
| Start/Reset/Repeat `$10` | Manuel : START bit7, RESET bit0, REPEAT bit4 ; reset efface start/repeat ; stop `$10=0` efface sortie | `neogeo_audio.c:27-39` : reset bit0 remet la voie à zéro, start bit7 charge adresse/step ; repeat testé à la fin ; **stop `$10=0` n’efface pas le bit EOS B** | **partiel / divergent** : EOS B non effacé par stop/reset ; reset ne vide pas le flag | aucun | faible à moyen : un driver qui arrête/relance en se basant sur EOS B peut boucler sur un ancien flag | Effacer `eos &= ~0x80` quand `value&1` (reset) ou quand start absent, comme `adpcm_b_channel::write` ; test des séquences stop/reset/start (S). |
| Décodage Delta-T | Manuel/ymfm : step 127..24576, table 57/57/57/57/77/102/128/153, clamp 16 bits, delta `(2c+1)*step/8` | `neogeo_audio.c:90-112` et `delta` | conforme (mêmes tables/constantes que le manuel/ymfm) | aucun | nul | — |
| Boucle repeat | Wiki : répétition depuis start | `neogeo_audio.c:103-104` : réarme nibble/step/sample mais **ne remet pas `audio->fraction` à 0** | divergent | aucun | faible : phase de boucle décalée | Remettre `audio->fraction=0` au repeat (S) ; test de durée de boucle. |
| Interpolation et sortie | Manuel/ymfm : interpolation linéaire, volume `$1B / 512`, pan `$11` | `neogeo_audio.c:199-205` | conforme | aucun | faible | — |
| Fin de voie et flags | Manuel : flag B bit7, masque `$1C` | `neogeo_audio.c:109-111`, `neogeo.c:689-692` | conforme pour la pose/masque ; voir stop/reset ci-dessus | aucun | faible | — |

---

## 7. Poste registres système et I/O

Référence : Wiki `Memory_mapped_registers` (P1CNT `$300000`, DIP `$300001`, SYSTYPE `$300080/81`, P2 `$340000`, REG_STATUS_B `$380000`, SYSTEM latch `$3A0000`, registres son/RTC), `Hardware_DIPs`, `NEO-C1`, `Watchdog`, `Backup_RAM`.

| Élément | Référence | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| P1CNT `$300000`/DIP `$300001` | Wiki : bits actifs bas D,C,B,A,Right,Left,Down,Up ; DIPs actifs bas | `neogeo.c:223-227` (`~p1<<8 | dips`) | conforme | `ng_port_end_to_end` utilise le pad synthétique ; pas de test de mapping boutons | nul | — |
| P2CNT `$340000` | Wiki : même mapping P2, octet bas non utilisé | `neogeo.c:236` (`~p2<<8 | 0xff`) | conforme | aucun | nul | — |
| SYSTYPE `$300080/81` | Wiki : bit7 TEST actif bas, bit6 type 0=2 slots / 1=4/6 slots | `neogeo.c:225-226` (`test ? 0xff00 : 0xff80`) : bit7 TEST inversé correct, **bit6 toujours 0** | partiel | `test_neogeo_credits` non | faible (détection nombre de slots dans BIOS/HLE) | Exposer un bit de type machine configurable (2/4/6 slots), tester lecture `$300081` (S). |
| SOUND `$320000`/STATUS_A `$320001` | Wiki : `$320000` commande/réponse ; `$320001` bit7 RTC data, bit6 TP, bit5 sens 4/6 slots, bit4..0 coins/service actifs bas | `neogeo.c:228-234` : données RTC/TP correctes, low bits `0x1f & ~coins` (service bit2, coins1/2 ok), **bit5=0**, coin3/4 absents | conforme sur le MVS 2/4 slots par défaut ; partiel sur sens slot/coins 3–4 | `test_neogeo_credits` vérifie des réponses de crédit, pas le port brut | faible | Ajouter sens de slot et coins 3/4 si cible multi-slots (S). |
| STATUS_B `$380000` | Wiki : bit7 MVS, bit6 WP carte, bits5/4 présence carte, bits3..0 Start/Select P2/P1 actifs bas | `neogeo.c:237-241` : `0xfa00 | (~starts&0x05)<<8 | 0xff` ; Start P1 bit0 / P2 bit2 corrects ; pas de Select ; carte toujours absente | conforme pour MVS sans carte ; partiel pour Select/carte | aucun test | faible sans carte | — |
| POUTPUT `$380001`, CRDBANK `$380011`, SLOT `$380021`, LEDLATCH `$380031`, LEDDATA `$380041`, RTCCTRL `$380051`, coin/lock out `$380061..` | Wiki : écritures latchs ; seules RTCCTRL a un effet visible (RTC) ; sorties non nécessaires au CPU | `neogeo.c:506-511` : stocke `board_io[(a&0xfe)>>1]` ; RTC si reg `0x28` (`$380051`) ; aucune lecture des latches | partiel : écritures stockées mais aucune sortie LED/coin/lockout et lecture renvoie toujours STATUS_B ; décodage des miroirs de ces registres imparfait | aucun | faible (sauf RTC) | Décoder les masques réels (`$FE00F1` etc), garder les valeurs, tester RTCCTRL aux adresses miroirs (S). |
| SYSTEM latch `$3A0000-$3A001F` | Wiki : 74HC259, écritures octets impairs seules, bit4 = donnée, paires ; shadow/vecteurs/carte/brdfix/sram/palette | `neogeo.c:513-528` : index `((a>>1)&7)`, donnée `(a&16)`, accepte mot ; tous les bits stockés dans `sys`, seuls bit0 shadow, bit1 vecteurs, bit5 S/M1, bit6 SRAM, bit7 palette ont un effet | conforme sur la logique des 8 bits ; bits carte sans effet (voir carte) ; aucun contrôle des miroirs/écritures octet paires | aucun test de latches | faible à moyen (surtout carte) | Décoder les masques `$FE0001` et tester chaque bit du latch (M). |
| Watchdog `$300000` écrit | Wiki `Watchdog` : write any value `$300001` remet compteur ; ~3 244 030 mclk / 8 trames | `neogeo.c:500-502` (`watchdog_at = cycle + 1622015`), `1238` reset ; `1622015` cycles 12 MHz = 3 244 030 mclk = 8 trames | conforme | `test_neogeo_credits`/parcours HLE non exécutés | nul | — |
| Entrées manettes / timing de lecture | Wiki `Joypad`, `NEO-C1` : scan/latchs manette, lecture directe ports | `neogeo.c:223-240` lit l’état hôte direct ; `ng_inputs` pas de latence/scan | partiel (pas de scan matériel) ; suffisant pour l’émulation haut niveau | `ng_port_end_to_end` | faible | — |
| `HELLO`/DIP/SERVICE dans HLE et deepeel | `memscan/src/mach/neogeo_machine.c:471-484` | `input` mappe Up/Down/Left/Right/A/B/C/D, Start P1/P2, coin/service/test | conforme au mapping documenté ; pas de Select AES | aucun test dédié | faible | — |

---

## 8. RAM de sauvegarde et carte mémoire

### 8.1 Backup RAM (SRAM)

Référence : Wiki `Backup_RAM` (64 KiB batterie `$D00000-$D0FFFF`, miroir jusqu’à `$DFFFFF`, carte décrite ; structure de sauvegarde et de bookkeeping), `Memory_mapped_registers` `REG_SRAMLOCK/UNLOCK`, `CARD` (BIOS CARD).

| Élément | Référence | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| 64 Kio miroir `$D00000-$DFFFFF` | Wiki `Backup_RAM` | `neogeo.c:213-216`, `473-476` (`(a>>20)==0xd`, offset `&0xffff`) | conforme | aucun test dédié ; `ng_bios_hle_boot` initialise et jeux écrivent | nul | — |
| Protection écriture `REG_SRAMLOCK/UNLOCK` | Wiki `Memory_mapped_registers` `$3A000D/$3A001D` | `neogeo.c:477-480` : écriture seulement si `sys & 0x40` | conforme | `bios_input_read` HLE écrit `$3A001D` avant lecture/écriture (ligne 1233) ; pas de test unitaire du verrou | faible | Ajouter test d’écriture SRAM verrouillée/déverrouillée (S). |
| Accès octet/mot big-endian | 68000 big-endian | `neogeo.c:247-250`, `473-480` | conforme | aucun | nul | — |
| Initialisation BIOS/HLE de la structure | Wiki `Backup_RAM` (banner, dates, tableaux) | `neogeo_bios_hle.c:2648-2761` (`bios_backup_init`, `bios_system_init`) reconstruit banner, date RTC, compteurs, tables slot, records par jeu | conforme au modèle documenté (vérifié sur captures selon `NEOGEO-HLE.fr.md`, non reproduit ici) ; dépend du calendrier/date | `test_neogeo_tables` vérifie le buffer/VRAM de boot, pas SRAM détaillée | faible | Ajouter un test de l’image SRAM vierge attendue (M). |
| Persistance batterie |Wiki : sauvegarde tant que batterie alimentée | `neogeo.h:44` SRAM en RAM process ; `neogeo_host` n’a ni chargement ni sauvegarde de fichier SRAM ; seuls snapshots NGB2/NGB3 contiennent SRAM | absent côté hôte | aucun | moyen pour les scores/sauvegardes entre lancements | Ajouter un fichier `.sav` (64 Kio) chargé après `ng_create` et sauvegardé à la sortie, avec option CLI (M). |
| Bookkeeping (play time, coins, monthly/daily) | Wiki `Backup_RAM` | partiellement mise à jour par les services HLE (`bios_system_io`, `bios_coin_door`, `credit_12be6`), pas de comptabilité complète hors HLE | partiel | `test_neogeo_credits.c` couvre une partie des compteurs de crédit | faible (surtout menu/statistiques) | Compléter les comptes si un jeu les affiche ; test des compteurs (M). |

### 8.2 Carte mémoire (Memory Card)

Référence : Wiki `Memory_card` (JEIDA V3, 2–16 Kio par pas de 2 Kio, blocs de 64 octets, header/directory/FAT1/FAT2/checksums, registres CRD, écriture autorisée par `CRDUNLOCK1/2`, statut WP/CD1/CD2 bits 6/5/4 de `REG_STATUS_B`), `CARD` (commandes BIOS `$0..$7` : format, search, load, save, delete, read title, save/load user name ; codes d’erreur `$80..$85`).

| Élément | Référence | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| Bus carte `$800000-$BFFFFF` (mots/octets hauts, 2 wait states) | Wiki `Memory_card`, `Memory_mapped_registers`/`NEO-C1` (CRDO/CRDW/CRDC) | aucun décodage dans `main_read`/`ng68k_bus_write` (`neogeo.c:196-251,451-535` : `$800000-$BFFFFF` non listé) | **absent** | aucun | moyen à élevé pour jeux AES utilisant la carte ; sur MVS la carte est optionnelle | Ajouter un périphérique carte (RAM/fichier, header/directory/FAT, checksums) et le mapper au bus (L). |
| Registres CRD et latchs `CRDUNLOCK/LOCK/REGSEL` | Wiki `Memory_mapped_registers` `$3A0005/15/07/17/09/19` | `neogeo.c:513-527` stocke les bits dans `sys`, sans effet sur un bus carte inexistant | partiel | aucun | lié au point précédent | Relier les bits CRD au bus carte (L). |
| Bits statut carte | Wiki `REG_STATUS_B` bits6 (WP),5/4 (CD1/CD2) | `neogeo.c:239` : bits toujours 1 (pas de carte) | conforme en absence de carte, impossible à insérer | aucun | moyen | Rendre configurable (carte présente/absente, WP) et tester le chemin présent (M). |
| BIOS `CARD` `$C00468` commandes 0–7 | Wiki `CARD` | `neogeo_bios_hle.c:2411-2446` : seul le chemin « pas de carte » est porté (`answer $80`), le chemin carte présente est marqué `TRACE_UNPORTED` et n’implémente aucune commande | **absent/partiel** | aucun test de carte | moyen à élevé pour sauvegardes AES | Implémenter les commandes 0–7 selon `CARD` et le format JEIDA (L), avec tests des header/FAT/answers (M). |

---

## 9. Calendrier (uPD4990A)

Référence : Wiki `RTC` (uPD4990A sur MVS, lecture via `REG_STATUS_A`, écriture via `REG_RTCCTRL`), manuel µPD4990A Renesas (commandes : 0 hold, 1 shift register read, 2 time set/counter hold, 3 time read, 4/5/6/7 TP 64/256/2048/4096 Hz, 8/9/10/11 interval TP 1/10/30/60 s, 12 reset, 13 start, 14 stop, 15 test ; registre de décalage 6 octets BCD second/minute/hour/day/month-weekday/year), `Backup_RAM` (date dans SRAM), `Memory_mapped_registers` `REG_RTCCTRL`.

| Élément | Référence | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| Époque, conversion date/heure BCD, année bissextile, jour semaine | Manuel/utilité BIOS : date calendrier, 2000-01-01 samedi | `neogeo.c:365-390` (`rtc_date`, `bcd`, mois/jours bissextiles, weekday `(days+6)%7`, epoch par défaut 2010-01-01) | conforme sur l’algorithme ; époque déterministe documentée pour TAS (MAME/BizHawk 2010-01-01) | `ng_port_end_to_end` non ; `test_neogeo_tables` non ; `--rtc` non testé ici | nul si date correcte | Ajouter un test de conversion pour plusieurs dates (29/02, changement d’heure) (S). |
| Registre 48 bits et ordre de décalage | Manuel : 6 octets BCD, LSB d’abord | `neogeo.c:385-387` empile année au high byte, second en low : sortie LSB d’abord donne second..année | conforme | aucun | nul | — |
| Commandes 0–3 | Manuel : hold, shift read, time set, time read | `neogeo.c:397-416` : commande 1 décale `rtc_shift` et met `rtc_data` LSB ; commande 0/3 règle data out 1 Hz / recharge date | conforme pour 0,1,3 ; commande 2 (time set) non implémentée (elle est traitée comme commande 1/2 branch `command==1||2` qui ne fait que lire, pas écrire la date) | aucun | faible à moyen si un jeu règle l’horloge via commande 2 | Implémenter le chargement du registre de décalage dans la date (commande 2) (S/M). |
| Commandes 4–7 (TP 64/256/2048/4096 Hz) | Manuel : sorties TP | `neogeo.c:394-395` (`half_period` 93750, 23437, 2929, 1464 cycles 12 MHz) | conforme (valeurs = 12e6/(2f), arrondis) ; ajustement de phase MAME `NG_MAME_RTC_TP` documenté | aucun test de fréquence TP | faible | Test de période TP par commande (S). |
| Commandes 8–11 (TP 1/10/30/60 s) | Manuel : intervalles 1/10/30/60 s | `half_period` 6 000 000, 60 000 000, 180 000 000, 360 000 000 | conforme | aucun | faible | — |
| Commandes 12–15 (interval reset/start/stop/test) | Manuel | `rtc_write` ne traite pas commandes >11 (aucun branchement) | absent | aucun | faible | Ajouter si nécessaire (S). |
| Séquence série : DIN/CLK/STB | Wiki `REG_RTCCTRL`, manuel | `neogeo.c:392-449` : front montant clock décale `rtc_serial`, front strobe fige la commande, lit/écrit les commandes | conforme sur le principe ; sens exact du registre de commande 4 bits et nombre d’impulsions non testés | aucun test unitaire | faible à moyen | Ajouter un test de séquence série complète (écriture puis lecture de date) (M). |
| Bits RTC dans `REG_STATUS_A` | Wiki : bit7 data out, bit6 TP | `neogeo.c:228-234` | conforme | aucun | nul | — |
| Services BIOS `READ_CALENDAR`/`SETUP_CALENDAR` | Wiki `CARD`/`System_ROM` ; BIOS calls `$C0045C/62` | `neogeo_bios_hle.c:342-343` hooks déclarés mais **aucun `case H_READ_CALENDAR/H_SETUP_CALENDAR` dans `service()`** (`2233-2543`) ; en HLE pur (sans ROM réelle) le service fait un retour muet avec résidu `a5=$10F300` (switch a5 lignes 2532-2537) ; en mode `keep_rom` il laisse le vrai BIOS s’exécuter (`2602-2610`) | **absent en HLE livré** | aucun test de service calendrier | moyen à élevé : jeux qui lisent la date au boot/attract, horloge de sauvegarde, service mode ; le document `NEOGEO-HLE.fr.md` indique que 12 jeux ont été resynchronisés en déléguant au vrai BIOS, pas en HLE | Implémenter `READ_CALENDAR` (retour des 6 octets BCD dans les variables BIOS) et `SETUP_CALENDAR` (écriture RTC) en C, avec tests unitaires des deux (M). |

---

## 10. Chiffrements et protections de cartouche présents

Référence : Wiki `NEO-CMC` (042/050 : brassage C/S/M1, fix bankswitching), `NEO-PCM2` (mélangeur V ROM, brouillage d’adresses V 4 bits bas, banque P), `NEO-SMA` (PRNG 16 bits LFSR, bancs P, réponses protection), `NEO-PVC` (RAM 8 Kio, banque P, pack/unpack couleur, brouillage P par jeu), `NEO-C1`/`Memory_mapped_registers` (zone port `$200000-$2FFFFF`), `System_ROM`.

| Élément | Référence | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| Détection/refus des P chiffrées | Wiki : jeux CMC/SMA/PCM2/PVC, P chiffrée | `neogeo_rom.c:104-121` `p_has_signature` sur `NEO-GEO` ; `376-389` refuse la cartouche si signature absente | conforme comme garde-fou (refuse plutôt que booter faux) ; **aucun déchiffrement P** | aucun test sur ROM protégée | élevé pour les jeux concernés (non jouables depuis un zip MAME chiffré) | Ajouter les déchiffreurs/descrambleurs par famille (L) ou documenter clairement le refus ; tests de CRC/vecteurs sur sets protégés (M). |
| NEO-CMC 042/050 (C/S/M entrelacés, M chiffré 050) | Wiki `NEO-CMC` | `neogeo_rom.c` assemble les C par paires brutes, S/M bruts ; aucune logique CMC (pas de clé, pas de bascule) | **absent** | aucun | élevé sur Garou, MS3, KOF99+, Matrimelee, SVC, KOF2003, MS4/5, etc. : ROM C/S/M chiffrées rendues en vrac si P passe | Implémenter le flux CMC (ou exiger .neo déchiffré documenté), tester sur images de référence (L). |
| NEO-SMA (PROGLBA/PROGSMA) | Wiki `NEO-SMA` : PRNG LFSR, banques P `$2FFFF1/$2FFFC0` etc., lecture présence `$2FE447`, PRN | `neogeo.c:490-495` traite tout `$2FFFF0-$2FFFFF` comme simple banque 1 Mio `(value&7)+1` ; aucune protection SMA | **absent** | aucun | élevé sur KOF99/KOF2000/MS3/Garou (défauts de banque/PRNG/anti-piratage) | Ajouter un modèle de chip protection par cartouche / table de banques (L), tests de lecture/écriture protection (M). |
| NEO-PCM2 (V demux/scramble, banque P) | Wiki `NEO-PCM2` | aucune logique V scatter ni port `$280000`; `neogeo.c:490-495` seulement banque générique | **absent** | aucun | élevé sur Metal Slug 4/5, KOF2001/2002/2003, Matrimelee, SVC Chaos, Rage of Dragons, SSV, Pochi (sons V brouillés) | Implémenter le demux V et le brouillage d’adresses / banque P selon jeu (L). |
| NEO-PVC (RAM 8 Kio, banque P, pack/unpack couleurs, scramble P) | Wiki `NEO-PVC` | aucune zone `$2FE000-$2FFFFF` spécialisée, pas de pack/unpack couleur | **absent** | aucun | élevé sur SVC Chaos, Metal Slug 5, KOF2003 | Implémenter protection PVC (L). |
| Protection autres (CMC/SMA/PCM2/PVC) et bank P générique | Wiki `Memory_mapped_registers` / `NEO-C1` | `neogeo.c:490-495` : `p_bank=(1+(value&7))*1MB`, clamp ; lecture `ng_main_rom` `92-95` | conforme au banc générique simple ; insuffisant dès qu’un chip de protection pilote la banque | aucun test de bank | moyen sur les cartouches protégées ; nul sur les jeux non protégés | Vérifier avec des jeux non protégés ; tests de banque P (S). |
| Conteneur `.neo` déchiffré | Wiki/format TerraOnion ; commentaire `neogeo_rom.c:467-473` | `load_neo` `474-517` importe P/S/M/V/C décrypté, swap P ; accepte sans vérifier les protections | conforme au format ; ne remplace pas le fix banking CMC | aucun test | moyen (contourne les protections mais pas les fonctions CMC) | Tester un .neo réel hors audit ; vérifier que les jeux CMC ont besoin du fix banking même en .neo (L). |

---

## 11. BIOS émulé (HLE, sans copier de BIOS)

Référence : Wiki `System_ROM`, `System_ROM_tables`, `CARD`, `68k_interrupts`, `Memory_mapped_registers`, `Backup_RAM`, `Z80/YM2610_interface`, `68k/Z80_communication`. La référence de synchronisation revendiquée est le BIOS `euro` `sp-s2.sp1` (CRC `9036d879`), selon `NEOGEO-HLE.fr.md` et `neogeo_rom.c:125-132`.

| Élément | Référence / doc | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| Image synthétique 128 Kio, aucun octet BIOS complet | Exigence « sans copier de BIOS » | `neogeo_bios_hle.c:756-832` : remplissage table d’appels RTS, vecteurs big-endian, stub RTE, tables `$C02000/$C03000/$C04000/$C04200`, codes 68000 réimplémentés aux adresses BIOS | conforme au principe (pas d’image BIOS complète) ; quelques tables constantes sont dérivées/recopiées du BIOS (`random_permutation` lignes 668-685, `cfg_*` lignes 14-17) | `test_neogeo_tables.c` vérifie les CRC des tables distance/sine et des marqueurs VRAM | nul fonctionnel ; remarque provenance pour les 256 octets `random_permutation` et 13 octets cfg | Remplacer les tables constantes par génération si possible ou documenter la provenance ; garder `neogeo_bios_boot.h` hors livraison (S). |
| Résidu de blobs BIOS dans l’arbre | `NEOGEO-HLE.fr.md:113,167,580` dit fichier non inclus mais présent | `targets/neogeo/runtime/neogeo_bios_boot.h` (354 809 lignes, 32 États NGB3 de 221 652 octets dérivés de vrais BIOS) toujours présent, non inclus par CMake (`runtime/CMakeLists.txt`) | conforme à l’exécution (non lu) ; **écart d’hygiène / « sans copier de BIOS »** : données dérivées de BIOS réelles encore dans le dépôt | aucun | nul en exécution ; risque de conformité/clean-room | Supprimer le fichier (et les références au script de génération) ou le déplacer hors dépôt (S). |
| Vecteurs reset/exception et table d’appels | Wiki `Vector_table_swap`, `System_ROM` | `synth_rom` `774-793` : reset SP=`$10F300`, PC=`$C00204` ; vecteurs exceptions vers RTE `$C0000600` ; IRQ1/2/3 vers `$C00438/43E/426` | conforme à la structure observée ; vecteurs écrits en big-endian explicite | `ng_port_end_to_end` teste un vecteur cartouche séparé ; pas de test HLE reset | faible | Ajouter test de vecteurs BIOS synthétiques (S). |
| Table des services `$C00402..$C004DA` | Wiki `Category:BIOS_calls` (ENTRY, SYSTEM_INT1/2, SYSTEM_RETURN, SYSTEM_IO, CREDIT_CHECK/DOWN, READ/SETUP_CALENDAR, CARD, CARD_ERROR, HOW_TO_PLAY, FIX_CLEAR, LSP_1ST, MESS_OUT, CONTROLLER_SETUP) | hooks `neogeo_bios_hle.c:322-353` ; `$402..$544` remplis de RTS `764-765` ; table couvre les entrées listées ; entrées CD absentes (MVS/AES) | conforme pour la liste MVS/AES ; services non portés = RTS silencieux : `H_READ_CALENDAR`, `H_SETUP_CALENDAR`, `H_CARD_ERROR`, `H_HOW_TO_PLAY` ; `H_CREDIT_DOWN` hors US = `TRACE_UNPORTED` no-op (`2306-2313`) ; `H_CARD` chemin carte présente non porté | `test_neogeo_credits` couvre crédits US et menu ; pas de test calendrier/carte/HOW_TO_PLAY | moyen à élevé (calendrier, carte, écrans d’aide/erreur) | Porter ces services en C (M pour calendrier/HOW_TO_PLAY, L pour carte) et tester chaque entrée (M). |
| `SYSTEM_RETURN` / hand-off invité | Wiki `System_ROM` / doc HLE | `handoff_code` `374-393`, `handoff_11286` `401-409`, `wait_code` `410-413`, `purge_code` `415-421`, `vram_clear_code` `423-429` ; `service H_RETURN` `2494-2528` ; `ng_bios_hle_step` handshake crédit `2550-2575` | conforme au comportement décrit par la doc HLE ; code 68000 réimplémenté aux adresses réelles | `test_neogeo_credits.c` teste le parcours menu et crédit ; pas de test de handoff réel comparé au BIOS (doc dit 2000 trames identiques pour mslug/tophuntr, non exécuté ici) | faible | Ajouter un test de handoff synthétique avec snapshots attendus (M). |
| `SYSTEM_INT1`/`INT2` | Wiki `68k_interrupts` ; doc HLE §2.4 | `service_int1` `2136-2211`, `service_int2` `2214-2222` : ack IRQ, watchdog, movem, MESS_OUT, SYSTEM_IO, `$10FE8C=0`, `$10FEE4++`, RTE | conforme au portage décrit ; chemins `TRACE_UNPORTED` sur callback crédit/certains demo | `test_neogeo_credits` couvre SYSTEM_IO/crédits | faible à moyen | Tests d’INT1/INT2 unitaires avec registres/résidus de pile (M). |
| Boot C depuis cartouche (plus de blob) | Doc HLE §2.3 | `boot_from_cart` `2907-2945` : timeline `frame=280, cycle=279*202752+188332`, cart_handoff, init SRAM, puis `ng_frame` | partiel : état reconstruit à partir de constantes, pas un boot BIOS reset ; **écart numérique avec la doc** : avec la frontière de trame actuelle (`VBLANK_IRQ-FRAME_LEAD=240*768+20`), `ng_frame` s’arrête à la frontière suivante, soit `frame=281`, cycle `56954900` (calcul : `56756140 + (202752-188332+184340) = 56954900`), alors que `NEOGEO-HLE.fr.md:137-143` annonce `frame=280`, cycle `56770562` (ancienne frontière de phase 0/2) | aucun test ne vérifie ces valeurs ; tests HLE non exécutés | moyen pour le calage des films TAS/pistes (`ng_bios_hle_offset` renvoie les valeurs réelles) | Mettre à jour le code ou la doc et ajouter un test qui fige `ng_bios_hle_offset` après boot (S). |
| Boot état SRAM vierge | Wiki `Backup_RAM` | `bios_backup_init`/`bios_system_init` `2648-2761` ; date issue du RTC, banner, tables slot | conforme au modèle documenté ; époque RTC 2010-01-01 déterministe | `test_neogeo_tables` ne vérifie pas SRAM ; test absent | faible | Test de comparaison SRAM vierge (M). |
| Détection soft-DIP / titre cartouche | Doc HLE `boot_work_page` 2768-2810 ; wiki header NGH | `cart_title` `2834-2841`, `boot_work_page` `2793-2809` ; rec[6+i]>>4 vers `$FD8A..` ; `$FD95=0` ; `$FEE8/9` ; `p_has_signature` 7 octets | conforme au comportement décrit ; garde-fou rec[6..17] | `test_neogeo_tables` ne vérifie pas le soft-DIP | faible | Test de soft-DIP sur cartouche synthétique (S). |
| Initialisation état hand-off (registres/board) | Doc HLE §2.3 | `cart_handoff` `2844-2887` : `sys=0xa6`, `vmode=0x4000`, `anim=5`, `anim_timer=46`, banks M, RTC phase, SRAM flags, registres CPU, `sr=0x2704` | conforme aux valeurs mesurées sur `sp-s2`/mslug/tophuntr (selon doc) ; apply à toutes cartouches sans distinction de variante au-delà titre ; **`a0`/`d1` etc dépendent de l’en-tête** | aucun test direct | faible à moyen sur cartouches aux en-têtes atypiques | Tester le boot C sur plusieurs cartouches (soft-DIP/pointeur titre variés) (M). |
| Boot HLE et détection slots | Doc HLE | `bios_system_init` `2705-2709` lit `$300080 bit6` et `$320000 bit5` mais ces bits sont fixes (voir §7) → chemin 6/4 slots jamais déclenché dynamiquement | partiel | aucun | faible | Rendre la lecture slots cohérente avec `NgBiosVariant.slots` ou exposer le port (S). |
| Warm reset | Wiki : reset watchdog/BIOS recharge la cartouche avec état SRAM conservé | `hle_warm_reset` `2893-2904` : `cart_handoff` + drapeaux `$FD80=82/$FDAE=2/$FDAF=1` ; ne réinitialise pas RTC/VRAM/anim comme un boot | partiel (approximation) | aucun | faible | Comparer au vrai BIOS reset chaud (M). |
| MESS_OUT / table de polices et commandes | Wiki service MESS_OUT ; doc HLE | `bios_mess_out` `957-1159` (drainer commandes 0..), `TRACE_UNPORTED("MESS_OUT commande ... non émulée")` `1145` ; `bios_input_read` `1173-...`, `bios_coin_door` `1651-...` | conforme sur les commandes courantes ; commandes exotiques non portées ; `TRACE_UNPORTED` sur plusieurs branches (lignes 1145,1220,1254,1458-1478,1709-1812,2001,2061,2117,2312,2442) | `test_neogeo_credits` couvre porte/crédit partiel | moyen (écrans BIOS, service mode, crédits) | Porter les branches restantes au cas par cas avec captures (M/L). |
| Tables mathématiques BIOS | Wiki `System_ROM_tables` : $C02000 METRIC/atan, $C03000 distance, $C04000 SIN glitchy, $C04200 RND | `fill_distance_table` `689-698`, `fill_sine_table` `703-721`, `fill_atan_table` `729-754`, `random_permutation` `668-685` ; `test_neogeo_tables` vérifie CRC distance/sine et présence `$C04080/180` ; 256 octets random | conforme aux tables documentées (CRC test existant pour 2 tables ; random non testé) | `test_neogeo_tables.c` (distance CRC `0x6ccf872c`, sine `0x97591b31`, random `0x05774a7f` dans le test) | faible | Ajouter tests CRC atan si disponible (S). |
| BIOS réel / mode différentiel | Doc HLE : BIOS réel reste oracle | `ng_bios_hle_arm` `862-865`, `keep_rom` ; `neogeo_host --check-armed`/`--bios-check` ; `neogeo_hle_sweep.sh` | conforme comme outil de mesure ; pas utilisé comme chemin livraison | campagnes non exécutées ici | nul | — |
| ROMs/BIOS dans le dépôt | Exigence audit | `roms/neogeo` absent à la racine du dépôt (seuls `roms/gb`, `roms/sg`), mais `neogeo_bios_boot.h` contient des états dérivés de BIOS (voir ligne dédiée) | partiel / hygiène | — | nul fonctionnel | Supprimer le fichier de blobs (S). |

---

## 12. Plateforme deepeel (`memscan`) et intégration

| Élément | Référence / contrat | Code | Statut | Test | Impact | Correction / test |
|---|---|---|---|---|---|---|
| Carte mémoire principale/deepeel | Wiki `68k_memory_map` | `memscan/src/mach/neogeo_machine.c:39-62` (adressage), `112-140` (rom/ram index), `142-155` (fetch) | conforme pour P/BIOS/WRAM/SRAM/ZRAM/VRAM/palette ; même absence carte mémoire/bus `$800000` que le cœur | aucun test | faible (outil) | Aligner après ajout carte (M). |
| Table des registres I/O | Wiki `Memory_mapped_registers` | `neogeo_machine.c:10-36` (regs) ; noms `STATUS_A` pour `$380000` au lieu de REG_STATUS_B, `SOUND_RTC_COIN` fusionne `$320000/1`, `COUNTER_COIN_LOCKOUT` couvre `$380060-67` | partiel : plages un peu larges/fusionnées, miroirs grossiers (`io_address` 47-61) ; pas de modèle carte/calendrier dans la table | aucun | faible pour exploration | Affiner les masques de décodage (S). |
| Entrées et manettes | Wiki `NEO-C1`, `Joypad` | `neogeo_machine.c:471-484` (`pad`, `input`, starts/coins/test) | conforme au mapping hardware (Up/Down/Left/Right/A/B/C/D, Start P1/P2, coins, service, test) ; pas de Select AES | tests de couverture génériques | faible | Ajouter Select si nécessaire (S). |
| IRQ/vecteurs pour exploration | Wiki `68k_interrupts` | `memscan/src/mach/neogeo_machine.c:72-79` irqs `(2,0x64,VBlank)`, `(1,0x68,raster)`, `(0,0x6c,power-on)` | conforme aux vecteurs autovectoriels niveau 1/2/3 | aucun | nul | — |
| Sauvegarde d’état/snapshots | Contrat deepeel | `neogeo_machine.c:308-330`, `dp_ng_declare` `neogeo_dsy.c:110-...` | conforme au modèle m0boy ; inclut SRAM/VRAM/palette/registres ; n’inclut pas de persistance fichier | aucun | faible | — |
| Profil de boot NGB2 | Doc `NEOGEO-HLE.fr.md` §2.3, `neogeo_profile.c` | `neogeo_profile.c:101-...` conversion DSY4 MAME/BizHawk (phase, mode, sys, RTC, mains/Z80, VRAM/SRAM/WRAM/palette) ; vérifie `m_use_cart_vectors=1`, RTC `m_c=1`, timer désactivé | conforme au format documenté ; dépend des items MAME nommés | aucun test direct dans cet audit | faible outil | Ajouter un test de conversion sur capture synthétique (M). |
| RTC des films | Wiki `RTC` / doc HLE §2.7 | `neogeo_profile.c`, `dpmovie.c:277-312` (refuse `UseRealTime=true`, lit `InitialTime`), `ng_set_rtc_epoch` `neogeo.c:1116-1119` | conforme au contrat TAS ; époque par défaut 2010-01-01 | aucun test dans cet audit | nul | — |

---

## 13. Écarts classés par impact

### Impact élevé

1. **Carte mémoire entièrement absente** (`§8.2`, `neogeo.c` pas de décodage `$800000-$BFFFFF`, `neogeo_bios_hle.c:2411-2446` CARD sans carte seulement). Les jeux AES qui sauvegardent sur carte mémoire ne peuvent ni lire ni écrire ; commandes BIOS CARD 0–7 non implémentées. Correction : périphérique carte + format JEIDA (L), tests associés (M).
2. **Protections/chiffrements de cartouche absents** (`§10`) : NEO-CMC 042/050, NEO-SMA, NEO-PCM2, NEO-PVC ne sont pas déchiffrés ni émulés ; les P chiffrées sont simplement refusées (`neogeo_rom.c:376-389`). Les jeux protégés avec P clair peuvent booter avec C/S/M ou V corrompus ; les jeux à P chiffrée ne bootent pas. Correction : modules de descrambling/déchiffrement et protections par cartouche (L), tests sur sets (M).
3. **Fix layer bankswitching NEO-CMC absent** (`§4.3`, `fixed_row` ignore `$7500-$75FF`). Textes/HUD des jeux tardifs (Garou, MS3/4/5, KOF2000/2003, Matrimelee, SVC) faux même avec des ROM déchiffrées. Correction : implémenter types 1 et 2 dans `fixed_row` (L), test frames (M).

### Impact moyen

4. **HLE pur : READ_CALENDAR / SETUP_CALENDAR absents** (`§9`, hooks `342-343`, aucun case dans `service()`), HOW_TO_PLAY / CARD_ERROR / CREDIT_DOWN partagé également muets. Jeux utilisant l’horloge/calendrier BIOS ou les écrans d’aide/erreur affectés. Correction : portage C des services (M/L), tests unitaires.
5. **Z80 : décodage des miroirs de ports non conforme** (`§3`, `neogeo.c:673-751`) : `$C0` mirroir documenté de `$00`, miroirs `$C4-$C7`, `$CC`, écritures NMI `$09-$0B/$19-$1B`. Risque de pilotes son qui ne reçoivent pas la commande ou n’écrivent pas le bon registre. Correction : masques `$0C/$1C` (M), test ports.
6. **Palette : écriture octet non dupliquée** (`§5`, `neogeo.c:485`), contraire à la doc (`/WE` communs). Couleurs fausses pour jeux utilisant `MOVE.B`. Correction S, test mots/octets.
7. **SRAM sans persistance disque** (`§8.1`) : les scores/sauvegardes sont perdus à la fin du processus hors snapshot. Correction : fichier `.sav` 64 Kio chargé/sauvegardé (M).
8. **Boot HLE : valeurs d’offset/documentation incohérentes** (`§11`, `boot_from_cart` finit à `frame=281`, cycle `56954900` avec la frontière VBlank actuelle, pas `280/56770562`). Impact sur le calage des films si `ng_bios_hle_offset` n’est pas utilisé dynamiquement ou si un outil fige l’ancienne valeur. Correction : figer par test et mettre la doc à jour (S).
9. **Wait states cartouche / carte absents** (`§2.1`) : jeux comptant sur les cycles d’attente pour espacer les accès mémoire/VRAM. Correction : config par cartouche + comptage (M), test.
10. **Niveaux/sortie YM2610 non vérifiés échantillon par échantillon** (`§6.1-6.2`) : FM/ADPCM/SSG mixés avec échelles et tables mais aucun comparateur de waveform ; risque de timbre/volume ou de tempo selon busy. Correction : comparateur flux vs référence (M).
11. **Carte BIOS/DT rumors** : `service H_SYSIO` / crédits et `MESS_OUT` ont plusieurs branches `TRACE_UNPORTED` (`§11`), entraînant des écarts de comportement en mode service/crédit selon les variantes. Correction : portage progressif (M/L).

### Impact faible

12. **ADPCM-B** : EOS B non effacé sur stop/reset et `fraction` non remise à zéro au repeat (`neogeo_audio.c:27-39,103-104`) ; CSM FM absent (`neogeo.c:791-800`, `md_ym2612.c:360`). Correction S, tests ADPCM-B.
13. **Réinitialisation `/reset`** : `ng_reset` ne remet pas à zéro plusieurs registres LSPC/latches ; IRQ3 réarmée à chaque reset ; banques Z80 initiales = hack MAME (`neogeo.c:851-882`). Correction S/M, test d’état de reset.
14. **SYSTYPE bit6 et sens 4/6 slots** : `neogeo.c:225-226` bit6 toujours 0 ; `bios_system_init` slots dynamiques jamais déclenchés ; Select AES absent. Correction S.
15. **Auto-animation tick à la ligne 16 au lieu de VSSTART (ligne 256)** : visible seulement pour les lectures CPU du compteur en VBlank (`neogeo.c:1216-1222`). Correction S.
16. **SSG fréquence : contradiction documentaire** wiki 250 kHz/valeur vs code/ymfm 125 kHz/valeur (`§6.3`, `neogeo_audio.c:146-157`) : à trancher par datasheet/capture, impact moyen sur hauteur si faux. Correction S/M après vérification.
17. **ADPCM-B/SSG tables d’amplitude et mixage global** : formes d’onde à comparer (`§6.2-6.3`). Correction M.
18. **Sensibilité PAL/AES** : pas de mode 50 Hz ni 312 lignes, pas de bit PAL/NTSC dans `REG_LSPCMODE` (`§4.1`). Correction M si cible AES PAL.
19. **`neogeo_bios_boot.h` résiduel** : 354 809 lignes de snapshots dérivés de BIOS réelles dans le dépôt bien que non lus (`§11`). Correction S (suppression).
20. **Registres vidéo non documentés / timerstop** : lectures `$3C0008..E` retournent `$FFFF`, `TIMERSTOP` absent (`§4.1`). Correction S.
21. **Sorties LED / coin lockout / POUTPUT** non modélisées (`§7`) : sans effet sur le jeu, sauf lecture éventuelle. Correction S.
22. **Accès carte et registres CRD côté deepeel** : alignement à faire après ajout carte (outil uniquement). Correction S/M.

---

## 14. Ce que je n'ai pas couvert

- **Aucune exécution** de ROM, BIOS, test ou outil de l’arbre : les tests existants sont décrits d’après leur code, pas rejoués ; les mesures de parité du document `NEOGEO-HLE.fr.md` ne sont pas revérifiées ici.
- **Instructions 68000 par opcode sur les 65 536 encodages** : je n'ai pas relu ligne à ligne `m68k_legal`, `m68k_interp.h` et l'émetteur pour chaque famille d'opcode (seulement les temps principaux, les exceptions et les points d'interruption) ; les tests `m68k_illegal`, `m68k_forms_ng` et `m68k_runtime` sont la référence existante, non exécutés et non audités exhaustivement.
- **Z80** : je n'ai pas audité toutes les instructions Z80 (`z80_ops.h`/`z80_fast.h`) ni les timings T-state de chaque opcode, seulement l'interface Neo Geo (ports, NMI/IRQ, banques, RAM). Les miroirs de ports autres que ceux cités n'ont pas été testés sur matériel.
- **YM2610** : pas de validation échantillon par échantillon des formes d'onde FM/SSG/ADPCM, du niveau relatif, des arrondis d'enveloppe/LFO, ni des délais exacts de busy/timers par rapport à une référence matérielle ou BizHawk ; le mode CSM et les commandes ADPCM-B rares n'ont pas été tracés sur ROM réelle. La formule de fréquence SSG contredit la page wiki et n'a pas été tranchée par un datasheet original téléchargé.
- **LSPC** : pas de vérification des effets de bord VRAM en cours de ligne, de l'overclock, des accès VRAM trop rapides, ni du mode PAL 50 Hz ; le rendu logiciel n'a pas été comparé à des captures matérielles, seulement au shader Vulkan par le test existant.
- **Palettes** : le modèle DAC résistif (8200/150 ohms) n'a pas été comparé à un oscilloscope ou à une capture analogique ; le comportement exact de l'écriture octet est basé sur la phrase du wiki, non sur un schéma de la carte.
- **Carte mémoire, protections NEO-CMC/SMA/PCM2/PVC** : aucune implémentation n'étant présente, je n'ai pas détaillé les algorithmes ; ils restent à écrire à partir des documents/MAME et à tester sur sets protégés.
- **Calendrier** : pas de test de séquence série complète, pas de vérification des commandes 12–15, pas de validation du fait que la commande 2 écrase bien l'heure ; le comportement de l'époque 2010-01-01 pour TAS n'a pas été confronté à une capture horodatée.
- **HLE BIOS** : le portage interne des services (`bios_mess_out`, `bios_input_read`, `bios_coin_door`, `bios_system_io`, crédits) n'a pas été relu instruction par instruction au-delà des points relevés ; les variantes AES/CD, les différences régionales autres que `euro`/`us-v2`, les cas de service mode et les jeux protégés n'ont pas été traités.
- **deepeel** : seul le raccordement Neo Geo (`neogeo_machine.c`, `neogeo_dsy.c`, `neogeo_profile.c`, parties `dpmovie.c` Neo Geo) a été inspecté ; l'explorateur, la couverture et desync ne sont pas audités en profondeur.
- **Aucun document officiel SNK/Neo Geo** (schémas, manuels MVS/AES) n'est présent localement en dehors des pages wiki et du manuel YM2610 ; les points marqués « non vérifiable » ou « d'après mes connaissances » restent à confirmer par ces sources ou par des mesures matérielles.

---

## 15. Propositions de tests à écrire (priorisées)

1. `test_neogeo_palette_bytes.c` : écritures `MOVE.W`, `MOVE.B` paire/impaire sur `$400000`, vérification mot dupliqué (attendu `0xA5A5` pour `0xA5` en octet).
2. `test_neogeo_z80_ports.c` : alimentation d’un flux de lecture/écriture via `sound_in/sound_out` sur `$00`, `$C0`, `$C4/$C7`, `$08-$0B` avec B, `$08/$09/$18/$19` ; vérification bancs, latch commande, NMI.
3. `test_neogeo_irq_timer.c` : timer A/B, niveaux d’IRQ, ack, VBlank à la frontière exacte, cold/warm reset et IRQ3.
4. `test_neogeo_ym2610_adpcm.c` : décodage ADPCM-A/B sur octets connus, fin/flag/masque, stop/reset/repeat, busy, timers, SSG pitch (si formule tranchée).
5. `test_neogeo_calendar.c` : conversion date, commandes uPD4990A 0–11, lecture des 6 octets BCD, services HLE READ/SETUP_CALENDAR (une fois portés).
6. `test_neogeo_sram_card.c` : verrou SRAM, miroir 64 Kio, persistance fichier, carte mémoire (header/FAT/directory/checksum, commandes BIOS 0–7) si ajoutée.
7. `test_neogeo_lspc_fix_banking.c` : frames de fix layer avec banques Garou et KOF2000+ (VRAM `$7500-$75DF`) et comparaison d’image de référence.
8. `test_neogeo_hle_offset.c` : vérifier la valeur exacte de `ng_bios_hle_offset` après `ng_bios_hle_boot` et figer l’offset attendu (résout l’écart doc `280/56770562` vs calcul `281/56954900`).
9. `test_neogeo_fix_palette_dac.c` : attendus des 4 modes dark/shadow et des 16 motifs de zoom horizontal.
