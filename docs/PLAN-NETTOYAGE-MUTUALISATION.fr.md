# Plan : mutualisation, simplification, nettoyage, achèvement de Saturn

Audit du 2 décembre 2026 (deepeel 0.508.0, m0boy `f60f99b`), par lecture du code et mesures de
taille. Règle de ce plan : **générique, mutualisé, factorisé** est la norme ; une limite par plateforme
n'est admise que si elle est technique et justifiée en doc (`AGENTS.md`, « couverture quoi qu'il arrive »).
Les efforts sont des ordres de grandeur (S < 1 j, M 1 à 3 j, L ≥ 1 semaine). Les points « à vérifier »
sont des soupçons non confirmés : les confirmer avant d'agir.

Garde-fous communs : `ctest --test-dir build --output-on-failure` vert (contrats du noyau épinglés),
aucun changement de comportement sans test, version incrémentée dans `CMakeLists.txt` pour tout
changement visible, un commit par chantier, commits d'agent signés `Co-Authored-By`.

## État mesuré

| Mesure | Valeur |
|---|---|
| `src/explore/core.c` / `src/deepeel.c` / `src/platform/pce/pcemach.c` / `src/core/desync_run.c` | 5 037 / 2 827 / 2 277 / 1 167 lignes |
| `getenv("DEEPEEL…")` dans `core.c` / `gb_machine.c` / `mdmach.c` / `deepeel.c` | 27 / 26 / 13 / 13 |
| Scripts Python de `tools/` | 27, 6 120 lignes |
| Oracles `desync` | 5 `*_compare_reference.c` (1 460 l.), 5 pilotes Lua, 3 `*_dsy.c` |
| Écrivains du flux d'écran DSC1 | 4 (C#, Lua, `harness.cpp`, `desync_src.c`) |
| Recompilateur m0boy | 37 000 lignes (`c_emitter.cpp` 5 182, `main.cpp` 3 610) |
| `docs/GB.fr.md` | 7 051 lignes (500 Ko) |

## Phase A — le contrat machine (débloque le reste)

**A1. Squelette commun des wrappers `DpMachine` (M).** Les huit `src/mach/*_machine.c` répètent `clone`,
`state_hash`, `ctx_reg_hash`, `set_input`, `poke`, `data_dest`, `cut_pc`, `cut_sp`. `ngp_clone` et
`ws_clone` sont identiques ; `gb_state_hash` refait à la main un FNV de l'image sauvegardée. Fournir
dans `dpmachine.h` des valeurs par défaut génériques (clone via une fonction `source`, hash de
l'image sauvegardée) ; chaque plateforme ne garde que son propre.

**A2. `render` et `watch` sur toutes les plateformes (M à L).** *(Fait 2026-12-03 : libretro et DOS ont `render` ; reste Saturn, `watch` GP32/NGP/DOS sans objet tant que le rendu est à la demande.)*
`render` manque à SNES, Saturn, DOS, libretro ; `watch` manque à GP32, NGP, Saturn, DOS. Le critère
d'écran de `desync run` ne s'applique donc pas à ces cibles. Contrat unique : chaque plateforme fournit
l'image **native** (jamais le panneau de la cible META) ; repli générique depuis un instantané de la
VRAM quand le cœur n'a pas de rendu de ligne.

**A3. Règle de rangement des cœurs (S, déplacement sans changement de logique) — FAIT pour `pcemach`, `ngpmach`, `wsmach` (désormais dans `src/mach/`) ; les backends Sega (`src/platform/sega/`) restent, imbriqués avec `closure`/`command`.** Aujourd'hui `nesmach`,
`mdmach` sont dans `src/mach`, mais `pcemach` (2 277 l.), `ngpmach`, `wsmach`, les backends Sega sont
dans `src/platform`. Choisir une règle (proposition : l'émulation dans `src/mach/<plateforme>/`, le
registre et les films dans `src/platform/<plateforme>/`) et l'appliquer à tous.

## Phase B — la couche `desync` et ses oracles

**B1. Un écrivain DSC1 partagé (S).** Un en-tête C unique (`screencmp.h` expose déjà
`dp_scr_put`) ; `harness.cpp` et `desync_src.c` l'utilisent, les pilotes Lua et C# documentent le
format et sont couverts par un test de relecture.

**B2. Descripteur d'oracle en table (L) — en grande partie fait : `platforms.c` porte déjà capacités et pilotes (`DpPlatInfo`, `REFBINS`) ; `own_domains` et `no_pointer_scan` y sont ajoutés. Restent des tests de nom propres à SNES/GBC (pilotes, BIOS) et les `*_compare_reference` : le chargement libretro (types, dlopen, symboles) est mutualisé dans `tools/lr_ref.h` pour nes/pce/msx/gg (md n’utilise pas libretro) ; reste la boucle de trame ; `msx_compare_reference.sh` est référencé par `DESYNC.fr.md`, donc conservé.** `desync_run.c` contient environ 13 branches
`streq(platform, …)`. Remplacer par une table : plateforme, émulateur, pilote, variables d'environnement,
capacité d'écran/RAM/timing. Généraliser les 5 `*_compare_reference` en un seul outil piloté par
cette table. `tools/msx_compare_reference.sh` n'est référencé nulle part : le retirer ou le brancher.

**B3. Flux d'écran manquants (M) — Snes9x fait (`tools/snes9x_ref/harness.cpp`, vérifié) ; lsnes couvert par le harnais bsnes natif ; reste EmuHawk SNES (Wine) :** lsnes (Lua) et EmuHawk SNES (Wine) n'écrivent pas encore
de flux ; libretro (`lr-reference`) est écrit mais jamais essayé sur un film réel. Valider le
renommage de palette sur GB, WS, SMS, PCE (aujourd'hui vérifié sur NES seulement).

*Statut (2026-12-04) : correction des faits. lsnes n'est pas absent : `output/desync-references/lsnes-rr2-beta23` porte
les binaires Windows (Wine), mais l'oracle lsnes de la matrice SNES est déjà le harnais bsnes natif, qui écrit son flux
d'écran (B1) ; il n'y a pas de flux supplémentaire à écrire côté lsnes. Renommage de palette : vérifié sur NES et sur
GB (SML, BizHawk 2.9.1 : écran 0,00 % alors que 1 666 octets de RAM diffèrent à la trame 1) ; SMS passe par le même
chemin (10 films avec écran). Restent : EmuHawk SNES sous Wine (flux d'écran à écrire), PCE (pas de flux d'écran côté
source) ; WS n'a aucun film dans l'inventaire de la matrice (rien à rejouer).*

**B4. Rejouer la matrice de compatibilité (M, long à tourner)** avec le critère d'écran, régénérer
`docs/COMPATIBILITE-MATRICE.fr.md`, la lier depuis `docs/COMPATIBILITE-EMULATEURS.fr.md`. Valider les
seuils estimés (5 %, 3 trames, 30 trames, tolérance 16) sur NES, SMS, PCE.

*Statut (2026-12-04) : NES, SMS, PCE rejoués avec le critère d'écran, matrice régénérée. NES : toutes les
révisions BizHawk 2.x et FCEUX testées concordent (écran 0,00 à 1,07 %) ; le premier rejeu divergeait « dès la trame 1 »
à cause du surbalayage (256x240 contre 256x224), corrigé par le rognage de `screencmp.c` (seuils 5 %/3/30/16
inchangés). Les films sur une ROM d'empreinte différente ou partant d'un savestate sont « non testables ». SMS
(BizHawk, RAM de départ) et PCE (BizHawk 2.3.1 à 2.4.0, octet `0xa`, trame 15) : mêmes résultats qu'avant, sans
oracle d'écran (pas de flux d'écran côté source) ; les films Dega `.mmv` restent illisibles. Reste : oracle d'écran
SMS/PCE, divergences BizHawk 1.x (QuickNES) non examinées.*

## Phase C — structure de deepeel

**C1. Commandes par plateforme pilotées par table (L) — partiel : `explore_common_option()` factorise les options communes (watch, caps, progress, jobs) de MD/NGP/WS ; GP32 et DOS utilisent désormais `explore_common_option()` (2026-12-03) ; NES/PCE partagent déjà leurs options via la macro `DP_CLI_COMMON` ; Saturn garde volontairement sa validation stricte des valeurs (`--jobs`/`--max-total` rejetés si invalides). Le pilotage complet par table (`platforms.c`) n’est pas fait : la factorisation des options communes l’a rendu secondaire.** Neuf `cmd_*` (nes, pce, md, ngp, ws, saturn,
gp32, dos, snes) font environ 1 300 lignes de `deepeel.c` ; `cmd_ngp`/`cmd_ws` se ressemblent à 55 %,
`cmd_nes`/`cmd_pce` à 38 %. Options, valeurs par défaut et registre déclarés en données dans
`platforms.c`. Objectif : `deepeel.c` ≈ 1 500 lignes.

**C2. Découper `core.c` et centraliser la configuration (L, risque moyen) — partiel : `core_config.c` (défauts et options communes, 160 lignes) , `core_closure.c` (passes statiques : fermeture, marcheur à états de registres, tables de sauts, balayage spéculatif, preuve statique ; 1 052 lignes, suite 215/215), `core_threads.c` (fils moniteur/contrôleur/limites et inférence statique ; 279 lignes), `core_report.c` (rapport texte, fichier de couverture, graines de transfert ; 217 lignes), `core_screen.c` (écran live, captures TAS, lignes DSY, sauvegarde de trames ; 173 lignes) et `core_dsy.c` (pilotes de capture DSY : démarrage, film ; 101 lignes, 2026-12-03) et `core_spool.c` (file de débordement RAM/disque, états différés, fichiers de frontière ; 326 lignes, types partagés dans `core_internal.h`, suite 214/214, 2026-12-03) et `core_observe.c` (observateurs lectures/écritures/ROM/copies/ports, `CopyObs` et aides RAM dans `core_internal.h` ; 247 lignes, suite 220/220, 2026-12-03) sortis de `core.c` ; `core_sites.c` (tables de sites, clés, solveur ; 300 lignes) et `core_workers.c` (fils de travail, identité des checkpoints, pilote ; 986 lignes, suite 220/220, 2026-12-03) sortis aussi ; le recorder de vol du film TAS (`core_flight_open`) est sorti dans `core_screen.c` (2026-12-04, suite 126/126) ; restent la boucle TAS, les checkpoints et les forks dans `run_path` (`core.c` : 1 123 lignes, dont une boucle `for(;;)` de ~950 lignes aux ~60 locales partagées : la couper demande un contexte de chemin `PathCtx`, risqué sans gain fonctionnel) ; la table des variables est dans `docs/VARIABLES.fr.md` (110 variables, toutes documentées ; les rôles issus d’une lecture du code (non du commentaire) sont à confirmer par le propriétaire).** Modules : frontière/spool,
boucle TAS, écran/flight recorder, checkpoints, forks. Un `DpExploreCfg` rempli une seule fois ; une
table unique, documentée, des variables `DEEPEEL_*`. Les contrats pincés par `test_core` et
`test_coverage` servent de filet.

**C3. Registres matériel : test de parité (M) — FAIT pour la Saturn (`tests/saturn_memmap_parity.py`, memory map du propriétaire ; relève `PARALLELIO = 0x2010007`, adresse à 7 chiffres, défaut de la map) ; NES, WonderSwan et NGP faits (`tests/{nes,ws,ngp}_regs_parity.py`, adresses de dispatch du runtime m0boy ; NGP : le port `0x21` est volontairement « inutilisé ») ; MSX fait aussi (`msx_regs_parity.py`) . PCE : dispatch par masques (`at & 7`) sans adresses littérales, un test de parité n’apporterait rien au-delà du registre (VCE `$0400-$0407` déjà couvert). GP32 fait (`gp32_regs_parity.py`, bases de périphériques de `s3c2400.c`) ; SG/SMS/GG décodent par masque de port (comme le PCE), sans test.** Les 10 `registry.c` (1 139 lignes) sont recopiés du
dispatch des runtimes m0boy. Un test échoue si un port géré par le runtime manque au registre.

**C4. CMake : `dp_embed_runtime()` (S) — FAIT.** Le bloc « runtime embarqué + préfixe objcopy » est répété
pour sms, nes, ngp, ws (le script est devenu `cmake/dp_prefix_symbols.cmake`).

## Phase D — nettoyage

**D1. Doublons Python / C (S à M) — `rip_verify.py` retiré (le C fait foi) ; `music_index.py` reste le constructeur d'index, le C n'étant que le lecteur ; tri des 25 scripts de `tools/` fait (2026-12-03) : **à garder, hors génériques** — analyses de référence ponctuelles liées à un jeu (`ladx_disasm_ref`, `ladx_cov_check`, `s1disasm_ref`, `ida_asm_cov`, `ida_idb_code`, `rom_unused`), pilotes d'émulateur externe (`bizhawk_gb_driver`, `dsydiff`, `dsy1_cmp`), `tasmeta` (obligatoire pour les outils Python, voir AGENTS.md) ; **candidats au portage en C** (génériques, utilisés par la campagne) — `compat_matrix` → `deepeel compat` (**`compat_table` porté : `deepeel compat table`, sortie identique octet pour octet sauf la ligne « Généré par », `tools/compat_table.py` retiré, 2026-12-03**), `tasvideos_fetch`, `bab_fetch`, `romset_batch`, `scan_all`, **`compare_platforms` porté (`deepeel compat compare`, sortie identique sur 1 266 lignes, 2026-12-03)** ; **`audit_matrix` porté (`deepeel compat audit`, 2026-12-03)** ; **décision 2026-12-03 : `bab_fetch` et `romset_batch` restent en Python** — ce sont des orchestrateurs d’outils externes (7z, mono/mcs, zip, groupes de processus, tranches de temps, heuristique de verdict TAS), pas du noyau ; un portage en C n’ajouterait aucune couverture et dupliquerait des dépendances externes (`romset_batch` lit déjà `emulatorVersion` dans l’API TASVideos, conforme à AGENTS.md). `compat_matrix` (table de ROMs codée en dur, pilote les émulateurs externes via `bizhawk_gb_driver.py`) et `scan_all` (documenté dans `README.md`, recette par répertoire ; la campagne C la recouvre en partie) restent aussi en Python pour la même raison : **D1 clos**, plus aucun portage en attente.** `tools/rip_verify.py` et `tools/music_index.py` ont des
équivalents C (`src/core/rip_verify.c`, `music_index.c`) : décider lequel fait foi, retirer l'autre.
Trier les 27 scripts par la règle « générique → C » (candidats : `compat_matrix`/`compat_table` →
`deepeel compat`, `tasvideos_fetch`, `bab_fetch`).

**D2. Films par plateforme (M, à vérifier) — identité SHA-1 mutualisée (`dp_tas_sha1_identity`, `src/core/sha1.c`) pour NES/PCE ; les chargeurs fm2/bk2/vbm diffèrent réellement par format et restent par plateforme (justifié : champs de touches et en-têtes propres).** `src/platform/{nes,pce,sega}/tas.c` (572 lignes)
contre `src/explore/tas.c` (496) : fusion probable.

**D3. Résidus des moteurs retirés (S) — FAIT (en-têtes `explore.h` réduits aux options ; audits marqués archive).** Les `explore.h` de NES (144 l.) et PCE (124 l.) datent des
moteurs historiques : y trier ce qui vit encore (types) et déplacer ou supprimer le reste ; retirer
les mentions « historique » de `COUVERTURE.fr.md` §1, `AUDIT-PARITE-MOTEURS.fr.md`,
`PLAN-SUPPORT-EXPLORATION.fr.md`.

**D4. Docs et fixtures (M) — critère d'écran documenté (`docs/CRITERE-ECRAN.fr.md`) ; `GB.fr.md` coupé en doc de référence (1 515 lignes) + `GB-HISTORIQUE.fr.md` (journal des versions, 5 542 lignes, où vont désormais les notes de version) ; `build_fixtures.py` (2 320 lignes) devient un point d’entrée de 30 lignes + `tests/fixtures/` (un module par famille ; 245 fichiers générés identiques, contenu des 4 `.bk2` identique, zips datés).** Découper `docs/GB.fr.md` par sujet. Découper
`tests/build_fixtures.py` (129 Ko) par plateforme. Documenter dans `docs/` le critère d'écran, les
options `--screen-every/--screen-pct/--screen-tol`, `DEEPEEL_SCREEN_OUT`, `DEEPEEL_SCREEN_REMAP`,
l'image native NES.

**D5. Hygiène du dépôt (S) — `build-*/` est dans `.gitignore` (fait).** Ajouter `build-saturn/` (et tout `build-*/`) au `.gitignore`.
Nettoyer `output/` (115 Go ; les gros essais vont sur `/run/media/m/Windows/deepeel-data`).
Incrémenter la version (0.508.0) pour les changements d'écran déjà commités.

## Phase E — Saturn : adapter aux normes puis terminer

Le travail Saturn d'une autre session a été **interrompu en plein milieu** ; il est dans l'arbre de
travail, non commité, mêlé à d'autres modifications. État constaté :

- deepeel : `src/mach/saturn_machine.c` (340 l.), `src/mach/sh2_isa.c` (58 l.),
  `src/platform/saturn/registry.c` (293 l.) + `saturn_platform.h`, commande `cmd_saturn`
  (`deepeel saturn explore IMAGE`), `deepeel regs saturn`, bloc CMake `m0boy_saturn_runtime`,
  fixtures `fix_saturn.bin/.iso/_raw.bin` dans `tests/`.
- m0boy : `targets/saturn/` (runtime `sh2.c` 475 l., bus, périphériques, image 165 l., hôte) et
  `recompiler/src/system/saturn/cartridge.cpp` (44 l.), non suivis ; modifications de
  `recompiler/…` (`system.h`, `system.cpp`, `main.cpp`, `m0boy_main.cpp`) à démêler du reste.
- Registre : repris de `r043v/sega.saturn.memory.map` (SMPC, VDP1, VDP2, SCU), sans `impl`.

**Note importante : la memory map du propriétaire.** `https://github.com/r043v/sega.saturn.memory.map`
est la memory map de la Saturn en champs de bits, écrite **à la main par le propriétaire** (r043v) ; elle
lui tient à cœur et doit être **utilisée en priorité** (source du registre `src/platform/saturn/registry.c`,
déjà adaptée de la révision `ff901a8`). Elle est imparfaite et boguée (notamment des inversions du sens des
champs de bits). Règles :

- ne pas la contourner par une table parallèle : la corriger à la source ;
- chaque correction se vérifie contre une référence (manuels matériel, comportement observé sur le runtime
  m0boy, ou sur un émulateur de référence) et se note dans le message de commit (quel champ, quel sens, quelle preuve) ;
- les corrections sont **commitées dans ce dépôt** (autorisation du propriétaire : c'est ainsi que
  l'accès au dépôt est donné) ; ne **pas** pousser sans que le propriétaire le demande, un push étant
  une action sortante ;
- côté deepeel, les décalages d'octets explicites du registre restent (ils rendent la disposition SMPC en
  voies impaires indépendante des champs de bits de l'hôte) ; l'ordre des bits d'un champ, lui, se déduit
  de la source corrigée, jamais de l'ABI du compilateur ;
- ajouter un test de parité entre la memory map et `registry.c` (C3), et tenir `impl` à jour à mesure que le
  cœur modélise un registre.

Étapes :

1. **Inventaire et séparation (S).** Cloner la memory map du propriétaire (hors du dépôt deepeel) et la relire avec le registre ; lire le travail existant en entier ; séparer dans les deux
   dépôts les hunks Saturn des hunks sans rapport (blob reconstruit depuis HEAD, comme pour `core.c`) ;
   ne rien commiter qui ne compile pas ; ajouter `build-saturn/` au `.gitignore` (D5).
2. **Mise aux normes (M).** Appliquer A1 (squelette de wrapper), A2 (`render`/`watch` natifs, images
   VDP2/VDP1), clés ROM compactes (index de la ROM, jamais un décalage de segment), `exec_outside`
   et `exec_wram_rom` pour le code exécuté en RAM (la Saturn exécute presque tout depuis la WRAM,
   donc ce rattachement est central), contrat `required`/`forced`, bornage et saturation rapportés,
   sans division obligatoire (`feedback-no-divisions` : le SH-2 a un diviseur matériel, à modéliser
   sans division hôte superflue). Commentaires en anglais, docs en français, `docs/platform/saturn/MATERIEL.fr.md`.
3. **Terminer le cœur d'exploration (L).** SH-2 : jeu d'instructions complet *(vérifié 2026-12-03 : le décodeur du runtime couvre exactement les 53 752 opcodes SH7604, épinglé par `tests/test_sh2_decode.c` ; le disque ISA de 58 lignes n'est qu'une façade sur ce décodeur)*, délais de branchement, deux SH-2 (maître/esclave), SCU/DMA,
   interruptions (V-Blank, H-Blank, timers), SMPC, CD-ROM : lecture du cue/bin MODE1/2352 (la
   détection existe déjà : secteur 2352 si l'en-tête `SEGA SEGASATURN ` est à l'octet 16), chargement
   de l'IP.BIN, des zones AREA SYMBOL/PROGRAM, sauts de fichiers. Copies ROM→RAM, banques de la
   cartouche, enregistrements de copie.
4. **Tests (M).** Fixtures générées par `tests/build_fixtures.py` (jamais de ROM dans le dépôt) :
   instructions SH-2 une à une, conditionnels, DMA, copie verbatim ROM→WRAM suivie d'exécution.
5. **Essai réel : Sonic Jam (Japan) (Rev A).** Extrait pour les essais **hors du dépôt** dans
   `/run/media/m/Windows/deepeel-data/roms-saturn/sonic-jam-rev-a/` (`.cue` + Track 1
   `MODE1/2352` 631 Mo + Track 2 audio 3,9 Mo ; l'en-tête `SEGA SEGASATURN SEGA ENTERPRISES` est
   confirmé). Un run à la fois, `TMPDIR` et `--out` sur le disque Windows, `SDL_AUDIODRIVER=dummy`.
   Les nombres obtenus sont des observations de l'outil, pas des mesures matérielles. Prérequis
   probable : lecteur de `.cue` et de plusieurs pistes (piste audio ignorée pour l'exploration).
6. **Recompilation et release (L, après validation).** Côté m0boy : `targets/saturn` et
   `recompiler/src/system/saturn` (objectif final : recompilation statique sans interpréteur annexe) ;
   mise à jour de `docs/EMULATEURS.fr.md`, de la matrice de couverture, version incrémentée.

## Phase F — m0boy

**F1. Fichiers cibles dupliqués (S) — examiné : les deux `sg_audio.h` ne diffèrent que par l’include et deux noms de fonction (cales de 7 lignes copiées par `sg1000/generator.cpp`) ; les deux `md_audio.h` ne sont pas des doublons (arithmétique 64 bits par rythme pour l’ESP32 contre 32 bits pour m0plus). Aucune fusion : elle exigerait de modifier le générateur, dont des fichiers sont déjà modifiés non commités (F2).** `sg_audio.h` (2 copies, 6 lignes de différence sur 10),
`md_audio.h` (2 copies, 28 sur 34), les `gbl_config.h` de test (3) : remonter dans
`targets/common/runtime`.

**F2. Hygiène (S).** 12 fichiers modifiés non commités (`recompiler/…`, `docs/GP32.fr.md`,
`targets/gp32/aka/gp32_aka.c`, `make_aka.py`…) à trier par sujet ; `tools/` contient environ 70 Mo de
binaires non suivis (AKA_Emulator, `aka_launcher.bin` et sa sauvegarde) à sortir du répertoire ;
archiver ou mettre à jour les docs datées (`META_STATUS_2026-09-30`, `ANALYSE_GG_SMS_2026-10-14`).

**F3. Squelette d'émetteur commun (L, risque élevé) — tests de référence posés 2026-12-03 (m0boy `tests/test_sg1000_golden.py` : condensat des sources générées par cible et mode, test `sg1000_generated_sources_reference`) ; la refonte reste à faire.** Les émetteurs par système (snes 1 543, sg1000
1 412, pce 1 253, vectrex 1 044, nes 840, md 770, ngp 525 lignes) suivent le même enchaînement
(`plan`, `emit_region`, `emit_ins`, `select`, `decode`). La duplication textuelle est faible
(générateurs similaires à 5–26 %) ; le doublon est structurel. À étudier sur `ir_builder` (utilisé
surtout par SM83 ? à vérifier). Règle bloquante : le firmware SG-1000 doit rester identique octet
pour octet ; poser des tests de référence **avant** toute refonte.

**F4. Audit des frontends (L) — audit de premier niveau fait (2026-12-03) : aucun fichier homonyme entre `m0plus` et `meta` (host, platform, runtime) ; les noyaux CPU diffèrent (ARMv6-M dans `m0plus/gm0/gm0.c`, ARM920T dans `gp32/runtime/arm920t.c`, LR35902 dans `meta/runtime/gbl_*`) ; `consoles` ne compte que 3,6 k lignes de C. Aucune factorisation sûre n'est apparente à ce niveau ; un audit fonction par fonction des couches `host`/`display` reste à faire avant toute refonte.** `m0plus` (12,3 k lignes), `meta` (11,3 k), `gp32` (12,9 k) et
`consoles` (5,8 k) ont des couches `host/platform/runtime` parallèles. Contenu non lu : l'ampleur
de la factorisation possible est inconnue, d'où un audit par couche avant de décider.

## Ordre de passage

1. A1, A2 (le contrat), avec D5 (hygiène minimale).
2. Phase E (Saturn) étapes 1 à 3, en profitant de A1/A2 : Saturn est le premier consommateur du
   contrat unifié, donc aucune dette de plus.
3. B1, B2, B3 ; puis E étapes 4 et 5 (Sonic Jam) ; B4 en tâche de fond.
4. C1 à C4, D1 à D4 (nettoyages à faible risque en intercalaire).
5. E étape 6, F1, F2, puis F3/F4 seulement après audit et tests de référence.


**Note D1 (2026-12-03).** `tools/scan_all.py` n'est référencé par aucun test ni par le code ; son mode `scan-z80` passait `--indirect-total`, option disparue du noyau (retirée du script), et son `digest` lit le schéma de `summary.json` de l'ère 0.249 (`closure`, `tree`, `queue_overflows`…) non revérifié contre le noyau actuel. Avant de le porter en C, décider s'il est encore utilisé : le porter à l'aveugle figerait un schéma peut-être périmé.
**`tasvideos_fetch` porté (2026-12-03)** : `deepeel tasfetch` couvre aussi `--search`, `--system`, `--game`, `--game-id` ; `--search` identique au Python sur 50 lignes ; script retiré.

## Calage du boot Saturn (2026-12-03)

Avec un BIOS fourni, le cœur démarre au vecteur de reset du BIOS sans précharger l'image en HWRAM (m0boy `saturn_boot`).
Contre un flux Yabause (240pSuite, BIOS US), `deepeel desync yb.dsy me.dsy --offset-a 1` : zone de travail du BIOS
(HWRAM `$06000000`–`$06001FFF`) en avance de quelques octets côté cœur (26 octets à la trame 20, nature sous-trame) ;
hors de cette zone l'accord tient jusqu'à la trame 72, où Yabause écrit en HWRAM `$06010002`… des données que le cœur
n'a pas (piste : fidélité du CD block pendant le chargement). À reprendre à partir de là.

Sonde `saturn_bios_probe BIOS ISO PAS` (`tools/`, cible CMake `saturn_bios_probe`) : avec le BIOS US et 240pSuite, le cœur
exécute le BIOS, le CD block reçoit 21 commandes vers 50 M de pas puis ~22 par 10 M de pas, 0 non gérée, et le PC arrive
dans le code du disque (`$0602xxxx`, boucle d'attente `$060402e4`). Le BIOS réel démarre donc le jeu de bout en bout ;
l'écart à Yabause (trame 72) est un écart de rythme du chargement CD, pas un échec de chargement.
